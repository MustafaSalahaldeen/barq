// The task manager in the look of Barq: what runs, what it costs, and how to end it.
// One question to Windows every two seconds, and only while the window is open.
#include "core.h"

struct Proc { DWORD pid = 0; ULONGLONG born = 0; wstring image, path, name; float cpu = 0; double mem = 0, io = 0; };
namespace {
struct Group {
    wstring key, name, path;
    vector<Proc> p;
    vector<HWND> h;
    float cpu = 0;
    double mem = 0, io = 0;
    bool hung = false, sys = false, self = false;
};
}

// ---------------------------------------------------------------- asking Windows
struct NtProc { // SYSTEM_PROCESS_INFORMATION, the header of Windows shows only half of it
    ULONG next, threads;
    LONGLONG mem_private;
    ULONG faults, threads_most;
    ULONGLONG cycles;
    LONGLONG born, user, kernel;
    struct { USHORT len, max; PWSTR s; } image;
    LONG prio;
    HANDLE pid, parent;
    ULONG handles, session;
    ULONG_PTR key;
    SIZE_T virt_most, virt;
    ULONG page_faults;
    SIZE_T ws_most, ws, quota[4], pagefile, pagefile_most, commit;
    LONGLONG read_n, write_n, other_n, read, write, other;
};
static LONG nt_query(int what, void* p, ULONG n, ULONG* got) {
    using F = LONG(NTAPI*)(int, void*, ULONG, ULONG*);
    static F f = (F)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation");
    return f ? f(what, p, n, got) : -1;
}
static wstring drive_path(const wstring& nt) { // \Device\HarddiskVolume3\x -> C:\x
    for (wchar_t c = L'A'; c <= L'Z'; ++c) {
        wchar_t d[] = {c, L':', 0}, to[300];
        if (!QueryDosDeviceW(d, to, 300)) continue;
        size_t n = wcslen(to);
        if (nt.size() > n && nt[n] == L'\\' && !_wcsnicmp(nt.c_str(), to, n)) return d + nt.substr(n);
    }
    return L"";
}
static wstring path_of(DWORD pid) {
    wchar_t b[1024];
    DWORD n = 1024;
    wstring o;
    if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        if (QueryFullProcessImageNameW(p, 0, b, &n)) o = b;
        CloseHandle(p);
    }
    if (!o.empty()) return o;
    struct { HANDLE pid; USHORT len, max; PWSTR s; } q{(HANDLE)(ULONG_PTR)pid, 0, sizeof b, b}; // also for programs of the system
    if (nt_query(88, &q, sizeof q, nullptr) >= 0 && q.len) o = drive_path(wstring(b, q.len / 2));
    return o;
}
wstring proc_path(DWORD pid) { return path_of(pid); } // for online.cpp
static wstring described(const wstring& path) { // what the program calls itself
    DWORD z, len = GetFileVersionInfoSizeW(path.c_str(), &z);
    vector<BYTE> b(len);
    struct { WORD l, c; }* tr;
    UINT k;
    wchar_t* s;
    if (len && GetFileVersionInfoW(path.c_str(), 0, len, b.data()) && VerQueryValueW(b.data(), L"\\VarFileInfo\\Translation", (void**)&tr, &k) && k >= 4 &&
        VerQueryValueW(b.data(), fmt(L"\\StringFileInfo\\%04x%04x\\FileDescription", tr->l, tr->c).c_str(), (void**)&s, &k) && k > 1) return trim(s);
    return L"";
}
static bool all_procs(vector<BYTE>& b) {
    ULONG n = 0;
    nt_query(5, nullptr, 0, &n);
    for (int i = 0; i < 4; ++i) {
        b.resize(n + 65536);
        if (nt_query(5, b.data(), (ULONG)b.size(), &n) >= 0) return true;
    }
    return false;
}
static vector<Proc> collect() { // on a thread of its own, never two at once
    struct Was { ULONGLONG born, time, io; wstring path; };
    static std::unordered_map<DWORD, Was> was;
    static std::unordered_map<wstring, wstring> names;
    static LARGE_INTEGER when{};
    vector<Proc> v;
    vector<BYTE> b;
    if (!all_procs(b)) return v;
    LARGE_INTEGER now, f;
    QueryPerformanceCounter(&now), QueryPerformanceFrequency(&f);
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    double sec = when.QuadPart ? (double)(now.QuadPart - when.QuadPart) / f.QuadPart : 0;
    if (sec > 30) sec = 0; // the window was closed in between
    when = now;
    std::unordered_map<DWORD, Was> next;
    for (size_t at = 0;;) {
        auto* q = (NtProc*)(b.data() + at);
        Proc p;
        p.pid = (DWORD)(ULONG_PTR)q->pid;
        if (p.pid) {
            p.born = q->born, p.mem = (double)q->mem_private;
            if (q->image.s) p.image.assign(q->image.s, q->image.len / 2);
            Was w{p.born, (ULONGLONG)(q->user + q->kernel), (ULONGLONG)(q->read + q->write)};
            auto i = was.find(p.pid);
            bool same = i != was.end() && i->second.born == p.born;
            if (same && sec > .1) {
                p.cpu = (float)std::clamp((double)(w.time - i->second.time) / 1e7 / sec / si.dwNumberOfProcessors, 0., 1.);
                p.io = w.io >= i->second.io ? (w.io - i->second.io) / sec : 0;
            }
            w.path = p.path = same ? i->second.path : p.pid == 4 ? L"" : path_of(p.pid);
            if (!p.path.empty()) {
                auto [k, fresh] = names.try_emplace(lower(p.path));
                if (fresh) k->second = described(p.path);
                p.name = k->second;
            }
            if (p.name.empty()) p.name = lower(p.image).ends_with(L".exe") ? p.image.substr(0, p.image.size() - 4) : p.image;
            next[p.pid] = std::move(w);
            v.push_back(std::move(p));
        }
        if (!q->next) break;
        at += q->next;
    }
    was = std::move(next);
    return v;
}

