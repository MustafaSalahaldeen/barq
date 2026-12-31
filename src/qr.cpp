// QR codes made here, without any service: bytes, error correction M, every size there is. And the window that shows one.
#include "core.h"

struct Qr {
    int ver = 0, n = 0, mask = 0, level = 1; // level: 0 L, 1 M, 2 Q, 3 H; n: how many squares are in a row
    vector<uint8_t> m;            // 1 dark
    vector<uint8_t> fixed;        // the patterns every code of this size has
    bool at(int x, int y) const { return m[(size_t)y * n + x]; }
};
// Error correction M, by version: how many extra bytes a block has, and how many blocks there are
static const uint8_t extra_[41] = {0, 10, 16, 26, 18, 24, 16, 18, 22, 22, 26, 30, 22, 22, 24, 24, 28, 28, 26, 26, 26, 26, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28};
static const uint8_t blocks_[41] = {0, 1, 1, 1, 2, 2, 4, 4, 4, 5, 5, 5, 8, 9, 9, 10, 10, 11, 13, 14, 16, 17, 17, 18, 20, 21, 23, 25, 26, 28, 29, 31, 33, 35, 37, 38, 40, 43, 45, 47, 49};
// The other three, for the reader (qrread.cpp) and to test it: L, Q, H
static const uint8_t extra_o[3][41] = {
    {0, 7, 10, 15, 20, 26, 18, 20, 24, 30, 18, 20, 24, 26, 30, 22, 24, 28, 30, 28, 28, 28, 28, 30, 30, 26, 28, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30},
    {0, 13, 22, 18, 26, 18, 24, 18, 22, 20, 24, 28, 26, 24, 20, 30, 24, 28, 28, 26, 30, 28, 30, 30, 30, 30, 28, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30},
    {0, 17, 28, 22, 16, 22, 28, 26, 26, 24, 28, 24, 28, 22, 24, 24, 30, 28, 28, 26, 28, 30, 24, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30}};
static const uint8_t blocks_o[3][41] = {
    {0, 1, 1, 1, 1, 1, 2, 2, 2, 2, 4, 4, 4, 4, 4, 6, 6, 6, 6, 7, 8, 8, 9, 9, 10, 12, 12, 12, 13, 14, 15, 16, 17, 18, 19, 19, 20, 21, 22, 24, 25},
    {0, 1, 1, 2, 2, 4, 4, 6, 6, 8, 8, 8, 10, 12, 16, 12, 17, 16, 18, 21, 20, 23, 23, 25, 27, 29, 34, 34, 35, 38, 40, 43, 45, 48, 51, 53, 56, 59, 62, 65, 68},
    {0, 1, 1, 2, 4, 4, 4, 5, 6, 8, 8, 11, 11, 16, 16, 18, 16, 19, 21, 25, 25, 25, 34, 30, 32, 35, 37, 40, 42, 45, 48, 51, 54, 57, 60, 63, 66, 70, 74, 77, 81}};
void qr_blocks(int v, int level, int& extra, int& blocks) { int i = level == 0 ? 0 : level - 1; extra = level == 1 ? extra_[v] : extra_o[i][v], blocks = level == 1 ? blocks_[v] : blocks_o[i][v]; }
static int bytes_of(int v) { // all bytes of this size, data and correction
    int r = (16 * v + 128) * v + 64;
    if (v >= 2) { int a = v / 7 + 2; r -= (25 * a - 10) * a - 55; if (v >= 7) r -= 36; }
    return r / 8;
}
static int data_of(int v, int level = 1) { int e, b; qr_blocks(v, level, e, b); return bytes_of(v) - e * b; }

