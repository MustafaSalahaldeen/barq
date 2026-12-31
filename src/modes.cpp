// Modes: work, study, play and your own. One click opens programs at their places, changes the moving
// wallpaper, the sound and whether Barq keeps quiet; another click brings all of that back.
#include "core.h"
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <set>

const wchar_t mode_icons[12] = {0xE821, 0xE7BE, 0xE7FC, 0xE80F, 0xE943, 0xE8D6, 0xE8B2, 0xE790, 0xE77B, 0xE734, 0xE708, 0xE8BD};

const char* mode_key(const wstring& id, const char* what) {
    static std::set<string> all; // the settings page keeps the pointer
    return all.insert("mode." + utf8(id) + "." + what).first->c_str();
}
vector<Mode> modes_list() {
    vector<Mode> v;
    for (auto& i : cfg.list("mode.list", L"work,study,play")) {
        const wchar_t* n = i == L"work" ? T(L"Work", L"شغل") : i == L"study" ? T(L"Study", L"دراسة") : i == L"play" ? T(L"Play", L"لعب") : T(L"My mode", L"وضع من عندي");
        wstring own = trim(cfg.s(mode_key(i, "name")));
        int at = (int)cfg.f(mode_key(i, "icon"), i == L"work" ? 0.f : i == L"study" ? 1.f : i == L"play" ? 2.f : 9.f);
        v.push_back({i, own.empty() ? n : own, mode_icons[std::clamp(at, 0, 11)]});
    }
    return v;
}

// ---------------------------------------------------------------- the programs of each mode, in a file of their own
static wstring file() { return data_dir() + L"\\modes.txt"; }
static std::map<wstring, vector<Seen>> apps;
static bool loaded = false;
static std::map<wstring, vector<Seen>> apps_read(const string& s) { // "M work", then the lines of again.cpp
    std::map<wstring, vector<Seen>> o;
    wstring id;
    string part;
    auto close = [&] { if (!id.empty()) o[id] = seen_read(part); part.clear(); };
    for (size_t a = 0; a < s.size();) {
        size_t b = std::min(s.find('\n', a), s.size());
        string l = s.substr(a, b - a);
        if (l.rfind("M\t", 0) == 0) close(), id = trim(wide(l.substr(2)));
        else part += l + "\n";
        a = b + 1;
    }
    close();
    return o;
}
static string apps_text(const std::map<wstring, vector<Seen>>& m) {
    string o;
    for (auto& [id, v] : m) if (!v.empty()) o += "M\t" + utf8(id) + "\n" + seen_text(v);
    return o;
}
const vector<Seen>& mode_apps(const wstring& id) {
    if (!loaded) loaded = true, apps = apps_read(read_file(file()));
    return apps[id];
}
void mode_apps_set(const wstring& id, const vector<Seen>& v) { mode_apps(id), apps[id] = v, write_file(file(), apps_text(apps)), settings_touch(); }
wstring mode_add() {
    auto l = cfg.list("mode.list", L"work,study,play");
    int n = 1;
    while (std::find(l.begin(), l.end(), fmt(L"own%d", n)) != l.end()) ++n;
    wstring id = fmt(L"own%d", n);
    l.push_back(id), cfg.setlist("mode.list", l);
    return id;
}
void mode_drop(const wstring& id) {
    if (cfg.s("mode.now") == id) mode_start(L"");
    auto l = cfg.list("mode.list", L"work,study,play");
    std::erase(l, id);
    mode_apps_set(id, {}), cfg.erase(mode_key(id, "")), cfg.setlist("mode.list", l);
}

