// Large clocks for the desktop: with hands, with thin digits, in two bold rows, the time in Arabic words,
// and a quiet one with both dates. They are cards like all others and paint once a minute; only the hand for
// the seconds wants more, and only where it was switched on.
#include "core.h"

// ================================================================ letters of any font, on a line that is given
static ComPtr<IDWriteFactory> dw;
static ComPtr<IDWriteFontCollection> fonts;
static bool ready() {
    if (!dw) DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.GetAddressOf());
    if (dw && !fonts) dw->GetSystemFontCollection(&fonts);
    return dw && fonts;
}
bool font_there(const wchar_t* fam) {
    UINT32 i;
    BOOL there = FALSE;
    return ready() && SUCCEEDED(fonts->FindFamilyName(fam, &i, &there)) && there;
}
static float cap_of(const Type& t) { // how high its capitals and digits are, for size 1
    static std::map<std::pair<wstring, int>, float> known;
    auto [i, fresh] = known.try_emplace({t.fam, t.weight}, .7f);
    if (!fresh || !ready()) return i->second;
    UINT32 n;
    BOOL there = FALSE;
    ComPtr<IDWriteFontFamily> f;
    ComPtr<IDWriteFont> q;
    DWRITE_FONT_METRICS m{};
    if (SUCCEEDED(fonts->FindFamilyName(t.fam, &n, &there)) && there && SUCCEEDED(fonts->GetFontFamily(n, &f)) && SUCCEEDED(f->GetFirstMatchingFont((DWRITE_FONT_WEIGHT)t.weight, DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &q)))
        if (q->GetMetrics(&m); m.designUnitsPerEm && m.capHeight) i->second = (float)m.capHeight / m.designUnitsPerEm;
    return i->second;
}
static ComPtr<IDWriteTextLayout> lay(const wstring& t, const Type& y) {
    ComPtr<IDWriteTextFormat> f;
    ComPtr<IDWriteTextLayout> l;
    if (!ready() || FAILED(dw->CreateTextFormat(y.fam, nullptr, (DWRITE_FONT_WEIGHT)y.weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, y.size, y.rtl ? L"ar" : L"en", &f))) return l;
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    if (y.rtl) f->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
    dw->CreateTextLayout(t.c_str(), (UINT32)t.size(), f.Get(), y.rtl ? 0.f : 4000.f, 100, &l);
    return l;
}
static Rc ink_of(IDWriteTextLayout* l) { // what is really painted, counted from the corner of the layout
    DWRITE_OVERHANG_METRICS o{};
    float w = l->GetMaxWidth(), h = l->GetMaxHeight();
    l->GetOverhangMetrics(&o);
    return {-o.left, -o.top, w + o.left + o.right, h + o.top + o.bottom};
}
float type_w(const wstring& t, const Type& y) { auto l = lay(t, y); return l ? ink_of(l.Get()).w : 0; }
static void put(Pic& p, IDWriteTextLayout* l, float x, float y, const Type& t) {
    if (t.soft > 0) // over the bare wallpaper: a little dark around the letters
        for (int ring = 1; ring <= 3; ++ring) for (int i = 0; i < 8; ++i) {
            float a = i * .7854f + ring * .4f, d = ring * t.soft;
            p.t->DrawTextLayout({x + cosf(a) * d, y + sinf(a) * d + t.soft * .6f}, l, p.ink(rgb(0, .052f * t.c.a)));
        }
    ComPtr<ID2D1GradientStopCollection> gs;
    ComPtr<ID2D1LinearGradientBrush> g;
    if (t.low.a > 0) {
        Rc k = ink_of(l);
        D2D1_GRADIENT_STOP st[2] = {{0, {t.c.r, t.c.g, t.c.b, t.c.a}}, {1, {t.low.r, t.low.g, t.low.b, t.low.a}}};
        p.t->CreateGradientStopCollection(st, 2, &gs);
        p.t->CreateLinearGradientBrush({{x, y + k.y}, {x, y + k.b()}}, gs.Get(), &g);
    }
    p.t->DrawTextLayout({x, y}, l, g ? (ID2D1Brush*)g.Get() : p.ink(t.c));
}
void type_at(Pic& p, const wstring& s, float x, float base, const Type& y) { // on a line; x is its left, middle or right end
    auto l = lay(s, y);
    if (!l || s.empty()) return;
    DWRITE_LINE_METRICS m{};
    UINT32 n = 0;
    l->GetLineMetrics(&m, 1, &n);
    Rc k = ink_of(l.Get());
    put(p, l.Get(), x - k.x - (y.align == CENTER ? k.w / 2 : y.align == RIGHT ? k.w : 0), base - m.baseline, y);
}
void type_mid(Pic& p, const wstring& s, float x, float middle, const Type& y) { type_at(p, s, x, middle + cap_of(y) * y.size / 2, y); } // digits and capitals: their middle is here
void type_in(Pic& p, const wstring& s, Rc r, Type y) { // as large as it gets, at most y.size, in the middle of the place by what is painted
    for (int i = 0; i < 2; ++i) {
        auto l = lay(s, y);
        if (!l || s.empty()) return;
        Rc k = ink_of(l.Get());
        float f = std::min({1.f, r.w / std::max(1.f, k.w), r.h / std::max(1.f, k.h)});
        if (!i && f < .999f) { y.size *= f * .995f; continue; }
        put(p, l.Get(), r.cx() - k.cx(), r.cy() - k.cy(), y);
        return;
    }
}

