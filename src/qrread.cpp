// Reads QR codes from a picture of the screen, with nothing but what is here: every size, every correction level, turned, mirrored,
// a little tilted or blurred, light on dark. What comes out may have been written by anybody: it is shown whole, and nothing is
// opened, dialled or connected by itself.
#include "core.h"

// ================================================================ Reed and Solomon, the other way round
namespace {
struct Field { uint8_t e[512]{}; int l[256]{}; Field() { int x = 1; for (int i = 0; i < 255; ++i) e[i] = e[i + 255] = (uint8_t)x, l[x] = i, x = x << 1 ^ (x >> 7) * 0x11d; } };
}
static const Field gf;
static uint8_t mul(uint8_t a, uint8_t b) { return a && b ? gf.e[gf.l[a] + gf.l[b]] : 0; }
static uint8_t inv(uint8_t a) { return gf.e[255 - gf.l[a]]; }
// d: data and n extra bytes. How many bytes were wrong and are right now; -1: too many. most: more than that is not believed.
static int repair(vector<uint8_t>& d, int n, int most) {
    const int len = (int)d.size();
    auto sums = [&](vector<uint8_t>& s) { bool any = false; for (int i = 0; i < n; ++i) { uint8_t v = 0; for (uint8_t c : d) v = mul(v, gf.e[i]) ^ c; s[i] = v, any |= v != 0; } return any; };
    vector<uint8_t> s(n), c(n + 1), b(n + 1), t;
    if (n < 2 || len <= n || len > 255) return -1;
    if (!sums(s)) return 0;
    c[0] = b[0] = 1;
    int L = 0, m = 1;
    uint8_t bb = 1;
    for (int k = 0; k < n; ++k) { // Berlekamp and Massey
        uint8_t dd = s[k];
        for (int i = 1; i <= L; ++i) dd ^= mul(c[i], s[k - i]);
        if (!dd) { ++m; continue; }
        t = c;
        uint8_t q = mul(dd, inv(bb));
        for (int i = 0; i + m <= n; ++i) c[i + m] ^= mul(q, b[i]);
        if (2 * L <= k) L = k + 1 - L, b = t, bb = dd, m = 1; else ++m;
    }
    if (L < 1 || L > most) return -1;
    vector<uint8_t> o(n); // the sizes of the mistakes
    for (int i = 0; i < n; ++i) for (int j = 0; j <= std::min(i, L); ++j) o[i] ^= mul(c[j], s[i - j]);
    int found = 0;
    for (int p = 0; p < len; ++p) { // p counted from the end
        uint8_t x = gf.e[(255 - p) % 255], v = 0, w = 0, z = 0;
        for (int i = L; i >= 0; --i) v = mul(v, x) ^ c[i];
        if (v) continue;
        for (int i = n - 1; i >= 0; --i) w = mul(w, x) ^ o[i];
        uint8_t x2 = mul(x, x), y = 1;
        for (int i = 1; i <= L; i += 2) z ^= mul(c[i], y), y = mul(y, x2);
        if (!z || ++found > L) return -1;
        d[len - 1 - p] ^= mul(gf.e[p], mul(w, inv(z)));
    }
    return found == L && !sums(s) ? L : -1;
}