// ---------------------------------------------------------------- what is changed, and how it was before
// Every thing a mode can change is one key with one text. What it was before the first mode is written into
// the settings, so the way back is still there after a restart.
using Bits = std::map<wstring, wstring>;
static Bits plan(const Bits& want, Bits& was, const std::function<wstring(const wstring&)>& now) {
    Bits o;
    for (auto& [k, v] : want) {
        wstring n = now(k);
        was.try_emplace(k, n);
        if (n != v) o[k] = v;
    }
    for (auto i = was.begin(); i != was.end();) // the mode before this one changed it, this one does not
        if (want.count(i->first)) ++i;
        else o[i->first] = i->second, i = was.erase(i);
    return o;
}
static Bits bits_read(const wstring& s) {
    Bits o;
    for (auto& e : split(s, L'|')) if (size_t a = e.find(L'='); a != wstring::npos) o[e.substr(0, a)] = e.substr(a + 1);
    return o;
}
static wstring bits_text(const Bits& b) {
    wstring o;
    for (auto& [k, v] : b) o += (o.empty() ? L"" : L"|") + k + L"=" + v;
    return o;
}
static ComPtr<IAudioEndpointVolume> volume_of(const wstring& dev) {
    ComPtr<IMMDeviceEnumerator> en;
    ComPtr<IMMDevice> d;
    ComPtr<IAudioEndpointVolume> v;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&en))) && SUCCEEDED(en->GetDevice(dev.c_str(), &d))) d->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, (void**)v.GetAddressOf());
    return v;
}
static wstring bit_now(const wstring& k) {
    if (k == L"out") return sound.dev;
    if (k.rfind(L"vol:", 0) == 0) {
        float f = -1;
        if (auto v = volume_of(k.substr(4))) v->GetMasterVolumeLevelScalar(&f);
        return f < 0 ? L"" : fmt(L"%.2f", f);
    }
    return cfg.s(utf8(k).c_str(), k == L"live.on" ? L"1" : k == L"mode.hush" ? L"0" : L"");
}
static void bit_set(const wstring& k, const wstring& v) {
    if (k == L"out" || k.rfind(L"vol:", 0) == 0) {
#ifdef BARQ_PROF // tests never touch the real sound
        write_file(data_dir() + L"\\sound.txt", read_file(data_dir() + L"\\sound.txt") + utf8(k + L"=" + v) + "\n");
#else
        if (v.empty()) return;
        if (k == L"out") set_output(v);
        else if (auto e = volume_of(k.substr(4))) e->SetMasterVolumeLevelScalar(std::clamp((float)_wtof(v.c_str()), 0.f, 1.f), nullptr);
#endif
    } else cfg.set(utf8(k).c_str(), v);
}
static Bits wants(const wstring& id, const Bits& was, const vector<wstring>& screens, const vector<wstring>& outs, const wstring& dev, bool* gone = nullptr) {
    Bits o;
    if (id.empty()) return o;
    if (wstring w = cfg.s(mode_key(id, "wall")); !w.empty()) {
        for (auto& k : screens) o[k] = w == L"-" ? L"" : w;
        if (w != L"-") o[L"live.on"] = L"1";
    }
    if (cfg.b(mode_key(id, "hush"), id == L"study")) o[L"mode.hush"] = L"1";
    wstring to = cfg.s(mode_key(id, "out"));
    if (!to.empty() && std::find(outs.begin(), outs.end(), to) == outs.end()) { if (gone) *gone = true; to.clear(); } // these headphones are not here now
    if (!to.empty()) o[L"out"] = to;
    else if (auto i = was.find(L"out"); i != was.end()) to = i->second;
    else to = dev;
    if (float v = cfg.f(mode_key(id, "vol"), -1); v >= 0 && !to.empty()) o[L"vol:" + to] = fmt(L"%.2f", v / 100);
    return o;
}