// Ending one of these would take Windows down with it. A program that only has the name of one is not protected.
static bool of_windows(const wstring& image, const wstring& path) {
    wstring p = lower(path);
    if (p.empty()) return true; // System, Registry, protected ones: nobody can end them
    wchar_t w[MAX_PATH];
    GetSystemDirectoryW(w, MAX_PATH);
    if (p.rfind(lower(w) + L"\\", 0) != 0) return false;
    for (const wchar_t* x : {L"smss.exe", L"csrss.exe", L"wininit.exe", L"winlogon.exe", L"services.exe", L"lsass.exe", L"lsaiso.exe", L"svchost.exe", L"fontdrvhost.exe", L"dwm.exe", L"ntoskrnl.exe", L"logonui.exe"})
        if (lower(image) == x) return true;
    return false;
}
// the short version, for heavy.cpp
namespace { struct Load { DWORD pid; ULONGLONG born, time; double mem; wstring image; }; }
bool loads_now(vector<Load>& v) {
    vector<BYTE> b;
    if (!all_procs(b)) return false;
    for (size_t at = 0;;) {
        auto* q = (NtProc*)(b.data() + at);
        if (q->pid && q->image.s) v.push_back({(DWORD)(ULONG_PTR)q->pid, (ULONGLONG)q->born, (ULONGLONG)(q->user + q->kernel), (double)q->mem_private, wstring(q->image.s, q->image.len / 2)});
        if (!q->next) return true;
        at += q->next;
    }
}
wstring load_path(DWORD pid) { return path_of(pid); }
bool load_of_windows(const wstring& image, const wstring& path) { return of_windows(image, path); }
static vector<Group> grouped(vector<Proc> v, const wstring& self) {
    vector<Group> g;
    std::unordered_map<wstring, size_t> at;
    for (auto& p : v) {
        wstring k = lower(p.path.empty() ? p.image : p.path);
        auto [i, fresh] = at.try_emplace(k, g.size());
        if (fresh) {
            g.push_back({k, p.name, p.path});
            g.back().sys = of_windows(p.image, p.path), g.back().self = k == self;
        }
        auto& x = g[i->second];
        x.cpu += p.cpu, x.mem += p.mem, x.io += p.io, x.p.push_back(std::move(p));
    }
    for (auto& x : g) std::sort(x.p.begin(), x.p.end(), [](auto& a, auto& b) { return a.mem != b.mem ? a.mem > b.mem : a.pid < b.pid; });
    return g;
}

