// Before a game: which open programs take a lot, and may be closed. Nothing is closed without a click, except
// what the user said should always go. They are asked to close as with their own X, never ended: a program that
// wants to save something first can say so. Afterwards they can all be opened again.
#include "core.h"
#include <psapi.h>
#include <tlhelp32.h>

static constexpr UINT_PTR T_HELP = 225;

namespace {
struct Heavy { wstring key, path, name; double ram = 0; float cpu = 0; int wins = 0; bool on = false, always = false; };
struct Use { ULONGLONG cpu = 0; double ram = 0; };
}
static bool may_close(const wstring& key) { // lower case
    if (key.empty() || key.starts_with(L"windows.") || key.starts_with(L"microsoftwindows.") || key.starts_with(L"microsoft.windows.startmenu") || key.starts_with(L"microsoft.windows.shell") || key.find(L"sechealthui") != wstring::npos || is_game(key)) return false;
    wchar_t w[MAX_PATH]{};
    GetWindowsDirectoryW(w, MAX_PATH);
    if (key.starts_with(lower(w) + L"\\")) return false;
    wstring n = key.substr(key.find_last_of(L'\\') + 1);
    // Barq, the launchers (a game may go with them), voices, what runs fans, mice and sound, and what records
    static const wchar_t* no[] = {L"barq.exe", L"steam.exe", L"steamwebhelper.exe", L"epicgameslauncher.exe", L"epicwebhelper.exe", L"riotclientservices.exe", L"riotclientux.exe", L"riot client.exe", L"leagueclient.exe", L"leagueclientux.exe", L"eadesktop.exe", L"ealauncher.exe", L"origin.exe", L"upc.exe",
        L"ubisoftconnect.exe", L"uplaywebcore.exe", L"galaxyclient.exe", L"battle.net.exe", L"xboxpcapp.exe", L"rockstarservice.exe", L"launcher.exe", L"discord.exe", L"discordptb.exe", L"discordcanary.exe", L"vesktop.exe", L"teamspeak.exe", L"ts3client_win64.exe", L"mumble.exe", L"obs64.exe", L"obs32.exe", L"streamlabs obs.exe",
        L"medal.exe", L"msiafterburner.exe", L"rtss.exe", L"icue.exe", L"lghub.exe", L"razer synapse 3.exe", L"razerappengine.exe", L"steelseriesgg.exe", L"armourycrate.exe", L"nzxt cam.exe", L"fancontrol.exe", L"voicemeeter.exe", L"voicemeeterpro.exe", L"voicemeeter8.exe", L"nvidia app.exe", L"nvidia broadcast.exe", L"radeonsoftware.exe", L"wallpaper64.exe", L"wallpaper32.exe"};
    for (auto* x : no) if (n == x) return false;
    return key.find(L"gamingapp") == wstring::npos;
}
static ULONGLONG ft(const FILETIME& f) { return ((ULONGLONG)f.dwHighDateTime << 32) | f.dwLowDateTime; }
static std::map<wstring, Use> measure(const std::map<wstring, wstring>& want) { // by key; path -> key. All processes of that file together, a browser has many
    std::map<wstring, Use> o;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return o;
    PROCESSENTRY32W p{sizeof p};
    for (BOOL ok = Process32FirstW(s, &p); ok; ok = Process32NextW(s, &p)) {
        HANDLE h = p.th32ProcessID > 4 ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p.th32ProcessID) : nullptr;
        if (!h) continue;
        wchar_t b[MAX_PATH * 2]{};
        DWORD n = _countof(b);
        if (QueryFullProcessImageNameW(h, 0, b, &n)) if (auto i = want.find(lower(b)); i != want.end()) {
            PROCESS_MEMORY_COUNTERS_EX m{sizeof m};
            FILETIME c, e, k, u;
            auto& x = o[i->second];
            if (K32GetProcessMemoryInfo(h, (PROCESS_MEMORY_COUNTERS*)&m, sizeof m)) x.ram += (double)m.PrivateUsage;
            if (GetProcessTimes(h, &c, &e, &k, &u)) x.cpu += ft(k) + ft(u);
        }
        CloseHandle(h);
    }
    CloseHandle(s);
    return o;
}
static wstring file_of(HWND h) { // also of a Store app: that of the process that has the window
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    wchar_t b[MAX_PATH * 2]{};
    DWORD n = _countof(b);
    if (!p) return L"";
    if (!QueryFullProcessImageNameW(p, 0, b, &n)) n = 0;
    CloseHandle(p);
    return wstring(b, n);
}
static bool heavy(const Heavy& h) { return h.ram >= 300. * 1048576 || h.cpu >= 3; }