// ---------------------------------------------------------------- Reed and Solomon
static uint8_t mul(int a, int b) { int z = 0; for (int i = 7; i >= 0; --i) z = (z << 1) ^ ((z >> 7) * 0x11d), z ^= (b >> i & 1) * a; return (uint8_t)z; }
static vector<uint8_t> correct(const vector<uint8_t>& d, int n) {
    vector<uint8_t> g(n), r(n);
    g[n - 1] = 1;
    int root = 1;
    for (int i = 0; i < n; ++i, root = mul(root, 2)) for (int j = 0; j < n; ++j) { g[j] = mul(g[j], root); if (j + 1 < n) g[j] ^= g[j + 1]; }
    for (uint8_t b : d) { uint8_t f = b ^ r[0]; r.erase(r.begin()), r.push_back(0); for (int i = 0; i < n; ++i) r[i] ^= mul(g[i], f); }
    return r;
}

// ---------------------------------------------------------------- the squares
static bool flips(int k, int x, int y) {
    switch (k) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
    }
}
static vector<int> marks_at(int v) { // the middles of the small squares
    vector<int> o;
    if (v < 2) return o;
    int a = v / 7 + 2, step = v == 32 ? 26 : (v * 4 + a * 2 + 1) / (a * 2 - 2) * 2, last = v * 4 + 10;
    for (int i = 0; i < a - 1; ++i) o.insert(o.begin(), last - i * step);
    o.insert(o.begin(), 6);
    return o;
}
static int format_bits(int mask, int level = 1) {
    int d = (level == 0 ? 1 : level == 1 ? 0 : level == 2 ? 3 : 2) << 3 | mask, r = d;
    for (int i = 0; i < 10; ++i) r = (r << 1) ^ ((r >> 9) * 0x537);
    return (d << 10 | r) ^ 0x5412;
}
static int version_bits(int v) {
    int r = v;
    for (int i = 0; i < 12; ++i) r = (r << 1) ^ ((r >> 11) * 0x1f25);
    return v << 12 | r;
}
static void put(Qr& q, int x, int y, bool dark) { q.m[(size_t)y * q.n + x] = dark, q.fixed[(size_t)y * q.n + x] = 1; }
static void format_put(Qr& q, int mask) {
    int b = format_bits(mask, q.level), n = q.n;
    auto bit = [&](int i) { return (b >> i & 1) != 0; };
    for (int i = 0; i <= 5; ++i) put(q, 8, i, bit(i));
    put(q, 8, 7, bit(6)), put(q, 8, 8, bit(7)), put(q, 7, 8, bit(8));
    for (int i = 9; i < 15; ++i) put(q, 14 - i, 8, bit(i));
    for (int i = 0; i < 8; ++i) put(q, n - 1 - i, 8, bit(i));
    for (int i = 8; i < 15; ++i) put(q, 8, n - 15 + i, bit(i));
    put(q, 8, n - 8, true);
}
static void fixed_put(Qr& q) {
    int n = q.n;
    for (int i = 0; i < n; ++i) put(q, 6, i, i % 2 == 0), put(q, i, 6, i % 2 == 0);
    for (auto [cx, cy] : {std::pair{3, 3}, std::pair{n - 4, 3}, std::pair{3, n - 4}})
        for (int dy = -4; dy <= 4; ++dy) for (int dx = -4; dx <= 4; ++dx) {
            int x = cx + dx, y = cy + dy, d = std::max(std::abs(dx), std::abs(dy));
            if (x >= 0 && y >= 0 && x < n && y < n) put(q, x, y, d != 2 && d != 4);
        }
    auto a = marks_at(q.ver);
    for (size_t i = 0; i < a.size(); ++i) for (size_t j = 0; j < a.size(); ++j) {
        if ((!i && !j) || (!i && j + 1 == a.size()) || (i + 1 == a.size() && !j)) continue; // there are the large ones
        for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx) put(q, a[i] + dx, a[j] + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
    }
    format_put(q, 0);
    if (q.ver >= 7) for (int i = 0, b = version_bits(q.ver); i < 18; ++i) { int x = n - 11 + i % 3, y = i / 3; put(q, x, y, b >> i & 1), put(q, y, x, b >> i & 1); }
}
static void walk(const Qr& q, const std::function<void(int, int)>& f) { // the way the bits go, up and down in pairs from the right
    for (int r = q.n - 1; r >= 1; r -= 2) {
        if (r == 6) r = 5;
        for (int i = 0; i < q.n; ++i) for (int j = 0; j < 2; ++j) {
            int x = r - j, y = ((r + 1) & 2) == 0 ? q.n - 1 - i : i;
            if (!q.fixed[(size_t)y * q.n + x]) f(x, y);
        }
    }
}
static void turn(Qr& q, int mask) { for (int y = 0; y < q.n; ++y) for (int x = 0; x < q.n; ++x) if (!q.fixed[(size_t)y * q.n + x] && flips(mask, x, y)) q.m[(size_t)y * q.n + x] ^= 1; }
static int penalty(const Qr& q) { // how hard it is to read
    int n = q.n, sum = 0, dark = 0;
    for (int way = 0; way < 2; ++way) for (int y = 0; y < n; ++y) {
        auto at = [&](int i) { return i < 0 || i >= n ? false : way ? q.at(y, i) : q.at(i, y); };
        for (int x = 0, run = 0; x < n; ++x) {
            run = x && at(x) == at(x - 1) ? run + 1 : 1;
            if (run == 5) sum += 3; else if (run > 5) ++sum;
        }
        for (int x = -4; x + 7 <= n + 4; ++x) { // looks like one of the large corners, with room on one side
            static const bool like[7] = {1, 0, 1, 1, 1, 0, 1};
            bool same = x >= 0 && x + 7 <= n;
            for (int i = 0; i < 7 && same; ++i) same = at(x + i) == like[i];
            if (!same) continue;
            bool a = true, b = true;
            for (int i = 1; i <= 4; ++i) a &= !at(x - i), b &= !at(x + 6 + i);
            sum += (a + b) * 40;
        }
    }
    for (int y = 0; y + 1 < n; ++y) for (int x = 0; x + 1 < n; ++x) if (bool c = q.at(x, y); c == q.at(x + 1, y) && c == q.at(x, y + 1) && c == q.at(x + 1, y + 1)) sum += 3;
    for (uint8_t c : q.m) dark += c;
    int all = n * n, k = (std::abs(dark * 20 - all * 10) + all - 1) / all - 1;
    return sum + std::max(0, k) * 10;
}
static Qr qr_make(const string& t, int force = -1, int level = 1) { // force: this mask
    Qr q;
    q.level = level;
    int v = 1;
    auto bits_for = [&](int v) { return 4 + (v < 10 ? 8 : 16) + (int)t.size() * 8; };
    while (v <= 40 && bits_for(v) > data_of(v, level) * 8) ++v;
    if (v > 40 || t.empty()) return q;
    q.ver = v, q.n = 17 + 4 * v, q.m.assign((size_t)q.n * q.n, 0), q.fixed = q.m;
    vector<bool> bits;
    auto add = [&](int x, int n) { for (int i = n - 1; i >= 0; --i) bits.push_back(x >> i & 1); };
    int all = data_of(v, level) * 8;
    add(4, 4), add((int)t.size(), v < 10 ? 8 : 16);
    for (char c : t) add((uint8_t)c, 8);
    add(0, std::min(4, all - (int)bits.size())), add(0, (8 - (int)bits.size() % 8) % 8);
    for (int p = 0xec; (int)bits.size() < all; p ^= 0xec ^ 0x11) add(p, 8);
    vector<uint8_t> d(all / 8);
    for (size_t i = 0; i < bits.size(); ++i) d[i / 8] |= bits[i] << (7 - i % 8);
    // blocks, each with its correction, mixed so that a scratch does not hit one alone
    int nb, e, raw = bytes_of(v);
    qr_blocks(v, level, e, nb);
    int shorter = nb - raw % nb, len = raw / nb;
    vector<vector<uint8_t>> b, c;
    for (int i = 0, k = 0; i < nb; ++i) { int l = len - e + (i >= shorter); b.push_back({d.begin() + k, d.begin() + k + l}), c.push_back(correct(b.back(), e)), k += l; }
    vector<uint8_t> o;
    for (int i = 0; i <= len - e; ++i) for (auto& x : b) if (i < (int)x.size()) o.push_back(x[i]);
    for (int i = 0; i < e; ++i) for (auto& x : c) o.push_back(x[i]);
    fixed_put(q);
    size_t i = 0;
    walk(q, [&](int x, int y) { if (i < o.size() * 8) q.m[(size_t)y * q.n + x] = o[i / 8] >> (7 - i % 8) & 1, ++i; });
    int best = 1 << 30;
    for (int k = 0; k < 8 && force < 0; ++k) {
        turn(q, k), format_put(q, k);
        if (int p = penalty(q); p < best) best = p, q.mask = k;
        turn(q, k);
    }
    if (force >= 0) q.mask = force;
    turn(q, q.mask), format_put(q, q.mask);
    return q;
}
static string qr_read(const vector<uint8_t>& m, int n) { // reads one again, only to check the one above; nothing if a single square is wrong
    Qr q;
    q.ver = (n - 17) / 4, q.n = n, q.m.assign((size_t)n * n, 0), q.fixed = q.m;
    fixed_put(q);
    auto at = [&](int x, int y) { return m[(size_t)y * n + x]; };
    int f = 0;
    for (int i = 0; i < 8; ++i) f |= at(n - 1 - i, 8) << i;
    for (int i = 8; i < 15; ++i) f |= at(8, n - 15 + i) << i;
    int mask = -1;
    for (int k = 0; k < 8; ++k) if (format_bits(k) == f) mask = k;
    if (mask < 0) return "";
    format_put(q, mask);
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) if (q.fixed[(size_t)y * n + x] && q.at(x, y) != (at(x, y) != 0)) return "";
    vector<uint8_t> o(bytes_of(q.ver));
    size_t i = 0;
    walk(q, [&](int x, int y) { if (i < o.size() * 8) o[i / 8] |= (at(x, y) ^ (flips(mask, x, y) ? 1 : 0)) << (7 - i % 8), ++i; });
    int nb = blocks_[q.ver], e = extra_[q.ver], raw = (int)o.size(), shorter = nb - raw % nb, len = raw / nb;
    vector<vector<uint8_t>> b(nb);
    size_t k = 0;
    for (int j = 0; j <= len - e; ++j) for (int x = 0; x < nb; ++x) if (j < len - e || x >= shorter) b[x].push_back(o[k++]);
    for (int j = 0; j < e; ++j) for (int x = 0; x < nb; ++x) b[x].push_back(o[k++]);
    vector<uint8_t> d;
    for (auto& x : b) {
        for (int j = 0, a = 1; j < e; ++j, a = mul(a, 2)) { uint8_t s = 0; for (uint8_t c : x) s = mul(s, a) ^ c; if (s) return ""; } // every one of these sums is 0 when nothing is wrong
        d.insert(d.end(), x.begin(), x.end() - e);
    }
    size_t p = 0;
    auto take = [&](int c) { int v = 0; while (c--) v = v << 1 | (d[p / 8] >> (7 - p % 8) & 1), ++p; return v; };
    if (take(4) != 4) return "";
    int count = take(q.ver < 10 ? 8 : 16);
    string s;
    while (count-- && p + 8 <= d.size() * 8) s += (char)take(8);
    return s;
}

