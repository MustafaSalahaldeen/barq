// Tells when a program has added itself to what starts with Windows, and offers to switch it off, in the same way as the
// page "Startup programs". Windows tells when something changes there. The first time it only learns what is there.
#include "watch.h"
#include <set>

static Watch keys_[3], dirs_[2];
static std::set<wstring> known;            // everything that was ever seen since Barq started, or stood there the last time
static vector<Startup> fresh;              // still to be told
static ULONGLONG fresh_at = 0;
static bool running = false, first = true, learning = false, looking = false, once_more = false;
static wstring known_file() { return data_dir() + L"\\startup.txt"; }

static wstring mark_of(const Startup& s) { return fmt(L"%d%d%d ", s.root == HKEY_LOCAL_MACHINE, s.folder, s.wow) + lower(s.name); }
static vector<Startup> newcomers(const vector<Startup>& now, std::set<wstring>& seen, bool begin, bool learn, const wstring& self) {
    vector<Startup> v;
    std::set<wstring> all;
    for (auto& s : now) {
        wstring m = mark_of(s);
        all.insert(m);
        if (learn || seen.count(m) || !s.on || lower(s.cmd).find(self) != wstring::npos) continue; // what is switched off already does not start
        v.push_back(s);
    }
    if (begin) seen = all; // what went away meanwhile would be new again
    else seen.insert(all.begin(), all.end()); // some take themselves out and in again all day long: told once is enough
    return v;
}
static wstring exe_in(const wstring& cmd) { // the program in a command line, or nothing
    wchar_t b[2048];
    wstring c = trim(cmd);
    if (DWORD n = ExpandEnvironmentStringsW(c.c_str(), b, 2048); n && n <= 2048) c = b;
    if (!c.empty() && c[0] == L'"') { size_t e = c.find(L'"', 1); return e == wstring::npos ? L"" : c.substr(1, e - 1); }
    size_t e = lower(c).find(L".exe");
    return e == wstring::npos ? L"" : c.substr(0, e + 4);
}
static wstring called(const Startup& s, const wstring& exe) {
    wstring n = s.name, f = lower(exe.substr(exe.find_last_of(L'\\') + 1));
    if (s.folder) { size_t p = n.find_last_of(L'.'); return p && p != wstring::npos ? n.substr(0, p) : n; }
    for (const wchar_t* x : {L"", L"update.exe", L"updater.exe", L"rundll32.exe", L"cmd.exe", L"powershell.exe", L"wscript.exe", L"cscript.exe", L"mshta.exe", L"regsvr32.exe", L"schtasks.exe"}) if (f == x) return n; // says nothing about who it is
    return PathFileExistsW(exe.c_str()) ? app_name(Win{nullptr, L"", app_key(exe), exe, nullptr, false, false}) : n;
}
static void switch_off(const Startup& s, const wstring& name) {
    note_drop();
    if (startup_set(s, false) && s.root == HKEY_CURRENT_USER) note_say({L"", 0xE7E8, name, T(L"no longer starts with Windows", L"ما بعود يفتح مع الويندوز"), {0, 0, 0, 0}, true}, 3000);
    settings_touch();
}
static void tell() {
    auto v = std::move(fresh);
    fresh.clear();
    auto show = [] { note_drop(), settings_open(L"startup"); };
    if (v.size() == 1) {
        auto s = v[0];
        wstring exe = s.folder ? s.cmd : exe_in(s.cmd), name = called(s, exe);
        Note n{L"", 0xE7E8, fmt(T(L"%s now starts with Windows", L"\u202B%s صار يفتح مع الويندوز\u202C"), name.c_str()), s.root == HKEY_LOCAL_MACHINE ? T(L"For everybody here. Windows will ask for an administrator", L"لكل المستخدمين. الويندوز رح يطلب صلاحية مسؤول") : T(L"It has added itself to the programs that start alone", L"ضاف حاله للبرامج اللي بتفتح لحالها")};
        n.pic = exe;
        return note_ask(n, 20000, {{T(L"Leave it", L"خليه"), note_drop}, {T(L"Switch it off", L"طفّيه"), [s, name] { switch_off(s, name); }, true}}, show);
    }
    wstring names;
    for (auto& s : v) names += (names.empty() ? L"" : T(L", ", L"، ")) + called(s, s.folder ? s.cmd : exe_in(s.cmd));
    note_ask({L"", 0xE7E8, fmt(v.size() == 2 ? T(L"%d programs now start with Windows", L"برنامجين صاروا يفتحوا مع الويندوز") : T(L"%d programs now start with Windows", L"\u202B%d برامج صارت تفتح مع الويندوز\u202C"), (int)v.size()), names}, 20000, {{T(L"Leave them", L"خليهم"), note_drop}, {T(L"Show them", L"ورجيني إياهم"), show, true}}, show);
}
static void look() {
    if (looking) { once_more = true; return; }
    looking = true;
    bg([] {
        Sleep(500); // an installer writes several things in a row
        auto now = startup_list();
        ui([now] {
            looking = false;
            if (!running) return;
            auto was = known;
            auto v = newcomers(now, known, first, learning, lower(exe_path()));
            first = learning = false;
            if (!v.empty()) fresh.insert(fresh.end(), v.begin(), v.end()), fresh_at = GetTickCount64();
            if (known != was || !PathFileExistsW(known_file().c_str())) {
                string o;
                for (auto& k : known) o += utf8(k) + "\n";
                write_file(known_file(), o);
            }
            if (once_more) once_more = false, look();
        });
    });
}
void newcomers_sync() {
    bool on = cfg.b("startup.watch", true) && !demo;
#ifdef BARQ_PROF
    extern wstring startup_test, startup_test_dir;
    startup_test = cfg.s("startup.key"), startup_test_dir = cfg.s("startup.dir");
    if (try_mode && startup_test.empty()) on = false; // for tests: a key of its own, not the list of the one who works here
    wstring base = startup_test;
#else
    wstring base;
#endif
    if (on == running) return;
    running = on;
    if (!on) {
        for (auto& k : keys_) k.stop();
        for (auto& d : dirs_) d.stop();
        known.clear(), fresh.clear(), DeleteFileW(known_file().c_str()); // the next time it learns anew
        return;
    }
    first = true, learning = !PathFileExistsW(known_file().c_str());
    known.clear();
    for (auto& l : split(wide(read_file(known_file())), L'\n')) known.insert(l);
    const wchar_t* run_ = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    if (!base.empty()) keys_[0].on_key(HKEY_CURRENT_USER, base + L"\\Run", look);
    else keys_[0].on_key(HKEY_CURRENT_USER, run_, look), keys_[1].on_key(HKEY_LOCAL_MACHINE, run_, look), keys_[2].on_key(HKEY_LOCAL_MACHINE, L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Run", look);
    for (int i = 0; i < 2; ++i) {
        wchar_t d[MAX_PATH]{};
        if (SUCCEEDED(SHGetFolderPathW(nullptr, i ? CSIDL_COMMON_STARTUP : CSIDL_STARTUP, nullptr, 0, d)) && base.empty()) dirs_[i].on_dir(d, look);
    }
#ifdef BARQ_PROF
    if (!startup_test_dir.empty()) dirs_[0].on_dir(startup_test_dir, look);
#endif
    look();
}
void newcomers_tick(bool locked) { // only while there is something to tell: not in the middle of a game or a film
    if (fresh.empty() || locked || play.on || calm_on || hushed() || note_busy() || GetTickCount64() - fresh_at < 1500 || full_screen(MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY))) return;
    tell();
}
void newcomers_end() { for (auto& k : keys_) k.stop(); for (auto& d : dirs_) d.stop(); }
void newcomers_rows(Rows& s) {
    s.sw(T(L"Tell me when something adds itself", L"خبرني لما إشي يضيف حاله"), T(L"A note in the island, with a button to switch it off", L"خبر بالجزيرة، مع زر لتطفيه"), "startup.watch", true);
}