// ================================================================ what the bytes say
namespace {
struct Bits { // never beyond the end
    const vector<uint8_t>& d;
    size_t p = 0;
    bool bad = false;
    explicit Bits(const vector<uint8_t>& x) : d(x) {}
    size_t left() const { return d.size() * 8 - p; }
    int take(int n) { if ((size_t)n > left()) { bad = true; return 0; } int v = 0; while (n--) v = v << 1 | (d[p / 8] >> (7 - p % 8) & 1), ++p; return v; }
};
}
static wstring from(const string& b, UINT cp, DWORD flags = 0) {
    int n = b.empty() ? 0 : MultiByteToWideChar(cp, flags, b.data(), (int)b.size(), nullptr, 0);
    wstring o(std::max(0, n), 0);
    if (n > 0) MultiByteToWideChar(cp, flags, b.data(), (int)b.size(), o.data(), n);
    return o;
}
static wstring letters(const string& b, int eci) { // eci: what the code says about its letters, -1: nothing
    if (b.empty()) return L"";
    if (eci == 25) { wstring o; for (size_t i = 0; i + 1 < b.size(); i += 2) o += (wchar_t)((uint8_t)b[i] << 8 | (uint8_t)b[i + 1]); return o; }
    if (eci == 20) return from(b, 932);
    if (eci >= 21 && eci <= 24) { static const UINT c[] = {1250, 1251, 1252, 1256}; return from(b, c[eci - 21]); }
    if (eci >= 4 && eci <= 18 && eci != 14) if (auto o = from(b, 28588 + eci); !o.empty()) return o;
    if (eci == 28 || eci == 29 || eci == 30) return from(b, eci == 28 ? 950 : eci == 29 ? 936 : 949);
    if (auto o = from(b, CP_UTF8, MB_ERR_INVALID_CHARS); !o.empty()) return o; // also where it says Latin: many makers are wrong about it
    return from(b, 1252);
}
static bool spell(const vector<uint8_t>& d, int ver, QrText& o) {
    static const char al[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";
    Bits b(d);
    string raw;
    int eci = -1, g = ver < 10 ? 0 : ver < 27 ? 1 : 2;
    bool fnc = false;
    auto flush = [&] { o.text += letters(raw, eci), raw.clear(); };
    while (b.left() >= 4) {
        int mode = b.take(4);
        if (!mode) break;
        if (mode == 1) {
            int n = b.take(10 + 2 * g);
            for (; n > 0 && !b.bad; n -= 3) {
                int k = std::min(n, 3), v = b.take(k == 3 ? 10 : k == 2 ? 7 : 4);
                if (v >= (k == 3 ? 1000 : k == 2 ? 100 : 10)) return false;
                for (int q = k == 3 ? 100 : k == 2 ? 10 : 1; q; q /= 10) raw += (char)('0' + v / q % 10);
            }
        } else if (mode == 2) {
            int n = b.take(9 + 2 * g);
            string s;
            for (; n > 0 && !b.bad; n -= 2) {
                int v = b.take(n > 1 ? 11 : 6);
                if (v >= (n > 1 ? 45 * 45 : 45)) return false;
                if (n > 1) s += al[v / 45];
                s += al[v % 45];
            }
            if (fnc) for (size_t i = 0; i < s.size(); ++i) if (s[i] == '%') { if (i + 1 < s.size() && s[i + 1] == '%') s.erase(i, 1); else s[i] = 0x1d; }
            raw += s;
        } else if (mode == 4) {
            int n = b.take(g ? 16 : 8);
            if ((size_t)n * 8 > b.left()) return false;
            while (n-- > 0) raw += (char)b.take(8);
        } else if (mode == 8) {
            int n = b.take(8 + 2 * g);
            if ((size_t)n * 13 > b.left()) return false;
            flush();
            string s;
            while (n-- > 0) { int v = b.take(13); v = v / 0xc0 << 8 | v % 0xc0, v += v < 0x1f00 ? 0x8140 : 0xc140, s += (char)(v >> 8), s += (char)v; }
            o.text += from(s, 932);
        } else if (mode == 7) {
            int v = b.take(8);
            v = !(v & 0x80) ? v : (v & 0xc0) == 0x80 ? (v & 0x3f) << 8 | b.take(8) : (v & 0xe0) == 0xc0 ? (v & 0x1f) << 16 | b.take(16) : -2;
            if (v < 0) return false;
            flush(), eci = v;
        } else if (mode == 3) o.part = b.take(4), o.parts = b.take(4) + 1, b.take(8);
        else if (mode == 5) fnc = true;
        else if (mode == 9) fnc = true, b.take(8);
        else return false;
        if (b.bad) return false;
    }
    flush();
    return !o.text.empty();
}

// ================================================================ from squares to bytes. m: n in a row, 1 dark
static int ones(unsigned v) { int n = 0; for (; v; v &= v - 1) ++n; return n; }
static bool decode(const vector<uint8_t>& m, int n, QrText& o) {
    if (n < 21 || n > 177 || (n - 17) % 4 || m.size() != (size_t)n * n) return false;
    int ver = (n - 17) / 4, a = 0, b = 0, mask = 0, level = 0, best = 99;
    auto at = [&](int x, int y) -> int { return m[(size_t)y * n + x]; };
    for (int i = 0; i <= 5; ++i) a |= at(8, i) << i;
    a |= at(8, 7) << 6 | at(8, 8) << 7 | at(7, 8) << 8;
    for (int i = 9; i < 15; ++i) a |= at(14 - i, 8) << i;
    for (int i = 0; i < 8; ++i) b |= at(n - 1 - i, 8) << i;
    for (int i = 8; i < 15; ++i) b |= at(8, n - 15 + i) << i;
    for (int l = 0; l < 4; ++l) for (int k = 0; k < 8; ++k) { int f = qr_format_bits(k, l), d = std::min(ones(f ^ a), ones(f ^ b)); if (d < best) best = d, mask = k, level = l; }
    if (best > 3) return false;
    // The patterns of one size, kept: the same one is tried a few times
    static thread_local int had = 0;
    static thread_local vector<uint8_t> dark, fixed;

    if (had != ver) qr_fixed(ver, dark, fixed), had = ver;
    vector<uint8_t> raw(qr_bytes(ver));
    size_t i = 0, all = raw.size() * 8;
    for (int r = n - 1; r >= 1; r -= 2) {
        if (r == 6) r = 5;
        for (int k = 0; k < n; ++k) for (int j = 0; j < 2; ++j) {
            int x = r - j, y = ((r + 1) & 2) == 0 ? n - 1 - k : k;
            if (fixed[(size_t)y * n + x]) continue;
            if (i < all) raw[i / 8] |= (at(x, y) ^ (qr_flips(mask, x, y) ? 1 : 0)) << (7 - i % 8);
            ++i;
        }
    }
    int e, nb;
    qr_blocks(ver, level, e, nb);
    int shorter = nb - (int)raw.size() % nb, len = (int)raw.size() / nb;
    vector<vector<uint8_t>> bl(nb);
    size_t k = 0;
    for (int j = 0; j <= len - e; ++j) for (int x = 0; x < nb; ++x) if (j < len - e || x >= shorter) bl[x].push_back(raw[k++]);
    for (int j = 0; j < e; ++j) for (int x = 0; x < nb; ++x) bl[x].push_back(raw[k++]);
    int most = (e - (ver == 1 ? level == 0 ? 3 : level == 1 ? 2 : 1 : ver == 2 && !level ? 2 : ver == 3 && !level ? 1 : 0)) / 2; // the smallest ones keep some of it to notice mistakes
    vector<uint8_t> d;
    o = {};
    for (auto& x : bl) { int f = repair(x, e, most); if (f < 0) return false; o.fixed += f, d.insert(d.end(), x.begin(), x.end() - e); }
    o.ver = ver, o.level = level;
    return spell(d, ver, o);
}

// ================================================================ finding them
namespace {
struct Gray { int w = 0, h = 0; vector<uint8_t> g; };
struct Eye { float x, y, m; int hits; }; // the middle of one of the large corners; m: a square, measured along the row
struct Map { double a[8]{1, 0, 0, 0, 1, 0, 0, 0}; P2 at(double x, double y) const { double z = a[6] * x + a[7] * y + 1; return {(float)((a[0] * x + a[1] * y + a[2]) / z), (float)((a[3] * x + a[4] * y + a[5]) / z)}; } };
}
static Gray half(const Gray& a) {
    Gray o{a.w / 2, a.h / 2};
    o.g.resize((size_t)o.w * o.h);
    for (int y = 0; y < o.h; ++y) { auto *p = &a.g[(size_t)y * 2 * a.w], *q = p + a.w; for (int x = 0; x < o.w; ++x) o.g[(size_t)y * o.w + x] = (uint8_t)((p[x * 2] + p[x * 2 + 1] + q[x * 2] + q[x * 2 + 1] + 2) / 4); }
    return o;
}
static float look(const Gray& g, float x, float y) { // between the dots
    x = std::clamp(x - .5f, 0.f, g.w - 1.001f), y = std::clamp(y - .5f, 0.f, g.h - 1.001f);
    int a = (int)x, b = (int)y;
    float fx = x - a, fy = y - b;
    const uint8_t *p = &g.g[(size_t)b * g.w + a], *q = p + g.w;
    return (p[0] * (1 - fx) + p[1] * fx) * (1 - fy) + (q[0] * (1 - fx) + q[1] * fx) * fy;
}
static Gray twice(const Gray& a) {
    Gray o{a.w * 2, a.h * 2};
    o.g.resize((size_t)o.w * o.h);
    for (int y = 0; y < o.h; ++y) for (int x = 0; x < o.w; ++x) o.g[(size_t)y * o.w + x] = (uint8_t)(look(a, (x + .5f) / 2, (y + .5f) / 2) + .5f);
    return o;
}
static vector<uint8_t> darks(const Gray& a, bool local, bool other) { // 1 where it is dark; other: where it is light
    vector<uint8_t> o((size_t)a.w * a.h);
    if (!local) { // one border for all: the one that parts the two heaps best
        double n[256]{}, all = (double)a.g.size(), sum = 0, w = 0, s = 0, best = -1;
        for (uint8_t v : a.g) ++n[v];
        for (int i = 0; i < 256; ++i) sum += i * n[i];
        int at = 127;
        for (int i = 0; i < 255; ++i) {
            w += n[i], s += i * n[i];
            if (w <= 0 || w >= all) continue;
            double d = s / w - (sum - s) / (all - w), v = w * (all - w) * d * d;
            if (v > best) best = v, at = i;
        }
        for (size_t i = 0; i < o.size(); ++i) o[i] = (a.g[i] <= at) != other;
        return o;
    }
    int r = std::clamp(std::max(a.w, a.h) / 16, 12, 90); // darker than what is around it
    vector<uint32_t> col(a.w), run((size_t)a.w + 1);
    auto line = [&](int y, int k) { auto* p = &a.g[(size_t)y * a.w]; for (int x = 0; x < a.w; ++x) col[x] += k * p[x]; };
    for (int y = 0; y < std::min(r, a.h); ++y) line(y, 1);
    for (int y = 0; y < a.h; ++y) {
        if (y + r < a.h) line(y + r, 1);
        if (y - r - 1 >= 0) line(y - r - 1, -1);
        int rows = std::min(a.h - 1, y + r) - std::max(0, y - r) + 1;
        for (int x = 0; x < a.w; ++x) run[x + 1] = run[x] + col[x];
        for (int x = 0; x < a.w; ++x) {
            int l = std::max(0, x - r), e = std::min(a.w, x + r + 1), m = (int)((run[e] - run[l]) / (uint32_t)((e - l) * rows)), v = a.g[(size_t)y * a.w + x];
            o[(size_t)y * a.w + x] = other ? v > m + 4 : v < m - 4;
        }
    }
    return o;
}
static bool like_eye(const int* c) { // one, one, three, one, one
    int all = 0;
    for (int i = 0; i < 5; ++i) { if (!c[i]) return false; all += c[i]; }
    if (all < 7) return false;
    float m = all / 7.f, v = m * .55f + .3f;
    return std::abs(c[0] - m) < v && std::abs(c[1] - m) < v && std::abs(c[3] - m) < v && std::abs(c[4] - m) < v && std::abs(c[2] - 3 * m) < 3 * v;
}
static float across(const vector<uint8_t>& b, int w, int h, int x, int y, bool down, int most, int& all) { // the middle, seen the other way; -1: it is none
    auto at = [&](int i) { return down ? b[(size_t)i * w + x] : b[(size_t)y * w + i]; };
    int size = down ? h : w, s = down ? y : x, c[5]{}, i = s;
    if (!at(s)) return -1;
    for (; i >= 0 && at(i) && c[2] <= most; --i) ++c[2];
    for (; i >= 0 && !at(i) && c[1] <= most; --i) ++c[1];
    for (; i >= 0 && at(i) && c[0] <= most; --i) ++c[0];
    int j = s + 1;
    for (; j < size && at(j) && c[2] <= most; ++j) ++c[2];
    int end = j;
    for (; j < size && !at(j) && c[3] <= most; ++j) ++c[3];
    for (; j < size && at(j) && c[4] <= most; ++j) ++c[4];
    if (!like_eye(c)) return -1;
    all = c[0] + c[1] + c[2] + c[3] + c[4];
    return end - c[2] / 2.f;
}
static vector<Eye> eyes(const vector<uint8_t>& b, int w, int h) {
    vector<Eye> v;
    for (int y = 0; y < h; ++y) {
        auto* p = &b[(size_t)y * w];
        int c[5]{}, n = 0; // the last five runs; the newest is c[4]
        for (int x = 0; x < w;) {
            int e = x;
            while (e < w && p[e] == p[x]) ++e;
            c[0] = c[1], c[1] = c[2], c[2] = c[3], c[3] = c[4], c[4] = e - x, ++n;
            if (p[x] && n >= 5 && like_eye(c)) {
                int all = e - (x - c[0] - c[1] - c[2] - c[3]), tall = 0, wide_ = 0;
                float cx = x - c[3] - c[2] / 2.f, cy = across(b, w, h, (int)cx, y, true, all, tall);
                if (cy >= 0 && std::abs(tall - all) * 5 < all * 2) if (float c2 = across(b, w, h, (int)cx, std::min(h - 1, (int)cy), false, all, wide_); c2 >= 0) {
                    cx = c2;
                    float m = (tall + wide_) / 14.f;
                    bool had = false;
                    for (auto& q : v) if (std::abs(q.x - cx) <= m * 1.5f && std::abs(q.y - cy) <= m * 1.5f && std::abs(q.m - m) < m * .5f + 1) {
                        float k = (float)q.hits;
                        q.x = (q.x * k + cx) / (k + 1), q.y = (q.y * k + cy) / (k + 1), q.m = (q.m * k + m) / (k + 1), ++q.hits, had = true;
                        break;
                    }
                    if (!had && v.size() < 3000) v.push_back({cx, cy, m, 1});
                }
            }
            x = e;
        }
    }
    std::erase_if(v, [](auto& e) { return e.hits < 2; });
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.hits > b.hits; });
    if (v.size() > 60) v.resize(60);
    return v;
}
static bool map_of(const P2* s, const P2* d, Map& o) { // four points to four points
    double m[8][9];
    for (int i = 0; i < 4; ++i) {
        double x = s[i].x, y = s[i].y, u = d[i].x, v = d[i].y, r[2][9] = {{x, y, 1, 0, 0, 0, -u * x, -u * y, u}, {0, 0, 0, x, y, 1, -v * x, -v * y, v}};
        memcpy(m[i * 2], r, sizeof r);
    }
    for (int i = 0; i < 8; ++i) {
        int p = i;
        for (int j = i + 1; j < 8; ++j) if (std::abs(m[j][i]) > std::abs(m[p][i])) p = j;
        if (std::abs(m[p][i]) < 1e-9) return false;
        if (p != i) for (int k = 0; k < 9; ++k) std::swap(m[p][k], m[i][k]);
        for (int j = 0; j < 8; ++j) if (j != i) { double f = m[j][i] / m[i][i]; for (int k = i; k < 9; ++k) m[j][k] -= f * m[i][k]; }
    }
    for (int i = 0; i < 8; ++i) o.a[i] = m[i][8] / m[i][i];
    return true;
}
static bool read_squares(const Gray& g, const Map& t, int n, bool other, QrText& o) {
    vector<float> v((size_t)n * n), u;
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
        float s = 0;
        static const float d[5][2] = {{.5f, .5f}, {.32f, .5f}, {.68f, .5f}, {.5f, .32f}, {.5f, .68f}};
        for (auto& k : d) { P2 p = t.at(x + k[0], y + k[1]); if (!(std::abs(p.x) < 1e6f && std::abs(p.y) < 1e6f)) return false; s += look(g, p.x, p.y); }
        v[(size_t)y * n + x] = other ? 255 - s / 5 : s / 5;
    }
    vector<uint8_t> m((size_t)n * n), r = m;
    for (float sharp : {0.f, .12f, .22f}) {
        u = v;
        if (sharp > 0) for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) { // what ran over from the ones beside it goes back
            auto at = [&](int a, int b) { return a < 0 || b < 0 || a >= n || b >= n ? 255.f : v[(size_t)b * n + a]; };
            u[(size_t)y * n + x] = v[(size_t)y * n + x] * (1 + 4 * sharp) - sharp * (at(x - 1, y) + at(x + 1, y) + at(x, y - 1) + at(x, y + 1));
        }
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) { // against the darkest and the lightest around it
            float lo = 1e9f, hi = -1e9f;
            for (int b = std::max(0, y - 4); b <= std::min(n - 1, y + 4); ++b) for (int a = std::max(0, x - 4); a <= std::min(n - 1, x + 4); ++a) lo = std::min(lo, u[(size_t)b * n + a]), hi = std::max(hi, u[(size_t)b * n + a]);
            m[(size_t)y * n + x] = u[(size_t)y * n + x] < (lo + hi) / 2;
        }
        if (decode(m, n, o)) return true;
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) r[(size_t)x * n + y] = m[(size_t)y * n + x]; // seen in a mirror
        if (decode(r, n, o)) return true;
    }
    return false;
}
static bool try_three(const Gray& g, Eye a, Eye b, Eye c, bool other, QrText& o) { // a: the corner between the two others
    if ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) < 0) std::swap(b, c);
    auto square = [](Eye& p, Eye& q) { // along a line that leans, the row crosses more of a square than there is
        float dx = q.x - p.x, dy = q.y - p.y, l = std::hypot(dx, dy);
        return l / ((p.m + q.m) / 2 * std::max(std::abs(dx), std::abs(dy)) / l);
    };
    float guess = (square(a, b) + square(a, c)) / 2 + 7;
    int mid = (int)std::lround((guess - 17) / 4), reach = 1 + mid / 9;
    vector<std::pair<float, int>> sizes;
    auto plain = [&](int n) { float k = n - 7.f; Map t; t.a[0] = (b.x - a.x) / k, t.a[3] = (b.y - a.y) / k, t.a[1] = (c.x - a.x) / k, t.a[4] = (c.y - a.y) / k, t.a[2] = a.x - 3.5 * (t.a[0] + t.a[1]), t.a[5] = a.y - 3.5 * (t.a[3] + t.a[4]); return t; };
    auto val = [&](const Map& t, double x, double y) { P2 p = t.at(x, y); float v = look(g, p.x, p.y); return other ? 255 - v : v; };
    for (int v = std::max(1, mid - reach); v <= std::min(40, mid + reach); ++v) { // the dotted lines between the corners tell the size
        int n = 17 + 4 * v, good = 0, all = 0;
        Map t = plain(n);
        for (int way = 0; way < 2; ++way) for (int i = 8; i < n - 9; ++i) { float p = way ? val(t, 6.5, i + .5) : val(t, i + .5, 6.5), q = way ? val(t, 6.5, i + 1.5) : val(t, i + 1.5, 6.5); good += i % 2 ? p > q + 6 : p + 6 < q, ++all; }
        if (all && good > all * .6f) sizes.push_back({-(float)good / all, v});
    }
    std::sort(sizes.begin(), sizes.end());
    if (sizes.size() > 3) sizes.resize(3);
    for (auto [s, v] : sizes) {
        int n = 17 + 4 * v;
        Map t = plain(n), t2;
        if (v >= 2) { // a tilted one: the last small square says how much
            float best = 0;
            P2 at{}, p0{n - 6.5f, n - 6.5f};
            auto fit = [&](float dx, float dy) {
                float l = 0, d = 0, lo = 1e9f, hi = 0;
                for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x) { float q = val(t, p0.x + dx + x, p0.y + dy + y); if (std::max(std::abs(x), std::abs(y)) == 1) l += q, lo = std::min(lo, q); else d += q, hi = std::max(hi, q); }
                return (l / 8 - d / 17 + (lo - hi) * .5f) / (1 + .02f * std::hypot(dx, dy));
            };
            float far_ = std::clamp(n * .12f, 3.f, 12.f);
            best = 20;
            bool any = false;
            for (float y = -far_; y <= far_; y += .5f) for (float x = -far_; x <= far_; x += .5f) if (float f = fit(x, y); f > best) best = f, at = {x, y}, any = true;
            P2 base = at;
            if (any) for (float y = -.375f; y <= .4f; y += .125f) for (float x = -.375f; x <= .4f; x += .125f) if (float f = fit(base.x + x, base.y + y); f > best) best = f, at = {base.x + x, base.y + y};
            if (any) {
                P2 from_[4] = {{3.5f, 3.5f}, {n - 3.5f, 3.5f}, {3.5f, n - 3.5f}, p0}, to_[4] = {{a.x, a.y}, {b.x, b.y}, {c.x, c.y}, t.at(p0.x + at.x, p0.y + at.y)};
                if (map_of(from_, to_, t2) && read_squares(g, t2, n, other, o)) return true;
            }
        }
        if (read_squares(g, t, n, other, o)) return true;
    }
    return false;
}
static void find_in(const Gray& g, bool local, bool other, vector<QrText>& out) {
    auto b = darks(g, local, other);
    auto e = eyes(b, g.w, g.h);
    vector<uint8_t>().swap(b);
    struct Three { float bad; int a, b, c; };
    vector<Three> v;
    const int n = (int)e.size();
    for (int a = 0; a < n; ++a) for (int i = 0; i < n; ++i) for (int j = i + 1; j < n; ++j) {
        if (i == a || j == a) continue;
        float ux = e[i].x - e[a].x, uy = e[i].y - e[a].y, vx = e[j].x - e[a].x, vy = e[j].y - e[a].y, lu = std::hypot(ux, uy), lv = std::hypot(vx, vy);
        float ms = std::min({e[a].m, e[i].m, e[j].m}), mb = std::max({e[a].m, e[i].m, e[j].m});
        if (mb > ms * 1.6f + .7f || std::min(lu, lv) < ms * 8 || std::max(lu, lv) > mb * 185) continue;
        float r = std::max(lu, lv) / std::min(lu, lv) - 1, c = std::abs(ux * vx + uy * vy) / (lu * lv);
        if (r > .5f || c > .4f) continue;
        v.push_back({r * 2 + c * 2 + (mb / ms - 1) - .002f * std::min(60, e[a].hits + e[i].hits + e[j].hits), a, i, j});
    }
    std::sort(v.begin(), v.end(), [](auto& x, auto& y) { return x.bad < y.bad; });
    if (v.size() > 150) v.resize(150);
    vector<uint8_t> used(n);
    for (auto& t : v) {
        if (used[t.a] || used[t.b] || used[t.c] || out.size() >= 8) continue;
        QrText o;
        if (!try_three(g, e[t.a], e[t.b], e[t.c], other, o)) continue;
        used[t.a] = used[t.b] = used[t.c] = 1;
        if (std::none_of(out.begin(), out.end(), [&](auto& x) { return x.text == o.text && x.part == o.part; })) out.push_back(std::move(o));
    }
}
vector<QrText> qr_find(const vector<uint32_t>& px, int w, int h) {
    vector<QrText> out;
    if (w < 21 || h < 21 || w > 40000 || h > 40000 || px.size() < (size_t)w * h) return out;
    Gray g{w, h};
    g.g.resize((size_t)w * h);
    for (size_t i = 0; i < g.g.size(); ++i) { uint32_t p = px[i]; g.g[i] = (uint8_t)(((p >> 16 & 255) * 77 + (p >> 8 & 255) * 150 + (p & 255) * 29) >> 8); }
    while ((double)g.w * g.h > 1.2e7) g = half(g);
    auto round_ = [&](const Gray& a) { for (int k = 0; k < 4 && out.size() < 8; ++k) find_in(a, k < 2, k & 1, out); return !out.empty(); };
    if (round_(g)) return out;
    if ((double)g.w * g.h < 2.2e6 && round_(twice(g))) return out; // very small squares
    for (int i = 0; i < 2 && std::min(g.w, g.h) >= 80; ++i) if (g = half(g); round_(g)) return out; // very large ones, or noise
    return out;
}

