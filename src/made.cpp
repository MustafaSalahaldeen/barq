// A wallpaper of layers. What stands still is painted once, each run of such layers onto a picture of its own; what moves is
// drawn once in each of its poses and then only copied, dot onto dot. So a layer can lie before or behind any other one and
// still only the few places where something moved are put together again.
// The file of such a wallpaper is small text: it is read strictly, names no other file, and every number has its limits.
#include "made.h"
#include "cut.h"
#include <set>

static const float PI = 3.14159265f;
const LayerKind layer_kinds[L_KINDS] = {
    {L"sky", L"Sky", L"السما", 0xE753, U_COL | U_COL2, 50, 50, 5, 0, 0, 100, L"hour,own", L"By the hour,Own colours", L"حسب الساعة,ألوان من عندي"},
    {L"sun", L"Sun or moon", L"شمس أو قمر", 0xE706, U_X | U_Y | U_SIZE | U_COL | U_DEPTH, 72, 26, 5, 0, 0, 300, L"sun,moon,crescent,hour", L"Sun,Moon,Crescent,By the hour", L"شمس,بدر,هلال,حسب الساعة"},
    {L"stars", L"Stars", L"نجوم", 0xE734, U_Y | U_SIZE | U_COL | U_MANY | U_SPEED | U_DEPTH | U_SEED, 50, 60, 5, 4, 0, 300, L"", L"", L""},
    {L"clouds", L"Clouds", L"غيوم", 0xE753, U_Y | U_SIZE | U_COL | U_MANY | U_SPEED | U_DEPTH | U_SEED, 50, 24, 5, 3, 2, 250, L"", L"", L""},
    {L"mountains", L"Mountains", L"جبال", 0xE81D, U_Y | U_SIZE | U_COL | U_MANY | U_DEPTH | U_SEED, 50, 72, 4, 0, 2, 300, L"snow,bare", L"With snow,Bare", L"عليها ثلج,بدون ثلج"},
    {L"hills", L"Hills", L"تلال", 0xE80A, U_Y | U_SIZE | U_COL | U_MANY | U_DEPTH | U_SEED, 50, 82, 4, 0, 4, 300, L"", L"", L""},
    {L"city", L"City", L"مدينة", 0xE731, U_Y | U_SIZE | U_COL | U_MANY | U_SPEED | U_DEPTH | U_SEED, 50, 90, 5, 4, 4, 250, L"", L"", L""},
    {L"trees", L"Trees", L"شجر", 0xE8BE, U_Y | U_SIZE | U_COL | U_MANY | U_DEPTH | U_SEED, 50, 90, 4, 0, 6, 300, L"pine,round,palm", L"Pines,Round,Palms", L"صنوبر,عادي,نخل"},
    {L"sea", L"Sea", L"بحر", 0xEB42, U_Y | U_COL | U_MANY | U_SPEED | U_DEPTH | U_SEED, 50, 74, 5, 4, 3, 100, L"", L"", L""},
    {L"rain", L"Rain", L"مطر", 0xE945, U_SIZE | U_COL | U_MANY | U_SPEED | U_DEPTH, 50, 50, 5, 5, 8, 250, L"", L"", L""},
    {L"snow", L"Snow", L"ثلج", 0xEA38, U_SIZE | U_COL | U_MANY | U_SPEED | U_DEPTH, 50, 50, 5, 4, 8, 300, L"", L"", L""},
    {L"fireflies", L"Fireflies", L"حشرات مضيئة", 0xE793, U_Y | U_SIZE | U_COL | U_MANY | U_SPEED | U_DEPTH, 50, 78, 4, 4, 7, 300, L"", L"", L""},
    {L"shooting", L"Shooting stars", L"شهب", 0xE735, U_Y | U_SIZE | U_COL | U_MANY | U_SPEED, 50, 40, 4, 5, 0, 250, L"", L"", L""},
    {L"walkers", L"Who walks by", L"مين بيمشي", 0xE805, U_Y | U_SIZE | U_MANY | U_SPEED | U_DEPTH | U_SEED, 50, 96, 2, 4, 8, 200, L"mix,cat,dog,chick,man,robot,zombie,dino,penguin,ninja,ghost", L"All sorts,Cat,Dog,Chick,Little guy,Robot,Zombie,Dinosaur,Penguin,Ninja,Ghost", L"مشكّل,قطة,كلب,صوص,زلمة,روبوت,زومبي,ديناصور,بطريق,نينجا,شبح"},
    {L"words", L"Text", L"كلام", 0xE8D2, U_X | U_Y | U_SIZE | U_COL | U_DEPTH | U_TEXT, 50, 30, 5, 0, 5, 300, L"bold,light,book,hand", L"Bold,Light,Book,By hand", L"عريض,رفيع,كتاب,خط إيد"},
    {L"clock", L"Clock", L"ساعة", 0xE823, U_X | U_Y | U_SIZE | U_COL | U_DEPTH, 50, 24, 5, 0, 5, 300, L"time,date", L"Time,With the date", L"الوقت,مع التاريخ"},
};
static int looks_of(int kind) { return (int)split(layer_kinds[kind].looks, L',').size(); }
WallLayer layer_new(int kind) {
    WallLayer l;
    auto& k = layer_kinds[kind];
    l.kind = kind, l.x = k.x, l.y = k.y, l.amount = k.amount, l.speed = k.speed, l.depth = k.depth;
    if (kind == L_SKY) l.col = 0x3a7bd5, l.col2 = 0xffd9b0;
    return l;
}

