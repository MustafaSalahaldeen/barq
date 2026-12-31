// Text inside screenshots. Off until somebody switches it on, because it reads pictures: Windows itself recognises the text, on this
// PC, one picture at a time and only when nobody plays and the PC is not on battery. The reading happens in a process of its own
// (Barq.exe --seek), so what the recogniser needs is gone again afterwards. What it finds lies in one small file, shots.idx, and
// nowhere else; switching off deletes it.
#include "filewin.h"
#include "watch.h"
#include <atomic>
#include <thread>
#include <shlobj.h>

static const size_t MOST = 3000, LONGEST = 4000; // pictures (the newest ones), letters of each
namespace { struct Shot { wstring path, text; ULONGLONG time = 0, size = 0; }; }

// ================================================================ the file
static const char* HEAD = "barq shots 1\n";
static string seek_write(const vector<Shot>& v) {
    string o = HEAD;
    for (auto& s : v) o += utf8(s.path + fmt(L"|%llu|%llu|", s.time, s.size) + s.text) + "\n";
    return o;
}
static vector<Shot> seek_read(const string& b) {
    vector<Shot> v;
    if (b.rfind(HEAD, 0)) return v;
    for (size_t a = strlen(HEAD); a < b.size() && v.size() < MOST;) {
        size_t e = std::min(b.find('\n', a), b.size());
        wstring l = wide(b.substr(a, e - a));
        a = e + 1;
        size_t p = l.find(L'|'), q = p == wstring::npos ? p : l.find(L'|', p + 1), r = q == wstring::npos ? q : l.find(L'|', q + 1);
        if (r == wstring::npos || p < 4) continue;
        v.push_back({l.substr(0, p), l.substr(r + 1, LONGEST), _wcstoui64(l.c_str() + p + 1, nullptr, 10), _wcstoui64(l.c_str() + q + 1, nullptr, 10)});
    }
    return v;
}
static wstring flat(const wstring& s) { // as it is kept: one line, small letters, Arabic letters people mix up the same
    wstring o;
    for (wchar_t c : norm(s)) {
        if (c == 0x640) continue; // drawn out letters
        if (c < 32 || c == 0xA0) c = L' ';
        if (c != L' ' || (!o.empty() && o.back() != L' ')) o += c;
        if (o.size() >= LONGEST) break;
    }
    return trim(o);
}
static vector<wstring> seek_words(const wstring& q) { vector<wstring> v; for (auto& w : split(flat(q), L' ')) if (!w.empty()) v.push_back(w); return v; }
static vector<int> seek_find(const vector<Shot>& v, const vector<wstring>& w) { // all of the words; the newest first
    vector<int> o;
    if (w.empty()) return o;
    for (int i = 0; i < (int)v.size(); ++i) if (std::all_of(w.begin(), w.end(), [&](auto& x) { return v[i].text.find(x) != wstring::npos; })) o.push_back(i);
    std::sort(o.begin(), o.end(), [&](int a, int b) { return v[a].time > v[b].time; });
    return o;
}
static wstring around(const wstring& t, const vector<wstring>& w, size_t room) { // the text near the first word that was looked for
    size_t at = w.empty() ? 0 : t.find(w[0]);
    if (at == wstring::npos) at = 0;
    size_t a = at > room / 4 ? at - room / 4 : 0;
    if (a) if (size_t s = t.find(L' ', a); s != wstring::npos && s < at) a = s + 1;
    size_t e = std::min(t.size(), a + room);
    if (e < t.size()) if (size_t s = t.rfind(L' ', e); s != wstring::npos && s > at + w[0].size()) e = s;
    return (a ? L"\u2026" : L"") + t.substr(a, e - a) + (e < t.size() ? L"\u2026" : L"");
}