// for the reader (qrread.cpp)
int qr_bytes(int v) { return bytes_of(v); }
vector<int> qr_marks(int v) { return marks_at(v); }
bool qr_flips(int mask, int x, int y) { return flips(mask, x, y); }
int qr_format_bits(int mask, int level) { return format_bits(mask, level); }
void qr_fixed(int v, vector<uint8_t>& dark, vector<uint8_t>& fixed) { Qr q; q.ver = v, q.n = 17 + 4 * v, q.m.assign((size_t)q.n * q.n, 0), q.fixed = q.m, fixed_put(q), dark = std::move(q.m), fixed = std::move(q.fixed); }
bool qr_squares(const string& t, int level, int mask, vector<uint8_t>& m, int& n) { Qr q = qr_make(t, mask, level); m = std::move(q.m), n = q.n; return n > 0; }

static void plate(Surface& u, Rc c, const Qr& q) {
    u.fill(c, 14, rgb(0xffffff));
    if (!q.n) return;
    const float s = u.s, W = u.W(); // whole dots of the screen, so that every edge is sharp
    float dot = std::max(1.f, std::floor(c.w * s / (q.n + 8))) / s, size = q.n * dot, x0 = std::round((c.cx() - size / 2) * s) / s, y0 = std::round((c.cy() - size / 2) * s) / s;
    if (u.rtl) x0 = std::round((W - c.cx() - size / 2) * s) / s; // a mirrored code can not be read
    for (int y = 0; y < q.n; ++y) for (int x = 0; x < q.n;) {
        int e = x;
        while (e < q.n && q.at(e, y)) ++e;
        if (e == x) { ++x; continue; }
        float w = (e - x) * dot, X = x0 + x * dot;
        u.fill({u.rtl ? W - X - w : X, y0 + y * dot, w, dot}, 0, rgb(0x000000)), x = e;
    }
}
void qr_paint(Surface& u, Rc c, const string& t) { // the same for others, who paint it again and again
    static string had;
    static Qr q;
    if (t != had) had = t, q = qr_make(t);
    plate(u, c, q);
}