static vector<Heavy> list_;
static vector<App> closed_;         // to be opened again
static vector<std::pair<wstring, HWND>> asked; // told to close, are they gone?
static bool counting = false, seen_list = false;
static int still_open = 0;
static vector<wstring> always() { return cfg.list("help.always", L"", L'|'); }
static bool is_always(const wstring& k) { auto v = always(); return std::find(v.begin(), v.end(), k) != v.end(); }
static void show_again();

static void collect(std::function<void()> done) {
    if (counting) return;
    vector<Heavy> v;
    std::map<wstring, wstring> want;
    for (auto& w : wins) {
        if (!may_close(w.key) || w.h == play.h) continue;
        auto i = std::find_if(v.begin(), v.end(), [&](auto& x) { return x.key == w.key; });
        if (i == v.end()) v.push_back({w.key, w.path, app_name(w)}), i = v.end() - 1;
        ++i->wins;
        if (wstring f = lower(file_of(w.h)); !f.empty() && !f.ends_with(L"\\applicationframehost.exe")) want[f] = w.key;
    }
    counting = true;
    bg([v, want, done]() mutable {
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        auto a = measure(want);
        ULONGLONG t = GetTickCount64();
        Sleep(900);
        auto b = measure(want);
        double all = (double)(GetTickCount64() - t) * 10000 * si.dwNumberOfProcessors;
        for (auto& h : v) if (auto i = b.find(h.key); i != b.end()) h.ram = i->second.ram, h.cpu = i->second.cpu > a[h.key].cpu ? (float)((i->second.cpu - a[h.key].cpu) / all * 100) : 0;
        std::stable_sort(v.begin(), v.end(), [](auto& x, auto& y) { return x.ram + x.cpu * 1e8 > y.ram + y.cpu * 1e8; });
        ui([v, done]() mutable {
            counting = false, seen_list = true;
            for (auto& h : v) {
                h.always = is_always(h.key), h.on = h.always || heavy(h);
                for (auto& o : list_) if (o.key == h.key) h.on = o.on; // what was ticked stays
            }
            list_ = v;
            show_again();
            if (done) done();
        });
    });
}
static void close_them(const vector<Heavy>& v) { // as with their own X
    for (auto& h : v) {
        bool any = false;
        for (auto& w : wins) if (w.key == h.key && may_close(w.key)) PostMessageW(w.h, WM_CLOSE, 0, 0), asked.push_back({h.key, w.h}), any = true;
        if (any && std::none_of(closed_.begin(), closed_.end(), [&](auto& a) { return a.key == h.key; })) closed_.push_back({h.name, h.path, L"", h.key, L""});
    }
    SetTimer(host, T_HELP, 2500, [](HWND t, UINT, UINT_PTR i, DWORD) { // who is still there wants to ask something, and was not closed
        KillTimer(t, i), still_open = 0;
        for (auto& [k, h] : asked) if (IsWindow(h) && IsWindowVisible(h)) ++still_open, std::erase_if(closed_, [&](auto& a) { return a.key == k; });
        asked.clear(), list_.clear(), collect(nullptr);
    });
}
static void open_again() { for (auto& a : closed_) launch(a); closed_.clear(), show_again(); }