// ================================================================ the time in Arabic words
static const wchar_t* hours_ar[] = {L"الثانية عشرة", L"الواحدة", L"الثانية", L"الثالثة", L"الرابعة", L"الخامسة", L"السادسة", L"السابعة", L"الثامنة", L"التاسعة", L"العاشرة", L"الحادية عشرة"};
static wstring minutes_ar(int n) { // 1 to 59, counted with the feminine word for minute
    static const wchar_t* one[] = {L"", L"إحدى", L"اثنتان", L"ثلاث", L"أربع", L"خمس", L"ست", L"سبع", L"ثماني", L"تسع", L"عشر"};
    static const wchar_t* ten[] = {L"", L"", L"عشرون", L"ثلاثون", L"أربعون", L"خمسون"};
    if (n == 1) return L"ودقيقة";
    if (n == 2) return L"ودقيقتان";
    if (n <= 10) return wstring(L"و") + one[n] + L" دقائق";
    if (n < 20) return wstring(L"و") + (n == 12 ? L"اثنتا" : one[n - 10]) + L" عشرة دقيقة";
    return wstring(L"و") + (n % 10 ? wstring(n % 10 == 8 ? L"ثمانٍ" : one[n % 10]) + L" و" : L"") + ten[n / 10] + L" دقيقة";
}
void words_ar(int min, wstring& hour, wstring& rest) { // minutes after midnight
    int h = min / 60 % 12, m = min % 60;
    static const std::pair<int, const wchar_t*> said[] = {{0, L"تمامًا"}, {15, L"والربع"}, {20, L"والثلث"}, {25, L"والنصف إلا خمس دقائق"}, {30, L"والنصف"}, {35, L"والنصف وخمس دقائق"}, {40, L"إلا ثلثًا"}, {45, L"إلا ربعًا"}, {50, L"إلا عشر دقائق"}, {55, L"إلا خمس دقائق"}};
    rest.clear();
    for (auto& [at, w] : said) if (at == m) rest = w;
    if (m >= 40 && !rest.empty()) h = (h + 1) % 12; // a quarter to the next one
    if (rest.empty()) rest = minutes_ar(m);
    hour = hours_ar[h];
}
static const wchar_t* part_ar(int h) { return h < 4 ? L"بعد منتصف الليل" : h < 12 ? L"صباحًا" : h < 15 ? L"ظهرًا" : h < 18 ? L"عصرًا" : h < 21 ? L"مساءً" : L"ليلًا"; }
const wchar_t* words_font() { // the first two come with the Arabic fonts of Windows, the last one is on every PC
    wstring want = cfg.s("clock.font", L"auto");
    static std::map<wstring, const wchar_t*> had;
    auto [i, fresh] = had.try_emplace(want, L"Times New Roman");
    if (!fresh) return i->second;
    vector<const wchar_t*> v = {L"Aldhabi", L"Arabic Typesetting", L"Sakkal Majalla", L"Traditional Arabic"};
    if (want == L"nasta") v.insert(v.begin(), L"Urdu Typesetting");
    if (want == L"naskh") v = {L"Sakkal Majalla", L"Traditional Arabic", L"Simplified Arabic"};
    for (auto* f : v) if (font_there(f)) return i->second = f;
    return i->second;
}