// ================================================================ the file
bool made_ok(const Made& m) { // one sky, at the very back
    if (m.v.empty() || m.v.size() > MOST_LAYERS || m.v[0].kind != L_SKY || m.v[0].off || !file_plain(m.name, 40)) return false;
    for (size_t i = 0; i < m.v.size(); ++i) {
        auto& l = m.v[i];
        if (l.kind < 0 || l.kind >= L_KINDS || (i && l.kind == L_SKY) || !file_plain(l.t, 60)) return false;
        if (l.look < 0 || l.look >= std::max(1, looks_of(l.kind)) || l.seed < 1 || l.seed > 999) return false;
        if (!(l.x >= 0 && l.x <= 100 && l.y >= 0 && l.y <= 100 && l.size >= 25 && l.size <= std::max(100.f, layer_kinds[l.kind].big) && l.amount >= 1 && l.amount <= 10 && l.speed >= 0 && l.speed <= 10 && l.depth >= 0 && l.depth <= 10)) return false;
        for (unsigned c : {l.col, l.col2}) if (c != NO_COL && c > 0xffffff) return false;
    }
    return m.v[0].look == 0 || (m.v[0].col != NO_COL && m.v[0].col2 != NO_COL);
}
bool made_read(const string& bytes, Made& m, int& bad) {
    m = {}, bad = 1;
    if (bytes.empty() || bytes.size() > 16384 || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), (int)bytes.size(), nullptr, 0)) return false;
    int n = 0;
    std::set<wstring> seen;
    for (auto raw : split(wide(bytes), L'\n')) {
        if (n && !raw.empty() && raw.back() == L'\r') raw.pop_back();
        if (!n) { if (raw[0] == 0xFEFF) raw.erase(0, 1); if (!raw.empty() && raw.back() == L'\r') raw.pop_back(); }
        ++n, bad = n;
        size_t a = raw.find_first_not_of(L' ');
        wstring s = a == wstring::npos ? L"" : raw.substr(a);
        if (n == 1) { if (s != L"barq wallpaper 1") return false; continue; }
        if (s.empty()) continue;
        if (!file_plain(s, 100)) return false;
        size_t p = s.find(L' ');
        wstring w = s.substr(0, p), x = p == wstring::npos ? L"" : s.substr(p + 1);
        if (w == L"layer") {
            int k = 0;
            while (k < L_KINDS && x != layer_kinds[k].id) ++k;
            if (k == L_KINDS || m.v.size() >= MOST_LAYERS || (k == L_SKY) != m.v.empty()) return false;
            m.v.push_back(layer_new(k)), seen.clear();
            continue;
        }
        if (!seen.insert(w).second) return false; // each may be said once
        if (m.v.empty()) { if (w != L"name" || x.size() > 40) return false; m.name = x; continue; }
        WallLayer& l = m.v.back();
        auto& k = layer_kinds[l.kind];
        float f = 0;
        auto num = [&](int use, float lo, float hi, float& to) { return (k.uses & use) && file_number(x, lo, hi, f) && (to = f, true); };
        if (w == L"x" ? num(U_X, 0, 100, l.x) : w == L"y" ? num(U_Y, 0, 100, l.y) : w == L"size" ? num(U_SIZE, 25, k.big, l.size) : w == L"amount" ? num(U_MANY, 1, 10, l.amount)
            : w == L"speed" ? num(U_SPEED, 0, 10, l.speed) : w == L"depth" ? num(U_DEPTH, 0, 10, l.depth) : false) continue;
        if (w == L"color" && (k.uses & U_COL) && file_colour(x, l.col)) continue;
        if (w == L"color2" && (k.uses & U_COL2) && file_colour(x, l.col2)) continue;
        if (w == L"shape" && (k.uses & U_SEED) && file_number(x, 1, 999, f) && f == std::floor(f)) { l.seed = (int)f; continue; }
        if (w == L"says" && (k.uses & U_TEXT) && x.size() <= 60) { l.t = x; continue; }
        if (w == L"off" && x.empty() && l.kind != L_SKY) { l.off = true; continue; }
        if (w == L"look") {
            auto v = split(k.looks, L',');
            auto i = std::find(v.begin(), v.end(), x);
            if (i != v.end()) { l.look = (int)(i - v.begin()); continue; }
        }
        return false;
    }
    return made_ok(m);
}
string made_write(const Made& m) {
    wstring o = L"barq wallpaper 1\n";
    if (!m.name.empty()) o += L"name " + m.name + L"\n";
    auto n = [](float f) { f = std::round(f * 10) / 10; return fmt(f == std::floor(f) ? L"%.0f" : L"%.1f", f); };
    for (auto& l : m.v) {
        auto& k = layer_kinds[l.kind];
        o += wstring(L"\nlayer ") + k.id + L"\n";
        if (l.off) o += L" off\n";
        if (l.look) o += L" look " + split(k.looks, L',')[l.look] + L"\n";
        if (k.uses & U_TEXT && !l.t.empty()) o += L" says " + l.t + L"\n";
        if (k.uses & U_X) o += L" x " + n(l.x) + L"\n";
        if (k.uses & U_Y) o += L" y " + n(l.y) + L"\n";
        if (k.uses & U_SIZE) o += L" size " + n(l.size) + L"\n";
        if (k.uses & U_MANY) o += L" amount " + n(l.amount) + L"\n";
        if (k.uses & U_SPEED) o += L" speed " + n(l.speed) + L"\n";
        if (k.uses & U_DEPTH) o += L" depth " + n(l.depth) + L"\n";
        if (k.uses & U_SEED) o += fmt(L" shape %d\n", l.seed);
        if (l.col != NO_COL && k.uses & U_COL) o += fmt(L" color #%06x\n", l.col);
        if (l.col2 != NO_COL && k.uses & U_COL2) o += fmt(L" color2 #%06x\n", l.col2);
    }
    return utf8(o);
}
wstring made_path(int n) { return data_dir() + fmt(L"\\walls\\%d.barqwall", n); }
static int num_of(const wstring& k) { // "make:3"
    if (k.size() < 6 || k.size() > 7 || k.rfind(L"make:", 0) || !std::all_of(k.begin() + 5, k.end(), [](wchar_t c) { return c >= '0' && c <= '9'; })) return 0;
    return _wtoi(k.c_str() + 5);
}
bool made_load(int n, Made& m) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    int bad;
    return n > 0 && GetFileAttributesExW(made_path(n).c_str(), GetFileExInfoStandard, &a) && !a.nFileSizeHigh && a.nFileSizeLow <= 16384 && made_read(read_file(made_path(n)), m, bad);
}
long long made_stamp(const wstring& k) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    int n = num_of(k);
    return n && GetFileAttributesExW(made_path(n).c_str(), GetFileExInfoStandard, &a) ? (long long)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime : 0;
}
vector<std::pair<wstring, wstring>> made_list() {
    vector<std::pair<wstring, wstring>> o;
    if (demo) return o;
    bool is[100]{}; // one look at the folder instead of asking for a hundred files
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW((data_dir() + L"\\walls\\*.barqwall").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return o;
    do if (int n = _wtoi(f.cFileName); n > 0 && n < 100) is[n] = true; while (FindNextFileW(h, &f));
    FindClose(h);
    for (int i = 1; i <= 99 && o.size() < MOST_MADE; ++i) if (Made m; is[i] && made_load(i, m)) o.push_back({fmt(L"make:%d", i), m.name.empty() ? fmt(T(L"My wallpaper %d", L"خلفيتي %d"), i) : m.name});
    return o;
}

// ================================================================ how it looks
struct WallDice { // the same seed always gives the same mountains
    unsigned s;
    explicit WallDice(unsigned n) : s(n * 7919u + 17) { (*this)(), (*this)(); }
    float operator()(float a = 0, float b = 1) { s = s * 1664525u + 1013904223u; return a + (b - a) * ((s >> 8) & 0xffff) / 65535.f; }
};
struct Pet_ { int frame = 0, st = PET_IDLE; };
struct WallItem {                               // one thing that moves
    int layer = 0;
    float x = 0, y = 0, vx = 0, vy = 0, t = 0, r = 1, left = 0;
    int n = 0, st = 0, step = 0;
    bool on = false;
    Rc win;                                 // a window of the city
    int X = 0, Y = 0;                       // what is on the screen now
    uint64_t key = 0;
};
struct WallLook { uint64_t key = 0; Rc box; std::function<void(Pic&)> f; int X = 0, Y = 0; }; // key 0: nothing to be seen
static const wchar_t* pet_of(const WallLayer& l, int i) {
    if (l.look) return split(layer_kinds[L_WALK].looks, L',')[l.look] == pet_kinds[l.look - 1].id ? pet_kinds[l.look - 1].id : L"cat";
    return pet_kinds[(l.seed * 3 + i % 4 * 3) % pet_kinds.size()].id; // four sorts at most, each one costs memory
}
struct MadeScene : Scene {
    Made m;
    vector<WallItem> it;
    struct Flat { vector<int> v; float near_ = 0; Cut c; bool ready = false; };
    vector<Flat> flats;
    vector<int> under;                      // layers painted right onto the back
    std::unordered_map<uint64_t, Cut> cuts_;
    size_t cut_px = 0;
    HourLight L{};
    float night = 0, ext;                   // ext: so much is painted beyond the edges, for the depth
    int now = 0;
    bool by_hour = false, needs_now = false;

    MadeScene(const Made& m_, float w, float h) : Scene(w, h), m(m_), ext(std::ceil(40 * k) + 16) {
        by_hour = m.v[0].look == 0;
        for (auto& l : m.v) needs_now |= !l.off && ((l.kind == L_SUN && l.look == 3) || (l.kind == L_SKY && by_hour));
        now = minute(), light();
        const bool layers = cfg.b("live.depth", false);
        int want[MOST_LAYERS]{}, all = 0;
        for (size_t i = 0; i < m.v.size(); ++i) all += want[i] = m.v[i].off ? 0 : many(m.v[i]);
        const float less = all > (int)MOST_MOVING ? (float)MOST_MOVING / all : 1.f;
        bool first = true;
        for (int i = 1; i < (int)m.v.size(); ++i) {
            auto& l = m.v[i];
            if (l.off) continue;
            if (still(l)) {
                float q = layers ? l.depth * .12f : 0;
                if (first && !q) under.push_back(i);
                else {
                    if (flats.empty() || bits.empty() || bits.back().n >= 0 || flats.back().near_ != q) flats.push_back({{}, q}), bits.push_back({{}, {}, true, -(int)flats.size()}), first = false;
                    flats.back().v.push_back(i);
                }
            }
            int n = want[i] ? std::max(1, (int)(want[i] * less)) : 0;
            if (n) first = false, begin(i, n);
        }
        while (it.size() > MOST_MOVING) { // only by rounding up
            std::erase_if(bits, [&](const Bit& b) { return b.n == (int)it.size() - 1; });
            it.pop_back();
        }
        for (auto& b : bits) {
            if (b.n < 0) b.box = {-ext, 0, W + 2 * ext, H + ext};
            else { WallLook q = look(it[b.n]); it[b.n].X = q.X, it[b.n].Y = q.Y, it[b.n].key = q.key, b.box = {q.X + q.box.x, q.Y + q.box.y, q.box.w, q.box.h}; }
            b.was = b.box;
        }
    }
    static bool still(const WallLayer& l) { return l.kind == L_SUN || l.kind == L_STARS || (l.kind >= L_MOUNTAINS && l.kind <= L_SEA) || l.kind == L_WORDS; }
    static int many(const WallLayer& l) {
        bool goes = l.speed > .05f;
        switch (l.kind) {
        case L_STARS: return goes ? (int)(l.amount * 2.4f) : 0;
        case L_CLOUDS: return (int)std::ceil(l.amount);
        case L_CITY: return goes ? (int)(l.amount * 1.5f) : 0;
        case L_SEA: return goes ? (int)(l.amount * 2.2f) : 0;
        case L_RAIN: case L_SNOW: return (int)(l.amount * 6);
        case L_FLIES: return (int)(l.amount * 2.5f);
        case L_SHOOT: case L_CLOCK: return 1;
        case L_WALK: return std::min(6, (int)std::ceil(l.amount * .6f));
        }
        return 0;
    }
    int minute() const {
        SYSTEMTIME t = today();
#ifdef BARQ_PROF
        if (int n = (int)cfg.f("test.min", 0)) return n;
#endif
        return demo ? 1000 : t.wHour * 60 + t.wMinute;
    }
    void light() {
        L = hour_light(now);
        if (by_hour) { night = 1 - std::min(1.f, L.light * 2.4f); return; }
        L.top = rgb(m.v[0].col), L.low = rgb(m.v[0].col2);
        Col a = mix(L.top, L.low, .5f);
        float lum = .3f * a.r + .6f * a.g + .1f * a.b;
        L.light = std::clamp(lum * 1.7f, 0.f, 1.f), night = std::clamp(1.35f - lum * 3.4f, 0.f, 1.f);
        L.tint = mix(mix(rgb(0x1b2550), rgb(0xffffff), std::clamp(.08f + lum * 1.7f, 0.f, 1.f)), L.low, .18f);
    }
    Col lit(Col d, float far_ = 0) const { return mix(mix(Col{d.r * L.tint.r, d.g * L.tint.g, d.b * L.tint.b, 1}, fade(L.tint, 1), .12f * (1 - night * .6f)), L.low, far_); }
    Col tone(const WallLayer& l, unsigned def, float far_ = 0) const {
        if (l.col != NO_COL) return by_hour ? lit(rgb(l.col), far_ * .5f) : mix(rgb(l.col), L.low, far_ * .4f);
        return lit(rgb(def), far_);
    }
    static float haze(const WallLayer& l) { return .34f * (1 - l.depth / 10); }

    // ------------------------------------------------------------ what stands still
    void sun(Pic& p, const WallLayer& l) {
        float r = 46 * k * l.size / 100, x = W * l.x / 100, y = H * l.y / 100, a = 1;
        int what = l.look;
        if (what == 3) { // on its way over the sky: the height of the layer is that of noon
            bool day = L.sun > -.06f && L.sun < 1.06f;
            float len = (float)(1440 - L.m[4] + L.m[1]), q = day ? L.sun : std::clamp(fmodf((float)(now - L.m[4] + 1440), 1440) / std::max(60.f, len), 0.f, 1.f);
            what = day ? 0 : 1, x = W * (.1f + .8f * q), y = H * (.66f - (.66f - l.y / 100) * sinf(std::clamp(q, 0.f, 1.f) * PI));
        }
        if (what == 0) {
            Col c = l.col != NO_COL ? rgb(l.col) : by_hour ? mix(rgb(0xffb066), rgb(0xfff6d8), std::min(1.f, L.light * 1.1f)) : mix(rgb(0xfff2c8), L.low, .25f);
            p.glow(x, y, r * 8, fade(c, .42f * a)), p.glow(x, y, r * 3.2f, fade(c, .6f)), p.ell(x, y, r, r, c);
            return;
        }
        Col c = l.col != NO_COL ? rgb(l.col) : rgb(0xf4f1dc), spot = mix(c, rgb(0x8f8a78), .28f);
        p.glow(x, y, r * 6, fade(c, .10f + .20f * night));
        if (what == 1) { p.ell(x, y, r, r, c), p.ell(x - r * .3f, y - r * .22f, r * .22f, r * .19f, spot), p.ell(x + r * .36f, y + r * .28f, r * .27f, r * .24f, spot), p.ell(x + r * .16f, y - r * .5f, r * .13f, r * .11f, spot); return; }
        vector<P2> v; // the crescent: the outer arc, and back along the inner one
        for (int i = 0; i <= 18; ++i) { float q = -PI * .5f + PI * i / 18; v.push_back({x + cosf(q) * r, y + sinf(q) * r}); }
        for (int i = 1; i < 18; ++i) { float q = PI * .5f - PI * i / 18; v.push_back({x + cosf(q) * r * .52f, y + sinf(q) * r}); }
        p.push(x, y, 1, 1, -28), p.push(-x, -y), p.shape(v, c, false), p.pop(), p.pop();
    }
    void stars(Pic& p, const WallLayer& l) {
        WallDice d(l.seed);
        float a = by_hour ? night : std::max(.35f, night);
        for (int i = 0, n = (int)(l.amount * 34); i < n; ++i) {
            float x = d(-ext, W + ext), y = d(0, H * l.y / 100), r = (d() * d() * 1.7f + .6f) * k * l.size / 100, q = d(.25f, .95f) * (1 - .5f * y / std::max(1.f, H * l.y / 100));
            if (a > .02f) p.ell(x, y, r, r, fade(l.col != NO_COL ? rgb(l.col) : i % 7 ? rgb(0xffffff) : rgb(0xffe2b8), q * a));
        }
    }
    void mountains(Pic& p, const WallLayer& l) {
        WallDice d(l.seed);
        for (int row = 0; row < 2; ++row) {
            float base = H * l.y / 100 + (row ? .02f : -.03f) * H, f = haze(l) + (row ? 0 : .22f), step_ = (W + 2 * ext) / (1.6f + l.amount * .62f + row * .7f), up = H * (row ? .20f : .27f) * l.size / 100;
            Col c = tone(l, 0x6d7f9a, f), dark = mix(c, mix(L.top, rgb(0x10131f), .55f), .34f), snow = mix(lit(rgb(0xf6f9ff), f * .7f), c, .08f);
            struct Peak { float x, h, w; };
            vector<Peak> v;
            for (float x = -ext - d(0, .5f) * step_; x < W + ext + step_; x += step_ * d(.72f, 1.2f)) { float h = up * d(.55f, 1.05f); v.push_back({x, h, std::max(step_ * .74f, h * d(1.05f, 1.5f))}); }
            std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.h > b.h; });
            for (auto& q : v) {
                float t = base - q.h, m1 = d(-.10f, .12f) * q.w, m2 = d(-.12f, .06f) * q.w, a1 = d(.38f, .56f), a2 = d(.40f, .60f);
                P2 top{q.x, t}, in1{q.x + m1, t + q.h * .36f}, in2{q.x + m2, t + q.h * .68f}, foot{q.x + m1 * .6f, base};
                p.shape({{q.x - q.w, base}, {q.x - q.w * a1, t + q.h * (a1 + .06f)}, {q.x - q.w * .2f, t + q.h * .17f}, top, {q.x + q.w * .22f, t + q.h * .20f}, {q.x + q.w * a2, t + q.h * (a2 + .05f)}, {q.x + q.w, base}}, c, false);
                p.shape({top, {q.x + q.w * .22f, t + q.h * .20f}, {q.x + q.w * a2, t + q.h * (a2 + .05f)}, {q.x + q.w, base}, foot, in2, in1}, dark, false);
                if (l.look) continue;
                float z = .27f; // the snow follows the edges of the rock
                p.shape({{q.x - q.w * z * 1.02f, t + q.h * (z * .96f)}, {q.x - q.w * .2f, t + q.h * .17f}, top, {q.x + q.w * .22f, t + q.h * .20f}, {q.x + q.w * z * 1.08f, t + q.h * (z * 1.0f)}, {q.x + q.w * .17f, t + q.h * .26f}, {q.x + q.w * .10f, t + q.h * .37f}, {q.x + q.w * .02f, t + q.h * .27f}, {q.x - q.w * .08f, t + q.h * .39f}, {q.x - q.w * .15f, t + q.h * .27f}}, snow, false);
                p.shape({top, {q.x + q.w * .22f, t + q.h * .20f}, {q.x + q.w * z * 1.08f, t + q.h * z}, {q.x + q.w * .17f, t + q.h * .26f}, {q.x + q.w * .10f, t + q.h * .37f}, {q.x + m1 * .6f, t + q.h * .24f}}, fade(mix(dark, snow, .55f), .8f), false);
            }
            p.sky({-ext, base - up * .3f, W + 2 * ext, up * .3f}, fade(c, 0), c); // no hard edge at their feet
            p.rect({-ext, base - 1, W + 2 * ext, H + ext - base + 1}, c);
            if (row) p.sky({-ext, base - 1, W + 2 * ext, H * .1f}, fade(L.low, .16f), fade(L.low, 0)); // mist at their feet
        }
    }
    void hills(Pic& p, const WallLayer& l) {
        WallDice d(l.seed);
        for (int row = 0; row < 3; ++row) {
            float base = H * (l.y / 100 + (row - 1) * .035f), a = H * (.05f - row * .009f) * l.size / 100, w1 = (1.4f + l.amount * .5f) * d(.85f, 1.15f), w2 = w1 * d(1.7f, 2.4f), p1 = d(0, 6.3f), p2 = d(0, 6.3f);
            vector<P2> v{{-ext - 60, H + ext + 60}, {-ext - 60, base}};
            for (int i = 0; i <= 40; ++i) { float q = i / 40.f; v.push_back({-ext + (W + 2 * ext) * q, base - a * (sinf(q * w1 * PI + p1) + .42f * sinf(q * w2 * PI + p2))}); }
            v.push_back({W + ext + 60, base}), v.push_back({W + ext + 60, H + ext + 60});
            p.shape(v, mix(tone(l, 0x62ad66, haze(l) * (1 - row * .4f)), rgb(0x06120c), row * .07f + night * .06f));
        }
    }
    void city(Pic* p, const WallLayer& l, vector<Rc>* wins) { // without p: only where its windows are
        WallDice d(l.seed);
        const float s = k * l.size / 100, base = H * l.y / 100;
        const unsigned walls[] = {0xd8c7ae, 0xc9b79c, 0xe4d8c4, 0xb9a88f, 0xcfc0ae};
        for (int row = 0; row < 2; ++row) {
            float f = haze(l) + (row ? 0 : .26f), y0 = base + (row ? 0 : -.015f * H);
            for (float x = -ext - d(0, 60) * s; x < W + ext;) {
                float w = d(58, 128) * s, h = d(90, 210 + l.amount * 22) * s * (row ? .82f : 1.25f), y = y0 - h;
                int what = (int)d(0, 8.99f);
                Col c = tone(l, walls[(int)d(0, 4.99f)], f), dark = mix(c, rgb(0x0b1020), .22f + night * .2f);
                if (what == 7 && row) h = d(66, 92) * s, w = 92 * s, y = y0 - h; // a mosque: a dome and a minaret
                if (p) {
                    p->rect({x, y, w, y0 - y + 2}, c), p->rect({x + w * .82f, y, w * .18f, y0 - y + 2}, dark);
                    if (what == 7 && row) {
                        Col dome = l.col != NO_COL ? mix(c, rgb(0xffffff), .2f) : lit(rgb(0x4f9d9a), f);
                        p->ell(x + w * .42f, y, w * .30f, w * .30f, dome), p->rect({x, y, w, 8 * s}, dark), p->line(x + w * .42f, y - w * .30f, x + w * .42f, y - w * .42f, 3 * s, dome);
                        float mx = x + w * .9f, mh = h * 2.3f;
                        p->rect({mx - 8 * s, y0 - mh, 16 * s, mh + 2}, c), p->rect({mx + 2 * s, y0 - mh, 6 * s, mh + 2}, dark), p->rect({mx - 13 * s, y0 - mh * .78f, 26 * s, 6 * s}, dark), p->shape({{mx - 9 * s, y0 - mh}, {mx, y0 - mh - 30 * s}, {mx + 9 * s, y0 - mh}}, dome, false);
                    } else {
                        p->rect({x - 3 * s, y, w + 6 * s, 5 * s}, dark);
                        if (what == 1 || what == 4) p->rect({x + w * .2f, y - 16 * s, 20 * s, 16 * s}, dark, 3 * s); // the water tank
                        if (what == 2) p->line(x + w * .5f, y, x + w * .5f, y - 34 * s, 2.4f * s, dark), p->line(x + w * .5f - 9 * s, y - 26 * s, x + w * .5f + 9 * s, y - 26 * s, 1.8f * s, dark);
                    }
                }
                const float cw = 21 * s, ch = 27 * s, x1 = x + w * .8f;
                float at_ = d(); // each house in its own pattern
                for (float yy = y + 17 * s; yy + 14 * s < y0 - 6 * s; yy += ch) for (float xx = x + 9 * s; xx + 11 * s < x1; xx += cw) {
                    at_ = fmodf(at_ * 7.13f + .377f, 1.f);
                    Rc q{std::round(xx), std::round(yy), std::max(2.f, std::round(10 * s)), std::max(2.f, std::round(14 * s))};
                    if (p) p->rect(q, at_ < .06f + .46f * night ? mix(rgb(at_ < .1f ? 0xbfe0ff : 0xffd27a), c, .12f) : mix(c, rgb(0x0e1424), .42f + .2f * night));
                    if (row && wins && q.x > 0 && q.r() < W) wins->push_back(q);
                }
                x += w + d(-2, 16) * s;
            }
        }
        if (p) p->rect({-ext, base, W + 2 * ext, H + ext - base}, mix(tone(l, 0x4c5468, haze(l) * .5f), rgb(0x0a0e1a), .3f));
    }
    void tree(Pic& p, const WallLayer& l, float x, float y, float s, WallDice& d) {
        const float f = haze(l) * .6f;
        Col wood = lit(rgb(0x6b4a34), f), a = tone(l, l.look == 2 ? 0x4c9a4f : l.look ? 0x5aa352 : 0x37794b, f), b = mix(a, rgb(0xfff6c0), .13f * L.light + .03f), c = mix(a, rgb(0x07140f), .24f);
        if (l.look == 0) {
            p.rect({x - 4 * s, y - 18 * s, 8 * s, 20 * s}, wood);
            for (int i = 0; i < 4; ++i) { float w = (36 - i * 7) * s, t = y - (12 + i * 24) * s; p.shape({{x - w, t}, {x, t - 46 * s}, {x + w, t}, {x, t + 5 * s}}, c, false), p.shape({{x - w, t}, {x, t - 46 * s}, {x + w * .12f, t + 4 * s}}, a, false); }
        } else if (l.look == 1) {
            p.rect({x - 5 * s, y - 34 * s, 10 * s, 36 * s}, wood), p.line(x, y - 28 * s, x + 15 * s, y - 48 * s, 5 * s, wood);
            p.ell(x, y - 70 * s, 38 * s, 34 * s, c), p.ell(x - 20 * s, y - 60 * s, 24 * s, 21 * s, a), p.ell(x + 20 * s, y - 66 * s, 22 * s, 20 * s, a), p.ell(x - 4 * s, y - 84 * s, 28 * s, 24 * s, a), p.ell(x - 12 * s, y - 90 * s, 14 * s, 11 * s, b);
        } else {
            float bend = d(-20, 20) * s;
            P2 top{x + bend, y - 122 * s};
            p.curve({{x, y + 2 * s}, {x + bend * .25f, y - 60 * s}, top}, 9 * s, wood);
            for (int i = 0; i < 8; ++i) {
                float q = -PI * .5f + (i - 3.5f) * .56f, n = 58 * s, ex = top.x + cosf(q) * n, ey = top.y + sinf(q) * n * .55f + 22 * s * std::abs(cosf(q)) + 6 * s, mx = top.x + cosf(q) * n * .5f, my = top.y + sinf(q) * n * .62f - 7 * s;
                p.shape({top, {mx, my - 6 * s}, {ex, ey}, {mx, my + 8 * s}}, i % 2 ? a : c);
            }
            p.ell(top.x - 4 * s, top.y + 5 * s, 4.5f * s, 4.5f * s, lit(rgb(0xb5762f), f)), p.ell(top.x + 5 * s, top.y + 6 * s, 4.5f * s, 4.5f * s, lit(rgb(0x9a5f25), f));
        }
    }
    void trees(Pic& p, const WallLayer& l) {
        WallDice d(l.seed);
        int n = (int)(l.amount * (l.look ? 2.4f : 4));
        struct T_ { float x, y, s; };
        vector<T_> v;
        for (int i = 0; i < n; ++i) v.push_back({(i + d(.1f, .9f)) / n * (W + 2 * ext) - ext, H * (l.y / 100 + d(-.014f, .018f)), d(.75f, 1.3f) * k * l.size / 100});
        std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.y < b.y; });
        for (auto& t : v) tree(p, l, t.x, t.y, t.s, d);
    }
    void sea(Pic& p, const WallLayer& l) {
        WallDice d(l.seed);
        float y = H * l.y / 100, h = std::max(8.f, H + ext - y);
        Col c = l.col != NO_COL ? tone(l, 0) : mix(lit(rgb(0x2f7fb5)), L.top, .3f), up = mix(c, L.low, .55f), low = mix(c, rgb(0x04101f), .42f);
        p.sky({-ext, y, W + 2 * ext, h}, up, low);
        p.rect({-ext, y, W + 2 * ext, 1.5f * k}, fade(mix(L.low, rgb(0xffffff), .5f), .5f));
        for (int i = 0; i < 46; ++i) { float q = d() * d(), yy = y + 6 * k + q * h * .95f, w = (16 + 120 * q) * k * d(.6f, 1.3f), x = d(-ext, W + ext); p.line(x, yy, x + w, yy, (1 + 2.6f * q) * k, fade(mix(up, rgb(0xffffff), .35f), .28f)); }
    }
    static bool arabic(const wstring& s) { return std::any_of(s.begin(), s.end(), [](wchar_t c) { return c >= 0x590 && c < 0x700; }); }
    Type type(const WallLayer& l, float size, bool rtl) const {
        const wchar_t* f = L"Segoe UI";
        int w = 700;
        if (l.kind == L_WORDS) {
            if (l.look == 1) f = L"Segoe UI", w = 300;
            if (l.look == 2) f = rtl ? L"Sakkal Majalla" : L"Georgia", w = rtl ? 700 : 600;
            if (l.look == 3) f = rtl ? L"Aldhabi" : L"Segoe Script", w = 400;
            if (l.look >= 2 && !font_there(f)) f = L"Segoe UI";
        } else w = 600;
        return Type{f, size, w, l.col != NO_COL ? rgb(l.col) : rgb(0xffffff), CENTER, rtl, {}, std::max(1.f, 1.3f * k)};
    }
    void words(Pic& p, const WallLayer& l) {
        wstring t = l.t.empty() ? wstring(T(L"Your words here", L"كلامك هون")) : l.t;
        Type y = type(l, 64 * k * l.size / 100, arabic(t));
        if (float w = type_w(t, y); w > W * .94f) y.size *= W * .94f / w; // never over the edge
        float half = std::min(W * .47f, type_w(t, y) / 2);
        type_mid(p, t, std::clamp(W * l.x / 100, half + W * .03f, W * .97f - half), H * l.y / 100, y);
    }
    void flat(Pic& p, int i) {
        auto& l = m.v[i];
        switch (l.kind) {
        case L_SUN: return sun(p, l);
        case L_STARS: return stars(p, l);
        case L_MOUNTAINS: return mountains(p, l);
        case L_HILLS: return hills(p, l);
        case L_CITY: return city(&p, l, nullptr);
        case L_TREES: return trees(p, l);
        case L_SEA: return sea(p, l);
        case L_WORDS: return words(p, l);
        }
    }
    void back(Pic& p) override {
        for (auto& f : flats) f.ready = false; // the light is another one
        cuts_.clear(), cut_px = 0;
        p.sky({0, 0, W, H * .78f}, L.top, L.low), p.rect({0, H * .78f - 1, W, H * .22f + 1}, L.low);
        for (int i : under) flat(p, i);
    }

    // ------------------------------------------------------------ what moves
    void begin(int li, int n) {
        auto& l = m.v[li];
        WallDice d(l.seed * 31 + li);
        vector<Rc> wins;
        if (l.kind == L_CITY) city(nullptr, l, &wins);
        float y = H * l.y / 100, s = l.size / 100;
        for (int i = 0; i < n; ++i) {
            WallItem a;
            a.layer = li, a.n = i, a.t = d(0, 9);
            switch (l.kind) {
            case L_STARS: a.x = d(.02f, .98f) * W, a.y = d(.02f, .95f) * y, a.r = d(1.6f, 3.4f) * k * s, a.vx = d(.5f, 1.4f); break;
            case L_CLOUDS: a.r = d(.6f, 1.15f) * k * s, a.x = (i + d()) / n * (W + 400 * a.r) - 200 * a.r, a.y = std::max(30 * a.r, y + d(-.10f, .10f) * H), a.vx = d(.65f, 1.35f) * l.speed * 3.2f * k, a.st = (int)d(0, 2.99f); break;
            case L_CITY: if (wins.empty()) continue; a.win = wins[(size_t)d(0, wins.size() - .01f)], a.on = d() < .2f + .5f * night; break;
            case L_SEA: { float q = (i + d()) / n; q *= q, a.y = y + 10 * k + q * std::max(10.f, H - y - 20 * k), a.x = d(0, W), a.r = (22 + 130 * q) * k, a.vx = d(.6f, 1.2f), a.vy = (1.2f + 2.4f * q) * k; break; }
            case L_RAIN: a.x = d(-.05f, 1.1f) * W, a.y = d(-.1f, 1) * H, a.st = i % 3, a.r = (.7f + .3f * a.st) * k * s, a.vy = (520 + 130 * l.speed) * (.75f + .16f * a.st) * k; break;
            case L_SNOW: a.x = d(0, W), a.y = d(-.05f, 1) * H, a.st = i % 4, a.r = (1.7f + .9f * a.st) * k * s, a.vy = (14 + 13 * l.speed) * (.6f + .25f * a.st) * k, a.vx = d(.4f, 1.1f); break;
            case L_FLIES: a.x = d(0, W), a.y = std::clamp(y + d(-.13f, .13f) * H, 0.f, H), a.r = d(2, 3.4f) * k * s, a.vx = d(.5f, 1.3f), a.vy = d(0, 6.3f); break;
            case L_SHOOT: a.left = d(1, 6); break;
            case L_WALK: a.x = d(.08f, .92f) * W, a.y = y + d(-.008f, .008f) * H * (n > 1), a.r = .95f * k * s, a.vx = d() < .5f ? -1.f : 1.f, a.left = d(4, 16), a.st = l.speed > .05f ? PET_WALK : PET_IDLE; break;
            }
            it.push_back(a), bits.push_back({{}, {}, true, (int)it.size() - 1});
        }
    }
    void go(WallItem& a, float dt, WallDice& d) {
        auto& l = m.v[a.layer];
        a.t += dt;
        switch (l.kind) {
        case L_STARS: a.vy += dt * a.vx * l.speed * .5f; break;
        case L_CLOUDS: a.x += a.vx * dt; if (a.x > W + 220 * a.r) a.x = -220 * a.r; break;
        case L_CITY: if (d() < dt * l.speed * .012f) a.on = !a.on; break;
        case L_SEA: a.vx += dt * (.12f + l.speed * .16f); break;
        case L_RAIN: a.y += a.vy * dt, a.x -= a.vy * dt * .12f; if (a.y > H + 60 * a.r) a.y = -d(20, 160) * k, a.x = d(0, 1.14f) * W; break;
        case L_SNOW: a.y += a.vy * dt, a.vx += dt * .8f, a.x += sinf(a.vx + a.n) * 16 * k * dt; if (a.y > H + 10 * k) a.y = -10 * k, a.x = d(0, W); break;
        case L_FLIES:
            a.vy += d(-2.4f, 2.4f) * dt * 3, a.x += cosf(a.vy) * l.speed * 5 * k * dt, a.y += sinf(a.vy) * l.speed * 3.4f * k * dt;
            if (float y = H * l.y / 100; std::abs(a.y - y) > H * .15f) a.vy = a.y > y ? -PI / 2 : PI / 2;
            if (a.x < -20 * k) a.x = W + 18 * k;
            if (a.x > W + 20 * k) a.x = -18 * k;
            break;
        case L_SHOOT:
            a.left -= dt;
            if (a.st) { a.x += a.vx * dt, a.y += a.vx * .42f * dt; if (a.left <= 0) a.st = 0, a.left = d(.4f, 1.6f) * 44 / (l.amount + 1); }
            else if (a.left <= 0) a.st = 1, a.left = 1.1f, a.x = d(.05f, .7f) * W, a.y = d(.02f, .8f) * H * l.y / 100, a.vx = (560 + 90 * l.speed) * k;
            break;
        case L_WALK: {
            bool runs = l.speed > 7.5f;
            if (a.st == PET_WALK) {
                a.x += a.vx * (runs ? 16 : 11) * l.speed * k * l.size / 100 * dt, a.vy += dt * (runs ? 14.f : 4.4f + l.speed * .9f);
                if (a.x < -90 * a.r) a.vx = 1, a.x = -90 * a.r;
                if (a.x > W + 90 * a.r) a.vx = -1, a.x = W + 90 * a.r;
            }
            a.left -= dt;
            if (a.left <= 0 && l.speed > .05f) { if (a.st == PET_WALK && a.x > 0 && a.x < W) a.st = d() < .3f ? PET_SIT : PET_IDLE, a.left = d(2, 7); else a.st = PET_WALK, a.left = d(7, 24), a.vx = d() < .25f ? -a.vx : a.vx; }
            break;
        }
        }
    }
    WallLook look(const WallItem& a) const { // in small steps, so that the same picture can be used again
        auto& l = m.v[a.layer];
        WallLook o;
        o.X = (int)std::lround(a.x), o.Y = (int)std::lround(a.y);
        auto key = [&](std::initializer_list<int> v) { o.key = hash(v) ^ (uint64_t)(a.layer + 1) * 0x9e3779b97f4a7c15ull; if (!o.key) o.key = 1; };
        auto size = [](float f) { return (int)std::lround(f * 8); };
        switch (l.kind) {
        case L_STARS: {
            int q = (int)std::lround((.5f + .5f * sinf(a.vy)) * 5 * (by_hour ? night : 1)), r8 = std::max(4, size(a.r) / 3 * 3);
            if (!q) return o;
            float r = r8 / 8.f, f = q / 5.f, z = r * 4;
            Col c = l.col != NO_COL ? rgb(l.col) : rgb(0xe8f0ff);
            key({q, r8}), o.box = {-z - 1, -z - 1, 2 * z + 2, 2 * z + 2};
            o.f = [=, this](Pic& p) { p.glow(0, 0, z, fade(c, .38f * f)), p.ell(0, 0, r * .7f, r * .7f, fade(c, .4f + .6f * f)), p.line(-r * 2.8f * f, 0, r * 2.8f * f, 0, std::max(1.f, k), fade(c, .7f * f)), p.line(0, -r * 2.8f * f, 0, r * 2.8f * f, std::max(1.f, k), fade(c, .7f * f)); };
            break;
        }
        case L_CLOUDS: {
            float s = std::max(1, size(a.r * 4)) / 32.f;
            int what = a.st;
            Col c = l.col != NO_COL ? (by_hour ? lit(rgb(l.col)) : rgb(l.col)) : mix(mix(rgb(0xffffff), L.low, .22f), L.top, night * .72f), low = mix(c, L.top, .34f);
            key({what, size(a.r * 4)}), o.box = {-168 * s, -76 * s, 336 * s, 116 * s};
            o.f = [=](Pic& p) {
                static const float v[3][6][3] = {{{-96, 6, 44}, {-48, -14, 52}, {8, -30, 42}, {56, -6, 50}, {104, 8, 38}, {0, 6, 60}}, {{-84, 8, 36}, {-30, -22, 48}, {34, -10, 50}, {88, 8, 40}, {4, 8, 50}, {-120, 14, 24}}, {{-70, 6, 50}, {-8, -24, 46}, {48, 2, 44}, {92, 12, 28}, {-112, 14, 28}, {12, 10, 46}}};
                p.push(0, 0, s, s);
                for (auto& e : v[what]) p.ell(e[0], e[1] + 6, e[2], e[2] * .54f, fade(low, 1)); // the shade below
                for (auto& e : v[what]) p.ell(e[0] - 3, e[1] - 3, e[2] * .95f, e[2] * .5f, c);
                p.pop();
            };
            break;
        }
        case L_CITY: {
            o.X = (int)a.win.x, o.Y = (int)a.win.y;
            float w = a.win.w, h = a.win.h;
            Col c = a.on ? rgb(0xffd98e) : mix(tone(l, 0xcfc0ae, haze(l)), rgb(0x0e1424), .42f + .2f * night);
            key({a.on, (int)w}), o.box = {0, 0, w, h}, o.f = [=](Pic& p) { p.rect({0, 0, w, h}, c); };
            break;
        }
        case L_SEA: {
            int q = (int)std::lround((.5f + .5f * sinf(a.vx * 1.7f + a.n)) * 5);
            if (!q) return o;
            int w8 = std::max(2, (int)std::lround(a.r / 6)) ;
            float w = w8 * 6.f, h = std::max(1.2f, std::round(a.vy * 2) / 2);
            Col c = mix(L.low, rgb(0xffffff), .55f);
            o.X = (int)std::lround(a.x + sinf(a.vx * .8f + a.n) * 14 * k);
            key({q, w8, size(h)}), o.box = {-w - h, -h - 1, 2 * w + 2 * h, 2 * h + 2};
            o.f = [=](Pic& p) { p.shape({{-w, 0}, {0, -h}, {w, 0}, {0, h}}, fade(c, .13f * q)); };
            break;
        }
        case L_RAIN: {
            float n = 34 * a.r, w = std::max(1.f, 1.5f * a.r);
            Col c = l.col != NO_COL ? rgb(l.col) : rgb(0xd5e4ff);
            key({a.st}), o.box = {-w, -n - w, n * .12f + 2 * w + 1, n + 2 * w};
            o.f = [=](Pic& p) { p.line(n * .12f, -n, 0, 0, w, fade(c, .42f)), p.line(n * .05f, -n * .4f, 0, 0, w, fade(c, .30f)); };
            break;
        }
        case L_SNOW: {
            float r = a.r;
            Col c = l.col != NO_COL ? rgb(l.col) : rgb(0xffffff);
            key({a.st}), o.box = {-r * 1.5f - 1, -r * 1.5f - 1, r * 3 + 2, r * 3 + 2};
            o.f = [=](Pic& p) { p.ell(0, 0, r * 1.5f, r * 1.5f, fade(c, .22f)), p.ell(0, 0, r, r, fade(c, .86f)); };
            break;
        }
        case L_FLIES: {
            int q = (int)std::lround(std::max(0.f, sinf(a.t * a.vx * 1.6f + a.n)) * 5 * std::max(.35f, by_hour ? night : 1.f)), r8 = std::max(6, size(a.r) / 4 * 4);
            if (!q) return o;
            float r = r8 / 8.f, z = r * 6, f = q / 5.f;
            Col c = l.col != NO_COL ? rgb(l.col) : rgb(0xe6ff8a);
            key({q, r8}), o.box = {-z - 1, -z - 1, 2 * z + 2, 2 * z + 2};
            o.f = [=](Pic& p) { p.glow(0, 0, z, fade(c, .55f * f)), p.ell(0, 0, r * .7f, r * .7f, fade(mix(c, rgb(0xffffff), .5f), f)); };
            break;
        }
        case L_SHOOT: {
            if (!a.st) return o;
            int q = (int)std::ceil(std::clamp(a.left / 1.1f, 0.f, 1.f) * 5);
            float n = 190 * k * l.size / 100, s = k * std::sqrt(l.size / 100), f = q / 5.f * (by_hour ? std::max(.15f, night) : 1);
            Col c = l.col != NO_COL ? rgb(l.col) : rgb(0xe2ecff);
            if (!q) return o;
            key({q}), o.box = {-n * .92f - 8 * s, -n * .39f - 8 * s, n * .92f + 16 * s, n * .39f + 16 * s};
            o.f = [=](Pic& p) { for (int i = 0; i < 6; ++i) { float g = n * (1 - i * .16f); p.line(0, 0, -g * .92f, -g * .386f, (1 + i * .5f) * s, fade(c, .2f * f)); } p.ell(0, 0, 3.2f * s, 3.2f * s, fade(rgb(0xffffff), f)); };
            break;
        }
        case L_WALK: {
            const wchar_t* who = pet_of(l, a.n);
            int st = a.st == PET_WALK && l.speed > 7.5f ? PET_RUN : a.st, dir = a.vx < 0 ? -1 : 1;
            int fr = st == PET_WALK || st == PET_RUN ? (int)std::floor(a.vy / (2 * PI) * 8) % 8 : 0;
            bool blink = !fr && st != PET_WALK && st != PET_RUN && fmodf(a.t + a.n, 3.7f) < .16f;
            float s = a.r;
            key({(int)idw("", who), st, dir, fr, blink}), o.box = {-78 * s, -128 * s, 156 * s, 134 * s};
            o.f = [=](Pic& p) { Pose q; q.st = st, q.phase = fr / 8.f * 2 * PI, q.t = fr * .2f + 1, q.blink = blink; p.push(0, 0, s * dir, s), p.push(-60, -114), pet_draw(p, who, q), p.pop(), p.pop(); };
            break;
        }
        case L_CLOCK: {
            wstring t = time_text(), day = l.look ? date_text(ar ? L"dddd d MMMM" : L"dddd, d MMMM") : L"";
            float s = 150 * k * l.size / 100;
            Type y = type(l, s, false), z = type(l, s * .24f, ar);
            float w = std::min(W * .96f, std::max(type_w(t, y), day.empty() ? 0 : type_w(day, z)) + 24 * k), x = std::clamp(W * l.x / 100, w / 2, std::max(w / 2, W - w / 2));
            if (float n = type_w(t, y); n > W * .94f) y.size *= W * .94f / n;
            o.X = (int)std::lround(x), o.Y = (int)std::lround(H * l.y / 100);
            key({(int)idw("", t + day)}), o.box = {-w / 2, -s * .5f - 8 * k, w, s + (day.empty() ? 0 : s * .32f) + 16 * k};
            o.f = [=](Pic& p) { type_mid(p, t, 0, 0, y); if (!day.empty()) type_mid(p, day, 0, s * .60f, z); };
            break;
        }
        }
        return o;
    }
    unsigned rnd_ = 1;
    void step(float dt, P2) override {
        if (needs_now) if (int n = minute(); std::abs(n - now) >= 4) {
            Col a = L.top, b = L.low;
            float s = L.sun;
            now = n, light();
            auto far_ = [](Col x, Col y) { return std::abs(x.r - y.r) + std::abs(x.g - y.g) + std::abs(x.b - y.b); };
            if (far_(a, L.top) + far_(b, L.low) > .012f || (std::abs(s - L.sun) > .001f && std::any_of(m.v.begin(), m.v.end(), [](auto& l) { return l.kind == L_SUN && l.look == 3 && !l.off; }))) stale = true;
        }
        WallDice d(++rnd_);
        for (auto& b : bits) {
            if (b.n < 0) continue;
            WallItem& a = it[b.n];
            go(a, dt, d);
            WallLook o = look(a);
            if (o.X == a.X && o.Y == a.Y && o.key == a.key) continue;
            if (!o.key && !a.key) continue; // was not to be seen, and is not
            a.X = o.X, a.Y = o.Y, a.key = o.key, b.dirty = true;
            b.box = o.key ? Rc{o.X + o.box.x, o.Y + o.box.y, o.box.w, o.box.h} : Rc{b.box.x, b.box.y, 0, 0};
        }
    }
    P2 near_(const Bit& b) const override { float q = b.n < 0 ? flats[-b.n - 1].near_ : cfg.b("live.depth", false) ? m.v[it[b.n].layer].depth * .12f : 0; return {q, q}; }
    void draw(Pic& p, Bit& b) override {
        if (b.n < 0) { for (int i : flats[-b.n - 1].v) flat(p, i); return; }
        WallLook o = look(it[b.n]);
        if (o.key) p.push((float)o.X, (float)o.Y), o.f(p), p.pop();
    }
    bool cuts() const override { return true; }
    void put(uint32_t* to, RECT c, Bit& b) override {
        if (b.n < 0) {
            Flat& f = flats[-b.n - 1];
            if (!f.ready) { // only as high as it really is
                const int x = -(int)ext, w = (int)W + 2 * (int)ext, h = (int)(H + ext);
                auto px = pic_pixels(w, h, [&](Pic& p) { p.push(ext, 0); for (int i : f.v) flat(p, i); p.pop(); });
                int a = 0, z = h;
                auto empty = [&](int y) { return std::all_of(px.begin() + (size_t)y * w, px.begin() + (size_t)(y + 1) * w, [](uint32_t q) { return !q; }); };
                while (a < z && empty(a)) ++a;
                while (z > a && empty(z - 1)) --z;
                f.c.x = x, f.c.y = a, f.c.w = w, f.c.h = z - a, f.c.px.assign(px.begin() + (size_t)a * w, px.begin() + (size_t)z * w), f.c.px.shrink_to_fit(), f.ready = true;
            }
            if (f.c.h > 0) f.c.put(to, c, 0, 0);
            return;
        }
        WallItem& a = it[b.n];
        if (!a.key) return;
        Cut* q;
        if (auto i = cuts_.find(a.key); i != cuts_.end()) q = &i->second;
        else {
            if (cut_px > 4000000) cuts_.clear(), cut_px = 0; // 16 MB are enough
            WallLook o = look(a);
            q = &cuts_[a.key], q->make(o.key, o.box, o.f), cut_px += q->px.size();
        }
        q->put(to, c, a.X, a.Y);
    }
};
std::unique_ptr<Scene> made_scene(const Made& m, int w, int h) { return made_ok(m) ? std::make_unique<MadeScene>(m, (float)w, (float)h) : nullptr; }
std::unique_ptr<Scene> made_scene(const wstring& kind, int w, int h) { Made m; return made_load(num_of(kind), m) ? made_scene(m, w, h) : nullptr; } // a broken file: there is just no such wallpaper
int made_moving(const Scene& s) { return (int)((const MadeScene&)s).it.size(); }