// ---------------------------------------------------------------- one click
static vector<std::pair<HWND, Place>> moved; // windows that were open already, and where they stood
static void windows_go(const vector<Seen>& v, bool place) {
    wins_refresh();
    vector<App> missing;
    auto was = std::move(moved);
    moved.clear();
    auto before = [&](const Win& w) { for (auto& m : was) if (m.first == w.h) return m.second; return place_of(w); };
    vector<HWND> done;
    for (auto& s : v) {
        size_t n = 0;
        bool open = false;
        for (auto& w : wins) {
            if (w.key != s.app.key) continue;
            open = true;
            if (!place || n >= s.at.size()) continue;
            moved.push_back({w.h, before(w)}), done.push_back(w.h), place_put(w, s.at[n++]);
        }
        if (!open) missing.push_back(s.app);
    }
    for (auto& [h, p] : was) // the ones that only the mode before this one had moved
        if (std::find(done.begin(), done.end(), h) == done.end())
            for (auto& w : wins) if (w.h == h) place_put(w, p);
    seen_open(v, missing, place);
}
wstring mode_sub(const wstring& id) {
    wstring o;
    auto add = [&](const wstring& t) { o += (o.empty() ? L"" : L"  ·  ") + t; };
    if (size_t n = mode_apps(id).size()) add(n == 1 ? mode_apps(id)[0].app.name : fmt(T(L"%d programs", L"%d برامج"), (int)n));
    if (wstring w = cfg.s(mode_key(id, "wall")); w == L"-") add(T(L"still wallpaper", L"خلفية ثابتة"));
    else if (!w.empty()) {
        wstring n = T(L"moving wallpaper", L"خلفية متحركة");
        for (auto& k : scene_kinds) if (k.id == w) n = T(k.en, k.arb);
        for (auto& [k, t] : made_list()) if (k == w) n = t;
        add(n);
    }
    if (!cfg.s(mode_key(id, "out")).empty()) add(T(L"sound output", L"مخرج الصوت"));
    if (float v = cfg.f(mode_key(id, "vol"), -1); v >= 0) add(fmt(T(L"volume %.0f", L"الصوت %.0f"), v));
    if (cfg.b(mode_key(id, "hush"), id == L"study")) add(T(L"quiet", L"بدون إزعاج"));
    return o;
}
void mode_start(const wstring& id) {
    if (demo) return;
    Bits was = bits_read(cfg.s("mode.was"));
    vector<wstring> screens, outs;
    for (HMONITOR m : screens_all()) screens.push_back(wide(live_key(m)));
    for (auto& o : sound.outs) outs.push_back(o.first);
    bool gone = false, place = cfg.b("mode.place", true);
    wstring old = cfg.s("mode.now");
    if (id.empty() && old.empty()) return;
    Bits todo = plan(wants(id, was, screens, outs, sound.dev, &gone), was, bit_now);
    cfg.keep("mode.was", bits_text(was)), cfg.keep("mode.now", id); // first written down, then changed
    for (auto& [k, v] : todo) if (k != L"live.on") bit_set(k, v);
    if (auto i = todo.find(L"live.on"); i != todo.end()) bit_set(i->first, i->second);
    windows_go(id.empty() ? vector<Seen>{} : mode_apps(id), place);
    auto l = modes_list();
    auto me = std::find_if(l.begin(), l.end(), [&](auto& m) { return m.id == id; });
    if (me != l.end()) note_say({L"", me->icon, me->name, gone ? wstring(T(L"Its sound output is not connected now", L"مخرج الصوت تبعه مش موصول هسا")) : mode_sub(id), {0, 0, 0, 0}, true}, 3500);
    else note_say({L"", 0xE7A7, T(L"Back to how it was", L"رجع كل إشي زي ما كان"), T(L"Your programs stay open", L"وبرامجك ضلت مفتوحة"), {0, 0, 0, 0}, true}, 3000);
    shell_update(), panels_touch(), settings_touch();
}
void mode_toggle(const wstring& id) {
    if (cfg.s("mode.now") == id) return mode_start(L"");
    if (mode_sub(id).empty()) { panels_close(), settings_open((L"modes:" + id).c_str()); return; } // nothing is chosen for it yet
    mode_start(id);
}
void mode_row(Surface* s, Rc r) {
    auto l = modes_list();
    wstring now = cfg.s("mode.now");
    bool quiet = hushed(), names = l.size() <= 4;
    if (l.size() > 7) l.resize(7);
    float w = l.empty() ? 0 : (r.w - 52 - (l.size() - 1) * 6) / l.size();
    for (size_t i = 0; i < l.size(); ++i) {
        Rc c{r.x + i * (w + 6), r.y, w, r.h};
        uint64_t k = idw("mode", l[i].id);
        float v = s->to(k ^ 5, now == l[i].id ? 1.f : 0.f, 24);
        s->fill(c, 14 * th.radius, mix(mix(th.fill, th.fill2, s->hov(k)), th.accent, v));
        Col q = mix(th.text, th.on_accent, v);
        s->glyph(l[i].icon, names ? Rc{c.x, c.y + 5, c.w, 20} : c, 15, q);
        if (names) s->text(l[i].name, {c.x + 4, c.y + 26, c.w - 8, 17}, 11.5f, q, CENTER, 600);
        wstring sub = mode_sub(l[i].id);
        s->hit(k, c, [id = l[i].id](const Ev& e) { if (e.kind == RCLICK) panels_close(), settings_open((L"modes:" + id).c_str()); else mode_toggle(id); }, CLICK | RCLICK, now == l[i].id ? T(L"Click again: back to how it was", L"اكبس كمان مرة: بيرجع كل إشي زي ما كان") : sub.empty() ? T(L"Choose what it does", L"اختار شو يعمل") : l[i].name + L": " + sub);
    }
    Rc c{r.r() - 46, r.y, 46, r.h};
    float v = s->to(id("hush") ^ 5, quiet ? 1.f : 0.f, 24);
    s->fill(c, 14 * th.radius, mix(mix(th.fill, th.fill2, s->hov(id("hush"))), th.accent, v));
    s->glyph(0xE7ED, c, 15, mix(th.text, th.on_accent, v));
    s->hit(id("hush"), c, [](const Ev&) { cfg.set("mode.hush", !hushed()); }, CLICK, quiet ? T(L"Barq keeps quiet. Click to hear from it again.", L"برق ساكت. اكبس ليرجع يخبرك.") : T(L"Barq keeps quiet", L"برق ما يزعجك"));
}

