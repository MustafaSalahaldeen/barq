// Files that are there more than once, with exactly the same content. Nothing is chosen by itself, one of each always
// stays, and what is chosen goes to the Recycle Bin, after it was compared byte by byte with the one that stays.
#include "filewin.h"
#include <atomic>
#include <bcrypt.h>

static constexpr UINT_PTR T_TWINS = 424;
static constexpr DWORD FAR_ = FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN | FILE_ATTRIBUTE_OFFLINE; // only in the cloud: reading would fetch it
bool bin_it(const wstring& p);             // leave.cpp

namespace {
struct Copy { wstring path; double size = 0; ULONGLONG when = 0; bool on = false; }; // on: chosen, to go
typedef vector<Copy> Same;
struct Work { std::atomic<bool> stop{false}; std::atomic<unsigned> files{0}; std::atomic<double> read{0}, all{0}; };
}
static wstring long_(const wstring& p) { return p.rfind(L"\\\\", 0) == 0 ? p : L"\\\\?\\" + p; }

// ================================================================ looking
static bool closed_(const wstring& dir) { // belongs to Windows or to programs: they want their copies
    static const vector<wstring> no = [] {
        vector<wstring> v;
        for (auto& f : {FOLDERID_Windows, FOLDERID_ProgramFiles, FOLDERID_ProgramFilesX86, FOLDERID_ProgramData, FOLDERID_RoamingAppData, FOLDERID_LocalAppData, FOLDERID_LocalAppDataLow}) {
            PWSTR p = nullptr;
            if (SUCCEEDED(SHGetKnownFolderPath(f, KF_FLAG_DONT_VERIFY, nullptr, &p))) v.push_back(lower(p));
            CoTaskMemFree(p);
        }
        return v;
    }();
    wstring l = lower(dir);
#ifdef BARQ_PROF
    if (l.rfind(lower(data_dir()), 0) == 0) return false; // where the tests are
#endif
    for (auto& n : no) if (l == n || l.rfind(n + L"\\", 0) == 0) return true;
    return false;
}
static bool skip(const wchar_t* n) { // folders of tools: what is in them is meant to be there
    wstring l = lower(n);
    for (const wchar_t* k : {L"node_modules", L"$recycle.bin", L"system volume information", L"steamapps", L"__pycache__", L"windowsapps"}) if (l == k) return true;
    return l[0] == L'.';
}
static void walk(const wstring& dir, double least, vector<Copy>& o, Work& w, int depth) {
    if (w.stop || depth > 100 || o.size() > 400000 || closed_(dir)) return;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileExW((long_(dir) + L"\\*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        DWORD a = f.dwFileAttributes;
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..") || (a & (FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN))) continue;
        if ((a & FILE_ATTRIBUTE_REPARSE_POINT) && IsReparseTagNameSurrogate(f.dwReserved0)) continue; // a link
        if (a & FILE_ATTRIBUTE_DIRECTORY) { if (!(a & FILE_ATTRIBUTE_RECALL_ON_OPEN) && !skip(f.cFileName)) walk(dir + L"\\" + f.cFileName, least, o, w, depth + 1); continue; }
        ++w.files;
        double size = (double)((ULONGLONG)f.nFileSizeHigh << 32 | f.nFileSizeLow);
        if ((a & FAR_) || size < 1 || size < least) continue;
        o.push_back({dir + L"\\" + f.cFileName, size, (ULONGLONG)f.ftLastWriteTime.dwHighDateTime << 32 | f.ftLastWriteTime.dwLowDateTime});
    } while (!w.stop && FindNextFileW(h, &f));
    FindClose(h);
}
static HANDLE open_(const wstring& p) { return CreateFileW(long_(p).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr); }
static string number_of(HANDLE h) { // two names can be one and the same file
    BY_HANDLE_FILE_INFORMATION i{};
    if (!GetFileInformationByHandle(h, &i)) return "";
    char b[64];
    snprintf(b, 64, "%lx-%lx-%lx", i.dwVolumeSerialNumber, i.nFileIndexHigh, i.nFileIndexLow);
    return b;
}
static string print_of(const wstring& p, double most, Work& w, vector<char>& buf, string* number) { // SHA-256 of all of it, or of so many bytes at its beginning; "" where it can not be read
    HANDLE h = open_(p);
    if (h == INVALID_HANDLE_VALUE) return "";
    if (number) *number = number_of(h);
    BCRYPT_HASH_HANDLE k = nullptr;
    string o;
    if (BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &k, nullptr, 0, nullptr, 0, 0) >= 0) {
        DWORD got = 0;
        bool ok = true;
        double n = 0;
        while (n < most && !w.stop && (ok = ReadFile(h, buf.data(), (DWORD)std::min<double>((double)buf.size(), most - n), &got, nullptr) != 0) && got) BCryptHashData(k, (PUCHAR)buf.data(), got, 0), n += got, w.read = w.read + got;
        UCHAR d[32];
        if (ok && !w.stop && BCryptFinishHash(k, d, 32, 0) >= 0) o.assign((char*)d, 32);
        BCryptDestroyHash(k);
    }
    CloseHandle(h);
    return o;
}
static vector<Same> find(const vector<wstring>& dirs, double least, Work& w) {
    vector<Copy> all;
    vector<wstring> d;
    for (auto x : dirs) { while (x.size() > 3 && x.back() == L'\\') x.pop_back(); if (x.size() == 3) x.pop_back(); d.push_back(x); }
    for (size_t i = 0; i < d.size(); ++i) { // one inside of another would show every file twice
        bool in = false;
        for (size_t j = 0; j < d.size(); ++j) if (i != j) { wstring a = lower(d[i]), b = lower(d[j]); in |= a.rfind(b + L"\\", 0) == 0 || (a == b && j < i); }
        if (!in) walk(d[i], least, all, w, 0);
    }
    std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.size > b.size; });
    static constexpr double FIRST = 65536;
    double sum = 0;
    for (size_t i = 0, j; i < all.size(); i = j) { for (j = i + 1; j < all.size() && all[j].size == all[i].size; ++j); if (j - i > 1) sum += (j - i) * all[i].size; }
    w.all = sum;
    vector<Same> o;
    vector<char> buf(1 << 20);
    for (size_t i = 0, j; i < all.size() && !w.stop; i = j) {
        for (j = i + 1; j < all.size() && all[j].size == all[i].size; ++j);
        if (j - i < 2) continue;
        std::map<string, vector<size_t>> first;
        vector<string> seen;
        double before = w.read;
        for (size_t k = i; k < j && !w.stop; ++k) {
            string no, p = print_of(all[k].path, FIRST, w, buf, &no);
            if (p.empty() || (!no.empty() && std::find(seen.begin(), seen.end(), no) != seen.end())) continue; // the same file under another name takes no room
            seen.push_back(no), first[p].push_back(k);
        }
        for (auto& [p, v] : first) {
            if (v.size() < 2 || w.stop) continue;
            std::map<string, Same> whole;
            for (size_t k : v) if (string q = all[k].size <= FIRST ? p : print_of(all[k].path, 1e18, w, buf, nullptr); !q.empty()) whole[q].push_back(all[k]);
            for (auto& [q, s] : whole) if (s.size() > 1) o.push_back(s);
        }
        w.read = before + (j - i) * all[i].size; // so the ring goes on also where little had to be read
    }
    if (w.stop) o.clear();
    std::sort(o.begin(), o.end(), [](auto& a, auto& b) { return a[0].size * (a.size() - 1) > b[0].size * (b.size() - 1); });
    return o;
}
static bool equal(const wstring& a, const wstring& b) { // every byte, right before one of them goes
    HANDLE x = open_(a), y = open_(b);
    bool ok = x != INVALID_HANDLE_VALUE && y != INVALID_HANDLE_VALUE;
    if (ok) if (string n = number_of(x); n.empty() || n == number_of(y)) ok = false; // one file: with it both would be gone
    vector<char> p(1 << 20), q(1 << 20);
    while (ok) {
        DWORD m = 0, n = 0;
        ok = ReadFile(x, p.data(), (DWORD)p.size(), &m, nullptr) && ReadFile(y, q.data(), (DWORD)q.size(), &n, nullptr) && m == n && !memcmp(p.data(), q.data(), m);
        if (!m) break;
    }
    if (x != INVALID_HANDLE_VALUE) CloseHandle(x);
    if (y != INVALID_HANDLE_VALUE) CloseHandle(y);
    return ok;
}
static int plainness(const wstring& path) { // which one is the original? The fewer the better
    wstring l = lower(path), n = l.substr(l.find_last_of(L'\\') + 1), stem = n.substr(0, n.find_last_of(L'.'));
    int k = 0;
    if (stem.size() > 3 && stem.back() == L')' && stem.find(L'(') != wstring::npos) k += 4; // "photo (1)"
    for (const wchar_t* w : {L" - copy", L"copy of", L" copy", L"نسخة", L"- نسخة"}) if (stem.find(w) != wstring::npos) { k += 4; break; }
    if (l.find(L"\\downloads\\") != wstring::npos || l.find(L"\\temp\\") != wstring::npos) k += 2;
    return k;
}
static size_t the_first(const Same& s) { // plain name, then the older one, then the shorter way
    size_t b = 0;
    for (size_t i = 1; i < s.size(); ++i) {
        int p = plainness(s[i].path), q = plainness(s[b].path);
        if (p != q ? p < q : s[i].when != s[b].when ? s[i].when < s[b].when : s[i].path.size() < s[b].path.size()) b = i;
    }
    return b;
}
static bool may_choose(const Same& s, size_t i) { size_t n = 0; for (auto& c : s) n += !c.on; return s[i].on || n > 1; } // one of them stays
static vector<Same> take(vector<Same> g, int& gone, double& room, int& left_) { // the chosen ones into the bin; returns what is still there twice
    for (auto& s : g) {
        const Copy* k = nullptr;
        for (auto& c : s) if (!c.on) { k = &c; break; }
        if (!k) { for (auto& c : s) left_ += c.on, c.on = false; continue; }
        wstring keep = k->path;
        std::erase_if(s, [&](Copy& c) {
            if (!c.on) return false;
            if (equal(keep, c.path) && bin_it(c.path)) return ++gone, room += c.size, true;
            return ++left_, c.on = false, false;
        });
    }
    std::erase_if(g, [](auto& s) { return s.size() < 2; });
    return g;
}