// ---------------------------------------------------------------- the window
struct Tasks : Window {
    vector<Group> all;
    Edit q;
    float scroll = 0, most = 0;
    int tab = 0, by = 2;     // name, processor, memory, disk
    wstring open;            // the one that shows its parts
    uint64_t sure = 0;       // "End" was pressed once, until then
    ULONGLONG sure_at = 0;
    wstring said, as_admin;  // the last word, and what an administrator could end
    float ram[36]{}, net[36]{}, gpu[36]{};
    double net_top = 1;
    Rc list;
    static constexpr float C[4] = {0, 84, 96, 96}, END = 92;

    Tasks() { focusable = true, rtl = ar, focus = &q, q.changed = [this] { scroll = 0; }; }
    void closed() override;
    bool key(WPARAM k) override {
        if (k != VK_ESCAPE) return false;
        if (q.t.empty()) hide(true); else q.put(L"");
        return true;
    }
    void wheel(int d) override { scroll = std::clamp(scroll - d * 88.f, 0.f, most); }

    void order() {
        std::stable_sort(all.begin(), all.end(), [&](auto& a, auto& b) {
            if (!by) return CompareStringEx(LOCALE_NAME_USER_DEFAULT, LINGUISTIC_IGNORECASE, a.name.c_str(), -1, b.name.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN;
            if (by == 1 && a.cpu != b.cpu) return a.cpu > b.cpu;
            if (by == 3 && a.io != b.io) return a.io > b.io;
            return a.mem > b.mem;
        });
    }
    void settle() { // a row only moves up when it takes clearly more than the one above: a list that jumps all the time can not be read
        if (!by) return order();
        for (size_t i = 1; i < all.size(); ++i) {
            size_t j = i;
            auto more = [&](const Group& a, const Group& b) { return by == 1 ? a.cpu > b.cpu + .006f : by == 3 ? a.io > b.io * 1.3 + 2e5 : a.mem > b.mem * 1.06 + 2e6; };
            while (j > 0 && more(all[i], all[j - 1])) --j;
            if (j < i) std::rotate(all.begin() + j, all.begin() + i, all.begin() + i + 1);
        }
    }
    void take(vector<Group> v) {
        std::unordered_map<wstring, size_t> old;
        for (size_t i = 0; i < all.size(); ++i) old[all[i].key] = i;
        for (auto& g : v) if (auto i = old.find(g.key); i != old.end()) g.cpu = (g.cpu + all[i->second].cpu) / 2; // calmer numbers
        for (auto& w : wins) {
            wstring p = lower(window_path(w.h));
            for (auto& g : v) if (g.key == p) { g.h.push_back(w.h), g.hung |= !!IsHungAppWindow(w.h); break; }
        }
        bool still = hot && mx > 0 && mx < W() && my > list.y && my < list.b(); // nothing jumps away from under the mouse
        std::stable_sort(v.begin(), v.end(), [&](auto& a, auto& b) {
            auto i = old.find(a.key), j = old.find(b.key);
            return (i == old.end() ? 1u << 30 : i->second) < (j == old.end() ? 1u << 30 : j->second);
        });
        bool first = all.empty();
        all = std::move(v);
        if (first) order(); else if (!still) settle();
        auto push_ = [](float* a, float x) { std::copy(a + 1, a + 36, a), a[35] = x; };
        push_(ram, stats.ram), push_(net, (float)(stats.down + stats.up)), push_(gpu, std::max(0.f, stats.gpu));
        net_top = std::max(200e3, (double)*std::max_element(net, net + 36));
        touch();
    }
    bool shows(const Group& g) {
        if (tab == 1 && g.h.empty()) return false;
        if (tab == 2 && !g.h.empty()) return false;
        wstring f = lower(trim(q.t));
        if (f.empty() || lower(g.name).find(f) != wstring::npos || g.key.find(f) != wstring::npos) return true;
        for (auto& p : g.p) if (std::to_wstring(p.pid) == f) return true;
        return false;
    }
    void end(const wstring& name, const vector<Proc>& v) {
        int ok = 0, no = 0;
        wstring left;
        bool shell = !v.empty() && lower(v[0].image) == L"explorer.exe";
        for (auto& p : v) {
            HANDLE h_ = OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p.pid);
            FILETIME a{}, b, c, d;
            if (h_ && GetProcessTimes(h_, &a, &b, &c, &d) && ((ULONGLONG)a.dwHighDateTime << 32 | a.dwLowDateTime) != p.born) { CloseHandle(h_); continue; } // the number belongs to another one by now
            if (h_ && TerminateProcess(h_, 1)) ++ok;
            else if (DWORD e = GetLastError(); e != ERROR_INVALID_PARAMETER) ++no, left += L" /pid " + std::to_wstring(p.pid); // that error: it is gone already
            if (h_) CloseHandle(h_);
        }
        as_admin = left;
        said = no ? fmt(T(L"%s: Windows wants an administrator for that", L"%s: ويندوز بده صلاحية مسؤول لهاي"), name.c_str()) : fmt(T(L"%s was ended", L"%s انتهى"), name.c_str());
        if (shell && ok) bg([] { // Windows brings it back itself, most of the time
            Sleep(3000);
            if (!FindWindowW(L"Shell_TrayWnd", nullptr)) run(L"explorer.exe");
        });
        SetTimer(host, 96, 350, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), tasks_tick(); });
    }
    void end_button(uint64_t k, Rc r, const wstring& name, vector<Proc> v, bool again) {
        bool on = sure == k && GetTickCount64() - sure_at < 4000;
        Col red = rgb(0xe5484d);
        float o = std::max(hov(k), on ? 1.f : 0.f);
        fill(r, 9 * th.radius, on ? red : mix(fade(th.fill2, .7f), fade(red, .85f), o));
        text(on ? T(L"Sure?", L"متأكد؟") : again ? T(L"Restart", L"إعادة") : T(L"End", L"إنهاء"), r, 12.5f, mix(th.text, rgb(0xffffff), o), CENTER, 600);
        hit(k, r, [this, k, name, v = std::move(v)](const Ev&) {
            if (sure == k && GetTickCount64() - sure_at < 4000) { sure = 0, end(name, v); return; }
            sure = k, sure_at = GetTickCount64(), said.clear(), as_admin.clear();
        }, CLICK, on || again ? L"" : T(L"What is not saved is lost", L"اللي مش محفوظ بيروح"));
    }
    void menu(const Group& g, POINT at) {
        vector<std::pair<int, wstring>> v;
        if (!g.h.empty()) v.push_back({1, T(L"Go to it", L"روح عليه")}), v.push_back({2, T(L"Close it", L"سكّره")}), v.push_back({0, L""});
        if (!g.path.empty()) v.push_back({3, T(L"Show the file", L"ورجيني الملف")});
        v.push_back({4, T(L"What is this? (web)", L"شو هاد؟ (بحث بالنت)")});
        wstring path = g.path, exe = g.p.empty() ? g.name : g.p[0].image;
        auto hs = g.h;
        int c = popup(h, at, v);
        if (c == 1) activate(hs[0]);
        if (c == 2) for (HWND x : hs) PostMessageW(x, WM_CLOSE, 0, 0);
        if (c == 3) run(L"explorer.exe", L"/select,\"" + path + L"\"");
        if (c == 4) run(cfg.s("start.web", L"https://www.google.com/search?q=") + url_encode(exe));
    }
    void heat(Rc r, const wstring& t, float v, bool strong) { // the more it takes, the more colour
        if (v > .01f) fill(r.in(3, 5), 8 * th.radius, fade(th.accent, std::min(.55f, v)));
        text(t, r.in(8, 0), 13, strong ? th.text : th.dim, RIGHT, strong ? 600 : 400);
    }
    void cells(Rc r, float cpu, double mem, double io, bool strong) {
        float x = r.r() - END - C[3];
        heat({x, r.y, C[3], r.h}, io > 50e3 ? size_text(io) + L"/s" : L"-", (float)std::min(1., io / 60e6), strong && io > 50e3), x -= C[2];
        heat({x, r.y, C[2], r.h}, size_text(mem), (float)std::min(1., mem / std::max(1., stats.ram_total) * 5), strong), x -= C[1];
        heat({x, r.y, C[1], r.h}, cpu < .0005f ? L"0%" : fmt(L"%.1f%%", cpu * 100), std::min(1.f, cpu * 3), strong && cpu >= .0005f);
    }
    void card(int n, Rc r, const wchar_t* name, const wstring& big, const wstring& sub, const float* v, double top, int sort) {
        uint64_t k = id("card", n);
        fill(r, 16 * th.radius, mix(th.fill, th.fill2, sort >= 0 ? hov(k) : 0));
        float f[36];
        for (int i = 0; i < 36; ++i) f[i] = (float)(v[i] / top);
        clip(r.in(2)), spark({r.x + 2, r.y + r.h * .42f, r.w - 4, r.h * .55f}, f, 36, fade(th.accent, .55f)), unclip();
        text(name, {r.x + 16, r.y + 10, r.w - 32, 18}, 12.5f, th.dim, LEFT, 600);
        text(big, {r.x + 16, r.y + 26, r.w - 32, 32}, 23, th.text, LEFT, 700);
        text(sub, {r.x + 16, r.b() - 25, r.w - 32, 18}, 12, th.dim, LEFT, 500);
        if (sort >= 0) hit(k, r, [this, sort](const Ev&) { by = sort, scroll = 0, order(); }, CLICK, T(L"Sort by this", L"رتّب حسبه"));
    }
    void paint() override {
        const float M = 18;
        Rc r = Rc{0, 0, W(), H()}.in(M);
        shadow(r, 26 * th.radius, M, .10f), glass(r, 26 * th.radius, .45f);
        hit(id("back"), r, nullptr);
        hit(id("drag"), {r.x, r.y, r.w, 66}, [this](const Ev&) { drag(); }, DOWN);
        Rc lg{r.x + 22, r.y + 18, 34, 34};
        fill(lg, 11 * th.radius, th.accent), glyph(0xE9D9, lg, 18, th.on_accent);
        text(T(L"Task Manager", L"مدير المهام"), {r.x + 68, r.y + 17, 260, 34}, 20, th.text, LEFT, 700);
        field(id("q"), {r.r() - 62 - 300, r.y + 17, 300, 36}, q, T(L"Name or number", L"الاسم أو الرقم"), 0xE721);
        iconbtn(id("x"), {r.r() - 50, r.y + 18, 34, 34}, 0xE711, [this] { hide(true); }, L"", 12);

        bool g3 = stats.gpu >= 0;
        int nc = g3 ? 4 : 3;
        float x = r.x + 20, w = r.w - 40, y = r.y + 72, cw = (w - (nc - 1) * 10) / nc;
        size_t n = 0;
        for (auto& g : all) n += g.p.size();
        card(0, {x, y, cw, 98}, T(L"Processor", L"المعالج"), fmt(L"%.0f%%", stats.cpu * 100), fmt(T(L"%d processes", L"%d عملية"), (int)n), stats.hist, 1, 1);
        card(1, {x + cw + 10, y, cw, 98}, T(L"Memory", L"الرام"), fmt(L"%.0f%%", stats.ram * 100), size_text(stats.ram_used) + T(L" of ", L" من ") + size_text(stats.ram_total), ram, 1, 2);
        card(2, {x + 2 * (cw + 10), y, cw, 98}, T(L"Network", L"الشبكة"), size_text(stats.down) + L"/s", T(L"up ", L"رفع ") + size_text(stats.up) + L"/s", net, net_top * 1.1, -1);
        if (g3) card(3, {x + 3 * (cw + 10), y, cw, 98}, T(L"Graphics", L"كرت الشاشة"), fmt(L"%.0f%%", stats.gpu * 100), stats.gpu_temp > 0 ? fmt(L"%.0f°C", stats.gpu_temp) : L"", gpu, 1, -1);
        y += 110;
        segs(id("tab"), {x, y, 400, 34}, {T(L"All", L"الكل"), T(L"Open", L"المفتوحة"), T(L"Background", L"بالخلفية"), T(L"Internet", L"النت")}, tab, [this](int i) { tab = i, scroll = 0, conns_tick(); });
        if (tab == 3) { list = {x, y + 42, w, r.b() - 58 - y - 42}, conns_paint(*this, list, scroll, most, lower(trim(q.t))), foot(r, x); return; }
        const wchar_t* hn[] = {T(L"Name", L"الاسم"), T(L"Processor", L"المعالج"), T(L"Memory", L"الرام"), T(L"Disk", L"القرص")};
        float hx = x + w - END;
        for (int i = 3; i >= 0; --i) {
            float ww = i ? C[i] : 70;
            hx -= ww;
            uint64_t k = id("head", i);
            Rc c{i ? hx : x + 412, y, ww, 34};
            text(hn[i], c.in(8, 0), 12.5f, by == i ? th.accent : mix(th.dim, th.text, hov(k)), i ? RIGHT : LEFT, by == i ? 700 : 500);
            hit(k, c, [this, i](const Ev&) { by = i, scroll = 0, order(); });
        }
        y += 40;

        list = {x, y, w, r.b() - 58 - y};
        size_t from = hits.size();
        clip(list);
        float at = to(id("scroll"), scroll, 24), pos = 0;
        int shown_ = 0;
        for (size_t i = 0; i < all.size(); ++i) {
            auto& g = all[i];
            if (!shows(g)) continue;
            ++shown_;
            bool op = open == g.key;
            float hh = 46 + (op ? g.p.size() * 32.f + 34 : 0), yy = pos;
            uint64_t kr = idw("row", g.key);
            if (pos > at - 400 && pos < at + list.h + 200) yy = to(kr, pos, 18); // rows glide to their new place
            else set_to(kr, pos); // nobody sees it
            yy += list.y - at, pos += hh + 4;
            if (yy > list.b() || yy + hh < list.y) continue;
            Rc c{list.x, yy, list.w, hh}, a{list.x, yy, list.w, 46};
            uint64_t k = idw("g", g.key);
            fill(c, 13 * th.radius, mix(th.fill, th.fill2, hov(k)));
            hit(k, c, [this, i, key = g.key](const Ev& e) {
                if (e.kind == CLICK) open = open == key ? L"" : key;
                else if (i < all.size() && all[i].key == key) menu(all[i], e.screen);
            }, CLICK | RCLICK);
            if (auto* p = g.path.empty() ? nullptr : icon(g.path)) img(p, {a.x + 14, a.cy() - 12, 24, 24});
            else glyph(0xE713, {a.x + 14, a.y, 24, a.h}, 17, th.dim);
            wstring nm = g.p.size() > 0 && lower(g.p[0].image) == L"explorer.exe" ? T(L"File Explorer and desktop", L"الملفات وسطح المكتب") : g.name;
            float room = a.w - 48 - END - C[1] - C[2] - C[3] - 8, tw_ = std::min(room - 44, tw(nm, 13.5f, 600) + 4), nx = a.x + 48;
            text(nm, {nx, a.y, tw_, a.h - 1}, 13.5f, th.text, LEFT, 600), nx += tw_ + 8;
            if (g.p.size() > 1) {
                wstring t = std::to_wstring(g.p.size());
                float bw_ = tw(t, 11, 700) + 13;
                fill({nx, a.cy() - 9, bw_, 18}, 9, th.fill2), text(t, {nx, a.cy() - 9, bw_, 17}, 11, th.dim, CENTER, 700), nx += bw_ + 8;
            }
            if (g.hung && nx + 60 < a.x + 48 + room) text(T(L"does not answer", L"مش عم يرد"), {nx, a.y, a.x + 48 + room - nx, a.h - 1}, 12, rgb(0xf5a524), LEFT, 600);
            cells(a, g.cpu, g.mem, g.io, true);
            Rc e{a.r() - 80, a.cy() - 15, 70, 30};
            bool shell = !g.p.empty() && lower(g.p[0].image) == L"explorer.exe";
            if (g.self) text(T(L"this is Barq", L"هاد برق"), e, 12, th.accent, CENTER, 600);
            else if (g.sys) glyph(0xEA18, e, 14, fade(th.dim, .6f)), hit(k ^ 5, e, nullptr, CLICK, T(L"Windows needs this one", L"ويندوز بحاجته"));
            else end_button(k ^ 7, e, nm, g.p, shell);
            if (!op) continue;
            float py = a.b();
            for (size_t j = 0; j < g.p.size(); ++j, py += 32) {
                if (py > list.b() || py + 32 < list.y) continue;
                auto& p = g.p[j];
                Rc m{a.x, py, a.w, 32};
                wstring t = fmt(T(L"Number %u", L"رقم %u"), p.pid);
                for (HWND x_ : g.h) { DWORD o; GetWindowThreadProcessId(x_, &o); if (o == p.pid) { for (auto& w_ : wins) if (w_.h == x_ && !w_.title.empty()) t += L"  ·  " + w_.title; break; } }
                text(t, {m.x + 48, m.y, room, m.h}, 12.5f, th.dim);
                cells(m, p.cpu, p.mem, p.io, false);
                if (!g.self && !g.sys && g.p.size() > 1) end_button(id("p", p.pid), {m.r() - 80, m.cy() - 13, 70, 26}, nm, {p}, false);
            }
            text(g.path.empty() ? T(L"A part of Windows", L"جزء من ويندوز") : g.path, {a.x + 48, py, a.w - 180, 26}, 12, th.dim);
            if (!g.path.empty()) iconbtn(k ^ 9, {a.r() - 60, py - 1, 30, 28}, 0xE838, [path = g.path] { run(L"explorer.exe", L"/select,\"" + path + L"\""); }, T(L"Show the file", L"ورجيني الملف"), 13);
        }
        if (!shown_) text(all.empty() ? T(L"One moment...", L"لحظة...") : T(L"Nothing found", L"ما لقيت إشي"), {list.x, list.y + 30, list.w, 40}, 14, th.dim, CENTER);
        unclip(), trim_hits(from, list);
        most = std::max(0.f, pos - list.h);
        if (scroll > most) scroll = most;
        if (most > 0) {
            float hh = std::max(24.f, list.h * list.h / (list.h + most));
            fill({r.r() - 12, list.y + (list.h - hh) * std::min(1.f, at / most), 4, hh}, 2, th.fill2);
        }

        foot(r, x);
    }
    void foot(Rc r, float x) {
        float by_ = r.b() - 48;
        float bx = r.r() - 20 - 190;
        button(id("win"), {bx, by_, 190, 34}, 0, T(L"The one of Windows", L"مدير مهام ويندوز"), [] { run(L"taskmgr.exe"); });
        button(id("start"), {bx - 178, by_, 170, 34}, 0, T(L"Startup programs", L"برامج بدء التشغيل"), [] { settings_open(L"startup"); });
        float room = bx - 178 - x - 12;
        if (!as_admin.empty()) {
            float bw_ = tw(T(L"As administrator", L"كمسؤول"), 13, 600) + 30;
            button(id("adm"), {x, by_, bw_, 34}, 0, T(L"As administrator", L"كمسؤول"), [this] {
                wchar_t s_[MAX_PATH];
                GetSystemDirectoryW(s_, MAX_PATH);
                run(wstring(s_) + L"\\taskkill.exe", L"/f" + as_admin, L"runas"), as_admin.clear(), said.clear();
            }, true);
            text(said, {x + bw_ + 12, by_, room - bw_ - 12, 34}, 12.5f, th.text);
        } else {
            ULONGLONG up = GetTickCount64() / 1000;
            text(!said.empty() ? said : demo ? L"" : T(L"The PC has been on for ", L"الجهاز شغّال من ") + span_text((int)up), {x, by_, room, 34}, 12.5f, said.empty() ? th.dim : th.text);
        }
    }
};
static Tasks* win = nullptr;
void Tasks::closed() { dead = true; if (win == this) win = nullptr; conns_tick(), icons_trim(); }

