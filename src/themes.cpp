// Ready looks, looks of your own, and looks from other people. A theme is a small text file. It may come from
// anybody, so only the keys in this table are read from it, each with its own check. There is no way in it to
// name a file, a program or anything else, and what it wants is shown before it happens.
#include "core.h"
#include <commdlg.h>

namespace {
enum { ONE_OF, YES_NO, NUMBER, COLOUR };
struct Key { const char* k; int kind; const wchar_t* of; float lo, hi; const wchar_t *def, *en, *arb; };
using Vals = std::map<string, wstring>;
struct Look { wstring name; Vals v; wstring file; };
}
static const Key keys[] = {
    {"look.style", ONE_OF, L"glass|black|light|neon", 0, 0, L"glass", L"Style", L"الستايل"},
    {"look.accent", COLOUR, L"", 0, 0, L"auto", L"Accent", L"لون التمييز"},
    {"look.glass", NUMBER, L"", 0, 1, L"0.5", L"See-through", L"الشفافية"},
    {"look.blur", NUMBER, L"", .1f, 1, L"0.5", L"Blur", L"البلور"},
    {"look.radius", NUMBER, L"", 0, 1, L"1", L"Round corners", L"تدوير الزوايا"},
    {"look.shadow", YES_NO, L"", 0, 0, L"1", L"Shadows", L"الظلال"},
    {"look.time", YES_NO, L"", 0, 0, L"0", L"Colours of the hour", L"ألوان حسب الوقت"},
    {"bar.shape", ONE_OF, L"islands|pills|full", 0, 0, L"islands", L"Bar", L"البار"},
    {"bar.h", NUMBER, L"", 26, 48, L"34", L"Bar height", L"ارتفاع البار"},
    {"bar.join", YES_NO, L"", 0, 0, L"1", L"Join maximised windows", L"التحام البار"},
    {"dock.size", NUMBER, L"", 28, 72, L"44", L"Dock size", L"حجم الدوك"},
    {"dock.mag", NUMBER, L"", 0, 1, L"0.45", L"Dock magnification", L"تكبير الدوك"},
    {"island.look", ONE_OF, L"black|glass", 0, 0, L"black", L"Island", L"الجزيرة"},
    {"island.bounce", YES_NO, L"", 0, 0, L"1", L"Springy island", L"جزيرة مرنة"},
    {"cards.glass", NUMBER, L"", 0, 1, L"1", L"Glass of the cards", L"زجاج الكروت"},
};
static constexpr size_t MOST = 4096; // bytes: a real one has about 300