// ================================================================ ready ones, and those by chance
struct Set1 { char c; double f; };
static WallLayer with(int kind, std::initializer_list<Set1> v, int look = 0, unsigned col = NO_COL, unsigned col2 = NO_COL) {
    WallLayer l = layer_new(kind);
    l.look = look;
    if (col != NO_COL) l.col = col;
    if (col2 != NO_COL) l.col2 = col2;
    for (auto [c, f] : v) (c == 'x' ? l.x : c == 'y' ? l.y : c == 's' ? l.size : c == 'n' ? l.amount : c == 'v' ? l.speed : l.depth) = (float)f;
    return l;
}
static WallLayer seeded(WallLayer l, int s) { return l.seed = s, l; }
vector<Made> made_starts() {
    return {
        {T(L"Amman by the hour", L"عمّان حسب الساعة"), {layer_new(L_SKY), with(L_STARS, {{'n', 6}}), with(L_SUN, {{'y', 14}}, 3), with(L_CLOUDS, {{'n', 4}, {'y', 22}}), seeded(with(L_HILLS, {{'y', 72}, {'d', 1}}, 0, 0xb9a06c), 5), seeded(with(L_CITY, {{'y', 88}}), 12), with(L_TREES, {{'y', 99}, {'n', 3}, {'s', 120}, {'d', 8}}, 1)}},
        {T(L"Evening in Aqaba", L"مسا العقبة"), {with(L_SKY, {}, 1, 0x3b3f8f, 0xffa36b), with(L_SUN, {{'x', 38}, {'y', 60}, {'s', 170}}, 0, 0xffe0a0), with(L_CLOUDS, {{'y', 20}, {'n', 4}}, 0, 0xffb9a8), seeded(with(L_MOUNTAINS, {{'y', 71}, {'s', 70}, {'d', 1}}, 1, 0x7a4a68), 8), with(L_SEA, {{'y', 70}, {'n', 8}}), seeded(with(L_TREES, {{'y', 100}, {'n', 4}, {'s', 210}, {'d', 8}}, 2, 0x2c3a3c), 3)}},
        {T(L"Night in Wadi Rum", L"ليل وادي رم"), {with(L_SKY, {}, 1, 0x070a24, 0x3a2a5c), with(L_STARS, {{'n', 9}, {'y', 75}}), with(L_SHOOT, {{'n', 6}}), with(L_SUN, {{'x', 78}, {'y', 20}, {'s', 90}}, 2), seeded(with(L_MOUNTAINS, {{'y', 80}, {'s', 130}, {'n', 6}, {'d', 2}}, 1, 0x5b3040), 21), seeded(with(L_HILLS, {{'y', 90}, {'s', 60}, {'d', 5}}, 0, 0x6e4038), 9), with(L_WALK, {{'y', 97}, {'n', 3}, {'s', 80}}, 1)}},
        {T(L"Snow in Ajloun", L"ثلج عجلون"), {with(L_SKY, {}, 1, 0x7d93b5, 0xdfe6ee), with(L_CLOUDS, {{'n', 5}, {'y', 16}, {'s', 130}, {'v', 2}}, 0, 0xc9d3e0), with(L_MOUNTAINS, {{'y', 68}}), with(L_HILLS, {{'y', 82}}, 0, 0xeef3f8), with(L_TREES, {{'y', 90}, {'n', 7}, {'s', 130}}), with(L_SNOW, {{'n', 7}})}},
        {T(L"Zombies in town", L"زومبيز بالبلد"), {with(L_SKY, {}, 1, 0x0b1424, 0x2f4a4a), with(L_STARS, {{'n', 3}}), with(L_SUN, {{'x', 24}, {'y', 24}, {'s', 170}}, 1, 0xe9f2c8), with(L_CLOUDS, {{'n', 3}, {'y', 26}}, 0, 0x24343c), seeded(with(L_CITY, {{'y', 90}, {'n', 7}, {'s', 120}}), 4), with(L_WALK, {{'y', 98}, {'n', 9}, {'s', 120}, {'v', 2}}, 6), with(L_FLIES, {{'y', 88}, {'n', 3}})}},
        {T(L"Only a sky", L"سما بس"), {layer_new(L_SKY)}},
    };
}
Made made_random(unsigned seed) {
    WallDice d(seed);
    auto one = [&](float p) { return d() < p; };
    auto n = [&](float a, float b) { return std::round(d(a, b)); };
    static const unsigned skies[][2] = {{0x2f86dc, 0xbfe4ff}, {0x070b22, 0x1c2450}, {0x0a0a2a, 0x4a2a6a}, {0x3b3f8f, 0xffa36b}, {0x5a3f8c, 0xff8a9a}, {0x7d93b5, 0xdfe6ee}, {0x0b1e2e, 0x1f6a6a}, {0xf2a65a, 0xffe6b8}, {0x31406e, 0xe8a0b0}, {0x1a1033, 0xb0455e}};
    Made m;
    WallLayer sky = layer_new(L_SKY);
    int s = (int)d(0, 9.99f);
    bool hour = one(.3f), dark = !hour && (s == 1 || s == 2 || s == 6 || s == 9), cold = !hour && s == 5;
    if (!hour) sky.look = 1, sky.col = skies[s][0], sky.col2 = skies[s][1];
    m.v.push_back(sky);
    auto add = [&](WallLayer l) { if (layer_kinds[l.kind].uses & U_SEED) l.seed = 1 + (int)d(0, 998); if (m.v.size() < MOST_LAYERS) m.v.push_back(l); };
    if (hour || dark) add(with(L_STARS, {{'n', n(4, 9)}, {'y', n(50, 80)}}));
    if (dark && one(.5f)) add(with(L_SHOOT, {{'n', n(2, 7)}}));
    if (one(.85f)) add(with(L_SUN, {{'x', n(12, 88)}, {'y', n(14, hour ? 20.f : 52.f)}, {'s', n(70, 200)}}, hour ? 3 : dark ? 1 + one(.5f) : 0));
    if (one(.65f)) add(with(L_CLOUDS, {{'n', n(2, 7)}, {'y', n(12, 34)}, {'s', n(70, 150)}, {'v', n(1, 6)}}));
    float y = n(62, 72);
    if (one(.7f)) add(with(L_MOUNTAINS, {{'y', y}, {'n', n(3, 8)}, {'s', n(70, 160)}, {'d', 1}}, cold ? 0 : one(.5f), one(.35f) ? (dark ? 0x5b3040 : 0x9a6a5a) : NO_COL));
    bool town = one(.35f), sea = !town && one(.4f);
    if (sea) add(with(L_SEA, {{'y', y + n(1, 5)}, {'n', n(3, 9)}}));
    else add(with(L_HILLS, {{'y', y + n(8, 12)}, {'n', n(2, 8)}, {'s', n(60, 170)}}, 0, cold ? 0xeef3f8 : one(.3f) ? 0xc2a266 : NO_COL));
    if (town) add(with(L_CITY, {{'y', n(86, 92)}, {'n', n(3, 9)}, {'s', n(70, 140)}}));
    if (one(.6f)) add(with(L_TREES, {{'y', n(94, 100)}, {'n', n(2, 7)}, {'s', n(100, 200)}}, sea ? 2 : cold ? 0 : one(.5f)));
    if (one(.5f)) add(with(L_WALK, {{'y', n(95, 99)}, {'n', n(1, 6)}, {'s', n(60, 130)}, {'v', n(2, 6)}}, one(.5f) ? 0 : 1 + (int)d(0, 9.99f)));
    if ((dark || hour) && one(.5f)) add(with(L_FLIES, {{'n', n(2, 6)}, {'y', n(74, 88)}}));
    if (cold ? one(.9f) : one(.16f)) add(with(cold ? L_SNOW : L_RAIN, {{'n', n(3, 8)}}));
    return m;
}