// ================================================================ what it is, and what to be careful about
namespace {
struct Link { bool web = false; wstring host, open; vector<wstring> beware; }; // web: may be opened; open: what is handed to the browser
struct Wifi { bool is = false, hidden = false; wstring name, pass, kind; };
}
static bool unseen(wchar_t c) { return c < 32 || c == 127 || (c >= 0x80 && c < 0xa0) || c == 0xad || c == 0x61c || c == 0x180e || (c >= 0x200b && c <= 0x200f) || (c >= 0x2028 && c <= 0x202e) || (c >= 0x2060 && c <= 0x206f) || c == 0xfeff || (c >= 0xfff0 && c <= 0xfffb); }
static wstring seen(const wstring& s) { // nothing hides: what can not be seen is written out
    wstring o;
    for (wchar_t c : s) if (unseen(c) && c != L'\n' && c != L'\t' && c != L'\r') o += fmt(L"[U+%04X]", c); else if (c != L'\r') o += c;
    return o;
}
static Link link_of(const wstring& t) {
    Link o;
    wstring s = trim(t), l = lower(s);
    size_t at = l.rfind(L"https://", 0) == 0 ? 8 : l.rfind(L"http://", 0) == 0 ? 7 : 0;
    if (!at) return o;
    for (wchar_t c : s) if (unseen(c) || iswspace(c)) return o; // no address has these
    size_t end = std::min(s.size(), s.find_first_of(L"/?#\\", at));
    wstring who = s.substr(at, end - at), port;
    bool user = false;
    if (size_t p = who.find_last_of(L'@'); p != wstring::npos) user = true, who = who.substr(p + 1);
    bool six = !who.empty() && who[0] == L'[';
    if (size_t p = who.find_last_of(L':'); p != wstring::npos && (!six || p > who.find(L']'))) port = who.substr(p + 1), who = who.substr(0, p);
    if (who.empty() || who.size() > 253 || who.find_first_of(L"%\"'<>^`{}|,;!$&()*+=~") != wstring::npos || port.find_first_not_of(L"0123456789") != wstring::npos || port.size() > 5) return o;
    if (six && who.find_first_not_of(L"[]:.0123456789abcdefABCDEF") != wstring::npos) return o;
    wstring plain = lower(who);
    bool foreign = plain.find(L"xn--") != wstring::npos;
    if (std::any_of(who.begin(), who.end(), [](wchar_t c) { return c > 126; })) {
        wchar_t b[300]{};
        int n = IdnToAscii(0, who.c_str(), (int)who.size(), b, 299);
        if (n <= 0) return o;
        plain = lower(wstring(b, n)), foreign = true;
    }
    if (!six) for (wchar_t c : plain) if (!(c < 127 && iswalnum(c)) && c != L'.' && c != L'-' && c != L'_') return o;
    size_t last = plain.find_last_not_of(L'.');
    if (last == wstring::npos) return o;
    wstring tail = plain.substr(plain.find_last_of(L'.', last) + 1);
    bool number = six || (!tail.empty() && (iswdigit(tail[0])) && (tail.find_first_not_of(L"0123456789.") == wstring::npos || tail.rfind(L"0x", 0) == 0));
    o.web = true, o.host = plain;
    if (at == 7) o.beware.push_back(T(L"http, not https: others on the way can read and change what is sent", L"http مش https: اللي بالنص بيقدروا يشوفوا ويغيّروا اللي بينبعت"));
    if (user) o.beware.push_back(T(L"There is an @ in it: what stands before it is only a disguise. The site is the one written large above.", L"فيه @ بالعنوان: اللي قبلها بس تمويه. الموقع الحقيقي هو المكتوب كبير فوق."));
    if (number) o.beware.push_back(T(L"The site is a bare number instead of a name", L"الموقع رقم وما إله اسم"));
    if (foreign) o.beware.push_back(T(L"The name has letters that can look like others (punycode). Make sure it is really the site you mean.", L"بالاسم حروف ممكن تشبه غيرها (punycode). تأكد إنه فعلاً الموقع اللي بدك إياه."));
    if (!port.empty() && port != (at == 7 ? L"80" : L"443")) o.beware.push_back(fmt(T(L"An unusual port: %s", L"منفذ مش معتاد: %s"), port.c_str()));
    if (s.find(L'\\') != wstring::npos) o.beware.push_back(T(L"There are backslashes in it, an honest address has none", L"فيه خطوط مايلة بالعكس، والعنوان السليم ما فيه منها"));
    static const wchar_t* const shorts[] = {L"bit.ly", L"t.co", L"tinyurl.com", L"goo.gl", L"is.gd", L"cutt.ly", L"ow.ly", L"rb.gy", L"t.ly", L"shorturl.at", L"tiny.cc", L"rebrand.ly", L"qrco.de"};
    for (auto* x : shorts) if (plain == x || plain == wstring(L"www.") + x) o.beware.push_back(T(L"A shortened address: it leads on to another one that you can not see here", L"رابط مختصر: بيحوّلك على عنوان ثاني مش مبين هون"));
    // what the browser gets: written anew, so that nothing in it can mean something to Windows
    o.open = at == 7 ? L"http://" : L"https://";
    o.open += plain + (port.empty() ? L"" : L":" + port);
    for (char c : utf8(s.substr(end))) o.open += (c > 32 && c < 127 && !strchr("\"<>\\^`{|}", c)) ? wstring(1, (wchar_t)c) : c == '\\' ? wstring(L"/") : fmt(L"%%%02X", (uint8_t)c);
    if (o.open.size() > 2000) o.web = false, o.beware.push_back(T(L"It is too long to be opened from here", L"أطول من إنه ينفتح من هون"));
    return o;
}
static Wifi wifi_of(const wstring& s) { // WIFI:T:WPA;S:name;P:word;;
    Wifi o;
    if (lower(s.substr(0, 5)) != L"wifi:") return o;
    wstring part;
    vector<wstring> v;
    for (size_t i = 5; i < s.size(); ++i) {
        if (s[i] == L'\\' && i + 1 < s.size()) { part += s[++i]; continue; }
        if (s[i] == L';') v.push_back(part), part.clear(); else part += s[i];
    }
    if (!part.empty()) v.push_back(part);
    for (auto& p : v) if (p.size() > 1 && p[1] == L':') { wstring x = p.substr(2); switch (towupper(p[0])) { case L'S': o.name = x; break; case L'P': o.pass = x; break; case L'T': o.kind = x; break; case L'H': o.hidden = lower(x) == L"true"; break; } }
    return o.is = !o.name.empty(), o;
}
static bool secret_copy(const wstring& t) { // a password: not into any list of what was copied
    if (!OpenClipboard(host)) return false;
    EmptyClipboard();
    auto put = [](UINT f, const void* p, size_t n) { if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, n)) { memcpy(GlobalLock(g), p, n), GlobalUnlock(g); if (!SetClipboardData(f, g)) GlobalFree(g); } };
    DWORD no = 0;
    put(RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing"), &no, 4), put(RegisterClipboardFormatW(L"CanIncludeInClipboardHistory"), &no, 4), put(RegisterClipboardFormatW(L"CanUploadToCloudClipboard"), &no, 4);
    put(CF_UNICODETEXT, t.c_str(), (t.size() + 1) * 2);
    CloseClipboard();
    return true;
}