static bool check(const Key& k, const wstring& s, wstring& out) { // out: written the way Barq writes it
    if (s.empty() || s.size() > 16) return false;
    if (k.kind == YES_NO) { if (s != L"0" && s != L"1") return false; out = s; return true; }
    if (k.kind == ONE_OF) { for (auto& o : split(k.of, L'|')) if (s == o) { out = s; return true; } return false; }
    if (k.kind == COLOUR) {
        if (s == L"auto") { out = s; return true; }
        if (s.size() != 6) return false;
        for (wchar_t c : s) if (!(c >= L'0' && c <= L'9') && !(c >= L'a' && c <= L'f') && !(c >= L'A' && c <= L'F')) return false;
        out = s;
        for (auto& c : out) if (c >= L'A' && c <= L'F') c += 32;
        return true;
    }
    int points = 0, digits = 0;
    for (wchar_t c : s) if (c == L'.') ++points; else if (c >= L'0' && c <= L'9') ++digits; else return false; // no signs, no 1e9, no nan
    if (points > 1 || !digits) return false;
    float v = (float)_wtof(s.c_str());
    if (!(v >= k.lo && v <= k.hi)) return false;
    out = fmt(L"%.4g", v);
    return true;
}
static wstring clean_name(const wstring& s) { // what a stranger calls it is shown, so nothing in it may turn the line around or end it
    wstring o;
    for (wchar_t c : s) {
        if (c < 32 || (c >= 0x7f && c < 0xa0) || c == 0x61c || (c >= 0x200b && c <= 0x200f) || (c >= 0x2028 && c <= 0x202e) || (c >= 0x2060 && c <= 0x206f) || c == 0xfeff || c >= 0xfff0 || (c >= 0xe000 && c < 0xf900)) continue;
        o += c;
        if (o.size() == 40) break;
    }
    if (!o.empty() && o.back() >= 0xd800 && o.back() < 0xdc00) o.pop_back();
    return trim(o);
}
static bool parse(string s, Look& o, int& left_out) {
    o = {}, left_out = 0;
    if (s.size() > MOST) return false;
    if (s.rfind("\xEF\xBB\xBF", 0) == 0) s.erase(0, 3);
    bool first = true;
    for (size_t a = 0; a < s.size();) {
        size_t b = std::min(s.find('\n', a), s.size());
        string l = s.substr(a, b - a);
        a = b + 1;
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        if (first) { if (l != "barq-theme 1") return false; first = false; continue; }
        if (l.empty()) continue;
        size_t e = l.find('=');
        if (e == string::npos) { ++left_out; continue; }
        string k = l.substr(0, e);
        wstring v = wide(l.substr(e + 1)), good;
        if (k == "name") { if (o.name.empty()) o.name = clean_name(v); continue; }
        auto i = std::find_if(std::begin(keys), std::end(keys), [&](auto& x) { return k == x.k; });
        if (i == std::end(keys) || o.v.count(k) || !check(*i, v, good)) { ++left_out; continue; }
        o.v[k] = good;
    }
    return !o.v.empty();
}
static string text_of(const Look& t) {
    string o = "barq-theme 1\r\n";
    if (wstring n = clean_name(t.name); !n.empty()) o += "name=" + utf8(n) + "\r\n";
    for (auto& k : keys) if (auto i = t.v.find(k.k); i != t.v.end()) o += i->first + "=" + utf8(i->second) + "\r\n";
    return o;
}
static wstring now_of(const Key& k) { wstring g; return check(k, cfg.s(k.k, k.def), g) ? g : wstring(k.def); }
static Vals now_all() { Vals v; for (auto& k : keys) v[k.k] = now_of(k); return v; }
static bool on_now(const Look& t) {
    for (auto& k : keys) if (auto i = t.v.find(k.k); i != t.v.end() && i->second != now_of(k)) return false;
    return true;
}
static Look ready_one(const wchar_t* name, std::initializer_list<std::pair<const char*, const wchar_t*>> v) {
    Look t{name};
    for (auto& k : keys) t.v[k.k] = k.def;
    for (auto& [k, x] : v) t.v[k] = x;
    return t;
}
static vector<Look> ready() {
    return {
        ready_one(T(L"Barq", L"برق"), {}),
        ready_one(T(L"Petra", L"البترا"), {{"look.accent", L"ff8a5c"}, {"look.glass", L"0.6"}, {"bar.shape", L"pills"}, {"island.look", L"glass"}, {"look.radius", L"0.8"}}),
        ready_one(T(L"Dead Sea", L"البحر الميت"), {{"look.accent", L"3fd0c0"}, {"look.glass", L"0.85"}, {"look.blur", L"0.8"}, {"dock.size", L"48"}, {"island.look", L"glass"}}),
        ready_one(T(L"Olive grove", L"الزيتون"), {{"look.accent", L"9ccc65"}, {"look.glass", L"0.35"}, {"look.radius", L"0.5"}, {"bar.shape", L"full"}, {"bar.h", L"32"}, {"dock.mag", L"0.2"}}),
        ready_one(T(L"Midnight", L"نص الليل"), {{"look.style", L"black"}, {"look.accent", L"8c9eff"}, {"look.radius", L"0.7"}, {"look.shadow", L"0"}, {"dock.mag", L"0.3"}}),
        ready_one(T(L"Neon city", L"مدينة النيون"), {{"look.style", L"neon"}, {"look.accent", L"f26bd0"}, {"look.glass", L"0.4"}, {"bar.shape", L"pills"}, {"dock.mag", L"0.6"}}),
        ready_one(T(L"Paper", L"ورق"), {{"look.style", L"light"}, {"look.accent", L"2f7de1"}, {"look.glass", L"0.3"}, {"look.radius", L"0.6"}, {"bar.shape", L"full"}, {"dock.mag", L"0.25"}, {"island.look", L"glass"}}),
        ready_one(T(L"Sharp and small", L"حاد وصغير"), {{"look.style", L"black"}, {"look.accent", L"ffc53d"}, {"look.radius", L"0"}, {"look.shadow", L"0"}, {"bar.shape", L"full"}, {"bar.h", L"28"}, {"dock.size", L"34"}, {"dock.mag", L"0"}, {"island.bounce", L"0"}}),
    };
}