// ================================================================ the process that reads
static bool load(const wstring& path, vector<uint32_t>& px, int& w, int& h) {
    ComPtr<IWICImagingFactory> f;
    ComPtr<IWICBitmapDecoder> d;
    ComPtr<IWICBitmapFrameDecode> p;
    ComPtr<IWICBitmapScaler> s;
    ComPtr<IWICFormatConverter> c;
    UINT iw = 0, ih = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) || FAILED(f->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d)) || FAILED(d->GetFrame(0, &p)) || FAILED(p->GetSize(&iw, &ih)) || iw < 16 || ih < 16 || (ULONGLONG)iw * ih > 60000000) return false;
    float k = std::min(1.f, std::min(read_largest(), 8000) / (float)std::max(iw, ih));
    w = std::max(1, (int)(iw * k)), h = std::max(1, (int)(ih * k));
    if (FAILED(f->CreateBitmapScaler(&s)) || FAILED(s->Initialize(p.Get(), w, h, WICBitmapInterpolationModeFant)) || FAILED(f->CreateFormatConverter(&c)) || FAILED(c->Initialize(s.Get(), GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
    px.assign((size_t)w * h, 0);
    if (FAILED(c->CopyPixels(nullptr, w * 4, (UINT)px.size() * 4, (BYTE*)px.data()))) return false;
    for (auto& x : px) x |= 0xff000000;
    return true;
}
int seek_main() { // a path comes in, its text goes out, until nobody asks any more
    SetPriorityClass(GetCurrentProcess(), PROCESS_MODE_BACKGROUND_BEGIN), SetPriorityClass(GetCurrentProcess(), IDLE_PRIORITY_CLASS);
    std::thread([] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        HANDLE in = GetStdHandle(STD_INPUT_HANDLE), out = GetStdHandle(STD_OUTPUT_HANDLE);
        string all;
        char b[2048];
        DWORD n;
        while (ReadFile(in, b, sizeof b, &n, nullptr) && n) {
            all.append(b, n);
            for (size_t e; (e = all.find('\n')) != string::npos; all.erase(0, e + 1)) {
                vector<uint32_t> px;
                int w = 0, h = 0;
                string t = load(wide(all.substr(0, e)), px, w, h) ? utf8(flat(read_pixels(px, w, h))) : "";
                t += "\n";
                for (size_t i = 0; i < t.size(); i += n) if (!WriteFile(out, t.data() + i, (DWORD)(t.size() - i), &n, nullptr) || !n) return;
            }
        }
    }).join();
    TerminateProcess(GetCurrentProcess(), 0); // what WinRT started need not be taken apart
    return 0;
}
namespace {
struct Reader { // the other end of it
    HANDLE in = nullptr, out = nullptr, proc = nullptr;
    string rest;
    std::shared_ptr<std::atomic<ULONGLONG>> asked = std::make_shared<std::atomic<ULONGLONG>>(0);
    bool start() {
        SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
        HANDLE w = nullptr, r = nullptr;
        if (!CreatePipe(&out, &w, &sa, 0) || !CreatePipe(&r, &in, &sa, 0)) return false;
        SetHandleInformation(out, HANDLE_FLAG_INHERIT, 0), SetHandleInformation(in, HANDLE_FLAG_INHERIT, 0);
        SIZE_T n = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &n);
        vector<BYTE> mem(n);
        HANDLE two[2]{w, r};
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof si, si.StartupInfo.dwFlags = STARTF_USESTDHANDLES, si.StartupInfo.hStdOutput = w, si.StartupInfo.hStdInput = r;
        si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)mem.data();
        InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &n), UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, two, sizeof two, nullptr, nullptr);
        PROCESS_INFORMATION pi{};
        wstring c = L"\"" + exe_path() + L"\" --seek";
        bool ok = CreateProcessW(nullptr, c.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT | IDLE_PRIORITY_CLASS, nullptr, nullptr, &si.StartupInfo, &pi);
        CloseHandle(w), CloseHandle(r), DeleteProcThreadAttributeList(si.lpAttributeList);
        if (!ok) return false;
        CloseHandle(pi.hThread), proc = pi.hProcess;
        HANDLE k = nullptr;
        DuplicateHandle(GetCurrentProcess(), proc, GetCurrentProcess(), &k, 0, FALSE, DUPLICATE_SAME_ACCESS);
        bg([k, a = asked] { // a picture it hangs on for a minute is given up
            while (WaitForSingleObject(k, 5000) == WAIT_TIMEOUT) if (ULONGLONG t = *a; t && GetTickCount64() - t > 60000) TerminateProcess(k, 1);
            CloseHandle(k);
        });
        return true;
    }
    bool ask(const wstring& path, wstring& text) { // false: it is gone
        string q = utf8(path) + "\n";
        DWORD n;
        *asked = GetTickCount64();
        if (!WriteFile(in, q.data(), (DWORD)q.size(), &n, nullptr)) return false;
        char b[2048];
        size_t e;
        while ((e = rest.find('\n')) == string::npos) { if (!ReadFile(out, b, sizeof b, &n, nullptr) || !n || rest.size() > (1 << 20)) return false; rest.append(b, n); }
        *asked = 0, text = wide(rest.substr(0, e)), rest.erase(0, e + 1);
        return true;
    }
    void end() {
        if (in) CloseHandle(in);
        if (proc) { if (WaitForSingleObject(proc, 4000) == WAIT_TIMEOUT) TerminateProcess(proc, 1); CloseHandle(proc); }
        if (out) CloseHandle(out);
        in = out = proc = nullptr, rest.clear(), *asked = 0;
    }
};
}