// ================================================================ checks
bool selftest_made() {
    bool ok = true;
    auto all = made_starts();
#ifdef BARQ_PROF
    auto say = [](const wchar_t* w, int i, int a = 0) { wprintf(L"  made: %s %d %d\n", w, i, a); };
#else
    auto say = [](const wchar_t*, int, int = 0) {};
#endif
    int bad = 0;
    Made q;
    for (unsigned i = 1; i <= 400; ++i) all.push_back(made_random(i));
    Made each{L"كل إشي", {}}; // one of every kind, far too much of it
    for (int k = 0; k < L_KINDS && each.v.size() < MOST_LAYERS; ++k) { WallLayer l = layer_new(k); if (k) l.look = std::max(0, looks_of(k) - 1); if (layer_kinds[k].uses & U_MANY) l.amount = 10; if (layer_kinds[k].uses & U_SPEED) l.speed = 9; if (k == L_WORDS) l.t = L"صباح الخير; it = me"; each.v.push_back(l); }
    all.push_back(each), all.push_back({L"", {layer_new(L_SKY), layer_new(L_CLOCK), layer_new(L_WORDS)}});
    for (size_t i = 0; i < all.size(); ++i) if (!made_ok(all[i]) || !made_read(made_write(all[i]), q, bad) || !(q == all[i])) ok = false, say(L"does not come back", (int)i, bad);
    // strangers
    string h = "barq wallpaper 1\n", s = h + "layer sky\n";
    auto no = [&](const string& t) { Made m; int l; bool r = !made_read(t, m, l); if (!r) say(L"taken", (int)t.size()); return r; };
    ok &= made_read(s, q, bad) && made_read("\xEF\xBB\xBF" "barq wallpaper 1\r\nname Hi\r\n\r\nlayer sky\r\n look own\r\n color #102030\r\n color2 #ffffff\r\nlayer rain\r\n amount 3.5\r\n off\r\n", q, bad) && q.v.size() == 2 && q.v[1].off && q.v[1].amount == 3.5f && q.v[0].col == 0x102030;
    ok &= no("") && no("x") && no("barq wallpaper 2\nlayer sky\n") && no(h) && no(h + "layer rain\n") && no(s + "layer sky\n") && no(s + "layer picture\n") && no(s + "layer rain\n file C:\\x.png\n") && no(s + "layer rain\n look C:\\x.png\n") && no(s + " off\n") && no(s + " x 5\n") && no(s + "layer rain\n amount 11\n") && no(s + "layer rain\n amount nan\n") && no(s + "layer rain\n amount -1\n") && no(s + "layer rain\n amount 1e1\n") && no(s + "layer rain\n amount 3\n amount 3\n") && no(s + "layer walkers\n size 300\n") && no(s + "layer words\n says " + string(61, 'x') + "\n") && no(s + "layer words\n says a\xE2\x80\xAE" "b\n") && no(s + "layer words\n says \xff\n") && no(s + "layer trees\n shape 1.5\n") && no(s + "layer trees\n shape 0\n") && no(h + "name " + string(41, 'x') + "\nlayer sky\n") && no(s + "layer sun\n color red\n") && no(h + "url https://a.b\nlayer sky\n") && no(s + string(20000, ' '));
    string many = s;
    for (int i = 0; i < 14; ++i) many += "layer rain\n";
    ok &= no(many);
    WallDice d(99); // changed at random: it is read or refused, and what is read can be painted
    int taken = 0;
    for (int i = 0; i < 3000; ++i) {
        string t = made_write(all[(size_t)d(0, all.size() - .01f)]);
        for (int n = 1 + (int)d(0, 3); n--;) {
            size_t at = (size_t)d(0, t.size() - 1.f), len = std::min(t.size() - at, (size_t)d(1, 14));
            switch ((int)d(0, 3.99f)) { case 0: t[at] = (char)d(0, 255.9f); break; case 1: t.erase(at, len); break; case 2: t.insert(at, t.substr((size_t)d(0, t.size() - 1.f), len)); break; case 3: at = t.find_first_of("0123456789", at); if (at != string::npos && at > 16) t[at] = (char)d(48, 57.9f); break; }
        }
        Made m;
        if (!made_read(t, m, bad)) continue;
        ++taken;
        if (!made_ok(m) || !(made_read(made_write(m), q, bad))) ok = false, say(L"half read", i);
        if (taken % 40 == 0) { auto sc = made_scene(m, 200, 112); for (int j = 0; j < 4; ++j) sc->step(.07f, {}); auto px = pic_pixels(200, 112, [&](Pic& p) { sc->back(p); }); for (auto& b : sc->bits) sc->put(px.data(), {0, 0, 200, 112}, b); }
    }
    if (taken < 100) ok = false, say(L"hardly any read", taken);
    // what moves stays inside the box that is painted again, and from ready parts it looks as drawn
    auto keep = cfg.v;
    for (size_t i = 0; i < all.size(); i += i < 6 ? 1 : i > 400 ? 1 : 57) {
        cfg.v["live.depth"] = i % 2 ? L"1" : L"0";
        const int W = 480, H = 270;
        auto sc = made_scene(all[i], W, H);
        if (!sc) { ok = false, say(L"no scene", (int)i); continue; }
        if (made_moving(*sc) > (int)MOST_MOVING) ok = false, say(L"too much moves", (int)i, made_moving(*sc));
        auto back = pic_pixels(W, H, [&](Pic& p) { sc->back(p); });
        for (int j = 0; j < 30; ++j) {
            sc->step(.066f, {});
            if (j % 14) continue;
            for (auto& b : sc->bits) {
                auto one = back, two = pic_pixels(W, H, [&](Pic& p) { sc->back(p), sc->draw(p, b); });
                sc->put(one.data(), {0, 0, W, H}, b);
                double off = 0, n = 1;
                bool out = false;
                for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                    uint32_t a = one[(size_t)y * W + x], c = two[(size_t)y * W + x], z = back[(size_t)y * W + x];
                    if (a == z && c == z) continue;
                    ++n, off += std::abs((int)(a >> 8 & 255) - (int)(c >> 8 & 255));
                    if (b.n >= 0 && a != z && (x + 1 < b.box.x || y + 1 < b.box.y || x > b.box.r() + 1 || y > b.box.b() + 1)) out = true;
                }
                if (out) ok = false, say(L"outside its box: layer kind", ((MadeScene&)*sc).m.v[((MadeScene&)*sc).it[b.n].layer].kind, (int)i);
                if (n > 300 && off / n > 12) ok = false, say(L"looks different: bit", b.n, (int)(off / n));
            }
        }
    }
    cfg.v = keep;
    return ok && num_of(L"make:3") == 3 && !num_of(L"make:") && !num_of(L"make:..\\1") && !num_of(L"make:123") && !made_scene(L"make:98", 100, 100);
}