// ---------------------------------------------------------------- changing the look, and the way back
static void put(const string& k, const wstring* v) { // nothing: the default again
    if (v) { cfg.set(k.c_str(), *v); return; }
    if (!cfg.v.erase(k)) return;
    cfg.dirty = true, config_changed(k);
}
static wstring was_text() { // only what stands in the settings: a key that is not there goes away again
    wstring o;
    for (auto& k : keys) o += (o.empty() ? L"" : L";") + wide(k.k) + (cfg.v.count(k.k) ? L"=" + cfg.v[k.k] : L"");
    return o;
}
static vector<Look> mine;
static bool loaded = false;
static wstring dir() { return data_dir() + L"\\themes"; }
static bool read_small(const wstring& f, string& s) {
    HANDLE h = CreateFileW(f.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    s.assign(MOST + 1, 0);
    DWORD n = 0;
    bool ok = GetFileType(h) == FILE_TYPE_DISK && ReadFile(h, s.data(), (DWORD)s.size(), &n, nullptr); // one byte too many says that it is too long
    CloseHandle(h), s.resize(n);
    return ok && n <= MOST;
}
static void load() {
    if (loaded || demo) return;
    loaded = true, mine.clear();
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW((dir() + L"\\*.barqtheme").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        string s;
        Look t;
        int n;
        if (mine.size() < 24 && read_small(dir() + L"\\" + f.cFileName, s) && parse(s, t, n)) t.file = f.cFileName, mine.push_back(t);
    } while (FindNextFileW(h, &f));
    FindClose(h);
}
static wstring now_text() { wstring o; for (auto& [k, v] : now_all()) o += v + L";"; return o; }
static void apply(const Look& t) {
    // Trying one after the other still leads back to the look of your own, until something is changed by hand.
    if (cfg.s("theme.was").empty() || cfg.s("theme.is") != now_text()) cfg.keep("theme.was", was_text());
    for (auto& k : keys) if (auto i = t.v.find(k.k); i != t.v.end()) put(k.k, &i->second);
    cfg.keep("theme.is", now_text());
    if (!deeds_today((L"theme:" + t.name).c_str())) deed(L"theme:" + t.name);
}
static void back() {
    wstring was = cfg.s("theme.was");
    for (auto& e : split(was, L';')) {
        size_t q = e.find(L'=');
        string k = utf8(e.substr(0, q));
        auto i = std::find_if(std::begin(keys), std::end(keys), [&](auto& x) { return k == x.k; });
        if (i == std::end(keys)) continue;
        wstring v = q == wstring::npos ? L"" : e.substr(q + 1), good;
        if (q == wstring::npos) put(k, nullptr);
        else if (check(*i, v, good)) put(k, &v);
    }
    cfg.v.erase("theme.was"), cfg.v.erase("theme.is"), cfg.dirty = true, config_soon();
}
static bool save_mine(Look t) {
    load();
    if (mine.size() >= 24) return false;
    if (t.name = clean_name(t.name); t.name.empty()) t.name = fmt(T(L"My look %d", L"شكلي %d"), (int)mine.size() + 1);
    SHCreateDirectoryExW(nullptr, dir().c_str(), nullptr);
    int n = 1;
    while (PathFileExistsW((dir() + fmt(L"\\%d.barqtheme", n)).c_str())) ++n;
    t.file = fmt(L"%d.barqtheme", n);
    if (!write_file(dir() + L"\\" + t.file, text_of(t))) return false;
    mine.push_back(t);
    return true;
}

// ---------------------------------------------------------------- a small picture of it
static void picture(Surface& u, Rc r, Vals v, float rad) {
    for (auto& k : keys) if (!v.count(k.k)) v[k.k] = now_of(k); // what the file does not say stays
    auto f = [&](const char* k) { return (float)_wtof(v[k].c_str()); };
    wstring st = v["look.style"], ac = v["look.accent"], shape = v["bar.shape"];
    bool light = st == L"light", neon = st == L"neon", black = st == L"black";
    Col a = ac == L"auto" ? wall_accent : rgb(wcstoul(ac.c_str(), nullptr, 16)), tint = light ? rgb(0xffffff, .92f - .45f * f("look.glass")) : black ? rgb(0x08080b, .97f) : mix(rgb(0x0a0a10), a, .1f);
    if (!light && !black) tint.a = .92f - .56f * f("look.glass");
    Col ink = light ? rgb(0x15151c, .8f) : rgb(0xffffff, .85f), soft = light ? rgb(0x15151c, .25f) : rgb(0xffffff, .28f), edge = neon ? fade(a, .9f) : light ? rgb(0, .10f) : rgb(0xffffff, .14f);
    float k = r.w / 170, q = f("look.radius");
    u.fill(r, rad, rgb(0x5a4a86));
    if (Wall* w = wall_of(u.mon); w && w->bmp) u.img(w->bmp.Get(), r, rad);
    u.clip(r);
    auto glass_ = [&](Rc c, float cr, Col t) { u.fill(c, cr * q, t), u.stroke(c, cr * q, edge, neon ? 1.2f : .8f); };
    float bh = f("bar.h") / 34 * 9 * k, by = r.y + 5 * k;
    if (shape == L"full") u.fill({r.x, r.y, r.w, bh + 5 * k}, rad > 2 ? rad * .4f : 0, tint), by = r.y + 2.5f * k;
    for (int z = 0; z < 2; ++z) {
        const float ws[] = {13, 20, 11};
        float all = shape == L"pills" ? 50.f : 44.f, x = z ? r.r() - 5 * k - all * k : r.x + 5 * k;
        if (shape == L"islands") glass_({x, by, all * k, bh}, bh / 2, tint);
        for (int i = 0; i < 3; ++i) {
            float w = ws[z ? 2 - i : i] * k;
            if (shape == L"pills") glass_({x, by, w, bh}, bh / 2, tint);
            u.fill({x + 3 * k, by + bh / 2 - 1.2f * k, w - 6 * k, 2.4f * k}, 1.2f * k, i == (z ? 2 : 0) ? a : fade(ink, .7f));
            x += w + (shape == L"pills" ? 3 * k : 0);
        }
    }
    bool dark = v["island.look"] == L"black" && !light;
    glass_({r.cx() - 19 * k, by, 38 * k, bh}, bh / 2, dark ? rgb(0x050508, .95f) : tint);
    u.fill({r.cx() - 10 * k, by + bh / 2 - 1.2f * k, 20 * k, 2.4f * k}, 1.2f * k, dark ? rgb(0xffffff, .9f) : ink);
    // a panel
    Rc p{r.r() - 62 * k, by + bh + 6 * k, 56 * k, 42 * k};
    glass_(p, 8 * k, tint);
    u.fill({p.x + 6 * k, p.y + 6 * k, 26 * k, 3 * k}, 1.5f * k, ink), u.fill({p.x + 6 * k, p.y + 13 * k, 38 * k, 2.4f * k}, 1.2f * k, soft);
    u.fill({p.x + 6 * k, p.y + 20 * k, 44 * k, 5 * k}, 2.5f * k * q, soft), u.fill({p.x + 6 * k, p.y + 20 * k, 27 * k, 5 * k}, 2.5f * k * q, a);
    u.fill({p.x + 6 * k, p.y + 30 * k, 20 * k, 7 * k}, 3 * k * q, a), u.fill({p.x + 30 * k, p.y + 30 * k, 20 * k, 7 * k}, 3 * k * q, soft);
    // the dock
    float d = f("dock.size") / 44 * 9 * k, mag = f("dock.mag"), w = 6 * (d + 2 * k) + 4 * k;
    Rc b{r.cx() - w / 2, r.b() - d - 8 * k, w, d + 5 * k};
    glass_(b, 5 * k, tint);
    const unsigned icons[] = {0, 0xf6b73c, 0x3e92f2, 0x59c36a, 0xe2574c, 0xa48bf5};
    for (int i = 0; i < 6; ++i) {
        float z = d * (1 + (i == 2 ? mag * .8f : i == 1 || i == 3 ? mag * .35f : 0));
        u.fill({b.x + 3 * k + i * (d + 2 * k) + (d - z) / 2, b.b() - 2.5f * k - z, z, z}, z * .28f * std::max(q, .25f), i ? rgb(icons[i]) : a);
    }
    u.unclip();
}

// ---------------------------------------------------------------- on the page
static bool asks = false, bad = false; // a file was opened: what it is stands there
static Look asked;
static int asked_out = 0;
static Edit name_;
static int sure = 0;
void themes_drop() { asks = bad = loaded = false, asked = {}, mine.clear(), sure = 0, name_ = {}; }
static void open_file(const wstring& f) {
    string s;
    bad = !read_small(f, s) || !parse(s, asked, asked_out), asks = !bad;
}
static wstring say(const Key& k, const wstring& v) {
    if (k.kind == YES_NO) return v == L"1" ? T(L"on", L"شغّال") : T(L"off", L"مطفي");
    if (k.kind == COLOUR) return v == L"auto" ? wstring(T(L"from the wallpaper", L"من الخلفية")) : L"\u200E#" + v;
    if (k.kind == NUMBER) return k.hi > 1 ? v : fmt(L"%.0f%%", _wtof(v.c_str()) * 100);
    struct { const wchar_t *v, *en, *arb; } w[] = {{L"glass", L"glass", L"زجاج"}, {L"black", L"black", L"أسود"}, {L"light", L"light", L"فاتح"}, {L"neon", L"neon", L"نيون"}, {L"islands", L"islands", L"جزر"}, {L"pills", L"pills", L"كبسولات"}, {L"full", L"full width", L"عرض كامل"}};
    for (auto& x : w) if (v == x.v) return T(x.en, x.arb);
    return v;
}
static wstring file_name(wstring n) {
    for (auto& c : n) if (c < 32 || wcschr(L"\\/:*?\"<>|", c)) c = L' ';
    n = trim(n);
    while (!n.empty() && n.back() == L'.') n.pop_back();
    return n.empty() ? L"Barq" : n;
}
static void share(HWND h, Look t) {
    wchar_t f[MAX_PATH * 2]{};
    wcsncpy_s(f, file_name(t.name).c_str(), _TRUNCATE);
    OPENFILENAMEW o{sizeof o, h};
    o.lpstrFilter = L"Barq (*.barqtheme)\0*.barqtheme\0", o.lpstrFile = f, o.nMaxFile = _countof(f), o.lpstrDefExt = L"barqtheme", o.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
    if (GetSaveFileNameW(&o) && write_file(f, text_of(t))) run(L"explorer.exe", L"/select,\"" + wstring(f) + L"\"");
}
void themes_rows(Surface& u, Rows& s) {
    load();
    s.y -= 12, s.head(T(L"Ready looks", L"أشكال جاهزة"));
    if (asks) { // somebody's file: first what it is
        size_t n = asked.v.size(), lines = (n + 1) / 2;
        float ph = 128, hh = 76 + std::max(ph, lines * 21.f) + 62;
        Rc r{s.x, s.y, s.w, hh};
        u.fill(r, 16 * th.radius, th.fill), u.stroke(r, 16 * th.radius, fade(th.accent, .7f), 1.4f);
        u.text(asked.name.empty() ? wstring(T(L"A look without a name", L"شكل بدون اسم")) : asked.name, {r.x + 18, r.y + 12, r.w - 36, 26}, 17, th.text, LEFT, 700);
        u.text(T(L"This is all the file can change. Nothing has happened yet.", L"هاد كل اللي بيقدر الملف يغيّره. ولسا ما تغيّر إشي."), {r.x + 18, r.y + 38, r.w - 36, 20}, 12.5f, th.dim);
        picture(u, {r.x + 18, r.y + 72, 218, ph}, asked.v, 12 * th.radius);
        float cw = (r.w - 272) / 2;
        size_t i = 0;
        for (auto& k : keys) if (auto a = asked.v.find(k.k); a != asked.v.end()) {
            Rc c{r.x + 254 + (i % 2) * cw, r.y + 70 + (i / 2) * 21.f, cw - 10, 20};
            wstring t = say(k, a->second);
            float tw_ = u.tw(t, 12.5f, 600) + 4;
            u.text(T(k.en, k.arb), {c.x, c.y, c.w - tw_, c.h}, 12.5f, th.dim), u.text(t, {c.r() - tw_, c.y, tw_, c.h}, 12.5f, a->second == now_of(k) ? th.text : th.accent, RIGHT, 600), ++i;
        }
        float by = r.b() - 52;
        u.button(id("thuse"), {r.x + 18, by, 150, 38}, 0xE73E, T(L"Use it", L"استعمله"), [] { apply(asked), asks = false; }, true);
        u.button(id("thkeep"), {r.x + 176, by, 170, 38}, 0xE74E, T(L"Keep it in my looks", L"احفظه عندي"), [] { save_mine(asked), asks = false; });
        u.button(id("thno"), {r.x + 354, by, 100, 38}, 0, T(L"No", L"لأ"), [] { asks = false; });
        if (asked_out) u.text(fmt(T(L"%d lines left out", L"تجاهلنا %d سطر"), asked_out), {r.x + 464, by, r.w - 480, 38}, 12, rgb(0xf5a524));
        s.y += hh + 12;
    }
    auto v = ready();
    size_t own = v.size();
    v.insert(v.end(), mine.begin(), mine.end());
    const int cols = 4;
    float cw = (s.w - (cols - 1) * 12) / cols, ch = cw * .6f;
    for (size_t i = 0; i < v.size(); ++i) {
        Rc r{s.x + (i % cols) * (cw + 12), s.y + (i / cols) * (ch + 34), cw, ch};
        uint64_t k = i < own ? id("theme", i) : idw("thememy", v[i].file);
        bool on = on_now(v[i]);
        float g = u.hov(k);
        picture(u, r, v[i].v, 13 * th.radius);
        u.stroke(r.in(on ? -3.f : 0), (on ? 16 : 13) * th.radius, on ? th.accent : fade(th.text, .10f + .3f * g), on ? 3.f : 1.f);
        u.text(v[i].name, {r.x + 4, r.b() + 5, cw - 8, 22}, 12.5f, on ? th.text : mix(th.dim, th.text, g), LEFT, on ? 700 : 500);
        u.hit(k, r, [t = v[i], my = i >= own, w = u.h](const Ev& e) {
            if (e.kind == CLICK) { if (!on_now(t)) apply(t); return; }
            vector<std::pair<int, wstring>> m{{1, T(L"Use it", L"استعمله")}, {2, T(L"Share as a file...", L"شاركه كملف...")}};
            if (my) m.push_back({3, T(L"Delete", L"احذفه")});
            int c = popup(w, e.screen, m);
            if (c == 1 && !on_now(t)) apply(t);
            if (c == 2) share(w, t);
            if (c == 3) DeleteFileW((dir() + L"\\" + t.file).c_str()), loaded = false;
        }, CLICK | RCLICK);
    }
    s.y += ((v.size() + cols - 1) / cols) * (ch + 34) + 4;
    HWND h = u.h;
    float bx = s.x;
    auto next = [&](const char* k, wchar_t ic, const wchar_t* t, std::function<void()> f, bool main = false) { float bw = u.tw(t, 13, 600) + 50; u.button(id(k), {bx, s.y, bw, 38}, ic, t, std::move(f), main), bx += bw + 8; };
    if (!cfg.s("theme.was").empty()) next("thback", 0xE7A7, T(L"Back to how it was", L"رجّع شكلي القديم"), back, true);
    next("thopen", 0xE8E5, T(L"Open a theme file", L"افتح ملف شكل"), [h] {
        wchar_t f[MAX_PATH * 2]{};
        OPENFILENAMEW o{sizeof o, h};
        o.lpstrFilter = L"Barq (*.barqtheme)\0*.barqtheme\0", o.lpstrFile = f, o.nMaxFile = _countof(f), o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&o)) open_file(f);
    });
    next("thshare", 0xE72D, T(L"Share how it looks now", L"شارك الشكل الحالي"), [h] {
        Look t{L"Barq", now_all()};
        auto k = ready();
        k.insert(k.end(), mine.begin(), mine.end());
        for (auto& x : k) if (on_now(x)) t.name = x.name;
        share(h, t);
    });
    s.y += 46;
    if (bad) u.text(T(L"This is not a theme of Barq, or it is damaged. Nothing was changed.", L"هاد مش ملف شكل تبع برق، أو خربان. وما تغيّر إشي."), {s.x + 4, s.y, s.w, 22}, 12.5f, rgb(0xff6b6b)), s.y += 28;
    name_.enter = [] { if (save_mine({name_.t, now_all()})) name_.put(L""); };
    u.field(id("thname"), {s.x, s.y, s.w - 200, 42}, name_, T(L"Name for the look you have now", L"اسم للشكل الموجود هسا"), 0xE70F);
    u.button(id("thsave"), {s.x + s.w - 192, s.y, 192, 42}, 0xE74E, T(L"Save it as mine", L"احفظه كشكلي"), [] { name_.enter(); }), s.y += 50;
    u.text(T(L"A theme file holds colours, corners and sizes, nothing about you or this PC.", L"ملف الشكل فيه ألوان وزوايا وأحجام بس، وما فيه إشي عنك أو عن جهازك."), {s.x + 4, s.y, s.w, 22}, 12.5f, th.dim), s.y += 28;
    s.head(T(L"By hand", L"على مزاجك"));
}
#ifdef BARQ_PROF
void test_themes(int n) {
    if (n == 99) back();
    else if (n == 100) open_file(data_dir() + L"\\in.barqtheme");
    else if (n < 8) apply(ready()[n]);
    settings_touch();
}
#endif