// ================================================================ the window
namespace {
struct Twins : FileWin {
    vector<wstring> dirs;
    vector<Same> g;
    std::shared_ptr<Work> w;
    bool done = false, taking = false;
    int size_ = 1;
    ULONGLONG sure = 0;
    wstring said;
    void closed() override;
    void files(vector<wstring> v) override { for (auto& p : v) if (PathIsDirectoryW(p.c_str())) add(p); }
    void add(const wstring& p) {
        if (closed_(p)) { said = T(L"That folder belongs to Windows or to programs", L"هالمجلد لويندوز أو للبرامج"), touch(); return; }
        if (std::find(dirs.begin(), dirs.end(), p) == dirs.end() && dirs.size() < 12) dirs.push_back(p);
        fresh();
    }
    void fresh() { stop(), g.clear(), done = false, said.clear(), scroll = 0, touch(); }
    void stop() { if (w) w->stop = true; w.reset(), KillTimer(host, T_TWINS); }
    void go();
    void away();
    void chosen(int& n, double& b) const { n = 0, b = 0; for (auto& s : g) for (auto& c : s) if (c.on) ++n, b += c.size; }
    void paint() override {
        face(0xE8C8, T(L"Files that are there twice", L"ملفات مكررة"), T(L"The same to the last byte, whatever they are called", L"نفس المحتوى بالضبط، مهما كان اسمها"));
        Rc a{r.x + 22, r.y + 78, r.w - 44, r.h - 78 - 18};
        float x = a.x;
        for (size_t i = 0; i < dirs.size(); ++i) { // where it looks
            wstring n = name_of(dirs[i]).empty() ? ltr(dirs[i]) : name_of(dirs[i]);
            float cw = std::min(190.f, tw(n, 13, 600) + 62);
            if (x + cw > a.r()) x = a.x, a.y += 42, a.h -= 42;
            Rc c{x, a.y, cw, 34};
            fill(c, 17 * th.radius, th.fill2), glyph(0xE8B7, {c.x + 10, c.y, 16, c.h}, 13, th.accent), text(n, {c.x + 32, c.y, cw - 60, c.h - 1}, 13, th.text, LEFT, 600);
            hit(id("tdir", i), c, [](const Ev&) {}, CLICK, dirs[i]);
            iconbtn(id("tdx", i), {c.r() - 30, c.y + 4, 26, 26}, 0xE711, [this, i] { if (!taking) dirs.erase(dirs.begin() + i), fresh(); }, T(L"Not here", L"مش هون"), 9), x += cw + 8;
        }
        if (x + 150 > a.r()) x = a.x, a.y += 42, a.h -= 42;
        button(id("tadd"), {x, a.y, 142, 34}, 0xE710, T(L"Add a folder", L"أضف مجلد"), [this] { if (taking) return; auto v = files_ask(h, false); if (!v.empty()) add(v[0]); });
        a.y += 46, a.h -= 46;
        text(T(L"Larger than", L"أكبر من"), {a.x, a.y, 90, 34}, 13, th.dim);
        segs(id("tsize"), {a.x + 92, a.y, 330, 34}, {T(L"Any", L"الكل"), ltr(L"100 KB"), ltr(L"1 MB"), ltr(L"20 MB")}, size_, [this](int i) { if (!taking && i != size_) size_ = i, fresh(); });
        if (!w && !taking) button(id("tgo"), {a.r() - 150, a.y - 2, 150, 38}, 0xE721, done ? T(L"Look again", L"دوّر كمان مرة") : T(L"Look", L"دوّر"), [this] { go(); }, !done);
        a.y += 50, a.h -= 50;
        if (w || taking) {
            float f = w && w->all > 0 ? (float)std::min(.99, w->read / w->all) : 0;
            ring(a.cx(), a.cy() - 40, 34, 6, f > 0 ? f : .25f, th.accent, th.fill2);
            if (f > 0) text(fmt(L"%.0f%%", f * 100), {a.cx() - 40, a.cy() - 52, 80, 24}, 14, th.text, CENTER, 650);
            text(taking ? T(L"Comparing once more, then into the bin", L"بقارن كمان مرة، وبعدين عالسلة") : fmt(T(L"%u files", L"%u ملف"), (unsigned)w->files), {a.x, a.cy() + 14, a.w, 26}, 14, th.dim, CENTER);
            if (w) button(id("tstop"), {a.cx() - 70, a.cy() + 50, 140, 38}, 0, T(L"Stop", L"وقّف"), [this] { stop(), touch(); }, true);
            return;
        }
        if (g.empty()) {
            glyph(done ? 0xE73E : 0xE8C8, {a.x, a.cy() - 56, a.w, 40}, 32, done ? th.accent : th.dim);
            text(!said.empty() ? said : done ? T(L"Nothing is there twice", L"ما في إشي مكرر") : dirs.empty() ? T(L"Add a folder, or drop one here", L"أضف مجلد، أو ارميه هون") : T(L"Press \"Look\"", L"اكبس «دوّر»"), {a.x, a.cy() - 6, a.w, 26}, 15, th.text, CENTER, 600);
            text(T(L"Folders of Windows and of programs, links, and what is only in the cloud are left out.", L"مجلدات ويندوز والبرامج، والروابط، واللي بس بالسحابة ما بينحسبوا."), {a.x, a.cy() + 20, a.w, 22}, 13, th.dim, CENTER);
            return;
        }
        double could = 0;
        for (auto& s : g) could += s[0].size * (s.size() - 1);
        text(fmt(T(L"Groups: %d. %s could be free", L"مجموعات مكررة: %d، ممكن يفضى %s"), (int)g.size(), sz(could).c_str()), {a.x, a.y, a.w - 330, 34}, 14.5f, th.text, LEFT, 650);
        int n;
        double b;
        chosen(n, b);
        button(id("tall"), {a.r() - 300, a.y, 300, 34}, n ? 0xE711 : 0xE73A, n ? T(L"Choose nothing", L"شيل الاختيار") : T(L"Choose the copies, keep the original", L"اختار النسخ، وخلي الأصل"), [this, n] {
            for (auto& s : g) { size_t k = the_first(s); for (size_t i = 0; i < s.size(); ++i) s[i].on = !n && i != k; }
            sure = 0;
        });
        a.y += 44, a.h -= 44;
        vector<std::pair<int, int>> row; // a line for the group, then its files
        for (size_t i = 0; i < g.size(); ++i) { row.push_back({(int)i, -1}); for (size_t j = 0; j < g[i].size(); ++j) row.push_back({(int)i, (int)j}); }
        rows({a.x, a.y, a.w, a.h - 74}, row.size(), 42, [&](size_t k, Rc c) {
            Same& s = g[row[k].first];
            if (int j = row[k].second; j < 0) {
                text(name_of(s[the_first(s)].path), {c.x + 4, c.y + 12, c.w - 220, 26}, 14, th.text, LEFT, 650);
                text(fmt(T(L"%d times  ·  %s each", s.size() == 2 ? L"مرتين\u200F%.0d  ·  الوحدة %s" : L"\u200F%d مرات  ·  الوحدة %s"), s.size() == 2 && ar ? 0 : (int)s.size(), sz(s[0].size).c_str()), {c.r() - 260, c.y + 12, 256, 26}, 12.5f, th.dim, RIGHT);
            } else {
                Copy& f = s[j];
                c.h -= 4;
                uint64_t q = idw("tw", f.path);
                fill(c, 11 * th.radius, mix(th.fill, th.fill2, hov(q)));
                Rc x_{c.x + 12, c.cy() - 10, 20, 20};
                fill(x_, 6, f.on ? rgb(0xe5484d) : th.fill2);
                if (f.on) glyph(0xE74D, x_, 11, rgb(0xffffff));
                wstring d = dir_of(f.path);
                while (tw(d, 12.5f) > c.w - 330 && d.find(L'\\', 2) != wstring::npos) d = L"…" + d.substr(d.find(L'\\', 2));
                text(name_of(f.path), {c.x + 44, c.y, 240, c.h - 1}, 13, f.on ? th.dim : th.text, LEFT, 600), text(ltr(d), {c.x + 292, c.y, c.w - 336, c.h - 1}, 12.5f, th.dim);
                hit(q, c, [this, gi = row[k].first, j](const Ev&) {
                    if (!may_choose(g[gi], j)) said = T(L"One of them has to stay", L"لازم وحدة منهم تضل"); else g[gi][j].on = !g[gi][j].on, said.clear();
                    sure = 0;
                }, CLICK, f.path);
                iconbtn(q ^ 5, {c.r() - 36, c.cy() - 14, 28, 28}, 0xE838, [p = f.path] { run(L"explorer.exe", L"/select,\"" + p + L"\""); }, T(L"Show in Explorer", L"ورجيني إياه بالملفات"), 12);
            }
        });
        bool ask = sure && GetTickCount64() - sure < 6000;
        text(!said.empty() ? said : T(L"They go to the Recycle Bin and can be brought back. With OneDrive they go from the cloud as well.", L"بيروحوا عالسلة وبتقدر ترجّعهم. واللي بـOneDrive بيروح من السحابة كمان."), {a.x, a.b() - 58, a.w - 330, 44}, 12.5f, said.empty() ? th.dim : rgb(0xf5a524), LEFT, 400, TF_WRAP);
        if (n) button(id("tdel"), {a.r() - 310, a.b() - 52, 310, 40}, 0xE74D, ask ? T(L"Sure? Press again", L"متأكد؟ اكبس كمان مرة") : fmt(T(L"%d into the bin (%s)", L"\u200F%d عالسلة (%s)"), n, sz(b).c_str()), [this, ask] { if (ask) away(); else sure = GetTickCount64(); }, true);
    }
};
}
static Twins* win = nullptr;
void Twins::closed() { dead = true, stop(); if (win == this) win = nullptr; }
void Twins::go() {
    if (dirs.empty()) { said = T(L"Add a folder first", L"أضف مجلد أول"), touch(); return; }
    static const double least[] = {1, 1e5, 1e6, 2e7};
    fresh(), w = std::make_shared<Work>();
    SetTimer(host, T_TWINS, 250, [](HWND h, UINT, UINT_PTR t, DWORD) { if (win && win->w) win->touch(); else KillTimer(h, t); });
    bg([w = w, d = dirs, l = least[size_]] {
        SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN); // the disk serves everybody else first
        auto o = find(d, l, *w);
        SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_END);
        ui([w, o] { if (win && win->w == w) win->g = o, win->w.reset(), win->done = true, win->touch(); });
    });
}
void Twins::away() {
    taking = true, sure = 0, said.clear(), touch();
    bg([g = g] {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        int n = 0, l = 0;
        double b = 0;
        auto rest = take(g, n, b, l);
        CoUninitialize();
        ui([=] {
            wstring t = fmt(T(L"In the Recycle Bin now: %d, %s", L"صار بالسلة: %d، يعني %s"), n, sz(b).c_str());
            if (l) t += fmt(T(L". %d were left: changed meanwhile, or in use", L". وضل %d: تغيّروا بهالوقت أو مستخدمين"), l);
            if (win) win->g = rest, win->taking = false, win->said = t, win->touch(); else note_say({L"", 0xE74D, t, L"", {0, 0, 0, 0}, true}, 4000);
        });
    });
}
void twins_open() {
    if (!win) {
        win = new Twins, win->open_as(900, 720, T(L"Files that are there twice", L"ملفات مكررة"), true);
        if (wstring d = downloads_dir(); PathIsDirectoryW(d.c_str())) win->dirs.push_back(d);
    }
    win->show(true), activate(win->h);
}
void twins_end() { if (win) win->stop(); }