// ================================================================ the window
struct QrWin : Window {
    wstring t;
    Qr q;
    ULONGLONG told = 0; // when something was copied or saved
    wstring word;
    QrWin() { focusable = true, rtl = ar; }
    void closed() override;
    bool key(WPARAM k) override {
        bool ctrl = GetKeyState(VK_CONTROL) < 0;
        if (k == VK_ESCAPE) return hide(true), true;
        if (ctrl && k == 'C') return out(false), true;
        if (ctrl && k == 'S') return out(true), true;
        return false;
    }
    static vector<uint32_t> picture(const Qr& q, int dot, int& size) { // black on white, with the empty rim every reader needs
        size = (q.n + 8) * dot;
        vector<uint32_t> px((size_t)size * size, 0xffffffff);
        for (int y = 0; y < q.n * dot; ++y) for (int x = 0; x < q.n * dot; ++x) if (q.at(x / dot, y / dot)) px[(size_t)(y + 4 * dot) * size + x + 4 * dot] = 0xff000000;
        return px;
    }
    void say(const wchar_t* w) { word = w, told = GetTickCount64(), touch(), SetTimer(host, 213, 2600, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), touch_all(); }); }
    void out(bool save) {
        if (!q.n) return;
        int size, dot = std::max(4, 720 / (q.n + 8));
        auto px = picture(q, dot, size);
        string png = png_bytes(px, size, size);
        if (!save) return say(picture_copy(px, size, size, png) ? T(L"Copied", L"انتسخ") : T(L"The clipboard is busy", L"الحافظة مشغولة"));
        wstring f = shot_name(L" QR.png");
        say(!png.empty() && write_file(f, png) ? T(L"Saved with the screenshots", L"انحفظ مع لقطات الشاشة") : T(L"That folder can not be written to", L"ما قدرت أحفظ بهالمجلد"));
    }
    void paint() override {
        Rc r = Rc{0, 0, W(), H()}.in(12);
        shadow(r, 22 * th.radius, 12, .2f), glass(r, 22 * th.radius, .6f);
        hit(id("qrback"), r, [this](const Ev&) { drag(); }, DOWN);
        text(T(L"QR code", L"رمز QR"), {r.x + 20, r.y + 10, 200, 32}, 16, th.text, LEFT, 650);
        iconbtn(id("qrx"), {r.r() - 44, r.y + 10, 32, 32}, 0xE711, [this] { hide(true); }, T(L"Close  Esc", L"إغلاق  Esc"), 11);
        Rc c{r.x + 20, r.y + 50, r.w - 40, r.w - 40};
        plate(*this, c, q);
        if (!q.n) text(T(L"This is too long for a QR code", L"هاد أطول من إنه يصير QR"), c.in(20), 15, rgb(0x303038), CENTER, 600, TF_WRAP);
        bool news = GetTickCount64() - told < 2500;
        text(news ? word : t.substr(0, 300), {r.x + 22, c.b() + 6, r.w - 44, 38}, 12.5f, news ? th.accent : th.dim, CENTER, news ? 650 : 400, TF_WRAP);
        float bw = (r.w - 40 - 8) / 2, y = r.b() - 52;
        button(id("qrc"), {r.x + 20, y, bw, 38}, 0xE8C8, T(L"Copy", L"نسخ"), [this] { out(false); }, true);
        button(id("qrs"), {r.x + 28 + bw, y, bw, 38}, 0xE74E, T(L"Save", L"حفظ"), [this] { out(true); });
    }
};
static QrWin* win = nullptr;
void QrWin::closed() { dead = true; if (win == this) win = nullptr; }
void qr_open(const wstring& t) {
    wstring s = trim(t);
    if (s.empty()) return;
    panels_close();
    bool fresh = !win;
    if (fresh) win = new QrWin;
    win->t = s, win->q = qr_make(utf8(s)), win->told = 0;
    if (fresh) win->start(364, 500, L"QR"), win->show(true);
    win->touch(), activate(win->h);
}
bool is_link(const wstring& s) {
    if (s.size() < 4 || s.size() > 2300 || s.find_first_of(L" \t\r\n") != wstring::npos) return false;
    wstring l = lower(s);
    if (l.rfind(L"http://", 0) == 0 || l.rfind(L"https://", 0) == 0) return s.size() > 10;
    if (l.rfind(L"www.", 0) == 0) return l.find(L'.', 4) != wstring::npos;
    wstring h = l.substr(0, l.find_first_of(L"/?#"));
    size_t dot = h.find_last_of(L'.');
    if (dot == wstring::npos || !dot || dot + 1 >= h.size()) return false;
    for (wchar_t c : h) if (!iswalnum(c) && c != L'.' && c != L'-') return false;
    static const vector<wstring> ends = split(L"com,org,net,jo,io,dev,edu,gov,app,me,co,info,tv,gg,ps,sa,ae,eg,uk,de,ai,xyz,site,online,store", L',');
    return std::find(ends.begin(), ends.end(), h.substr(dot + 1)) != ends.end();
}
static wstring full_link(const wstring& s) { return s.find(L"://") != wstring::npos ? s : L"https://" + s; }
bool qr_typed(const wstring& typed, wstring& what, bool& link) { // "qr ..." or a link: what is to be shown
    wstring s = trim(typed), l = lower(s);
    link = false;
    if (l.rfind(L"qr ", 0) == 0) { what = trim(s.substr(3)); if (is_link(what)) what = full_link(what); return !what.empty(); }
    if (!is_link(s)) return false;
    what = full_link(s);
    return link = true;
}
#ifdef BARQ_PROF
Surface* demo_qr(int x, int y) {
    auto* w = new QrWin;
    w->create(false), w->s = 1, w->t = L"https://github.com", w->q = qr_make("https://github.com"), w->place(x, y, 364, 500);
    return w;
}
#endif