// ================================================================ the window
namespace {
struct ReadWin : WinFrame {
    vector<QrText> v;
    int cur = 0;
    Edit all;
    Link link;
    Wifi wifi;
    bool show_ = false;
    ULONGLONG told = 0;
    ReadWin() : WinFrame(0xED14, T(L"What the QR code says", L"شو مكتوب برمز QR")) {}
    void pick(int i) {
        cur = std::clamp(i, 0, (int)v.size() - 1), show_ = false, told = 0;
        link = link_of(v[cur].text), wifi = wifi_of(v[cur].text), all = {}, all.t = seen(v[cur].text);
        all.changed = [this, was = all.t] { if (all.t != was) all.t = was, all.a = all.c = 0; }; // for reading and marking only
        touch();
    }
    void closed() override;
    void copied() { told = GetTickCount64(), touch(), SetTimer(host, 362, 2200, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), touch_all(); }); }
    void paint() override {
        Rc r = frame_();
        auto& q = v[cur];
        float y = r.y;
        if (v.size() > 1) {
            vector<wstring> n;
            for (size_t i = 0; i < v.size(); ++i) n.push_back(std::to_wstring(i + 1));
            text(fmt(T(L"%d codes", L"%d رموز"), (int)v.size()), {r.x, y, 120, 34}, 13, th.dim);
            segs(id("rqwhich"), {r.r() - 44.f * n.size(), y, 44.f * n.size(), 34}, n, cur, [this](int i) { pick(i); }), y += 44;
        }
        float bottom = r.b() - 46;
        bool news = GetTickCount64() - told < 2100;
        auto small_ = [&](const wstring& s) { text(s, {r.x + 2, y, r.w, 20}, 12.5f, th.dim), y += 22; };
        if (wifi.is) {
            small_(T(L"A Wi-Fi network. Barq does not connect by itself.", L"شبكة واي فاي. برق ما بيشبك لحاله."));
            auto line = [&](const wchar_t* what, const wstring& x, bool secret) {
                Rc c{r.x, y, r.w, 62};
                fill(c, 14 * th.radius, th.fill);
                text(what, {c.x + 16, c.y + 8, 200, 18}, 12, th.dim);
                text(seen(secret && !show_ ? wstring(std::min<size_t>(12, x.size()), L'\u2022') : x), {c.x + 16, c.y + 27, c.w - (secret ? 190 : 32), 26}, 16, th.text, LEFT, 600);
                if (secret) {
                    iconbtn(id("rqeye"), {c.r() - 166, c.cy() - 17, 34, 34}, show_ ? 0xED1A : 0xE7B3, [this] { show_ = !show_; }, show_ ? T(L"Hide it", L"خبّيها") : T(L"Show it", L"أظهرها"), 14);
                    button(id("rqpass"), {c.r() - 126, c.cy() - 18, 114, 36}, news ? 0xE73E : 0xE8C8, news ? T(L"Copied", L"انتسخ") : T(L"Copy", L"نسخ"), [this] { if (secret_copy(wifi.pass)) copied(); }, true);
                }
                y += 70;
            };
            line(T(L"Name", L"الاسم"), wifi.name, false);
            if (!wifi.pass.empty()) line(T(L"Password", L"كلمة السر"), wifi.pass, true);
            small_((wifi.kind.empty() || lower(wifi.kind) == L"nopass" ? wstring(T(L"Without a password", L"بدون كلمة سر")) : T(L"Kind: ", L"النوع: ") + seen(wifi.kind.substr(0, 40))) + (wifi.hidden ? T(L"  ·  a hidden network", L"  ·  شبكة مخفية") : L""));
            text(T(L"The copied password does not go into the clipboard history.", L"كلمة السر المنسوخة ما بتدخل بسجل الحافظة."), {r.x + 2, bottom, r.w, 46}, 12.5f, th.dim);
            return;
        }
        bool address = !link.host.empty();
        if (address) {
            small_(T(L"A link. It leads to this site:", L"رابط. بيوديك على هالموقع:"));
            text(link.host, {r.x + 2, y, r.w - 4, 32}, 21, th.accent, LEFT, 700), y += 40;
            for (auto& w : link.beware) {
                float h = tw(w, 12.5f, 600) > r.w - 60 ? 46.f : 32.f;
                Rc c{r.x, y, r.w, h};
                fill(c, 11 * th.radius, rgb(0xff9f43, .16f)), glyph(0xE7BA, {c.x + 10, c.y, 20, c.h}, 14, rgb(0xff9f43)), text(w, {c.x + 38, c.y, c.w - 48, c.h - 1}, 12.5f, th.text, LEFT, 600, TF_WRAP), y += h + 6;
            }
            small_(T(L"The whole address", L"العنوان كامل"));
        } else small_(q.parts > 1 ? fmt(T(L"Text: part %d of %d of a longer one", L"نص: جزء %d من %d من نص أطول"), q.part + 1, q.parts) : wstring(T(L"Text", L"نص")));
        Rc b{r.x, y, r.w, std::max(60.f, bottom - 10 - y)};
        fill(b, 14 * th.radius, th.fill), area(id("rqall"), b.in(14, 10), all, L"", 14, th.text);
        float bw = link.web ? (r.w - 8) / 2 : r.w;
        button(id("rqcopy"), {r.x, bottom + 4, bw, 40}, news ? 0xE73E : 0xE8C8, news ? T(L"Copied", L"انتسخ") : T(L"Copy", L"نسخ"), [this] { clip_use(v[cur].text, false), copied(); }, !link.web || link.beware.empty() == false);
        if (link.web) button(id("rqopen"), {r.x + bw + 8, bottom + 4, bw, 40}, 0xE8A7, link.beware.empty() ? T(L"Open in the browser", L"افتحه بالمتصفح") : T(L"Open it anyway", L"افتحه مع هيك"), [this] { wstring u = link.open; if (!only_said(L"open " + u)) run(u); hide(true); }, link.beware.empty());
    }
};
}
static ReadWin* win = nullptr;
void ReadWin::closed() { dead = true; if (win == this) win = nullptr; }
static void result(vector<QrText> v) {
    if (v.empty()) { note_say({L"", 0xED14, T(L"No QR code found there", L"ما لقيت رمز QR هون"), T(L"Try again closer around the code, with a little room on every side", L"جرّب كمان مرة أقرب للرمز، مع شوية فراغ من كل جهة"), {0, 0, 0, 0}, true}, 5000); return; }
    bool fresh = !win;
    if (fresh) win = new ReadWin;
    win->v = std::move(v), win->pick(0);
    if (fresh) win->start(500, 500, T(L"What the QR code says", L"شو مكتوب برمز QR")), win->show(true);
    win->touch(), activate(win->h);
}
void readqr_show(vector<uint32_t> px, int w, int h) { bg([px = std::move(px), w, h] { auto v = qr_find(px, w, h); ui([v = std::move(v)]() mutable { result(std::move(v)); }); }); }
void readqr_soon() {
    panels_close();
    SetTimer(host, 363, 260, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), shot_pick_pixels(T(L"Drag around the QR code  ·  Click: the whole screen  ·  Esc", L"اسحب حوالين رمز QR  ·  كبسة: الشاشة كلها  ·  Esc"), [](vector<uint32_t> px, int w, int h) { readqr_show(std::move(px), w, h); }); });
}