bool selftest_twins() {
    wstring d = data_dir() + L"\\tw";
    SHCreateDirectoryExW(nullptr, (d + L"\\a\\Downloads").c_str(), nullptr), SHCreateDirectoryExW(nullptr, (d + L"\\.git").c_str(), nullptr);
    string big(200000, 'x'), other = big;
    other[150000] = 'y'; // the same size and the same beginning
    vector<std::pair<const wchar_t*, const string*>> l{{L"\\one.bin", &big}, {L"\\a\\one (1).bin", &big}, {L"\\a\\Downloads\\two.bin", &big}, {L"\\a\\other.bin", &other}, {L"\\.git\\x.bin", &big}};
    for (auto& [n, s] : l) write_file(d + n, *s);
    write_file(d + L"\\small1", "abc"), write_file(d + L"\\small2", "abc"), write_file(d + L"\\empty1", ""), write_file(d + L"\\empty2", "");
    CreateHardLinkW((d + L"\\linked.bin").c_str(), (d + L"\\a\\other.bin").c_str(), nullptr);
    Work w;
    auto g = find({d, d + L"\\a", d + L"\\"}, 1, w);
    bool ok = closed_(d) || (g.size() == 2 && g[0].size() == 3 && g[1].size() == 2); // the real build does not look into its own folder
    if (!closed_(d)) {
        ok &= g[0][the_first(g[0])].path == d + L"\\one.bin" && find({d}, 1e5, w).size() == 1;
        Work s;
        s.stop = true, ok &= find({d}, 1, s).empty();
    }
    ok &= equal(d + L"\\one.bin", d + L"\\a\\one (1).bin") && !equal(d + L"\\one.bin", d + L"\\a\\other.bin") && !equal(d + L"\\linked.bin", d + L"\\a\\other.bin") && !equal(d + L"\\one.bin", d + L"\\one.bin") && !equal(d + L"\\one.bin", d + L"\\none");
    Same t{{d + L"\\one.bin", 1}, {d + L"\\a\\one (1).bin", 1}};
    ok &= may_choose(t, 0), t[0].on = true, ok &= !may_choose(t, 1) && may_choose(t, 0);
    int n = 0, left_ = 0;
    double b = 0;
    t[1].on = true, take({t}, n, b, left_), ok &= n == 0 && left_ == 2 && PathFileExistsW(t[0].path.c_str()) && PathFileExistsW(t[1].path.c_str()); // all of them chosen, however that came: none goes
    wchar_t win_[MAX_PATH]{};
    GetWindowsDirectoryW(win_, MAX_PATH);
    ok &= closed_(win_) && closed_(wstring(win_) + L"\\System32") && !closed_(wstring(win_) + L"xyz");
    for (auto& [x, s] : l) DeleteFileW((d + x).c_str());
    for (const wchar_t* x : {L"\\small1", L"\\small2", L"\\empty1", L"\\empty2", L"\\linked.bin"}) DeleteFileW((d + x).c_str());
    for (const wchar_t* x : {L"\\a\\Downloads", L"\\a", L"\\.git", L""}) RemoveDirectoryW((d + x).c_str());
    return ok;
}
#ifdef BARQ_PROF
void test_twins(int n) { // 0: a folder of the tests, 1: look, 2: choose the copies, 3: into the bin of the tests
    if (n == 0) { twins_open(), win->dirs = {data_dir() + L"\\twins"}, win->size_ = 0, win->fresh(); return; }
    if (!win) return;
    if (n == 1) win->go();
    if (n == 2) { for (auto& s : win->g) { size_t k = the_first(s); for (size_t i = 0; i < s.size(); ++i) s[i].on = i != k; } win->touch(); }
    if (n == 3) win->away();
}
#endif