static uint64_t print_of(const Qr& q) { uint64_t h = 1469598103934665603ull; for (uint8_t c : q.m) h = (h ^ c) * 1099511628211ull; return h; }
bool selftest_qr() {
    // known from the standard
    bool ok = correct({32, 91, 11, 120, 209, 114, 220, 77, 67, 64, 236, 17, 236, 17, 236, 17}, 10) == vector<uint8_t>{196, 35, 39, 119, 235, 215, 231, 226, 93, 23};
    ok &= format_bits(0) == 0b101010000010010 && format_bits(5) == 0b100000011001110 && version_bits(7) == 0b000111110010010100 && version_bits(10) == 0b001010010011010011;
    ok &= data_of(1) == 16 && data_of(5) == 86 && data_of(10) == 216 && data_of(40) == 2334 && marks_at(7) == vector<int>{6, 22, 38} && marks_at(10) == vector<int>{6, 28, 50} && marks_at(32) == vector<int>{6, 34, 60, 86, 112, 138};
    // every size reads back as what went in, and a wrong square is noticed
    unsigned seed = 7;
    for (int v = 1; v <= 40; v += v < 12 ? 1 : 7) for (int k = v < 11 ? 0 : -1; k < (v < 11 ? 8 : 0); ++k) {
        string t((size_t)data_of(v) - (v < 10 ? 2 : 3), 0);
        for (auto& c : t) c = (char)((seed = seed * 1664525u + 1013904223u) >> 16);
        Qr q = qr_make(t, k);
        if (q.ver != v || (k >= 0 && q.mask != k) || qr_read(q.m, q.n) != t) return false;
        size_t i = q.m.size() / 2 + 3;
        q.m[i] ^= 1;
        if (qr_read(q.m, q.n) == t) return false;
    }
    ok &= !qr_make(string(3000, 'x')).n && !qr_make("").n;
    // the same squares as another program makes (qrcode-terminal, for each of the eight masks)
    static const struct { const char* t; int ver; uint64_t p[8]; } known[] = {
        {"https://a.jo", 1, {0x788ef5217bb7c873ull, 0x4b09bca189c2de21ull, 0xdf96cb1bb899d27dull, 0x93950165ecadba4full, 0xade9cb686f2eb325ull, 0x631e1281461d3e97ull, 0x892730f7df3a41d3ull, 0xf1a7603f0b354975ull}},
        {"https://github.com", 2, {0xa3edc408bfea4defull, 0x600987486c5955b5ull, 0x24867b33b4572d39ull, 0xdbd4d91112a83cefull, 0x1c64ad081a689565ull, 0x986e72d67bb63228ull, 0xf09e750abd250f73ull, 0x8669cc15852ec905ull}},
        {"https://www.example.org/a/long/link?with=parameters&more=of+them&number=1234567890", 5, {0x40cd4dca325e5429ull, 0x2145766bed9208a7ull, 0x184e21d828460cbfull, 0xdc2cb94f65546205ull, 0x734584d312ec9983ull, 0x21f6c21506ba2fb2ull, 0x9b1ce6de57afdab9ull, 0xfe611ab6924782e7ull}},
        {"https://www.example.org/abcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghij", 7, {0x45b29437e164d359ull, 0x2a17dccb7507ad8aull, 0x62552d167f133177ull, 0x1462aebf8de7199dull, 0xe9635be5a123f667ull, 0x2ac283649c9bff49ull, 0xefed35c9a5b3d971ull, 0x27d6a5032954d0a7ull}},
        {"https://www.example.org/012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789", 10, {0x5120cbc572e630abull, 0x9fa941e45c5b7050ull, 0x33691d227ca32601ull, 0x79091ff4f5bc52cbull, 0x5e191ef65a7f0709ull, 0x54adae89ac0a2ca3ull, 0xea9b81acf779824full, 0xecbdcff83c0f589dull}},
        {"https://www.example.org/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/QrCode-14/", 14, {0x84bc125a89d12f1full, 0x8a1d99183c039770ull, 0xbcb777447bf33939ull, 0x53b4558d6108e857ull, 0xeb459bc5f3568bafull, 0x65c2c70c7242d048ull, 0x4eb33248f24239c7ull, 0x773f37fb92b454c9ull}},
    };
    for (auto& w : known) for (int k = 0; k < 8; ++k) {
        Qr q = qr_make(w.t, k);
        if (q.ver != w.ver || print_of(q) != w.p[k]) {
            ok = false;
#ifdef BARQ_PROF
            wprintf(L"  qr: version %d mask %d is not as known\n", w.ver, k);
#endif
        }
    }
    wstring s;
    bool l;
    ok &= is_link(L"https://a.jo/x?y=1") && is_link(L"github.com/x") && is_link(L"www.example.org") && !is_link(L"notes.txt") && !is_link(L"5.5") && !is_link(L"hello there.com x") && !is_link(L"مرحبا");
    ok &= qr_typed(L"github.com", s, l) && l && s == L"https://github.com" && qr_typed(L"QR مرحبا", s, l) && !l && s == L"مرحبا" && !qr_typed(L"qr", s, l) && !qr_typed(L"notepad", s, l);
    return ok;
}