bool selftest_newcomers() {
    std::set<wstring> seen;
    auto e = [](const wchar_t* n, bool on = true, HKEY r = HKEY_CURRENT_USER, bool f = false) { return Startup{n, wstring(L"\"C:\\") + n + L".exe\" -x", r, f, false, on}; };
    vector<Startup> v{e(L"A"), e(L"B", false)};
    bool ok = newcomers(v, seen, true, true, L"c:\\barq.exe").empty() && seen.size() == 2; // the first time it only learns
    v.push_back(e(L"C")), v.push_back(e(L"D", false)), v.push_back(e(L"barq")), v.push_back(e(L"A", true, HKEY_LOCAL_MACHINE)), v.push_back(e(L"A", true, HKEY_CURRENT_USER, true));
    auto n = newcomers(v, seen, false, false, L"c:\\barq.exe");
    ok &= n.size() == 3 && n[0].name == L"C" && n[1].root == HKEY_LOCAL_MACHINE && n[2].folder && newcomers(v, seen, false, false, L"?").empty();
    v.erase(v.begin() + 2);
    ok &= newcomers(v, seen, false, false, L"?").empty();
    v.push_back(e(L"c")); // out and in again on the same day: not told twice, but after a new start it is new
    ok &= newcomers(v, seen, false, false, L"?").empty();
    v.pop_back(), newcomers(v, seen, true, false, L"?"), v.push_back(e(L"C"));
    ok &= newcomers(v, seen, true, false, L"?").size() == 1;
    ok &= exe_in(L"\"C:\\a b\\c.exe\" --x \"y\"") == L"C:\\a b\\c.exe" && exe_in(L"C:\\a b\\c.EXE /min") == L"C:\\a b\\c.EXE" && exe_in(L"\"C:\\x").empty() && exe_in(L"").empty() && exe_in(L"%windir%\\x.exe").find(L'%') == wstring::npos;
    return ok && called({L"Thing.lnk", L"C:\\s\\Thing.lnk", HKEY_CURRENT_USER, true}, L"C:\\s\\Thing.lnk") == L"Thing" && called({L"Chat", L"", HKEY_CURRENT_USER}, L"C:\\chat\\Update.exe") == L"Chat";
}