// ================================================================ the cards
static const wchar_t *THIN = L"Segoe UI Variable Display", *BOLD = L"Segoe UI Black", *TEXT = L"Segoe UI Variable Display";
static const wchar_t* fam_of(const wchar_t* f) { static bool new_ = font_there(L"Segoe UI Variable Display"); return new_ || f == BOLD ? f : f == THIN ? L"Segoe UI Light" : L"Segoe UI"; } // Windows 10
static bool bare() { return cfg.b("clock.bare", false); }
bool clock_size(const wstring& k, SIZE& z) {
    if (k == L"hands") z = {330, 330};
    else if (k == L"thin") z = {560, 250};
    else if (k == L"bold") z = {330, 400};
    else if (k == L"words") z = {430, 290};
    else if (k == L"quiet") z = {360, 300};
    else return false;
    return true;
}
bool clock_second(const wstring& k) { return k == L"hands" && cfg.b("clock.sec", false); }
bool clock_own_glass(const wstring& k) { SIZE z; return clock_size(k, z) && (k == L"hands" || bare()); }

namespace { struct Look { Col text, dim, accent, low; float soft; }; } // what the letters look like
static Look look_now() {
    if (bare()) return {rgb(0xffffff, .97f), rgb(0xffffff, .86f), th.light ? mix(th.accent, rgb(0xffffff), .45f) : th.accent, {}, 1.5f};
    Look l{th.text, th.dim, th.accent, {}, 0};
    if (th.neon) l.text = mix(th.accent, rgb(0xffffff), .25f), l.low = rgb(0x3ad7ff);
    return l;
}
static vector<wstring> digits_of(const SYSTEMTIME& t) { // "9", "41"
    wstring s = clock_text(t.wHour * 60 + t.wMinute);
    vector<wstring> v(1);
    for (wchar_t c : s) if (iswdigit(c)) v.back() += c; else if (!v.back().empty() && v.size() < 2) v.push_back(L"");
    if (v.size() < 2) v.push_back(L"");
    return v;
}
static wstring date_of(const SYSTEMTIME& t, const wchar_t* f) { wchar_t b[96]{}; GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &t, f, b, 96, nullptr); return b; }
static void moon(Pic& p, float x, float y, float r, float age, Col lit, Col dark) { // age 0 to 1: new, half, full, half
    p.ell(x, y, r, r, dark);
    float a = age * 6.2831853f, k = cosf(a);
    vector<P2> v;
    const int N = 40;
    float side = age <= .5f ? 1.f : -1.f; // it grows from the right
    for (int i = 0; i <= N; ++i) { float f = i * 3.14159265f / N; v.push_back({x + side * r * sinf(f), y - r * cosf(f)}); }
    for (int i = N - 1; i > 0; --i) { float f = i * 3.14159265f / N; v.push_back({x + side * r * k * sinf(f), y - r * cosf(f)}); }
    if (age > .02f && age < .98f) p.shape(v, lit, false);
}
static void hands(Surface& u, Rc r, const SYSTEMTIME& t) {
    Look l = look_now();
    float R = r.w / 2, a = cfg.f("cards.glass", 1);
    bool b = bare() || a < .05f, sec = cfg.b("clock.sec", false);
    if (!b) u.glass(r, R);
    else u.fill(r, R, rgb(0, .18f)); // enough to be held with the mouse, and to be read
    u.pic(r, 200, [&](Pic& p) {
        for (int i = 0; i < 60; ++i) {
            float an = i * .10471976f, s = sinf(an), c = -cosf(an);
            bool big = i % 5 == 0;
            float o = 91, n = i % 15 == 0 ? 78.f : big ? 82.f : 88.f;
            p.line(100 + s * n, 100 + c * n, 100 + s * o, 100 + c * o, i % 15 == 0 ? 2.6f : big ? 1.8f : .8f, i % 15 == 0 ? l.text : fade(l.dim, big ? .9f : .55f));
        }
        type_mid(p, date_of(t, ar ? L"dddd" : L"dddd"), 100, 58, {fam_of(TEXT), 8.6f, 500, l.dim, CENTER, ar});
        type_mid(p, std::to_wstring(t.wDay), 100, 141, {fam_of(TEXT), 15, 600, l.accent, CENTER});
        auto hand = [&](float turn, float back, float len, float w, Col c) {
            float an = turn * 6.2831853f, s = sinf(an), k = -cosf(an);
            p.line(100 + 1 - s * back, 100 + 1.8f - k * back, 100 + 1 + s * len, 100 + 1.8f + k * len, w + 1.2f, rgb(0, .10f)); // its shadow
            p.line(100 - s * back, 100 - k * back, 100 + s * len, 100 + k * len, w, c);
        };
        float s_ = sec ? t.wSecond / 60.f : 0, m = (t.wMinute + s_) / 60, h = (t.wHour % 12 + t.wMinute / 60.f) / 12;
        if (th.neon && !bare()) p.glow(100, 100, 60, fade(th.accent, .22f));
        hand(h, 0, 47, 6.4f, l.text), hand(m, 0, 73, 4.2f, l.low.a > 0 ? l.low : l.text);
        if (sec) hand(s_, 16, 82, 1.5f, l.accent);
        p.ell(100, 100, 5.4f, 5.4f, l.accent), p.ell(100, 100, 2, 2, th.light && !bare() ? rgb(0xffffff) : rgb(0x101018));
    });
}
bool clock_card(Surface& u, const wstring& k, Rc r) {
    SIZE z;
    if (!clock_size(k, z)) return false;
    SYSTEMTIME t = today();
    Look l = look_now();
    if (k == L"hands") return hands(u, r, t), true;
    if (bare()) u.fill(r, 26 * th.radius, rgb(0, 1.4f / 255)); // what is quite clear does not feel the mouse
    auto d = digits_of(t);
    wstring both = date_of(t, ar ? L"dddd، d MMMM" : L"dddd, d MMMM"), hj = hijri_on() ? hijri_text(false) : L"";
    u.pic(r, r.w, [&](Pic& p) {
        float w = r.w, h = r.h, c = w / 2;
        if (k == L"thin") {
            Type y{fam_of(THIN), 206, 200, l.text, CENTER};
            y.low = l.low.a > 0 ? l.low : fade(l.text, .72f), y.soft = l.soft;
            if (th.neon && !bare()) p.glow(c, h * .42f, w * .42f, fade(th.accent, .16f));
            type_mid(p, d[0] + L":" + d[1], c, h * .43f, y);
            type_mid(p, hj.empty() ? both : both + L"  ·  " + hj, c, h - 34, {fam_of(TEXT), 19, 450, l.dim, CENTER, ar, {}, l.soft * .5f});
        } else if (k == L"bold") {
            Type y{BOLD, 186, 900, l.text, CENTER, false, {}, l.soft}, y2 = y;
            y2.c = l.accent;
            if (l.low.a > 0) y2.low = l.low;
            type_mid(p, d[0], c, h * .235f, y), type_mid(p, d[1], c, h * .62f, y2);
            type_mid(p, both, c, h - 30, {fam_of(TEXT), 16.5f, 550, l.dim, CENTER, ar, {}, l.soft * .5f});
        } else if (k == L"words") {
            wstring a, b;
            words_ar(t.wHour * 60 + t.wMinute, a, b);
            const wchar_t* f = words_font();
            type_mid(p, L"الساعة الآن", c, 36, {fam_of(TEXT), 15, 600, l.accent, CENTER, true, {}, l.soft * .5f});
            Type y{f, 150, 400, l.text, CENTER, true, l.low, l.soft};
            type_in(p, a, {34, 58, w - 68, 92}, y);
            y.size = 74, y.low = {}, y.c = l.low.a > 0 ? l.low : l.text;
            type_in(p, b, {34, 162, w - 68, 58}, y);
            wchar_t day[96]{};
            GetDateFormatEx(L"ar-JO", 0, &t, L"dddd، d MMMM", day, 96, nullptr);
            type_mid(p, wstring(part_ar(t.wHour)) + L"  ·  " + day, c, h - 32, {fam_of(TEXT), 16, 500, l.dim, CENTER, true, {}, l.soft * .5f});
        } else { // both dates, and the moon of the Hijri month
            Hijri q = hijri_of(t);
            float age = std::clamp((q.d - .5f) / 29.53f, 0.f, 1.f);
            Col lit = th.light && !bare() ? mix(rgb(0xe9b949), th.accent, .15f) : rgb(0xf6ecd2);
            p.glow(c, 58, 54, fade(lit, .20f)), moon(p, c, 58, 25, age, lit, fade(l.dim, .20f));
            type_mid(p, date_of(t, L"dddd"), c, 128, {fam_of(TEXT), 50, 300, l.text, CENTER, ar, l.low, l.soft});
            type_mid(p, date_of(t, L"d MMMM yyyy"), c, 180, {fam_of(TEXT), 20, 450, l.dim, CENTER, ar, {}, l.soft * .5f});
            p.rect({c - 18, 208, 36, 2}, fade(l.accent, .8f), 1);
            type_mid(p, fmt(L"%d ", q.d) + hijri_month(q.m) + fmt(L" %d", q.y), c, 240, {fam_of(TEXT), 20, 600, l.accent, CENTER, ar, {}, l.soft * .5f});
        }
    });
    return true;
}
void clock_rows(Surface&, Rows& s) {
    s.head(T(L"Large clocks", L"الساعات الكبيرة"));
    s.sw(T(L"Without glass behind them", L"بدون زجاج وراهم"), T(L"White letters right on the wallpaper", L"كتابة بيضا على الخلفية نفسها"), "clock.bare", false);
    s.sw(T(L"A hand for the seconds", L"عقرب للثواني"), T(L"On the clock with hands. It then moves once a second", L"على الساعة أم عقارب، وبتتحرك كل ثانية"), "clock.sec", false);
    s.pick(T(L"Letters of the clock in words", L"خط الساعة بالكلمات"), font_there(L"Aldhabi") ? L"" : T(L"Windows has more of them with the Arabic language pack", L"بيصير في أكثر لما تضيف اللغة العربية بالويندوز"), "clock.font", L"auto", {{L"auto", T(L"Flowing", L"انسيابي")}, {L"naskh", T(L"Naskh", L"نسخ")}, {L"nasta", T(L"Nastaliq", L"نستعليق")}}, 300);
}