// ================================================================ who reads when
static bool on() { return !demo && cfg.b("seek.on", false); }
static wstring file_() { return data_dir() + L"\\shots.idx"; }
static vector<wstring> seek_dirs() {
    vector<wstring> v = cfg.list("seek.dirs", L"", L'|');
    std::erase_if(v, [](auto& d) { return trim(d).empty(); });
    if (cfg.b("seek.own", true)) v.insert(v.begin(), shot_dir());
#ifdef BARQ_PROF
    std::erase_if(v, [](auto& d) { return lower(d).rfind(lower(data_dir()), 0) != 0; }); // tests never read the pictures of the user
#endif
    return v;
}
static std::shared_ptr<std::atomic<bool>> work; // set: stop after this picture
static bool again = false, waits = false;       // look once more; there is something to read, but not now
static int have = 0, todo = 0, cloud = 0;
static ULONGLONG gen = 1, kept_gen = 0, used_at = 0;
static vector<Shot> kept;                       // only while somebody searches
static vector<std::unique_ptr<Watch>> watches;
struct FindWin;
static void win_touch();
static bool good() {
    SYSTEM_POWER_STATUS p;
    return !play.on && !(GetSystemPowerStatus(&p) && p.ACLineStatus == 0);
}
static bool picture(const wstring& n) { wstring l = lower(n); for (auto* e : {L".png", L".jpg", L".jpeg", L".bmp", L".webp"}) if (l.ends_with(e)) return true; return false; }
static vector<Shot> there(const vector<wstring>& dirs, int& cloud_) { // the newest pictures of these folders
    vector<Shot> v;
    for (auto& d : dirs) {
        WIN32_FIND_DATAW f;
        HANDLE h = FindFirstFileExW((d + L"\\*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if ((f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !picture(f.cFileName)) continue;
            if (f.dwFileAttributes & (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN)) { ++cloud_; continue; } // only in the cloud: reading would fetch it
            ULONGLONG z = (ULONGLONG)f.nFileSizeHigh << 32 | f.nFileSizeLow;
            if (z < 200 || z > (40 << 20)) continue;
            v.push_back({d + L"\\" + f.cFileName, L"", (ULONGLONG)f.ftLastWriteTime.dwHighDateTime << 32 | f.ftLastWriteTime.dwLowDateTime, z});
        } while (FindNextFileW(h, &f));
        FindClose(h);
    }
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.time != b.time ? a.time > b.time : a.path < b.path; });
    v.erase(std::unique(v.begin(), v.end(), [](auto& a, auto& b) { return a.path == b.path; }), v.end());
    if (v.size() > MOST) v.resize(MOST);
    return v;
}
static void go_() {
    if (!on()) return;
    if (work) { again = true; return; }
    again = waits = false;
    auto stop = work = std::make_shared<std::atomic<bool>>(false);
    bg([stop, dirs = seek_dirs(), file = file_(), may = good()] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
        int c = 0;
        auto now = there(dirs, c);
        auto old = seek_read(read_file(file));
        std::unordered_map<wstring, Shot*> m;
        for (auto& s : old) m[s.path] = &s;
        vector<Shot> v;
        vector<Shot> miss;
        for (auto& s : now) if (auto i = m.find(s.path); i != m.end() && i->second->time == s.time && i->second->size == s.size) v.push_back(*i->second); else miss.push_back(s);
        bool changed = v.size() != old.size();
        auto tell = [&](int left) { ui([a = (int)v.size(), left, c] { have = a, todo = left, cloud = c, win_touch(), settings_touch(); }); };
        auto save = [&] { if (!*stop) if (changed) write_file(file, seek_write(v)), changed = false, ui([] { ++gen, win_touch(); }); };
        tell((int)miss.size());
        Reader r;
        bool run_ = may && !miss.empty() && r.start();
        size_t i = 0;
        for (int falls = 0; run_ && i < miss.size() && !*stop; ++i) {
            if (!r.ask(miss[i].path, miss[i].text)) { r.end(); if (++falls > 3 || !r.start()) break; } // it fell over this one: that counts as read, without text
            if (*stop) break;
            v.push_back(miss[i]), changed = true;
            if (i % 5 == 4) tell((int)(miss.size() - i - 1));
            if (i % 100 == 99) save();
            Sleep(120);
        }
        r.end();
        std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.time > b.time; });
        save();
        int left = (int)(miss.size() - i);
        tell(left);
        ui([stop, left] {
            if (!on()) { DeleteFileW(file_().c_str()); return; } // switched off in the very moment it was written
            if (work == stop) work = nullptr;
            waits = left > 0;
            if (again) go_();
        });
    });
}
static void soon() { SetTimer(host, 342, 2500, [](HWND h, UINT, UINT_PTR t, DWORD) { KillTimer(h, t), go_(); }); } // the file has to be written to its end first
static void halt(bool hold) { if (work && hold) *work = true, waits = true, again = false; }
static void forget() {
    if (work) *work = true, work = nullptr;
    again = waits = false, kept.clear(), kept.shrink_to_fit(), have = todo = cloud = 0, ++gen, DeleteFileW(file_().c_str()), win_touch();
}
void seek_sync() {
    static wstring was;
    wstring want;
    if (on()) for (auto& d : seek_dirs()) want += d + L"|";
    if (want == was && !want.empty()) return;
    bool first = was.empty();
    was = want, watches.clear(), KillTimer(host, 342);
    if (want.empty()) { if (!demo && (!first || PathFileExistsW(file_().c_str()))) forget(); return; }
    for (auto& d : seek_dirs()) if (auto w = std::make_unique<Watch>(); w->on_dir(d, soon)) watches.push_back(std::move(w));
    soon();
}
void seek_tick(bool) {
    if (work) { if (!*work && todo > 0 && !good()) halt(true); }
    else if (waits) { static int n = 0; if (++n % 20 == 0 && good()) go_(); } // a glance at the plug and the game, only while something is left
    if (!kept.empty() && GetTickCount64() - used_at > 45000) kept.clear(), kept.shrink_to_fit(), kept_gen = 0;
}
void seek_end() { if (work) *work = true; watches.clear(); }
static const vector<Shot>& look() {
    used_at = GetTickCount64();
    if (kept_gen != gen) kept = seek_read(read_file(file_())), kept_gen = gen;
    return kept;
}
vector<SeekHit> seek_for(const wstring& q, size_t most) { // for Start
    vector<SeekHit> o;
    auto w = seek_words(q);
    if (!on() || flat(q).size() < 3) return o;
    auto& v = look();
    for (int i : seek_find(v, w)) { if (o.size() >= most) break; o.push_back({v[i].path, around(v[i].text, w, 60)}); }
    return o;
}