static bool busy = false;
bool tasks_net() { return win && win->shown && win->tab == 3; }
void tasks_tick() {
    conns_tick();
    if (!win || !win->shown || busy) return;
    busy = true;
    bg([self = lower(exe_path())] {
        auto v = grouped(collect(), self);
        ui([v = std::move(v)] { busy = false; if (win) win->take(v); });
    });
}
bool tasks_on() { return win && win->shown; }
void tasks_open() {
    if (!cfg.b("tasks.own", true)) { run(L"taskmgr.exe"); return; }
    if (!win) {
        win = new Tasks;
        std::fill(win->ram, win->ram + 36, stats.ram);
        win->start(980, 720, T(L"Task Manager", L"مدير المهام"));
        stats_tick(true), tasks_tick();
        SetTimer(host, 96, 900, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), stats_tick(true), tasks_tick(); }); // the load is known from the second look on
    }
    win->show(true), activate(win->h);
}
void tasks_net_open() { // its page with who is online, also when the one of Windows is preferred
    bool own = cfg.b("tasks.own", true);
    if (!own) cfg.v["tasks.own"] = L"1";
    tasks_open();
    if (!own) cfg.v["tasks.own"] = L"0";
    if (win) win->tab = 3, win->scroll = 0, win->touch(), conns_tick();
}
Surface* demo_tasks(int x, int y) {
    auto* t = new Tasks;
    struct { const wchar_t *n, *a; int c; float cpu; double mem, io; bool sys; } d[] = {{L"Web browser", L"المتصفح", 24, .062f, 1.9e9, 2.4e6, false}, {L"Rocket game", L"لعبة الصواريخ", 1, .184f, 1.4e9, 310e3, false}, {L"Voice chat", L"المكالمات", 6, .021f, 410e6, 90e3, false}, {L"Desktop Window Manager", L"Desktop Window Manager", 1, .013f, 120e6, 0, true}, {L"Music", L"الموسيقى", 5, .008f, 260e6, 60e3, false}, {L"Notes", L"الملاحظات", 1, 0, 42e6, 0, false}, {L"Barq", L"برق", 2, .001f, 11e6, 0, false}};
    int i = 0;
    for (auto& e : d) {
        Group g;
        g.key = std::to_wstring(i), g.name = T(e.n, e.a), g.cpu = e.cpu, g.mem = e.mem, g.io = e.io, g.sys = e.sys, g.self = i == 6, g.p.resize(e.c);
        if (!e.sys && i < (int)pins.size()) g.path = pins[i + (i > 0)].target;
        t->all.push_back(g), ++i;
    }
    for (int n = 0; n < 36; ++n) t->ram[n] = .46f + .02f * sinf(n * .3f), t->net[n] = 1.5f + sinf(n * .7f), t->gpu[n] = .5f;
    t->net_top = 3, t->order(), t->create(false), t->place(x, y, 980, 720);
    return t;
}