// ---------------------------------------------------------------- from everywhere
bool barq_go(const wstring& w) {
    if (w.rfind(L"mode:", 0) == 0) {
        for (auto& m : modes_list()) if (m.id == w.substr(5) || lower(m.name) == lower(w.substr(5))) return mode_toggle(m.id), true;
        return true;
    }
    if (w == L"back") return mode_start(L""), true;
    if (w == L"modes") return settings_open(L"modes"), true;
    if (w == L"usage") return usage_open(), true;
    if (w == L"mic") return mic_toggle(), true;
    return fun_go(w) || files_go(w) || more_go(w);
}
void own_keys() { // Ctrl+Alt+M, and Ctrl+Alt+1 to 9 for as many modes as there are
    if (try_mode || demo) return; // beside another Barq they belong to that one
    size_t n = cfg.b("keys.modes", true) ? modes_list().size() : 0;
    for (int i = 0; i < 10; ++i) {
        UnregisterHotKey(host, 120 + i);
        if (i ? (size_t)i <= n : cfg.b("mic.on", true)) RegisterHotKey(host, 120 + i, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, i ? '0' + i : 'M');
    }
}
void own_key(int n) {
    if (!n) return mic_toggle();
    if (auto l = modes_list(); n <= (int)l.size()) mode_toggle(l[n - 1].id);
}

bool selftest_modes() {
    // three things, two modes, and back
    std::map<wstring, wstring> pc = {{L"a", L"1"}, {L"b", L"x"}, {L"c", L""}};
    Bits was;
    auto now = [&](const wstring& k) { return pc[k]; };
    auto go = [&](const Bits& want) { for (auto& [k, v] : plan(want, was, now)) pc[k] = v; };
    auto first = pc;
    go({{L"a", L"2"}, {L"c", L"gif:C:\\k=v.gif"}});
    bool ok = pc[L"a"] == L"2" && pc[L"b"] == L"x" && was.size() == 2 && was[L"a"] == L"1";
    was = bits_read(bits_text(was)); // Barq was started anew
    go({{L"a", L"3"}, {L"b", L"y"}}); // from one mode right to the next
    ok &= pc[L"a"] == L"3" && pc[L"b"] == L"y" && pc[L"c"].empty() && was[L"a"] == L"1" && !was.count(L"c");
    go({{L"a", L"3"}, {L"b", L"y"}}), go({{L"a", L"3"}, {L"b", L"y"}}); // twice the same
    go({});
    ok &= pc == first && was.empty();
    ok &= bits_read(L"vol:{0.0}.{x}=0.50|live.at.A=gif:C:\\k=v.gif|rubbish") == Bits{{L"vol:{0.0}.{x}", L"0.50"}, {L"live.at.A", L"gif:C:\\k=v.gif"}};
    // what a mode asks for
    auto keep = cfg.v;
    cfg.v = {{"mode.own1.wall", L"zombies"}, {"mode.own1.out", L"H"}, {"mode.own1.vol", L"40"}, {"mode.own1.hush", L"1"}, {"mode.play.wall", L"-"}, {"mode.play.vol", L"70"}};
    bool gone = false;
    ok &= wants(L"own1", {}, {L"live.at.A", L"live.at.B"}, {L"S", L"H"}, L"S", &gone) == Bits{{L"live.at.A", L"zombies"}, {L"live.at.B", L"zombies"}, {L"live.on", L"1"}, {L"mode.hush", L"1"}, {L"out", L"H"}, {L"vol:H", L"0.40"}} && !gone;
    ok &= wants(L"own1", {}, {}, {L"S"}, L"S", &gone).count(L"vol:S") && gone;                 // the headphones are not there: the volume goes to what is
    ok &= wants(L"play", {{L"out", L"S"}}, {L"live.at.A"}, {L"S", L"H"}, L"H") == Bits{{L"live.at.A", L""}, {L"vol:S", L"0.70"}}; // the output goes back to S first
    ok &= wants(L"", {}, {L"live.at.A"}, {L"S"}, L"S").empty() && wants(L"study", {}, {}, {}, L"") == Bits{{L"mode.hush", L"1"}};
    cfg.v = keep;
    // the list of programs
    std::map<wstring, vector<Seen>> m;
    m[L"work"] = {{{L"محرر", L"C:\\x\\e.exe", L"", L"c:\\x\\e.exe", L""}, {{L"", L"\\\\.\\DISPLAY2", L"", 1, {-900, 5, 0, 600}}}}, {{L"Store", L"Some.App_x!App", L"", L"some.app_x!app", L""}, {}}};
    m[L"own1"] = {{{L"Game", L"D:\\steamapps\\common\\g\\g.exe", L"-w", L"d:\\steamapps\\common\\g\\g.exe", L""}, {}}};
    auto b = apps_read(apps_text(m));
    ok &= b.size() == 2 && b[L"work"].size() == 2 && b[L"work"][0].app.name == L"محرر" && b[L"work"][0].at.size() == 1 && b[L"work"][0].at[0].r.left == -900 && b[L"work"][0].at[0].key == L"c:\\x\\e.exe" && b[L"own1"].size() == 1 && b[L"own1"][0].app.args == L"-w";
    return ok && apps_read("").empty() && apps_read("rubbish\nM\t\n").empty();
}