// ================================================================ the window
static void open_(const wstring& p) { if (!only_said(L"picture " + p)) run(p); }
static void show_(const wstring& p) { if (!only_said(L"folder " + p)) run(L"explorer.exe", L"/select,\"" + p + L"\""); }
void seek_open(const wstring& p) { open_(p); }
static void copy_(const wstring& p) { // read once more, with its lines and letters as they are
    bg([p] {
        vector<uint32_t> px;
        int w = 0, h = 0;
        wstring t = load(p, px, w, h) ? read_pixels(px, w, h) : L"";
        ui([t] { if (!t.empty()) clip_use(t, false); note_say({L"", 0xE8C8, t.empty() ? T(L"No text found", L"ما لقيت نص") : T(L"Text copied", L"انتسخ النص"), t.empty() ? wstring() : fmt(T(L"%d letters", L"%d حرف"), (int)t.size()), {0, 0, 0, 0}, true}, 3000); });
    });
}
struct FindWin : WinFrame {
    Edit q;
    vector<int> res;
    vector<wstring> words;
    ULONGLONG at = 0;
    wstring for_;
    std::map<wstring, ComPtr<ID2D1Bitmap>> pics;
    std::shared_ptr<std::atomic<bool>> gone = std::make_shared<std::atomic<bool>>(false);
    bool busy = false;
    FindWin() : WinFrame(0xE721, T(L"Text inside screenshots", L"نص جوّا اللقطات")) { focus = &q, q.changed = [this] { scroll = 0; }; }
    void closed() override;
    void pic(const wstring& p) { // one after the other
        if (busy || pics.count(p)) return;
        busy = true;
        if (pics.size() > 40) pics.clear();
        bg([this, p, g = gone] {
            vector<uint32_t> px;
            bool ok = picture_read(p, 208, 120, px);
            ui([this, p, g, ok, px = std::move(px)] { if (*g) return; busy = false, pics[p] = ok ? make_bitmap(px.data(), 208, 120) : nullptr, touch(); });
        });
    }
    void paint() override {
        Rc r = frame_();
        if (!on()) {
            text(T(L"This is switched off", L"هاي مطفية"), {r.x, r.y + 110, r.w, 34}, 20, th.text, CENTER, 650);
            text(T(L"Switched on, Windows reads the text in your screenshots, on this PC, and you can search in it. The text is kept in one file that is deleted when you switch it off.", L"لما تشغّلها، ويندوز بيقرأ النص اللي بلقطاتك على جهازك، وبتقدر تدوّر فيه. النص بينحفظ بملف واحد بينحذف لما تطفّيها."), {r.x + 70, r.y + 150, r.w - 140, 70}, 13.5f, th.dim, CENTER, 400, TF_WRAP | TF_TOP);
            button(id("seekon"), {r.cx() - 90, r.y + 232, 180, 40}, 0xE73E, T(L"Switch it on", L"شغّلها"), [] { cfg.set("seek.on", true); }, true);
            return;
        }
        auto& v = look();
        if (at != gen || for_ != q.t) at = gen, for_ = q.t, words = seek_words(q.t), res = seek_find(v, words);
        field(id("q"), {r.x, r.y, r.w, 46}, q, T(L"A word you remember seeing", L"كلمة بتتذكر إنك شفتها"), 0xE721);
        wstring s_ = fmt(T(L"%d pictures read", L"انقرأ %d صورة"), have);
        if (todo) s_ += fmt(T(L"  ·  %d to go", L"  ·  ضايل %d"), todo);
        if (todo && !work) s_ += T(L", later: not on battery and not while you play", L"، بعدين: مش على البطارية ولا وإنت بتلعب");
        if (!words.empty()) s_ = fmt(T(L"%d found  ·  ", L"لقيت %d  ·  "), (int)res.size()) + s_;
        text(s_, {r.x + 4, r.y + 52, r.w - 8, 22}, 12.5f, th.dim);
        Rc l{r.x, r.y + 82, r.w, r.h - 82};
        if (res.empty()) {
            glyph(words.empty() ? 0xEB9F : 0xE721, {l.x, l.cy() - 60, l.w, 50}, 36, fade(th.dim, .6f));
            text(words.empty() ? T(L"Type a word that was in the picture", L"اكتب كلمة كانت بالصورة") : T(L"In none of them", L"ولا بوحدة منهم"), {l.x, l.cy(), l.w, 28}, 14, th.dim, CENTER);
            return;
        }
        const float RH = 88;
        most = std::max(0.f, res.size() * RH - l.h), scroll = std::min(scroll, most);
        float y0 = to(id("y"), scroll, 24);
        size_t from = hits.size();
        clip(l);
        for (int i = std::max(0, (int)(y0 / RH)); i < (int)res.size() && i * RH - y0 < l.h; ++i) {
            auto& x = v[res[i]];
            Rc a{l.x, l.y + i * RH - y0, l.w - 6, RH - 8};
            uint64_t k = idw("shot", x.path);
            fill(a, 14 * th.radius, mix(th.fill, th.fill2, hov(k) * .7f));
            Rc p{a.x + 10, a.y + 10, 104, 60};
            if (auto f = pics.find(x.path); f == pics.end()) fill(p, 8, th.fill2), pic(x.path);
            else if (f->second) img(f->second.Get(), p, 8);
            else fill(p, 8, th.fill2), glyph(0xEB9F, p, 20, th.dim);
            float tx = p.r() + 14, w_ = a.r() - tx - 92;
            FILETIME ft{(DWORD)x.time, (DWORD)(x.time >> 32)};
            SYSTEMTIME u, t;
            FileTimeToSystemTime(&ft, &u), SystemTimeToTzSpecificLocalTime(nullptr, &u, &t);
            wchar_t d[64]{};
            GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &t, L"d MMMM yyyy", d, 64, nullptr);
            text(ltr(name_of(x.path)), {tx, a.y + 8, w_ - 130, 20}, 13, th.text, LEFT, 600), text(d, {tx + w_ - 126, a.y + 8, 126, 20}, 11.5f, th.dim, RIGHT);
            wstring near_ = around(x.text, words, 170); // the words that were looked for stand out
            text(near_, {tx, a.y + 30, w_, 42}, 12.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP);
            hit(k, a, [this, p = x.path](const Ev& e) {
                int c = e.kind == CLICK ? 1 : popup(h, e.screen, {{1, T(L"Open", L"فتح")}, {2, T(L"Copy its text", L"انسخ النص اللي فيها")}, {3, T(L"Show in its folder", L"ورجيني إياها بمجلدها")}});
                if (c == 1) open_(p); else if (c == 2) copy_(p); else if (c == 3) show_(p);
            }, CLICK | RCLICK, L"");
            iconbtn(k + 1, {a.r() - 82, a.cy() - 17, 34, 34}, 0xE8C8, [p = x.path] { copy_(p); }, T(L"Copy its text", L"انسخ النص اللي فيها"), 14);
            iconbtn(k + 2, {a.r() - 44, a.cy() - 17, 34, 34}, 0xE838, [p = x.path] { show_(p); }, T(L"Show in its folder", L"ورجيني إياها بمجلدها"), 14);
        }
        unclip(), trim_hits(from, l), bar_(l, y0);
    }
};
static FindWin* win = nullptr;
void FindWin::closed() { *gone = true, dead = true; if (win == this) win = nullptr; }
static void win_touch() { if (win) win->touch(); }
void seek_window() {
    if (!win) win = new FindWin, win->start(720, 640, T(L"Text inside screenshots", L"نص جوّا اللقطات"));
    win->show(true), activate(win->h);
}