bool selftest_tasks() {
    collect();
    Sleep(300);
    volatile double x = 0;
    for (ULONGLONG t = GetTickCount64(); GetTickCount64() - t < 200;) x = x + 1;
    auto v = collect();
    bool ok = v.size() > 10, me = false;
    for (auto& p : v) if (p.pid == GetCurrentProcessId()) me = lower(p.path) == lower(exe_path()) && p.cpu > 0 && p.cpu <= 1 && p.mem > 1e5 && p.mem < 1e9 && p.born;
    ok &= me;
    wchar_t w[MAX_PATH];
    GetSystemDirectoryW(w, MAX_PATH);
    wstring s = w;
    ok &= of_windows(L"csrss.exe", s + L"\\csrss.exe") && of_windows(L"System", L"") && !of_windows(L"svchost.exe", L"C:\\Users\\x\\svchost.exe") && !of_windows(L"notepad.exe", s + L"\\notepad.exe");
    auto g = grouped({{1, 1, L"a.exe", L"C:\\a.exe", L"A", .1f, 10, 1}, {2, 1, L"b.exe", L"C:\\b.exe", L"B", .1f, 5, 1}, {3, 1, L"A.exe", L"c:\\A.exe", L"A", .2f, 20, 1}}, L"c:\\b.exe");
    return ok && g.size() == 2 && g[0].p.size() == 2 && g[0].p[0].pid == 3 && g[0].mem == 30 && !g[0].self && g[1].self;
}
