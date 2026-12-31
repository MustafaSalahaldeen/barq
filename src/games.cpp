// The installed games of all launchers in one place. Everything comes from the files and registry keys that the
// launchers leave on this PC: no internet, no account. A click hands the game to its launcher.
#include "core.h"

namespace {
struct Game {
    wstring id, name, from, link, args, dir, exe, cover, pic; // pic: whose icon it gets
    long long last = 0; // when it was played, seconds since 1970
    bool fav = false;
};
namespace { struct Mark { bool fav = false; long long last = 0; }; }
}
static vector<Game> games;
static ULONGLONG looked = 0;
static bool looking = false, known = false;

// ---------------------------------------------------------------- reading their files
static wstring unquote(const string& s, size_t& i, bool json) { // s[i] is the opening quote
    string o;
    for (++i; i < s.size() && s[i] != '"'; ++i) {
        if (s[i] != '\\' || i + 1 >= s.size()) { o += s[i]; continue; }
        char c = s[++i];
        if (json && c == 'u' && i + 4 < s.size()) { wchar_t w[2] = {(wchar_t)strtoul(s.substr(i + 1, 4).c_str(), nullptr, 16)}; if (w[0] >= 32 && (w[0] < 0xd800 || w[0] > 0xdfff)) o += utf8(w); i += 4; }
        else o += c == 'n' ? '\n' : c == 't' ? '\t' : c;
    }
    ++i;
    return wide(o);
}
static vector<std::pair<wstring, wstring>> vdf(const string& s) { // "key" "value" of Valve's files; what stands before a { has none
    vector<std::pair<wstring, wstring>> v;
    wstring key;
    bool has = false;
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '"') { wstring t = unquote(s, i, false); if (has) v.push_back({lower(key), t}), has = false; else key = t, has = true; }
        else if (s[i] == '{' || s[i] == '}') has = false, ++i;
        else ++i;
    }
    return v;
}
static wstring of(const vector<std::pair<wstring, wstring>>& v, const wchar_t* k) { for (auto& [a, b] : v) if (a == k) return b; return L""; }
static wstring json_text(const string& s, const char* key) { // a string or the word after "key":
    string k = string("\"") + key + "\"";
    for (size_t i = s.find(k); i != string::npos; i = s.find(k, i + 1)) {
        size_t j = i + k.size();
        while (j < s.size() && isspace((unsigned char)s[j])) ++j;
        if (j >= s.size() || s[j] != ':') continue;
        for (++j; j < s.size() && isspace((unsigned char)s[j]);) ++j;
        if (j < s.size() && s[j] == '"') return unquote(s, j, true);
        size_t e = s.find_first_of(",}\r\n", j);
        return j < s.size() ? trim(wide(s.substr(j, e == string::npos ? e : e - j))) : L"";
    }
    return L"";
}
static bool plain_id(const wstring& s, bool digits = false) { // these go into a link: nothing else may
    if (s.empty() || s.size() > 80) return false;
    for (wchar_t c : s) if (!(c >= L'0' && c <= L'9') && (digits || !((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || c == L'_' || c == L'-' || c == L'.' || c == L':'))) return false;
    return true;
}
static wstring slashes(wstring p) { for (auto& c : p) if (c == L'/') c = L'\\'; while (p.size() > 3 && p.back() == L'\\') p.pop_back(); return p; }
static bool here(const wstring& p) { return !p.empty() && GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
static vector<wstring> list_dir(const wstring& pattern, bool dirs) {
    vector<wstring> v;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, 0);
    if (h == INVALID_HANDLE_VALUE) return v;
    do if (((f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) == dirs && f.cFileName[0] != L'.') v.push_back(f.cFileName); while (v.size() < 2000 && FindNextFileW(h, &f));
    FindClose(h);
    return v;
}
static vector<wstring> sub_keys(HKEY root, const wchar_t* key) {
    vector<wstring> v;
    HKEY k;
    if (RegOpenKeyExW(root, key, 0, KEY_READ, &k)) return v;
    wchar_t n[256];
    for (DWORD i = 0, l = 256; !RegEnumKeyExW(k, i, n, &l, nullptr, nullptr, nullptr, nullptr); ++i, l = 256) v.push_back(n);
    RegCloseKey(k);
    return v;
}
static wstring last_part(const wstring& p) { return p.substr(p.find_last_of(L'\\') + 1); }

static bool steam_game(const string& s, Game& g) { // appmanifest_*.acf
    auto v = vdf(s);
    wstring id_ = of(v, L"appid"), name = of(v, L"name");
    if (!plain_id(id_, true) || name.empty() || !(_wtoi(of(v, L"stateflags").c_str()) & 4)) return false; // 4: all of it is there
    wstring l = lower(name);
    if (id_ == L"228980" || l.starts_with(L"steamworks ") || l.starts_with(L"proton ") || l.starts_with(L"steam linux ") || l.ends_with(L" dedicated server") || l.ends_with(L" soundtrack")) return false;
    g.id = L"steam-" + id_, g.name = name, g.from = L"Steam", g.link = L"steam://rungameid/" + id_, g.dir = of(v, L"installdir"), g.last = _wtoi64(of(v, L"lastplayed").c_str());
    return true;
}
static void steam(const wstring& root, vector<Game>& o) {
    if (!here(root)) return;
    vector<wstring> libs = {root};
    for (auto& [k, p] : vdf(read_file(root + L"\\steamapps\\libraryfolders.vdf"))) if (k == L"path") if (wstring d = slashes(p); std::none_of(libs.begin(), libs.end(), [&](auto& x) { return lower(x) == lower(d); })) libs.push_back(d);
    for (auto& l : libs) for (auto& f : list_dir(l + L"\\steamapps\\appmanifest_*.acf", false)) {
        Game g;
        if (!steam_game(read_file(l + L"\\steamapps\\" + f), g)) continue;
        g.dir = l + L"\\steamapps\\common\\" + g.dir;
        wstring n = g.id.substr(6), c = root + L"\\appcache\\librarycache\\";
        for (auto& p : {c + n + L"\\library_600x900.jpg", c + n + L"_library_600x900.jpg"}) if (g.cover.empty() && here(p)) g.cover = p;
        if (g.cover.empty()) for (auto& d : list_dir(c + n + L"\\*", true)) if (wstring p = c + n + L"\\" + d + L"\\library_600x900.jpg"; here(p)) { g.cover = p; break; } // the newer kind
        for (HKEY r : {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER}) if (g.pic.empty()) g.pic = reg_str(r, (L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App " + n).c_str(), L"DisplayIcon");
        o.push_back(g);
    }
}
static bool epic_game(const string& s, Game& g) { // *.item
    wstring app = json_text(s, "AppName"), ns = json_text(s, "CatalogNamespace"), it = json_text(s, "CatalogItemId"), name = json_text(s, "DisplayName"), dir = json_text(s, "InstallLocation");
    if (name.empty() || dir.empty() || !plain_id(app) || json_text(s, "bIsIncompleteInstall") == L"true" || app.starts_with(L"UE_")) return false;
    if (s.find("\"AppCategories\"") != string::npos && s.find("\"games\"") == string::npos) return false; // the engine and its parts
    if (wstring main = json_text(s, "MainGameAppName"); !main.empty() && main != app) return false;       // an addition to another game
    bool full = plain_id(ns) && plain_id(it);
    g.id = L"epic-" + app, g.name = name, g.from = L"Epic", g.dir = slashes(dir), g.exe = g.dir + L"\\" + slashes(json_text(s, "LaunchExecutable"));
    g.link = L"com.epicgames.launcher://apps/" + (full ? ns + L"%3A" + it + L"%3A" + app : app) + L"?action=launch&silent=true";
    return true;
}
static void epic(const wstring& dir, vector<Game>& o) {
    for (auto& f : list_dir(dir + L"\\*.item", false)) { Game g; if (epic_game(read_file(dir + L"\\" + f), g) && here(g.dir)) o.push_back(g); }
}
static void gog(vector<Game>& o) {
    const wchar_t* k = L"SOFTWARE\\WOW6432Node\\GOG.com\\Games";
    for (auto& i : sub_keys(HKEY_LOCAL_MACHINE, k)) {
        wstring at = wstring(k) + L"\\" + i;
        auto s = [&](const wchar_t* n) { return reg_str(HKEY_LOCAL_MACHINE, at.c_str(), n); };
        Game g{L"gog-" + i, s(L"gameName"), L"GOG"};
        g.dir = s(L"path"), g.exe = s(L"exe");
        if (!plain_id(i, true) || g.name.empty() || !s(L"dependsOn").empty() || !here(g.exe)) continue;
        g.link = g.exe, g.args = s(L"launchParam"), o.push_back(g); // these need no launcher
    }
}
static void ubisoft(vector<Game>& o) {
    const wchar_t* k = L"SOFTWARE\\WOW6432Node\\Ubisoft\\Launcher\\Installs";
    for (auto& i : sub_keys(HKEY_LOCAL_MACHINE, k)) {
        wstring dir = slashes(reg_str(HKEY_LOCAL_MACHINE, (wstring(k) + L"\\" + i).c_str(), L"InstallDir")), un = L"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Uplay Install " + i;
        if (!plain_id(i, true) || !here(dir)) continue;
        Game g{L"ubi-" + i, reg_str(HKEY_LOCAL_MACHINE, un.c_str(), L"DisplayName"), L"Ubisoft", L"uplay://launch/" + i + L"/0"};
        if (g.name.empty()) g.name = last_part(dir);
        g.dir = dir, g.pic = reg_str(HKEY_LOCAL_MACHINE, un.c_str(), L"DisplayIcon"), o.push_back(g);
    }
}
static wstring between(const string& s, const char* a, const char* b) { size_t i = s.find(a); if (i == string::npos) return L""; i += strlen(a); size_t e = s.find(b, i); return e == string::npos ? L"" : trim(wide(s.substr(i, e - i))); }
static void ea(vector<Game>& o) {
    const wchar_t* k = L"SOFTWARE\\WOW6432Node\\EA Games";
    for (auto& i : sub_keys(HKEY_LOCAL_MACHINE, k)) {
        wstring at = wstring(k) + L"\\" + i, dir = slashes(reg_str(HKEY_LOCAL_MACHINE, at.c_str(), L"Install Dir")), name = reg_str(HKEY_LOCAL_MACHINE, at.c_str(), L"DisplayName");
        if (!here(dir)) continue;
        wstring offer = between(read_file(dir + L"\\__Installer\\installerdata.xml"), "<contentID>", "</contentID>");
        if (!plain_id(offer)) continue; // no way to start it through its launcher
        Game g{L"ea-" + offer, name.empty() ? i : name, L"EA", L"origin2://game/launch/?offerIds=" + offer};
        g.dir = dir, o.push_back(g);
    }
}
static void riot(const wstring& data, vector<Game>& o) {
    string all = read_file(data + L"\\Riot Games\\RiotClientInstalls.json");
    wstring client = slashes(json_text(all, "rc_live"));
    if (client.empty()) client = slashes(json_text(all, "rc_default"));
    if (!here(client)) return;
    const struct { const wchar_t *id, *name; } ps[] = {{L"league_of_legends", L"League of Legends"}, {L"valorant", L"VALORANT"}, {L"bacon", L"Legends of Runeterra"}, {L"lion", L"2XKO"}};
    for (auto& p : ps) {
        wstring f = wstring(p.id) + L".live";
        string y = read_file(data + L"\\Riot Games\\Metadata\\" + f + L"\\" + f + L".product_settings.yaml");
        wstring dir = slashes(between(y, "product_install_full_path: \"", "\""));
        if (dir.empty() || !here(dir)) continue;
        Game g{wstring(L"riot-") + p.id, p.name, L"Riot", client, wstring(L"--launch-product=") + p.id + L" --launch-patchline=live"};
        g.dir = dir;
        for (auto& i : list_dir(data + L"\\Riot Games\\Metadata\\" + f + L"\\*.ico", false)) g.pic = data + L"\\Riot Games\\Metadata\\" + f + L"\\" + i;
        o.push_back(g);
    }
}
static void xbox(const vector<App>& apps, vector<Game>& o) {
    wchar_t d[256]{};
    GetLogicalDriveStringsW(255, d);
    for (wchar_t* p = d; *p; p += wcslen(p) + 1) {
        if (GetDriveTypeW(p) != DRIVE_FIXED) continue;
        wstring root = wstring(p) + L"XboxGames";
        for (auto& f : list_dir(root + L"\\*", true)) {
            wstring c = root + L"\\" + f + L"\\Content";
            string x = read_file(c + L"\\MicrosoftGame.config");
            size_t at = x.find("<Identity");
            if (at == string::npos) continue;
            wstring who = between(x.substr(at), "Name=\"", "\"");
            if (!plain_id(who)) continue;
            for (auto& a : apps) if (a.key.rfind(lower(who) + L"_", 0) == 0) { // the Store knows how to start it
                Game g{L"xbox-" + who, f, L"Xbox", L"shell:AppsFolder\\" + a.target};
                g.dir = c, g.pic = a.target, o.push_back(g);
                break;
            }
        }
    }
}
static wstring known_dir(REFKNOWNFOLDERID f) { PWSTR p = nullptr; wstring o; if (SUCCEEDED(SHGetKnownFolderPath(f, 0, nullptr, &p))) o = p; CoTaskMemFree(p); return o; }

// ---------------------------------------------------------------- what was marked here: favourites, and when it was started from Barq
static std::map<wstring, Mark> marks;
static wstring marks_file() { return data_dir() + L"\\games.txt"; }
static std::map<wstring, Mark> marks_read(const string& s) {
    std::map<wstring, Mark> m;
    for (auto& l : split(wide(s), L'\n')) if (auto f = split(trim(l), L'|'); f.size() == 3 && !f[0].empty()) m[f[0]] = {f[1] == L"1", _wtoi64(f[2].c_str())};
    return m;
}
static string marks_text(const std::map<wstring, Mark>& m) { wstring o; for (auto& [k, v] : m) if (v.fav || v.last) o += k + (v.fav ? L"|1|" : L"|0|") + fmt(L"%lld\n", v.last); return utf8(o); }
static void mark(const wstring& id_, const std::function<void(Mark&)>& f) {
    f(marks[id_]), write_file(marks_file(), marks_text(marks));
    for (auto& g : games) if (g.id == id_) g.fav = marks[id_].fav, g.last = std::max(g.last, marks[id_].last);
}

static void games_touch();
static void look(bool must) {
    if (demo || looking || (!must && looked && GetTickCount64() - looked < 600000)) return;
    looking = true;
    bg([apps = all_apps, test = cfg.s("games.root")] {
        vector<Game> v;
#ifdef BARQ_PROF
        if (!test.empty()) steam(test + L"\\steam", v), epic(test + L"\\epic", v); // for tests: not the games of the one who works here
        else
#endif
        {
            wstring data = known_dir(FOLDERID_ProgramData);
            steam(slashes(reg_str(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath")), v), epic(data + L"\\Epic\\EpicGamesLauncher\\Data\\Manifests", v);
            gog(v), ubisoft(v), ea(v), riot(data, v), xbox(apps, v);
        }
        for (auto& g : v) if (g.pic.empty() && here(g.exe)) g.pic = g.exe; else if (size_t c = g.pic.find_last_of(L','); c != wstring::npos && c > 3) g.pic = g.pic.substr(0, c); // "x.exe,0"
        std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return lower(a.name) < lower(b.name); });
        v.erase(std::unique(v.begin(), v.end(), [](auto& a, auto& b) { return a.id == b.id; }), v.end());
        ui([v] {
            looking = false, looked = GetTickCount64(), known = true, games = v;
            marks = marks_read(read_file(marks_file()));
            for (auto& g : games) if (auto i = marks.find(g.id); i != marks.end()) g.fav = i->second.fav, g.last = std::max(g.last, i->second.last);
            games_touch();
        });
    });
}
void games_look() { if (cfg.b("games.find", true)) look(false); }
static void game_start(const wstring& id_) {
    for (auto& g : games) {
        if (g.id != id_) continue;
#ifdef BARQ_PROF
        write_file(data_dir() + L"\\started.txt", utf8(g.link + L" " + g.args)); // for tests: only written down
#else
        run(g.link, g.args);
#endif
        note_say({L"\U0001F3AE", 0, g.name, fmt(T(L"%s opens it", L"%s عم يفتحها"), g.from.c_str()), {0, 0, 0, 0}, true}, 2500);
        mark(g.id, [](Mark& m) { m.last = (long long)time(nullptr); });
        return;
    }
}
vector<GameHit> games_find(const wstring& q, const std::function<int(const wstring&)>& score) {
    vector<GameHit> v;
    if (cfg.b("games.find", true) && !q.empty()) for (auto& g : games) if (score(g.name) > 12) { wstring t = L"barq:game:" + g.id; v.push_back({g.name, g.id, g.from, {g.name, t, L"", t, L""}}); }
    return v;
}
static wstring same(const wstring& s) { return plays_key(s); }

// ---------------------------------------------------------------- the window
namespace {
struct GamesWin : WinFrame {
    int by = 0;
    Edit q;
    std::map<wstring, ComPtr<ID2D1Bitmap>> covers;
    std::map<wstring, bool> asked;
    std::map<wstring, int> week; // seconds, by name
    vector<PlaySum> plays; // how it was played
    GamesWin() : WinFrame(0xE7FC, T(L"Games", L"الألعاب")) {
        by = std::clamp((int)cfg.f("games.sort", 0), 0, 2);
        q.changed = [this] { scroll = 0; };
        for (auto& p : played_list()) week[same(p.name)] += p.week;
        plays = plays_all();
    }
    void closed() override;
    int played(const Game& g) { auto i = week.find(same(g.name)); return i == week.end() ? 0 : i->second; }
    const PlaySum* sum(const Game& g) { wstring k = same(g.name); for (auto& p : plays) if (same(p.name) == k) return &p; return nullptr; }
    ID2D1Bitmap* cover(const Game& g, int w, int h_) {
        auto i = covers.find(g.id);
        if (i != covers.end()) return i->second.Get();
        if (g.cover.empty() || asked[g.id]) return nullptr;
        asked[g.id] = true;
        bg([f = g.cover, k = g.id, w, h_, me = this] {
            vector<uint32_t> px;
            bool ok = picture_read(f, w, h_, px);
            ui([=, px = std::move(px)] { if (still(me) && ok) me->covers[k] = make_bitmap(px.data(), w, h_), me->touch(); });
        });
        return nullptr;
    }
    static bool still(GamesWin* w);
    void menu(const Game& g, POINT p) {
        vector<std::pair<int, wstring>> m{{1, T(L"Play", L"العبها")}, {2, g.fav ? T(L"No longer a favourite", L"شيلها من المفضلة") : T(L"Favourite", L"مفضلة")}, {3, T(L"Open its folder", L"افتح مجلدها")}};
        auto* had = sum(g);
        if (had) m.push_back({4, T(L"How I played it", L"كيف لعبتها")});
        wstring exe = had ? had->exe : L"";
        int c = popup(h, p, m);
        if (c == 4) plays_open(exe);
        if (c == 1) game_start(g.id);
        if (c == 2) mark(g.id, [](Mark& m) { m.fav = !m.fav; });
        if (c == 3 && here(g.dir)) run(L"explorer.exe", L"\"" + g.dir + L"\"");
    }
    void paint() override {
        Rc r = frame_();
        field(id("q"), {r.x, r.y - 2, r.w - 412, 40}, q, T(L"Search", L"ابحث"), 0xE721);
        segs(id("by"), {r.r() - 400, r.y - 2, 400, 40}, {T(L"Last played", L"آخر لعب"), T(L"Most this week", L"الأكثر هالأسبوع"), T(L"A to Z", L"أبجدي")}, by, [this](int i) { by = i, scroll = 0, cfg.keep("games.sort", fmt(L"%d", i)); });
        float strip = plays.empty() ? 0.f : 70.f;
        Rc list{r.x, r.y + 52, r.w, r.h - 52 - strip};
        if (strip) { // the last weeks
            Rc c{r.x, r.b() - 58, r.w, 58};
            uint64_t k = id("gweeks");
            int all = 0, n = 0;
            for (auto& p : plays) all += p.weeks, n += p.weeks > 0;
            fill(c, 16 * th.radius, mix(th.fill, th.fill2, hov(k)));
            glyph(0xE916, {c.x + 16, c.y, 24, c.h}, 17, th.accent);
            text(T(L"Last four weeks", L"آخر أربع أسابيع"), {c.x + 54, c.y + 9, 260, 20}, 14, th.text, LEFT, 650);
            text(all >= 60 ? span_text(all - 59) + (n == 1 ? T(L", one game", L"، بلعبة وحدة") : n == 2 && ar ? L"، بلعبتين" : fmt(T(L", %d games", L"، بـ %d ألعاب"), n)) : wstring(T(L"Nothing played", L"ما لعبت إشي")), {c.x + 54, c.y + 30, 260, 18}, 12, th.dim);
            plays_bars(*this, {c.x + 330, c.y + 12, c.w - 390, 34}, plays, L"", false);
            glyph(rtl ? 0xE76B : 0xE76C, {c.r() - 40, c.y, 24, c.h}, 12, th.dim);
            hit(k, c, [](const Ev&) { plays_open(); }, CLICK, T(L"Sessions, the longest one, the last one", L"الجلسات، وأطول وحدة، وآخر وحدة"));
        }
        vector<const Game*> v;
        wstring find = lower(trim(q.t));
        for (auto& g : games) if (find.empty() || lower(g.name).find(find) != wstring::npos) v.push_back(&g);
        std::stable_sort(v.begin(), v.end(), [&](auto* a, auto* b) {
            if (a->fav != b->fav) return a->fav;
            if (by == 0) return a->last > b->last;
            if (by == 1) return played(*a) > played(*b);
            return false; // they come in this order
        });
        const int cols = std::max(3, (int)(r.w / 160));
        float cw = (r.w - (cols - 1) * 14) / cols, ph = cw * 1.5f, ch = ph + 52;
        size_t from = hits.size();
        clip(list);
        float y0 = list.y - to(id("scroll"), scroll, 24);
        for (size_t i = 0; i < v.size(); ++i) {
            Rc c{list.x + (i % cols) * (cw + 14), y0 + (i / cols) * ch + 4, cw, ph};
            if (c.b() + 50 < list.y || c.y > list.b()) continue;
            auto& g = *v[i];
            uint64_t k = idw("game", g.id), kf = idw("gfav", g.id);
            float o = std::max(hov(k), hov(kf));
            Rc p = c.in(-3 * o);
            if (auto* b = cover(g, (int)std::lround(cw * s), (int)std::lround(ph * s))) img(b, p, 14 * th.radius);
            else {
                fill(p, 14 * th.radius, mix(th.fill, th.fill2, o));
                Rc ic{c.cx() - 28, c.cy() - 40, 56, 56};
                if (auto* b2 = g.pic.empty() ? nullptr : icon(g.pic)) img(b2, ic);
                else glyph(0xE7FC, ic, 34, th.dim);
                text(g.name, {c.x + 10, c.cy() + 26, c.w - 20, 40}, 13, th.text, CENTER, 600, TF_WRAP | TF_TOP);
            }
            wstring tip = tw(g.name, 13, 650) > cw - 8 ? g.name : L"";
            if (auto* p = sum(g)) tip += (tip.empty() ? L"" : L"  ·  ") + plays_words(*p);
            hit(k, {c.x, c.y, c.w, ph + 44}, [this, g](const Ev& e) { e.kind == RCLICK ? menu(g, e.screen) : game_start(g.id); }, CLICK | RCLICK, tip);
            if (g.fav || o > .05f) {
                Rc f{p.r() - 38, p.y + 8, 30, 30};
                fill(f, 15, rgb(0x101014, .55f * (g.fav ? 1 : o))), glyph(g.fav ? 0xE735 : 0xE734, f, 14, rgb(g.fav ? 0xffc53d : 0xffffff, g.fav ? 1 : o));
                hit(kf, f, [i_ = g.id](const Ev&) { mark(i_, [](Mark& m) { m.fav = !m.fav; }); }, CLICK, g.fav ? T(L"No longer a favourite", L"شيلها من المفضلة") : T(L"Favourite", L"مفضلة"));
            }
            text(g.name, {c.x + 4, c.b() + 6, cw - 8, 20}, 13, th.text, LEFT, 650);
            int wk = played(g);
            text(g.from + L"  ·  " + (wk >= 60 ? span_text(wk) + T(L" this week", L" هالأسبوع") : g.last ? when(g.last) : wstring(T(L"not yet", L"لسا"))), {c.x + 4, c.b() + 25, cw - 8, 18}, 11.5f, th.dim);
        }
        unclip(), trim_hits(from, list);
        if (v.empty()) text(!known ? T(L"One moment...", L"لحظة...") : games.empty() ? T(L"No games of Steam, Epic, GOG, Ubisoft, EA, Riot or Xbox on this PC", L"ما في ألعاب من Steam أو Epic أو GOG أو Ubisoft أو EA أو Riot أو Xbox عهالجهاز") : T(L"Nothing with this name", L"ما في إشي بهالاسم"), {list.x, list.y + 80, list.w, 30}, 14, th.dim, CENTER);
        most = std::max(0.f, ((v.size() + cols - 1) / cols) * ch - list.h), scroll = std::min(scroll, most), bar_(list, scroll);
    }
    static wstring when(long long t) {
        long long days = ((long long)time(nullptr) - t) / 86400;
        if (days < 1) return T(L"in the last day", L"آخر يوم");
        if (days < 60) return fmt(T(L"%lld d ago", L"قبل %lld يوم"), days);
        return days < 730 ? fmt(T(L"%lld months ago", L"قبل %lld شهر"), days / 30) : fmt(T(L"%lld years ago", L"قبل %lld سنة"), days / 365);
    }
};
}
static GamesWin* win = nullptr;
bool GamesWin::still(GamesWin* w) { return w == win && win; }
void GamesWin::closed() { dead = true; if (win == this) win = nullptr; icons_trim(); }
static void games_touch() { if (win) win->touch(); }
void games_open() {
    if (!win) win = new GamesWin, win->start(900, 700, T(L"Games", L"الألعاب"));
    look(!looked || GetTickCount64() - looked > 60000), win->show(true), activate(win->h);
}
bool game_go(const wstring& w) { if (w.rfind(L"game:", 0) != 0) return false; game_start(w.substr(5)); return true; }
void games_rows(Surface& u, Rows& s) {
    s.head(T(L"Game library", L"مكتبة الألعاب"));
    s.sw(T(L"Find games in Start", L"لاقي الألعاب من ابدأ"), T(L"Those of Steam, Epic, GOG, Ubisoft, EA, Riot and Xbox, from the files on this PC", L"ألعاب Steam و Epic و GOG و Ubisoft و EA و Riot و Xbox، من الملفات اللي عالجهاز"), "games.find", true);
    u.button(id("gamesopen"), {s.x, s.y, 240, 38}, 0xE7FC, T(L"Open the library", L"افتح المكتبة"), games_open), s.y += 46;
}
#ifdef BARQ_PROF
void test_games() { // how many of each on this PC, no names
    games.clear(), looked = 0, look(true);
    SetTimer(host, 229, 1500, [](HWND h, UINT, UINT_PTR i, DWORD) {
        if (looking) return;
        KillTimer(h, i);
        std::map<wstring, int> n;
        int c = 0, p = 0;
        for (auto& g : games) ++n[g.from], c += !g.cover.empty(), p += !g.pic.empty();
        wstring o = fmt(L"%d games, %d covers, %d icons:", (int)games.size(), c, p);
        for (auto& [k, x] : n) o += fmt(L" %s %d", k.c_str(), x);
        write_file(data_dir() + L"\\games_count.txt", utf8(o));
    });
}
#endif

bool selftest_games() {
    Game g;
    bool ok = steam_game("\"AppState\"\n{\n\t\"appid\"\t\t\"730\"\n\t\"name\"\t\t\"Counter \\\"X\\\"\"\n\t\"StateFlags\"\t\t\"4\"\n\t\"installdir\"\t\t\"csgo\"\n\t\"LastPlayed\"\t\t\"1700000000\"\n\t\"UserConfig\"\n\t{\n\t\t\"language\"\t\t\"english\"\n\t}\n}", g);
    ok &= g.name == L"Counter \"X\"" && g.link == L"steam://rungameid/730" && g.dir == L"csgo" && g.last == 1700000000;
    ok &= !steam_game("\"appid\" \"73 & calc\" \"name\" \"x\" \"StateFlags\" \"4\"", g) && !steam_game("\"appid\" \"7\" \"name\" \"x\" \"StateFlags\" \"2\"", g) && !steam_game("\"appid\" \"228980\" \"name\" \"Steamworks Common Redistributables\" \"StateFlags\" \"4\"", g) && !steam_game("\"appid", g);
    auto v = vdf("\"libraryfolders\"{\"0\"{\"path\" \"C:\\\\Program Files (x86)\\\\Steam\" \"apps\"{\"730\" \"1\"}}\"1\"{\"path\" \"D:\\\\Games\"}}");
    int n = 0;
    for (auto& [k, p] : v) if (k == L"path") ok &= p == (n++ ? L"D:\\Games" : L"C:\\Program Files (x86)\\Steam");
    ok &= n == 2;
    ok &= epic_game("{\"bIsIncompleteInstall\": false,\r\n\"DisplayName\": \"Rocket \\u0041\", \"InstallLocation\": \"D:\\\\Epic/rl\", \"LaunchExecutable\": \"Bin/a.exe\", \"AppCategories\": [\"public\", \"games\"], \"CatalogNamespace\": \"9773\", \"CatalogItemId\": \"53\", \"AppName\": \"Sugar\"}", g) && g.name == L"Rocket A" && g.exe == L"D:\\Epic\\rl\\Bin\\a.exe" && g.link == L"com.epicgames.launcher://apps/9773%3A53%3ASugar?action=launch&silent=true";
    ok &= !epic_game("{\"DisplayName\":\"x\",\"InstallLocation\":\"c:\\\\x\",\"AppName\":\"a?b\"}", g) && !epic_game("{\"DisplayName\":\"x\",\"InstallLocation\":\"c:\\\\x\",\"AppName\":\"a\",\"bIsIncompleteInstall\":true}", g) && !epic_game("{\"DisplayName\"", g) && !epic_game("", g);
    auto m = marks_read("steam-1|1|5\nbad\nepic-2|0|7\n");
    return ok && m.size() == 2 && m[L"steam-1"].fav && m[L"epic-2"].last == 7 && marks_read(marks_text(m)).size() == 2 && same(L"Rocket League(R)") == L"rocketleaguer";
}