// ================================================================ checks
namespace {
struct Easel { // a picture with codes in it
    int w, h;
    vector<uint32_t> px;
    unsigned seed = 5;
    Easel(int w_, int h_, uint8_t c = 255) : w(w_), h(h_), px((size_t)w_ * h_, 0xff000000u | c * 0x10101u) {}
    int rnd() { return (seed = seed * 1664525u + 1013904223u) >> 16; }
    void code(const vector<uint8_t>& m, int n, const P2 (&at)[4], bool other, bool mirror = false) { // at: where its four corners go, with the empty rim
        P2 s[4] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
        Map t;
        if (!map_of(at, s, t)) return;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            float d = 0, in = 0;
            for (int k = 0; k < 9; ++k) {
                P2 p = t.at(x + (k % 3 * 2 + 1) / 6.f, y + (k / 3 * 2 + 1) / 6.f);
                if (p.x < 0 || p.y < 0 || p.x >= 1 || p.y >= 1) continue;
                int a = (int)std::floor(p.x * (n + 8)) - 4, b = (int)std::floor(p.y * (n + 8)) - 4;
                if (mirror) std::swap(a, b);
                ++in, d += a >= 0 && b >= 0 && a < n && b < n && m[(size_t)b * n + a];
            }
            if (!in) continue;
            float v = d / in * 220 + 20;
            int c = (int)(other ? v : 255 - v);
            px[(size_t)y * w + x] = 0xff000000u | (uint32_t)c * 0x10101u;
        }
    }
    void turned(const vector<uint8_t>& m, int n, float cx, float cy, float size, float deg, bool other = false, bool mirror = false) {
        float a = deg * 3.14159265f / 180, c = std::cos(a) * size / 2, s = std::sin(a) * size / 2;
        P2 at[4] = {{cx - c + s, cy - s - c}, {cx + c + s, cy + s - c}, {cx - c - s, cy - s + c}, {cx + c - s, cy + s + c}};
        code(m, n, at, other, mirror);
    }
    void blur(int r) {
        auto o = px;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { int s = 0, k = 0; for (int b = std::max(0, y - r); b <= std::min(h - 1, y + r); ++b) for (int a = std::max(0, x - r); a <= std::min(w - 1, x + r); ++a) s += o[(size_t)b * w + a] & 255, ++k; px[(size_t)y * w + x] = 0xff000000u | (uint32_t)(s / k) * 0x10101u; }
    }
    void noise(int k) { for (auto& p : px) { int v = std::clamp((int)(p & 255) + rnd() % (2 * k + 1) - k, 0, 255); p = 0xff000000u | (uint32_t)v * 0x10101u; } }
};
struct Pen { vector<uint8_t> d; int n = 0; void add(int v, int bits) { for (int i = bits - 1; i >= 0; --i, ++n) { if (n % 8 == 0) d.push_back(0); d.back() |= (v >> i & 1) << (7 - n % 8); } } };
}
bool selftest_readqr() {
    bool ok = true;
    auto want = [&](bool b, [[maybe_unused]] const char* what) {
        ok &= b;
#ifdef BARQ_PROF
        if (!b) printf("  readqr: %s\n", what);
#endif
    };
    // the tables: so many bytes fit into each size, as the standard says
    static const int fit[3][40] = {
        {17, 32, 53, 78, 106, 134, 154, 192, 230, 271, 321, 367, 425, 458, 520, 586, 644, 718, 792, 858, 929, 1003, 1091, 1171, 1273, 1367, 1465, 1528, 1628, 1732, 1840, 1952, 2068, 2188, 2303, 2431, 2563, 2699, 2809, 2953},
        {11, 20, 32, 46, 60, 74, 86, 108, 130, 151, 177, 203, 241, 258, 292, 322, 364, 394, 442, 482, 509, 565, 611, 661, 715, 751, 805, 868, 908, 982, 1030, 1112, 1168, 1228, 1283, 1351, 1423, 1499, 1579, 1663},
        {7, 14, 24, 34, 44, 58, 64, 84, 98, 119, 137, 155, 177, 194, 220, 250, 280, 310, 338, 382, 403, 439, 461, 511, 535, 593, 625, 658, 698, 742, 790, 842, 898, 958, 983, 1051, 1093, 1139, 1219, 1273}};
    for (int l = 0; l < 3; ++l) for (int v = 1; v <= 40; ++v) { int e, b; qr_blocks(v, l ? l + 1 : 0, e, b); want(qr_bytes(v) - e * b == fit[l][v - 1] + (v < 10 ? 2 : 3), "table"); }
    want(qr_format_bits(0, 0) == 0b111011111000100 && qr_format_bits(0, 2) == 0b011010101011111 && qr_format_bits(0, 3) == 0b001011010001001, "level bits");
    // bytes put right again, and no belief in what is beyond that
    unsigned seed = 11;
    auto rnd = [&] { return (int)((seed = seed * 1664525u + 1013904223u) >> 16); };
    vector<uint8_t> m;
    int n = 0;
    QrText o;
    for (int l = 0; l < 4; ++l) for (int v : {1, 2, 5, 7, 14, 26, 40}) {
        int e, b;
        qr_blocks(v, l, e, b);
        string t((size_t)qr_bytes(v) - e * b - (v < 10 ? 2 : 3), 0);
        for (auto& c : t) c = (char)('a' + rnd() % 26);
        want(qr_squares(t, l, rnd() % 8, m, n) && n == 17 + 4 * v && decode(m, n, o) && o.text == wide(t) && !o.fixed && o.level == l, "round trip");
        for (int i = 0; i < b * e / 6; ++i) m[(size_t)rnd() * 7 % m.size()] ^= 1;
        want(!decode(m, n, o) || o.text == wide(t), "never something else");
    }
    want(qr_squares("https://example.com/a", 3, 2, m, n), "make");
    { auto k = m; for (int y = 9; y < 14; ++y) for (int x = 9; x < 14; ++x) k[(size_t)y * n + x] ^= 1; want(decode(k, n, o) && o.text == L"https://example.com/a" && o.fixed > 0, "scratch"); }
    for (int i = 0; i < 400; ++i) { // rubbish: never beyond the ends, never a crash
        vector<uint8_t> d((size_t)rnd() % 200);
        for (auto& c : d) c = (uint8_t)rnd();
        QrText q;
        spell(d, 1 + rnd() % 40, q);
        auto k = m;
        for (int j = 0; j < i; ++j) k[(size_t)rnd() * 5 % k.size()] ^= 1;
        if (decode(k, n, q) && q.text != L"https://example.com/a") want(false, "rubbish was believed");
        int s = 21 + 4 * (rnd() % 40);
        vector<uint8_t> z((size_t)s * s);
        if (i % 8 == 0) { for (auto& c : z) c = rnd() & 1; decode(z, s, q); }
    }
    want(!decode({}, 0, o) && !decode(vector<uint8_t>(400), 20, o) && !decode(vector<uint8_t>(10), 21, o), "sizes");
    // the ways of writing
    auto says = [&](const Pen& p, int ver, const wchar_t* t) { QrText q; return spell(p.d, ver, q) && q.text == t; };
    { Pen p; p.add(1, 4), p.add(8, 10), p.add(12, 10), p.add(345, 10), p.add(67, 7), p.add(0, 4); want(says(p, 1, L"01234567"), "digits"); }
    { Pen p; p.add(2, 4), p.add(5, 9), p.add(10 * 45 + 12, 11), p.add(41 * 45 + 4, 11), p.add(2, 6), p.add(0, 4); want(says(p, 1, L"AC-42"), "letters"); }
    { Pen p; p.add(7, 4), p.add(26, 8), p.add(4, 4), p.add(4, 8), p.add(0xd8, 8), p.add(0xa8, 8), p.add(0xd8, 8), p.add(0xb1, 8), p.add(0, 4); want(says(p, 1, L"\u0628\u0631"), "ECI UTF-8"); }
    { Pen p; p.add(7, 4), p.add(24, 8), p.add(4, 4), p.add(1, 8), p.add(0xc8, 8), p.add(0, 4); want(says(p, 1, L"\u0628"), "ECI Arabic"); }
    { Pen p; p.add(8, 4), p.add(2, 8), p.add(0xd9f, 13), p.add(0x1aaa, 13), p.add(0, 4); want(says(p, 1, L"\u70b9\u8317"), "kanji"); }
    { Pen p; p.add(4, 4), p.add(1, 8), p.add(0xe9, 8), p.add(0, 4); want(says(p, 1, L"\u00e9"), "Latin"); }
    { Pen p; p.add(4, 4), p.add(200, 8), p.add('x', 8); QrText q; want(!spell(p.d, 1, q), "too short"); }
    { Pen p; p.add(3, 4), p.add(1, 4), p.add(2, 4), p.add(7, 8), p.add(4, 4), p.add(1, 8), p.add('x', 8), p.add(0, 4); QrText q; want(spell(p.d, 1, q) && q.part == 1 && q.parts == 3 && q.text == L"x", "parts"); }
    // pictures
    auto sees = [&](Easel& s, const vector<string>& t) { auto v = qr_find(s.px, s.w, s.h); for (auto& x : t) if (std::none_of(v.begin(), v.end(), [&](auto& q) { return q.text == wide(x); })) return false; return v.size() == t.size(); };
    const string a = "https://github.com", b = "WIFI:T:WPA;S:Home;P:12345678;;", big(400, 'k');
    for (float deg : {0.f, 7.f, 31.f, 45.f, 90.f, 128.f, 180.f, 263.f}) { qr_squares(deg > 40 ? b : a, (int)deg % 4, -1, m, n); Easel s(330, 330); s.turned(m, n, 165, 165, 200, deg); want(sees(s, {deg > 40 ? b : a}), "turned"); }
    { qr_squares(a, 1, -1, m, n); Easel s(300, 300, 20); s.turned(m, n, 150, 150, 220, 12, true); want(sees(s, {a}), "light on dark"); }
    { qr_squares(a, 1, -1, m, n); Easel s(300, 300); s.turned(m, n, 150, 150, 220, 0, false, true); want(sees(s, {a}), "mirrored"); }
    { qr_squares(b, 1, -1, m, n); Easel s(300, 300); s.turned(m, n, 150, 150, 230, 5), s.blur(2), s.noise(18); want(sees(s, {b}), "blurred"); }
    { qr_squares(b, 1, -1, m, n); Easel s(120, 120); s.turned(m, n, 60, 60, (n + 8) * 2.f, 0); want(sees(s, {b}), "small"); }
    { qr_squares(b, 1, -1, m, n); Easel s(400, 400); P2 at[4] = {{60, 50}, {340, 85}, {75, 350}, {310, 320}}; s.code(m, n, at, false); want(sees(s, {b}), "tilted"); }
    { qr_squares(big, 1, -1, m, n); Easel s(420, 420); s.turned(m, n, 210, 210, 380, 3); want(sees(s, {big}), "many squares"); }
    { Easel s(700, 330, 235); qr_squares(a, 0, -1, m, n), s.turned(m, n, 160, 165, 180, 0), qr_squares(b, 2, -1, m, n), s.turned(m, n, 500, 160, 210, 20); want(sees(s, {a, b}), "two of them"); }
    { Easel s(200, 160); s.noise(255); want(qr_find(s.px, s.w, s.h).empty() && qr_find({}, 0, 0).empty() && qr_find({1, 2}, 500, 500).empty(), "nothing there"); }
    // links
    auto w = [](const wchar_t* t) { return link_of(t); };
    want(w(L"https://example.com/a?b=1").web && w(L"https://example.com/a?b=1").beware.empty() && w(L"HTTPS://Example.COM/A").open == L"https://example.com/A", "honest link");
    want(w(L"http://example.com").beware.size() == 1 && w(L"https://bank.com@evil.example/x").host == L"evil.example" && w(L"https://bank.com@evil.example/x").beware.size() == 1, "http and @");
    want(w(L"https://evil.example\\@bank.com/").host == L"evil.example" && w(L"https://192.168.1.1/").beware.size() == 1 && w(L"https://3232235777/").beware.size() == 1 && w(L"https://0x7f.1/").beware.size() == 1 && w(L"https://[::1]:8443/").beware.size() == 2, "numbers");
    want(w(L"https://xn--80ak6aa92e.com/").beware.size() == 1 && w(L"https://\u0430pple.com/").host.rfind(L"xn--", 0) == 0 && w(L"https://bit.ly/x").beware.size() == 1 && w(L"https://a.example:444").beware.size() == 1, "look-alikes");
    for (auto* x : {L"javascript:alert(1)", L"file:///c:/x.exe", L"ms-settings:", L"https://", L"https:///x", L"https://a b.com", L"https://a.com/\u202egpj", L"https://a%2ecom/", L"tel:112", L"https://a.com:80a/", L"www.example.com", L"steam://run/1", L"https://a\"b.com/"}) want(!w(x).web, "must not open");
    want(w(L"https://a.com/\"%20--x <y>").open.empty() && w(L"https://a.com/\"--x<y>\u0628").open == L"https://a.com/%22--x%3Cy%3E%D8%A8", "written anew");
    auto f = wifi_of(L"WIFI:S:My\\;Net;T:WPA;P:a\\\\b\\:c;H:true;;");
    want(f.is && f.name == L"My;Net" && f.pass == L"a\\b:c" && f.hidden && !wifi_of(L"WIFI:;;").is && !wifi_of(L"wif").is && seen(L"a\u202eb") == L"a[U+202E]b", "Wi-Fi");
    return ok;
}
#ifdef BARQ_PROF
void test_readqr(int i) { // qr.txt: a code for each line. -1: the click on "Open"
    if (i == 9 && win && win->link.web) { only_said(L"would open " + win->link.open); return; }
    if (i == 7 && win) { bool ok = secret_copy(win->wifi.pass); write_file(data_dir() + L"\\secret.txt", std::to_string(ok) + (IsClipboardFormatAvailable(CF_UNICODETEXT) ? " text" : "")); return; }
    if (i == 8) { readqr_soon(); return; }
    if (i == 20) { // how often it works, by kind; and how long it takes
        string o;
        struct { const char* name; float dot0, dot1; int blur, noise; float tilt, deg; int vmax; } kinds[] = {{"straight, 2 to 4 dots", 2, 4, 0, 0, 0, 0, 10}, {"any angle, 3 to 6", 3, 6, 0, 10, 0, 180, 10}, {"any angle, 2 to 3", 2, 3, 0, 0, 0, 180, 7}, {"blur 1, 3 to 5", 3, 5, 1, 12, 0, 20, 8}, {"blur 2, 4 to 7", 4, 7, 2, 12, 0, 20, 6}, {"tilted 8 of 100", 4, 7, 0, 10, .08f, 30, 6}, {"tilted 15 of 100", 5, 8, 0, 10, .15f, 30, 5}, {"large sizes", 3, 4, 0, 0, 0, 5, 30}};
        srand(3);
        auto R = [] { return rand() / (float)RAND_MAX; };
        for (auto& k : kinds) {
            int good = 0, wrong = 0;
            ULONGLONG ms = 0;
            for (int t = 0; t < 50; ++t) {
                vector<uint8_t> m;
                int n, v = 1 + rand() % k.vmax, l = rand() % 4, e, b;
                qr_blocks(v, l, e, b);
                string s((size_t)std::max(1, qr_bytes(v) - e * b - 3), 0);
                for (auto& c : s) c = (char)(33 + rand() % 90);
                qr_squares(s, l, -1, m, n);
                float size = (n + 8) * (k.dot0 + (k.dot1 - k.dot0) * R());
                int W = (int)(size * 1.6f) + 20;
                Easel a(W, W);
                a.seed = rand();
                float g = (R() * 2 - 1) * k.deg * 3.14159f / 180, c = std::cos(g) * size / 2, z = std::sin(g) * size / 2, x = W / 2.f + R(), y = W / 2.f + R();
                P2 at[4] = {{x - c + z, y - z - c}, {x + c + z, y + z - c}, {x - c - z, y - z + c}, {x + c - z, y + z + c}};
                for (auto& p : at) p.x += (R() * 2 - 1) * size * k.tilt / 2, p.y += (R() * 2 - 1) * size * k.tilt / 2;
                a.code(m, n, at, rand() % 4 == 0);
                if (k.blur) a.blur(k.blur);
                if (k.noise) a.noise(k.noise);
                ULONGLONG q = GetTickCount64();
                auto r = qr_find(a.px, W, W);
                ms += GetTickCount64() - q;
                good += r.size() == 1 && r[0].text == wide(s), wrong += !r.empty() && r[0].text != wide(s);
            }
            o += string(k.name) + ": " + std::to_string(good) + " of 50, wrong " + std::to_string(wrong) + ", " + std::to_string(ms / 50) + " ms each\n";
        }
        write_file(data_dir() + L"\\qrstat.txt", o);
        return;
    }
    auto l = split(trim(wide(read_file(data_dir() + L"\\qr.txt"))), L'\n');
    Easel s(1000, 700, 240);
    vector<uint8_t> m;
    int n = 0;
    if (i > 0) l = {l[(size_t)std::min((int)l.size() - 1, i - 1)]};
    for (size_t k = 0; k < l.size() && k < 6; ++k) if (qr_squares(utf8(trim(l[k])), 1, -1, m, n)) s.turned(m, n, 170.f + k % 3 * 330, 170.f + k / 3 * 340, 220, 11.f * k);
    ULONGLONG t = GetTickCount64();
    auto v = qr_find(s.px, s.w, s.h);
    write_file(data_dir() + L"\\qrtime.txt", std::to_string(GetTickCount64() - t) + " ms, " + std::to_string(v.size()) + " codes");
    auto px = demo_wall(3840, 2160);
    t = GetTickCount64(), qr_find(px, 3840, 2160);
    write_file(data_dir() + L"\\qrtime4k.txt", std::to_string(GetTickCount64() - t) + " ms with nothing in it");
    readqr_show(s.px, s.w, s.h);
}
#endif