bool selftest_clocks() {
    auto says = [](int h, int m, const wchar_t* a, const wchar_t* b) { wstring x, y; words_ar(h * 60 + m, x, y); return x == a && y == b; };
    bool ok = says(3, 0, L"الثالثة", L"تمامًا") && says(15, 15, L"الثالثة", L"والربع") && says(12, 45, L"الواحدة", L"إلا ربعًا") && says(23, 40, L"الثانية عشرة", L"إلا ثلثًا") && says(11, 50, L"الثانية عشرة", L"إلا عشر دقائق");
    ok &= says(0, 1, L"الثانية عشرة", L"ودقيقة") && says(10, 2, L"العاشرة", L"ودقيقتان") && says(9, 3, L"التاسعة", L"وثلاث دقائق") && says(9, 11, L"التاسعة", L"وإحدى عشرة دقيقة") && says(9, 12, L"التاسعة", L"واثنتا عشرة دقيقة");
    ok &= says(1, 18, L"الواحدة", L"وثماني عشرة دقيقة") && says(1, 28, L"الواحدة", L"وثمانٍ وعشرون دقيقة") && says(1, 41, L"الواحدة", L"وإحدى وأربعون دقيقة") && says(1, 52, L"الواحدة", L"واثنتان وخمسون دقيقة") && says(20, 25, L"الثامنة", L"والنصف إلا خمس دقائق");
    for (int i = 0; i < 1440; ++i) { wstring a, b; words_ar(i, a, b), ok &= !a.empty() && !b.empty(); }
    auto was = cfg.v;
    cfg.v["general.clock"] = L"24", ok &= digits_of({2027, 1, 0, 1, 15, 7}) == vector<wstring>{L"15", L"07"};
    cfg.v["general.clock"] = L"12", ok &= digits_of({2027, 1, 0, 1, 15, 7}) == vector<wstring>{L"3", L"07"} && digits_of({2027, 1, 0, 1, 0, 30}) == vector<wstring>{L"12", L"30"};
    cfg.v = was;
    return ok && font_there(L"Times New Roman") && !font_there(L"No Such Font 9");
}