// ================================================================ settings
void seek_rows(Surface& u, Rows& s) {
    s.head(T(L"Text inside screenshots", L"نص جوّا اللقطات"));
    s.sw(T(L"Find screenshots by the words in them", L"لاقي اللقطات من الكلام اللي فيها"), T(L"Windows reads the pictures on this PC, slowly in the background. Switching off deletes what was read", L"ويندوز بيقرأ الصور على جهازك، شوي شوي بالخلفية. ولما تطفّيها بينحذف اللي انقرأ"), "seek.on", false);
    if (!cfg.b("seek.on", false)) return;
    wstring st = fmt(T(L"%d read", L"انقرأ %d"), have) + (todo ? fmt(T(L", %d to go", L"، ضايل %d"), todo) : L"") + (cloud ? fmt(T(L", %d only in the cloud are left out", L"، و%d بالسحابة بس ما بنقربهم"), cloud) : L"");
    Rc r = s.row(T(L"Languages Windows can read: ", L"اللغات اللي ويندوز بيقرأها: ") + read_languages(), st, 58, 270, 0xE8D2);
    u.button(id("skopen"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Search", L"دوّر"), seek_window, true);
    u.button(id("skagain"), {r.r() - 248, r.cy() - 18, 114, 36}, 0, T(L"Read again", L"اقرأ من جديد"), [] { forget(), soon(); });
    s.sw(T(L"The folder of Barq's screenshots", L"مجلد لقطات برق"), T(L"Only pictures right in it, not in folders below", L"بس الصور اللي فيه مباشرة، مش بالمجلدات اللي جوّاه"), "seek.own", true);
    auto v = cfg.list("seek.dirs", L"", L'|');
    for (size_t i = 0; i < v.size(); ++i) if (!trim(v[i]).empty()) {
        Rc d = s.row(ltr(v[i]), L"", 46, 60, 0xE8B7);
        u.iconbtn(id("skx", i), {d.r() - 44, d.cy() - 16, 32, 32}, 0xE711, [i] { auto w = cfg.list("seek.dirs", L"", L'|'); if (i < w.size()) w.erase(w.begin() + i), cfg.setlist("seek.dirs", w, L'|'); }, T(L"Remove", L"إزالة"), 11);
    }
    if (v.size() < 6) u.button(id("skadd"), {s.x, s.y + 2, 210, 38}, 0xE710, T(L"Another folder", L"مجلد ثاني"), [h = u.h] {
        auto f = files_ask(h, false);
        if (f.empty()) return;
        auto w = cfg.list("seek.dirs", L"", L'|');
        std::erase_if(w, [](auto& d) { return trim(d).empty(); });
        if (std::find(w.begin(), w.end(), f[0]) == w.end()) w.push_back(f[0]), cfg.setlist("seek.dirs", w, L'|');
    }), s.y += 50;
    s.sw(T(L"Also in Start's search", L"وكمان ببحث قائمة ابدأ"), T(L"After the programs, from three letters on", L"بعد البرامج، من ثلاث حروف وفوق"), "seek.start", true);
}

bool selftest_seek() {
    bool ok = flat(L"  Hello\r\n WORLD\tأَحْمَد  إلى المدرســة ") == L"hello world احمد الي المدرسه";
    vector<Shot> v{{L"C:\\a b\\1.png", L"invoice 2041 total paid", 100, 5}, {L"C:\\a b\\2.png", L"", 300, 6}, {L"C:\\ص\\3.png", L"فاتوره الكهرباء invoice", 200, 7}};
    auto b = seek_read(seek_write(v));
    ok &= b.size() == 3 && b[0].path == v[0].path && b[2].text == v[2].text && b[2].time == 200 && b[1].size == 6 && b[1].text.empty();
    ok &= seek_find(b, seek_words(L"INVOICE")) == vector<int>{2, 0} && seek_find(b, seek_words(L"total inv")) == vector<int>{0} && seek_find(b, seek_words(L"فاتورة")) == vector<int>{2} && seek_find(b, seek_words(L"nothing")).empty() && seek_find(b, seek_words(L"  ")).empty();
    ok &= seek_read("").empty() && seek_read("something else\nC:\\x.png|1|2|t").empty() && seek_read(string(HEAD) + "C:\\x.png\nC:\\x.png|1\n|||\nC:\\x.png|1|2|a|b\nrubbish").size() == 1; // a broken line is left out
    string big = HEAD;
    for (int i = 0; i < 5000; ++i) big += "C:\\" + std::to_string(i) + ".png|1|1|t\n";
    ok &= seek_read(big).size() == MOST && flat(wstring(20000, L'x')).size() == LONGEST;
    wstring t = L"one two three four five six seven eight nine ten eleven twelve";
    wstring a = around(t, {L"nine"}, 20);
    ok &= a.find(L"nine") != wstring::npos && a.size() < 26 && a.front() == L'\u2026' && around(L"short", {L"short"}, 50) == L"short" && around(L"", {}, 9).empty();
    return ok;
}
#ifdef BARQ_PROF
void test_seek(int n) { // 0 the state as a file, 1 the window, 2 read again, 3 as in a game, 4 and out of it
    static wstring q;
    if (n == 0) { string o = utf8(fmt(L"have %d todo %d cloud %d work %d waits %d watches %d kept %d\n", have, todo, cloud, work != nullptr, waits, (int)watches.size(), (int)kept.size())); if (win) for (int i : win->res) o += utf8(name_of(kept[i].path)) + "\n"; write_file(data_dir() + L"\\seek.txt", o); }
    if (n == 1) seek_window();
    if (n == 2) forget(), soon();
    if (n == 5) cfg.set("seek.on", false);
    if (n == 3) play.on = true;
    if (n == 4) play.on = false, waits = true;
}
#endif