namespace {
struct HelpWin : WinFrame {
    ULONGLONG until = 0; // came by itself: goes by itself, unless somebody uses it
    HelpWin() : WinFrame(0xE945, T(L"Room for the game", L"وسّع للعبة")) {}
    void closed() override;
    void paint() override {
        Rc r = frame_();
        text(T(L"These are open and may be closed. Each is asked to close as with its own X, so it can still save.", L"هدول مفتوحين وبيزبط يتسكروا. كل واحد بينطلب منه يسكّر زي ما بتكبس X، فبقدر يحفظ قبل."), {r.x, r.y - 4, r.w, 38}, 12.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP);
        Rc list{r.x, r.y + 40, r.w, r.h - 40 - 56};
        size_t from = hits.size();
        clip(list);
        float y = list.y - to(id("scroll"), scroll, 24);
        double sum = 0;
        int n = 0;
        for (size_t i = 0; i < list_.size(); ++i) {
            auto& q = list_[i];
            if (q.on) sum += q.ram, ++n;
            Rc a{list.x, y, list.w, 48};
            y += 54;
            if (a.b() < list.y || a.y > list.b()) continue;
            uint64_t k = idw("heavy", q.key), kp = idw("hpin", q.key);
            fill(a, 13 * th.radius, mix(th.fill, th.fill2, hov(k)));
            hit(k, a, [k2 = q.key](const Ev&) { for (auto& x : list_) if (x.key == k2) x.on = !x.on; });
            Rc t{a.x + 12, a.cy() - 11, 22, 22};
            fill(t, 7 * th.radius, q.on ? th.accent : th.fill2);
            if (q.on) glyph(0xE73E, t, 12, th.on_accent);
            if (auto* p = icon(q.path)) img(p, {a.x + 46, a.cy() - 13, 26, 26});
            else fill({a.x + 46, a.cy() - 13, 26, 26}, 8, th.fill2);
            text(q.name, {a.x + 82, a.y, a.w - 82 - 250, a.h - 1}, 13.5f, th.text, LEFT, 600);
            text(size_text(q.ram), {a.r() - 246, a.y, 90, a.h - 1}, 13, q.ram >= 300. * 1048576 ? th.text : th.dim, RIGHT, 600);
            text(fmt(L"%.0f%%", q.cpu), {a.r() - 150, a.y, 48, a.h - 1}, 13, q.cpu >= 3 ? th.text : th.dim, RIGHT, 600);
            Rc p{a.r() - 88, a.cy() - 14, 76, 28};
            fill(p, 14 * th.radius, q.always ? fade(th.accent, .9f) : mix(fade(th.fill2, .6f), th.fill2, hov(kp)));
            text(T(L"Always", L"دايماً"), p, 12, q.always ? th.on_accent : th.dim, CENTER, 600);
            hit(kp, p, [k2 = q.key](const Ev&) {
                auto v = always();
                if (auto at = std::find(v.begin(), v.end(), k2); at != v.end()) v.erase(at); else v.push_back(k2);
                for (auto& x : list_) if (x.key == k2) x.always = !x.always;
                cfg.setlist("help.always", v, L'|');
            }, CLICK, T(L"Close this one by itself whenever a game starts", L"سكّر هاد لحاله كل ما تبدا لعبة"));
        }
        unclip(), trim_hits(from, list);
        if (list_.empty()) text(!seen_list || counting ? T(L"One moment...", L"لحظة...") : T(L"Nothing is open that would have to go", L"ما في إشي مفتوح لازم يتسكر"), {list.x, list.y + 60, list.w, 30}, 14, th.dim, CENTER);
        most = std::max(0.f, list_.size() * 54.f - list.h), scroll = std::min(scroll, most), bar_(list, scroll);
        float by = r.b() - 42;
        if (!closed_.empty()) button(id("again"), {r.x, by, 210, 40}, 0xE7A7, T(L"Open them again", L"افتحهم من جديد"), open_again);
        else if (still_open) text(fmt(T(L"%d stayed open: it wants to ask you something", L"%d ضل مفتوح: بده يسألك إشي"), still_open), {r.x, by, r.w - 250, 40}, 12.5f, rgb(0xf5a524));
        wstring t = n ? fmt(ar ? L"سكّر %d (%s)" : L"Close %d (%s)", n, size_text(sum).c_str()) : wstring(T(L"Close", L"سكّر"));
        button(id("close"), {r.r() - 240, by, 240, 40}, 0xE711, t, [] { vector<Heavy> v; for (auto& h : list_) if (h.on) v.push_back(h); if (!v.empty()) close_them(v); }, n > 0);
    }
};
}
static HelpWin* win = nullptr;
void HelpWin::closed() { dead = true; if (win == this) win = nullptr; list_.clear(), seen_list = false, still_open = 0, icons_trim(); }
static void show_again() { if (win) win->touch(); }
static void open_(bool by_itself) {
    if (!win) win = new HelpWin, win->start(600, 560, T(L"Room for the game", L"وسّع للعبة"));
    collect(nullptr);
    if (by_itself) { // over the game, but the keyboard stays there
        win->until = GetTickCount64() + 20000, win->quiet = true, win->show(true), win->quiet = false;
        SetWindowPos(win->h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    } else win->until = 0, win->show(true), activate(win->h);
}
void help_open() { open_(false); }
void help_tick() {
    static bool was = false;
    bool now = !play.path.empty() || play.force;
    if (win && win->until) { if (win->hot || win->held) win->until = GetTickCount64() + 20000; else if (GetTickCount64() > win->until) win->hide(true); }
    if (now == was) return;
    was = now;
    if (now && cfg.b("help.on", false)) {
        collect([] {
            vector<Heavy> v;
            int more = 0;
            double sum = 0;
            for (auto& h : list_) if (h.always) v.push_back(h), sum += h.ram; else more += heavy(h);
            if (!v.empty()) close_them(v), banner_show(L"\U0001F3AE", T(L"Room for the game", L"وسّع للعبة"), fmt(T(L"%d closed, %s", L"سكّرنا %d، %s"), (int)v.size(), size_text(sum).c_str()), 3000, false);
            if (more && cfg.b("help.show", true)) open_(true);
            else if (!win) list_.clear();
        });
    }
    if (!now && !closed_.empty()) {
        wstring n;
        for (auto& a : closed_) n += (n.empty() ? L"" : T(L", ", L"، ")) + a.name;
        note_ask({L"\U0001F3AE", 0, T(L"Open them again?", L"نفتحهم من جديد؟"), n}, 20000, {{T(L"Open", L"افتح"), [] { note_drop(), open_again(); }, true}, {T(L"No", L"لأ"), [] { note_drop(), closed_.clear(), show_again(); }}}, nullptr);
    }
}
void help_end() { KillTimer(host, T_HELP); }
void help_rows(Surface& u, Rows& s) {
    s.head(T(L"Room for the game", L"وسّع للعبة"));
    s.sw(T(L"When a game starts", L"لما تبدا لعبة"), T(L"Shows what takes much memory and may be closed. Nothing is closed without you", L"بيعرض شو ماخذ رام كثير وبيزبط يتسكر. وما في إشي بيتسكر بدونك"), "help.on", false);
    if (cfg.b("help.on", false)) {
        s.sw(T(L"Show the list over the game", L"بيّن القائمة فوق اللعبة"), T(L"It goes away by itself after 20 seconds. Off: only those marked \"always\" are closed", L"بتختفي لحالها بعد 20 ثانية. وإذا مطفي: بس اللي معلّم عليهم \"دايماً\" بيتسكروا"), "help.show", true);
        auto v = always();
        for (size_t i = 0; i < v.size(); ++i) {
            wstring n = v[i].substr(v[i].find_last_of(L'\\') + 1);
            for (auto& w : wins) if (w.key == v[i]) { n = app_name(w); break; }
            s.drop_row(id("hx", i), fmt(T(L"Always closed with games: %s", L"بيتسكر دايماً مع الألعاب: %s"), n.c_str()), L"", 0xE711, [v, i]() mutable { v.erase(v.begin() + i), cfg.setlist("help.always", v, L'|'); });
        }
    }
    u.button(id("helpopen"), {s.x, s.y, 270, 38}, 0xE945, T(L"Look what could be closed now", L"شوف شو بيزبط يتسكر هسا"), help_open), s.y += 46;
}
#ifdef BARQ_PROF
void test_help(int n) {
    if (n == 1) play.path = L"d:\\games\\x\\x.exe", help_tick();
    if (n == 2) play.path.clear(), help_tick();
    if (n == 3) { wstring o; for (auto& h : list_) o += fmt(L"%s ram=%.0f cpu=%.1f on=%d always=%d wins=%d\n", h.name.c_str(), h.ram / 1048576, h.cpu, h.on, h.always, h.wins); o += fmt(L"closed=%d still=%d", (int)closed_.size(), still_open); write_file(data_dir() + L"\\help.txt", utf8(o)); }
}
#endif

bool selftest_helper() {
    wchar_t w[MAX_PATH]{};
    GetWindowsDirectoryW(w, MAX_PATH);
    bool ok = may_close(L"c:\\program files\\chat\\chat.exe") && may_close(L"c:\\program files\\google\\chrome\\application\\chrome.exe") && may_close(L"shop.music_8wekyb!app");
    for (const wstring& k : {wstring(), lower(w) + L"\\explorer.exe", lower(w) + L"\\system32\\taskmgr.exe", wstring(L"c:\\x\\barq.exe"), wstring(L"c:\\program files (x86)\\steam\\steam.exe"), wstring(L"d:\\steamapps\\common\\x\\x.exe"), wstring(L"windows.immersivecontrolpanel_cw5n1h2txyewy!microsoft.windows.immersivecontrolpanel"), wstring(L"c:\\u\\discord\\discord.exe")}) ok &= !may_close(k);
    ok &= !heavy({L"", L"", L"", 100. * 1048576, 1}) && heavy({L"", L"", L"", 400. * 1048576, 0}) && heavy({L"", L"", L"", 0, 12});
    auto m = measure({{lower(exe_path()), L"me"}}); // this program itself can be measured
    return ok && m.size() == 1 && m[L"me"].ram > 1e5;
}