bool selftest_themes() {
    Look t;
    int n = 0;
    bool ok = parse("barq-theme 1\r\nname=Evening\r\nlook.style=neon\r\nlook.accent=F26BD0\nlook.glass=0.40\nbar.h=30\n", t, n) && !n && t.name == L"Evening" && t.v.size() == 4 && t.v["look.accent"] == L"f26bd0" && t.v["look.glass"] == L"0.4";
    // what a stranger could try: other settings, programs, paths, values that are none
    for (const char* l : {"dock.pins=x>C:\\evil.exe", "live.at.X=gif:\\\\server\\share\\a.gif", "shot.dir=C:\\", "news.on=1", "bar.replace=0", "keys.win=0", "start.web=https://evil/?q=", "update.on=0", "lock.on=0", "look.styles=glass", "LOOK.STYLE=glass", " look.style=glass", "look.style=glass;x", "look.style=", "look.style",
             "look.accent=-1", "look.accent=0x7c8c", "look.accent=7c8cff00", "look.accent=%s%s%n", "look.glass=nan", "look.glass=1e9", "look.glass=-1", "look.glass=1.01", "look.glass=..", "look.glass=0.5\t", "bar.h=9999999999999999999999", "bar.h=25.9", "dock.size=0", "look.shadow=2", "look.shadow=true", "look.blur=0", "=", "==", "\xff\xfe=\xff", "look.radius=\xD9\xA1"}) {
        Look x;
        int m = 0;
        ok &= parse(string("barq-theme 1\nlook.time=0\n") + l + "\n", x, m) && m == 1 && x.v.size() == 1;
        ok &= !parse(string("barq-theme 1\n") + l, x, m);
    }
    ok &= !parse("", t, n) && !parse("look.style=neon", t, n) && !parse("barq-theme 2\nlook.style=neon", t, n) && !parse("barq-theme 1", t, n) && !parse("MZ\x90", t, n);
    ok &= !parse("barq-theme 1\nlook.style=neon\n" + string(5000, '#'), t, n);                               // too long
    ok &= parse("barq-theme 1\nlook.style=neon\nlook.style=light\n", t, n) && n == 1 && t.v["look.style"] == L"neon"; // twice
    ok &= parse(string("barq-theme 1\nlook.style=neon\0\nlook.time=1", 41), t, n) && n == 1;                       // a zero inside
    ok &= parse("barq-theme 1\nlook.time=1\nname=" + utf8(L"a\u202Eexe.\u0007\u2066b" + wstring(90, L'x')), t, n) && t.name.size() <= 40 && t.name.rfind(L"aexe.bx", 0) == 0;
    // there and back
    for (auto& x : ready()) { Look y; ok &= parse(text_of(x), y, n) && !n && y.v == x.v && y.name == x.name && x.v.size() == std::size(keys) && text_of(x).size() < 1000; }
    auto keep = cfg.v;
    cfg.v = {{"look.style", L"light"}, {"look.glass", L"0.7"}, {"look.autowin", L"0"}, {"bar.left", L"start"}};
    auto first = cfg.v;
    auto r = ready();
    apply(r[5]), ok &= on_now(r[5]) && cfg.s("bar.left") == L"start" && cfg.v.count("theme.was");
    Look odd{L"x", {{"bar.h", L"31"}}};
    apply(odd), apply(r[2]), ok &= on_now(r[2]) && !on_now(r[5]);
    back(), ok &= cfg.v == first;                                                                             // and nothing of it is left
    cfg.v = keep;
    return ok && file_name(L"a/b:c...") == L"a b c" && file_name(L"") == L"Barq";
}
