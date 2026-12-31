// Sounds to work by: rain, waves, fire, wind, a stream, crickets and brown noise, mixed as one likes. Every sample is
// calculated while it plays: no files, no internet, and nothing that comes around again. The thread and the way to the
// speakers exist only while something plays. The volume here is its own: that of Windows is never touched.
#include "core.h"
#include <atomic>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <pmmintrin.h>

static constexpr int RATE = 48000, BLOCK = 480; // calculated in pieces of 10 ms
enum { RAIN, WAVES, FIRE, WIND, STREAM, CRICKETS, BROWN, KINDS };
static const struct { const char* key; const wchar_t *id, *emo, *en, *arb; float def; } kinds[KINDS] = {
    {"hum.l.rain", L"rain", L"\U0001F327\uFE0F", L"Rain", L"مطر", .6f}, {"hum.l.waves", L"waves", L"\U0001F30A", L"Waves", L"موج", 0}, {"hum.l.fire", L"fire", L"\U0001F525", L"Fire", L"نار", 0},
    {"hum.l.wind", L"wind", L"\U0001F343", L"Wind", L"هوا", 0}, {"hum.l.stream", L"stream", L"\U0001F4A7", L"Stream", L"جدول مي", 0}, {"hum.l.crickets", L"crickets", L"\U0001F997", L"Crickets at night", L"صراصير الليل", 0},
    {"hum.l.brown", L"brown", L"\U0001F7E4", L"Brown noise", L"ضجيج بنّي", 0}};

// ================================================================ how they are made
namespace {
struct Rnd {
    uint64_t s;
    explicit Rnd(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull | 1) { for (int i = 0; i < 8; ++i) u(); }
    uint32_t u() { s ^= s << 13, s ^= s >> 7, s ^= s << 17; return (uint32_t)(s >> 32); }
    float n() { return (int32_t)u() * 4.6566129e-10f; }                      // -1 to 1
    float p() { return u() * 2.3283064e-10f; }                               // 0 to 1
    float in(float a, float b) { return a + (b - a) * p(); }
    float octaves(float a, float b) { return a * std::exp(p() * std::log(b / a)); }
};
float wave(float ph) { float y = 4 * ph * (1 - std::abs(ph)); return .775f * y + .225f * y * std::abs(y); } // a sine for -1 to 1
struct Low { float z = 0; float go(float x, float k) { return z += k * (x - z); } };
struct Band { // lets through what lies around one pitch
    float l = 0, b = 0;
    float go(float x, float f, float q) { l += f * b, b += f * (x - l - q * b); return b; }
};
struct Drift { // wanders slowly and never the same way twice
    float x, to;
    int left = 0;
    explicit Drift(float a) : x(a), to(a) {}
    float go(Rnd& r, float lo, float hi, float sec, float k = .012f) { if (--left <= 0) left = (int)(100 * r.in(.4f, 1.6f) * sec), to = r.in(lo, hi); return x += (to - x) * k; }
};
struct Ping { float ph = 0, d = 0, up = 1, a = 0, fall = 0, in = 0, inc = 0, l = 0, r = 0; int left = 0; }; // a drop, a bubble, a spark
template <int N> struct Pings {
    Ping v[N];
    void add(Rnd& q, float hz, float tau, float a, float attack, float bend = 0) { // bend: how much higher it is after one tau
        for (auto& p : v) if (p.left <= 0) {
            float pan = q.in(.12f, .88f);
            p = {0, 2 * hz / RATE, 1 + bend / (tau * RATE), a, std::exp(-1 / (tau * RATE)), 0, 1 / (attack * RATE), std::sqrt(1 - pan), std::sqrt(pan), (int)(tau * RATE * 7)};
            return;
        }
    }
    void mix(float* L, float* R) {
        for (auto& p : v) {
            if (p.left <= 0) continue;
            int n = std::min(p.left, BLOCK);
            for (int i = 0; i < n; ++i) {
                p.in = std::min(1.f, p.in + p.inc);
                float s = wave(p.ph) * p.a * p.in;
                L[i] += s * p.l, R[i] += s * p.r, p.a *= p.fall, p.d *= p.up;
                if ((p.ph += p.d) >= 1) p.ph -= 2;
            }
            p.left -= n;
        }
    }
};
int events(Rnd& r, float a_second) { float x = a_second * BLOCK / RATE; int n = (int)x; return n + (r.p() < x - n); }

struct Maker { // fills BLOCK samples for each ear
    Rnd r;
    explicit Maker(uint64_t seed) : r(seed) {}
    virtual ~Maker() {}
    virtual void go(float* L, float* R) = 0;
    void two(float& a, float& b, float same) { float m = r.n(); a = r.n() * (1 - same) + m * same, b = r.n() * (1 - same) + m * same; } // two ears hear nearly the same
};
struct Rain : Maker {
    Low h[2], l[2], deep[2];
    Drift much{1};
    Pings<28> drops;
    using Maker::Maker;
    void go(float* L, float* R) override {
        float g0 = much.x, g = much.go(r, .75f, 1.2f, 7), st = (g - g0) / BLOCK;
        for (int i = 0; i < BLOCK; ++i) {
            float a, b, v = (g0 += st);
            two(a, b, .35f);
            a -= h[0].go(a, .075f), b -= h[1].go(b, .075f);
            L[i] = v * (.40f * l[0].go(a, .45f) + 1.0f * deep[0].go(a, .05f)), R[i] = v * (.40f * l[1].go(b, .45f) + 1.0f * deep[1].go(b, .05f));
        }
        for (int n = events(r, 70 * g * g); n-- > 0;) { float p = r.p(); drops.add(r, r.octaves(1500, 6500), r.in(.0012f, .005f), .03f + .30f * p * p * p * p * p, .0004f); }
        drops.mix(L, R);
    }
};
struct Waves : Maker {
    struct One { float t, len, a, pan, e = 0; Low l[2], h[2]; } w[2];
    Low rum[2];
    explicit Waves(uint64_t s) : Maker(s), w{{r.in(1, 3), r.in(9, 14), 1, .4f}, {-r.in(2, 5), r.in(9, 14), .8f, .6f}} {}
    static float swell(float u) { // comes slowly, breaks, runs out
        if (u <= 0 || u >= 1) return 0;
        if (u < .38f) { float x = u / .38f; return x * x * (3 - 2 * x) * (.35f + .65f * x); }
        float x = (u - .38f) / .62f;
        return std::exp(-3.4f * x) * (1 - x * x);
    }
    void go(float* L, float* R) override {
        for (int i = 0; i < BLOCK; ++i) { float a, b; two(a, b, .5f), L[i] = .55f * rum[0].go(a, .012f), R[i] = .55f * rum[1].go(b, .012f); }
        for (auto& o : w) {
            o.t += (float)BLOCK / RATE;
            if (o.t > o.len) o.t = -r.in(0, 4), o.len = r.in(7, 17), o.a = r.in(.6f, 1.1f), o.pan = r.in(.25f, .75f);
            float e1 = o.a * swell(o.t / o.len), e = o.e, st = (e1 - e) / BLOCK, gl = 1.2f * std::sqrt(1 - o.pan), gr = 1.2f * std::sqrt(o.pan), k = .025f + .30f * e1 * e1, fizz = o.t / o.len > .38f ? .22f : .10f;
            o.e = e1;
            if (e <= 0 && e1 <= 0) continue;
            for (int i = 0; i < BLOCK; ++i) {
                float a, b;
                two(a, b, .4f), e += st;
                L[i] += gl * e * (o.l[0].go(a, k) + fizz * e * (a - o.h[0].go(a, .3f))), R[i] += gr * e * (o.l[1].go(b, k) + fizz * e * (b - o.h[1].go(b, .3f)));
            }
        }
    }
};
struct Fire : Maker {
    Low a_[2], b_[2], h[2];
    Drift much{.8f}, flame{1};
    Pings<24> sparks;
    int more = 0;                          // sparks come in little bursts
    using Maker::Maker;
    void go(float* L, float* R) override {
        float f0 = flame.x * much.x, f = flame.go(r, .5f, 1.35f, .25f, .10f) * much.go(r, .7f, 1.15f, 5), st = (f - f0) / BLOCK;
        for (int i = 0; i < BLOCK; ++i) {
            float a, b, g = (f0 += st);
            two(a, b, .6f);
            L[i] = g * (1.6f * b_[0].go(a_[0].go(a, .03f), .02f) + .020f * (a - h[0].go(a, .2f))), R[i] = g * (1.6f * b_[1].go(a_[1].go(b, .03f), .02f) + .020f * (b - h[1].go(b, .2f)));
        }
        if (events(r, 2.4f)) more += 1 + (int)(r.p() * r.p() * 7);
        if (more > 0 && r.p() < .35f) --more, sparks.add(r, r.octaves(800, 5200), r.octaves(.0006f, .004f), .08f + .55f * r.p() * r.p() * r.p(), .00025f);
        if (events(r, .22f)) sparks.add(r, r.octaves(220, 600), r.in(.006f, .014f), r.in(.12f, .3f), .001f); // a log gives way
        sparks.mix(L, R);
    }
};
struct Wind : Maker {
    Band b[2], c[2];
    Low d[2];
    Drift pitch{450}, side{1}, gust{.6f};
    using Maker::Maker;
    void go(float* L, float* R) override {
        float g0 = gust.x * gust.x, p = pitch.go(r, 260, 820, 3.5f, .008f), s = side.go(r, .85f, 1.2f, 5, .006f), g1 = gust.go(r, .3f, 1.1f, 3, .008f), st = (g1 * g1 - g0) / BLOCK;
        float f = 2 * std::sin(3.14159f * p / RATE), f2 = f * s, hi = f * 2.3f;
        for (int i = 0; i < BLOCK; ++i) {
            float x, y, g = (g0 += st);
            two(x, y, .3f);
            L[i] = g * (.62f * b[0].go(x, f, .22f) + .10f * c[0].go(x, hi, .3f)) + .5f * d[0].go(x, .018f), R[i] = g * (.62f * b[1].go(y, f2, .22f) + .10f * c[1].go(y, hi, .3f)) + .5f * d[1].go(y, .018f);
        }
    }
};
struct Stream : Maker {
    Band b[2];
    Low l[2];
    Drift much{1};
    Pings<48> bubbles;
    using Maker::Maker;
    void go(float* L, float* R) override {
        float g0 = much.x, g = much.go(r, .8f, 1.2f, 2), st = (g - g0) / BLOCK;
        for (int i = 0; i < BLOCK; ++i) {
            float x, y, v = (g0 += st);
            two(x, y, .2f);
            L[i] = v * (.16f * b[0].go(x, .13f, .9f) + .22f * l[0].go(x, .04f)), R[i] = v * (.16f * b[1].go(y, .13f, .9f) + .22f * l[1].go(y, .04f));
        }
        for (int n = events(r, 85 * g); n-- > 0;) { float p = r.p(), hz = r.octaves(380, 2600); bubbles.add(r, hz, r.in(5, 16) / hz, .035f + .28f * p * p * p, .0016f, r.in(.02f, .22f)); } // small ones are high and short
        bubbles.mix(L, R);
    }
};
struct Crickets : Maker {
    struct One { float d, a, l, r_, gap, wait, ph = 0, t = 0; int each, left = 0; } c[5];
    Low q[2];
    Band far_[2];
    explicit Crickets(uint64_t s) : Maker(s) {
        for (int i = 0; i < 5; ++i) { float pan = .1f + .2f * i; c[i] = {2 * r.in(3700, 4900) / RATE, i == 2 ? .24f : r.in(.06f, .15f), std::sqrt(1 - pan), std::sqrt(pan), r.in(.030f, .040f), r.in(0, 1.5f)}; c[i].each = 3 + (r.p() < .4f); }
    }
    void go(float* L, float* R) override {
        for (int i = 0; i < BLOCK; ++i) { float x, y; two(x, y, .3f); L[i] = .20f * q[0].go(x, .02f) + .004f * far_[0].go(x, .56f, .08f), R[i] = .20f * q[1].go(y, .02f) + .004f * far_[1].go(y, .56f, .08f); }
        for (auto& o : c) for (int i = 0; i < BLOCK; ++i) {
            if (o.left <= 0) {
                if ((o.wait -= 1.f / RATE) > 0) continue;
                o.left = o.each, o.t = 0;
            }
            float u = o.t / (o.gap * .62f);  // sounds for a little more than half of each beat
            if (u < 1) { float e = 4 * u * (1 - u), s = wave(o.ph) * o.a * e * e; L[i] += s * o.l, R[i] += s * o.r_; if ((o.ph += o.d) >= 1) o.ph -= 2; }
            if ((o.t += 1.f / RATE) >= o.gap) { o.t = 0; if (!--o.left) o.wait = r.p() < .09f ? r.in(2, 7) : o.gap * r.in(9, 14); }
        }
    }
};
struct Brown : Maker {
    Low a[2], b[2];
    using Maker::Maker;
    void go(float* L, float* R) override {
        for (int i = 0; i < BLOCK; ++i) { // falls by 6 dB with every octave; what is too low to be heard is taken out
            float x, y;
            two(x, y, .45f), x = a[0].go(x, .006f), y = a[1].go(y, .006f);
            L[i] = 3.6f * (x - b[0].go(x, .0022f)), R[i] = 3.6f * (y - b[1].go(y, .0022f));
        }
    }
};
std::unique_ptr<Maker> maker(int k, uint64_t s) {
    switch (k) {
    case RAIN: return std::make_unique<Rain>(s);
    case WAVES: return std::make_unique<Waves>(s);
    case FIRE: return std::make_unique<Fire>(s);
    case WIND: return std::make_unique<Wind>(s);
    case STREAM: return std::make_unique<Stream>(s);
    case CRICKETS: return std::make_unique<Crickets>(s);
    }
    return std::make_unique<Brown>(s);
}
float soft(float x) { float a = std::abs(x); return a < .6f ? x : std::copysign(.6f + .36f * std::tanh((a - .6f) / .36f), x); } // never more than .96

struct Live { // what the window says to the thread
    std::atomic<float> level[KINDS]{}, vol{.5f};
    std::atomic<bool> stop{false}, now{false}, moved{false}, over{false}; // now: Barq closes; moved: there is another output
    std::atomic<ULONGLONG> end{0};                      // 0: when somebody stops it
};
struct Mixer {
    std::unique_ptr<Maker> m[KINDS];
    float g[KINDS]{}, vol = 0, fade = 0;                // fade: 0 to 1 at the beginning, and back at the end
    uint64_t seed;
    explicit Mixer(uint64_t s) : seed(s) {}
    static constexpr float SLOW = 45000;                // how long the end by the clock takes, in ms
    bool go(float* out, const Live& l, ULONGLONG t) {   // BLOCK pairs; false: it is silent now, and for good
        float L[BLOCK], R[BLOCK], sumL[BLOCK]{}, sumR[BLOCK]{};
        ULONGLONG e = l.end;
        float late = !e ? 1.f : t >= e ? 0.f : std::min(1.f, (e - t) / SLOW);
        for (int k = 0; k < KINDS; ++k) {
            float want = l.level[k], a = g[k], b = std::abs(want - a) < .0005f ? want : a + (want - a) * .10f;
            g[k] = b;
            if (a <= 0 && b <= 0) { m[k].reset(); continue; }
            if (!m[k]) m[k] = maker(k, seed + k * 7919 + 1);
            m[k]->go(L, R);
            for (int i = 0; i < BLOCK; ++i) { float v = a + (b - a) * (i + 1) / BLOCK; v *= v, sumL[i] += L[i] * v, sumR[i] += R[i] * v; } // squared: the ear hears loudness that way
        }
        bool down = l.stop || late <= 0;
        float v0 = vol * fade * fade;
        fade = std::clamp(fade + (down ? (l.now ? -.12f : -.022f) : .009f), 0.f, 1.f);
        float w = l.vol, target = w * w * late * late;
        vol = vol <= 0 ? target : vol + (target - vol) * .10f;
        float v1 = vol * fade * fade;
        for (int i = 0; i < BLOCK; ++i) { float v = v0 + (v1 - v0) * (i + 1) / BLOCK; out[2 * i] = soft(sumL[i] * v), out[2 * i + 1] = soft(sumR[i] * v); }
        return !down || fade > 0;
    }
};

// ================================================================ the way out
#ifndef BARQ_PROF
struct Out { // the speakers Windows uses by default, shared with everybody else
    ComPtr<IAudioClient> c;
    ComPtr<IAudioRenderClient> r;
    UINT32 size = 0;
    bool open() {
        r.Reset(), c.Reset();
        ComPtr<IMMDeviceEnumerator> e;
        ComPtr<IMMDevice> d;
        WAVEFORMATEX f{WAVE_FORMAT_IEEE_FLOAT, 2, RATE, RATE * 8, 8, 32, 0};
        return SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e))) && SUCCEEDED(e->GetDefaultAudioEndpoint(eRender, eMultimedia, &d)) &&
               SUCCEEDED(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)c.GetAddressOf())) &&
               SUCCEEDED(c->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY | AUDCLNT_STREAMFLAGS_NOPERSIST, 2500000, 0, &f, nullptr)) &&
               SUCCEEDED(c->GetBufferSize(&size)) && size >= BLOCK * 2 && SUCCEEDED(c->GetService(IID_PPV_ARGS(&r)));
    }
    int room() { UINT32 p = 0; return FAILED(c->GetCurrentPadding(&p)) ? -1 : (int)(size - p); } // -1: the output is gone
    bool put(const float* s) { BYTE* b = nullptr; if (FAILED(r->GetBuffer(BLOCK, &b))) return false; memcpy(b, s, BLOCK * 8); return SUCCEEDED(r->ReleaseBuffer(BLOCK, 0)); }
    void start() { c->Start(); }
    void rest() { for (int i = 0; i < 30; ++i) { UINT32 p = 0; if (FAILED(c->GetCurrentPadding(&p)) || !p) break; Sleep(12); } c->Stop(); }
};
#else
struct Out { // test builds are never heard: a file in the data folder, at the pace of real speakers, for a minute at most
    HANDLE f = INVALID_HANDLE_VALUE;
    ULONGLONG t0 = 0;
    long long n = 0;
    bool open() {
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        f = CreateFileW((data_dir() + L"\\hum.raw").c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
        t0 = GetTickCount64(), n = 0;
        only_said(L"hum plays");
        return f != INVALID_HANDLE_VALUE;
    }
    int room() { return (int)std::clamp((long long)(GetTickCount64() - t0) * RATE / 1000 + RATE / 4 - n, 0ll, (long long)RATE / 4); }
    bool put(const float* s) { DWORD g; n += BLOCK; return n > RATE * 60ll || WriteFile(f, s, BLOCK * 8, &g, nullptr); }
    void start() {}
    void rest() { CloseHandle(f), f = INVALID_HANDLE_VALUE, only_said(L"hum ends"); }
};
#endif
void play_(const std::shared_ptr<Live>& l, uint64_t seed, const std::function<void(bool)>& done) { // on a thread of its own
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL); // it has little to do, but that in time
    _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON), _MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_ON);
    Mixer m(seed);
    Out o;
    float b[BLOCK * 2];
    bool on = true, ok = o.open();
    if (!ok) return done(false);
    auto fill = [&]() { int r = o.room(); for (; r >= BLOCK && on; r -= BLOCK) { on = m.go(b, *l, GetTickCount64()); if (!o.put(b)) return false; } return r >= 0; };
    ok = fill(), o.start();
    while (on) {
        Sleep(l->now ? 20 : 100);
        if (!l->moved.exchange(false) && (ok = fill())) continue;
        m.fade = 0; // begins softly at the new place
        for (int i = 0; i < 20 && !l->stop && !(ok = o.open()); ++i) Sleep(500);
        if (!ok || l->stop) break;
        fill(), o.start();
    }
    if (ok) o.rest();
    done(ok);
}

// A call or a song begins: quiet. It is over: go on. Only a beginning counts, so who presses play during a song gets both.
struct Polite {
    int was = 0, held = 0;                               // 1 a call, 2 a song
    int step(int now, bool playing) {                    // -1 be quiet, 1 go on
        int fresh = now & ~was;
        was = now;
        if (playing && fresh) return held |= fresh, -1;
        if (held && !playing) { held |= fresh; if (!(now & held)) return held = 0, 1; }
        return 0;
    }
};
}

// ================================================================ on and off
static std::shared_ptr<Live> live_;
static Polite polite;
static bool by_focus = false;
static void hum_look();
static float level(int k) { return std::clamp(cfg.f(kinds[k].key, kinds[k].def), 0.f, 1.f); }
static void tell_all() { if (live_) { for (int k = 0; k < KINDS; ++k) live_->level[k] = level(k); live_->vol = std::clamp(cfg.f("hum.vol", .6f), 0.f, 1.f); } }
static ULONGLONG end_at() { float m = cfg.f("hum.end", 0); return m > 0 ? GetTickCount64() + (ULONGLONG)(m * 60000) : 0; }
static bool any_level() { for (int k = 0; k < KINDS; ++k) if (level(k) > 0) return true; return false; }
bool hum_on() { return live_ != nullptr; }
static ULONGLONG ends = 0;
static void begin() {
    if (live_ || demo) return;
    if (!any_level()) cfg.set(kinds[RAIN].key, .6f);
    live_ = std::make_shared<Live>(), tell_all(), live_->end = ends;
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    bg([l = live_, s = (uint64_t)q.QuadPart] {
        play_(l, s, [l](bool ok) {
            l->over = true;
            ui([l, ok] {
                if (live_ != l) return;
                live_ = nullptr, by_focus = false, hum_look();
                if (!ok) note_say({L"", 0xE74F, T(L"No sound output", L"ما في مخرج صوت"), T(L"Windows gives Barq none right now", L"ويندوز مش عاطي برق ولا واحد هسا"), {0, 0, 0, 0}, true}, 4000);
            });
        });
    });
    hum_look();
}
static void hush() { if (live_) live_->stop = true, live_ = nullptr, hum_look(); }
void hum_play() { polite.held = 0, ends = end_at(), begin(); }
void hum_stop() { polite.held = 0, by_focus = false, hush(), hum_look(); }
void hum_end() {
    if (!live_) return;
    auto l = live_;
    l->now = true, l->stop = true, live_ = nullptr;
    for (int i = 0; i < 30 && !l->over; ++i) Sleep(20);
}
void hum_changed(const string& k) {
    tell_all();
    if (k == "hum.end" && (live_ || polite.held)) { ends = end_at(); if (live_) live_->end = ends; }
}
#ifdef BARQ_PROF
static int test_loud = 0; // a call or a song that is none
#endif
void hum_tick() { // once a second; nothing of it asks Windows anything
    static int part = -1, song = 0;
    int p, r;
    focus_state(p, r);
    if (part >= 0 && p != part && cfg.b("hum.focus", false)) {
        if (p == 1 && !live_ && !polite.held) hum_play(), by_focus = true;
        else if (p != 1 && by_focus) hum_stop();
    }
    part = p;
    song = media.any && media.playing ? song + 1 : 0; // what is only flicked through does not count
    int now = (cfg.b("hum.call", true) && uses_now & 2 ? 1 : 0) | (cfg.b("hum.song", true) && song > 2 ? 2 : 0);
#ifdef BARQ_PROF
    now = test_loud;
#endif
    if (polite.held && ends && GetTickCount64() >= ends) hum_stop();
    int s = polite.step(now, live_ != nullptr);
    if (s < 0) { bool f = by_focus; hush(), by_focus = f; }
    if (s > 0) begin();
    static wstring dev;
    if (dev != sound.dev) { if (live_ && !dev.empty()) live_->moved = true; dev = sound.dev; }
    if (!live_ && !polite.held) ends = 0;
}
static wstring what_plays() {
    wstring o;
    for (auto& k : kinds) if (cfg.f(k.key, k.def) > 0) o += (o.empty() ? L"" : T(L", ", L"، ")) + wstring(T(k.en, k.arb));
    return o;
}
static wstring state_words() {
    if (polite.held) return polite.held & 1 ? T(L"Quiet during the call", L"ساكت وقت المكالمة") : T(L"Quiet while something plays", L"ساكت طول ما في إشي شغّال");
    if (!live_) return T(L"Nothing plays", L"ما في إشي شغّال");
    int m = ends ? (int)(((long long)ends - (long long)GetTickCount64() + 59999) / 60000) : 0;
    return what_plays() + (m > 0 ? fmt(T(L"  ·  %d min left", L"  ·  باقي %d دقيقة"), m) : L"");
}
float hum_mark(Surface* s, float right, float cy, float a) { // in the island: what plays, a click stops it
    if (!live_ && !polite.held) return 0;
    if (!s) return 30;
    Rc r{right - 26, cy - 13, 26, 26};
    uint64_t k = id("hummark");
    int top = 0;
    for (int i = 1; i < KINDS; ++i) if (level(i) > level(top)) top = i;
    s->fill(r, 13, fade(th.fill2, a * (.5f + .5f * s->hov(k))));
    if (s->over(k)) s->glyph(0xE71A, r, 11, fade(th.text, a));
    else if (polite.held) s->glyph(0xE769, r, 11, fade(th.dim, a));
    else s->emoji(kinds[top].emo, r, 14);
    s->hit(k, r, [](const Ev& e) { if (e.kind == RCLICK) hum_open(); else hum_stop(); }, CLICK | RCLICK, state_words() + T(L". Click to stop.", L". اكبس ليوقف."));
    return 30;
}

// ================================================================ mixes
struct Blend { wstring name; float v[KINDS]{}; };
static vector<Blend> blends_read(const wstring& s) { // "Name:rain=0.5,fire=0.2|..."
    vector<Blend> o;
    for (auto& e : split(s, L'|')) {
        size_t c = e.find(L':');
        Blend b{trim(e.substr(0, c))};
        if (c == wstring::npos || b.name.empty() || o.size() >= 8) continue;
        for (auto& p : split(e.substr(c + 1), L',')) if (size_t q = p.find(L'='); q != wstring::npos) for (int k = 0; k < KINDS; ++k) if (p.substr(0, q) == kinds[k].id) { float f = (float)_wtof(p.c_str() + q + 1); b.v[k] = f > 0 && f <= 1 ? f : 0; }
        if (std::any_of(b.v, b.v + KINDS, [](float f) { return f > 0; })) o.push_back(b);
    }
    return o;
}
static wstring blends_write(const vector<Blend>& v) {
    wstring o;
    for (auto& b : v) {
        o += (o.empty() ? L"" : L"|") + b.name + L":";
        bool first = true;
        for (int k = 0; k < KINDS; ++k) if (b.v[k] > 0) o += (first ? L"" : L",") + wstring(kinds[k].id) + fmt(L"=%.2f", b.v[k]), first = false;
    }
    return o;
}
static vector<Blend> ready_made() {
    return {{T(L"Rainy night", L"ليلة مطر"), {.7f, 0, 0, 0, 0, .4f}}, {T(L"By the sea", L"عالبحر"), {0, .8f, 0, .4f}}, {T(L"Fireplace", L"جنب النار"), {.4f, 0, .8f}},
            {T(L"In the valley", L"بالوادي"), {0, 0, 0, .4f, .7f, .3f}}, {T(L"Storm outside", L"عاصفة برّا"), {.8f, 0, 0, .7f, 0, 0, .3f}}, {T(L"Only brown", L"بس بنّي"), {0, 0, 0, 0, 0, 0, .7f}}};
}
static void blend_use(const Blend& b) {
    for (int k = 0; k < KINDS; ++k) cfg.v[kinds[k].key] = fmt(L"%.2f", b.v[k]);
    cfg.dirty = true, config_changed("hum.l."), hum_play(), hum_look();
}
static bool blend_now(const Blend& b) { for (int k = 0; k < KINDS; ++k) if (std::abs(level(k) - b.v[k]) > .006f) return false; return true; }

// ================================================================ the window
namespace {
struct HumWin : WinFrame {
    Edit name_;
    HumWin() : WinFrame(0xE8D6, T(L"Sounds to focus by", L"أصوات للتركيز")) { name_.enter = [this] { keep(); }; }
    void closed() override;
    void keep() {
        Blend b{trim(name_.t)};
        std::erase_if(b.name, [](wchar_t c) { return wcschr(L"|:,=\n\r", c) != nullptr; });
        if (b.name.size() > 18) b.name.resize(18);
        for (int k = 0; k < KINDS; ++k) b.v[k] = level(k);
        if (b.name.empty() || !any_level()) return;
        auto v = blends_read(cfg.s("hum.mixes"));
        std::erase_if(v, [&](auto& x) { return x.name == b.name; });
        if (v.size() >= 8) v.erase(v.begin());
        v.push_back(b), cfg.set("hum.mixes", blends_write(v)), name_.put(L""), focus = nullptr;
    }
    void paint() override {
        Rc r = frame_();
        float y = r.y;
        bool on = live_ || polite.held;
        Rc p{r.x, y, r.w, 64};
        fill(p, 18 * th.radius, th.fill);
        Rc b{p.x + 10, p.y + 9, 46, 46};
        uint64_t k0 = id("humgo");
        fill(b, 23, mix(th.accent, th.text, hov(k0) * .15f)), glyph(on ? 0xE71A : 0xE768, b, 17, th.on_accent), hit(k0, b, [on](const Ev&) { on ? hum_stop() : hum_play(); }, CLICK, on ? T(L"Stop", L"وقّف") : T(L"Play", L"شغّل"));
        text(on ? state_words() : wstring(T(L"Press play. Barq calculates every sound itself.", L"اكبس تشغيل. برق بيحسب كل الأصوات لحاله.")), {p.x + 70, p.y, p.w - 70 - 220, p.h}, 13.5f, th.text, LEFT, 600, TF_WRAP);
        glyph(0xE767, {p.r() - 206, p.y, 24, p.h}, 15, th.dim);
        slider(id("humvol"), {p.r() - 176, p.cy() - 3, 158, 6}, cfg.f("hum.vol", .6f), [](float f) { cfg.set("hum.vol", f); });
        y += 74;
        float cw = (r.w - 10) / 2;
        for (int k = 0; k < KINDS + 1; ++k) {
            Rc c{r.x + (k & 1) * (cw + 10), y + (k >> 1) * 64.f, cw, 56};
            fill(c, 15 * th.radius, k < KINDS && level(k) > 0 ? mix(th.fill, th.accent, .16f) : th.fill);
            if (k == KINDS) {
                text(T(L"Ends by itself after minutes, slowly", L"بيوقف لحاله بعد دقايق، شوي شوي"), {c.x + 14, c.y + 3, c.w - 24, 18}, 12, th.dim, LEFT, 600);
                static const int m[] = {0, 15, 30, 60, 120};
                int cur = 0;
                for (int i = 0; i < 5; ++i) if ((int)cfg.f("hum.end", 0) == m[i]) cur = i;
                segs(id("humend"), {c.x + 10, c.y + 23, c.w - 20, 28}, {T(L"No", L"لا"), L"15", L"30", L"60", L"120"}, cur, [](int i) { cfg.set("hum.end", (float)m[i]); });
                break;
            }
            emoji(kinds[k].emo, {c.x + 10, c.y, 34, c.h}, 21);
            text(T(kinds[k].en, kinds[k].arb), {c.x + 52, c.y + 7, c.w - 66, 20}, 13.5f, th.text, LEFT, 600);
            slider(id("huml", k), {c.x + 52, c.y + 35, c.w - 70, 6}, level(k), [k](float f) { cfg.set(kinds[k].key, f < .02f ? 0.f : f); });
        }
        y += 4 * 64 + 6;
        text(T(L"Mixes", L"خلطات"), {r.x + 4, y, r.w, 22}, 13, th.accent, LEFT, 700), y += 26;
        auto ready = ready_made(), own = blends_read(cfg.s("hum.mixes"));
        float x = r.x;
        for (size_t i = 0; i < ready.size() + own.size(); ++i) {
            bool mine = i >= ready.size();
            const Blend& b = mine ? own[i - ready.size()] : ready[i];
            float w = tw(b.name, 13, 600) + (mine ? 50 : 28);
            if (x + w > r.r()) x = r.x, y += 38;
            Rc c{x, y, w, 32};
            uint64_t k = id("humx", i);
            bool now = blend_now(b);
            fill(c, 16 * th.radius, now ? th.accent : mix(th.fill, th.fill2, hov(k)));
            text(b.name, {c.x + 14, c.y, c.w - (mine ? 40 : 16), c.h - 1}, 13, now ? th.on_accent : th.text, LEFT, 600);
            hit(k, c, [b](const Ev&) { blend_use(b); });
            if (mine) iconbtn(k ^ 3, {c.r() - 30, c.y + 3, 26, 26}, 0xE711, [n = b.name] { auto v = blends_read(cfg.s("hum.mixes")); std::erase_if(v, [&](auto& q) { return q.name == n; }), cfg.set("hum.mixes", blends_write(v)); }, T(L"Delete", L"احذف"), 9);
            x += w + 8;
        }
        y += 42;
        field(id("humname"), {r.x, y, r.w - 178, 38}, name_, T(L"Name for your own mix", L"اسم لخلطة من عندك"), 0xE70F);
        button(id("humkeep"), {r.r() - 170, y, 170, 38}, 0xE74E, T(L"Keep this mix", L"احفظ هالخلطة"), [this] { keep(); }, true);
    }
};
}
static HumWin* win = nullptr;
void HumWin::closed() { dead = true; if (win == this) win = nullptr; }
static void hum_look() { shell_update(), island_touch_all(), settings_touch(); if (win) win->touch(); }
void hum_minute() { if (win && ends) win->touch(); }
void hum_open() {
    if (!win) win = new HumWin, win->start(660, 670, T(L"Sounds to focus by", L"أصوات للتركيز"));
    win->show(true), activate(win->h);
}
void hum_rows(Surface& u, Rows& s) {
    s.head(T(L"Sounds to focus by", L"أصوات للتركيز"));
    Rc r = s.row(T(L"Rain, waves, fire, wind, crickets...", L"مطر وموج ونار وهوا وصراصير..."), T(L"Calculated by Barq while they play, without files or internet. Mix them as you like.", L"برق بيحسبهم وهمّ شغّالين، بدون ملفات ولا نت. اخلطهم زي ما بدك."), 58, 270, 0xE8D6);
    bool on = live_ || polite.held;
    u.button(id("humopen"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Open", L"افتح"), hum_open, true);
    u.button(id("humplay"), {r.r() - 248, r.cy() - 18, 114, 36}, on ? 0xE71A : 0xE768, on ? T(L"Stop", L"وقّف") : T(L"Play", L"شغّل"), [on] { on ? hum_stop() : hum_play(); });
    s.sw(T(L"Together with the focus turns", L"مع جولات التركيز"), T(L"They begin with the work and end with it", L"بيبدأوا مع الشغل وبيوقفوا معه"), "hum.focus", false);
    s.sw(T(L"Quiet during a call", L"يسكت وقت المكالمة"), cfg.b("uses.on", true) ? T(L"As soon as a program opens the microphone; afterwards they go on", L"أول ما برنامج يفتح المايك، وبعدها بيكمّل") : T(L"Needs \"Show when they are in use\" on the page Quick tools", L"بدها \"بيّن لما يكونوا شغّالين\" من صفحة الأدوات السريعة"), "hum.call", true);
    s.sw(T(L"Quiet when a song or a film starts", L"يسكت لما تبدأ أغنية أو فيلم"), T(L"And goes on when it is over", L"وبيكمّل لما تخلص"), "hum.song", true);
}

// ================================================================ looked at by numbers, never heard
namespace {
struct Seen_ { double rms = 0, peak = 0, dc = 0, low = 0, mid = 0, high = 0, again = 0, jump = 0; }; // low: below 300 Hz, high: above 2500 Hz, as parts of 1; again: how alike it is to itself later
Seen_ measure(const vector<float>& s) { // one ear
    Seen_ o;
    double l = 0, h = 0, el = 0, eh = 0, all = 0;
    const double kl = 1 - std::exp(-6.2831853 * 300 / RATE), kh = 1 - std::exp(-6.2831853 * 2500 / RATE);
    for (size_t i = 0; i < s.size(); ++i) {
        double x = s[i];
        all += x * x, o.dc += x, o.peak = std::max(o.peak, std::abs(x)), l += kl * (x - l), h += kh * (x - h), el += l * l, eh += (x - h) * (x - h);
        if (i) o.jump = std::max(o.jump, std::abs(x - s[i - 1]));
    }
    o.rms = std::sqrt(all / s.size()), o.dc /= s.size(), o.low = el / all, o.high = eh / all, o.mid = std::max(0., 1 - o.low - o.high);
    // The same samples again? A 50th of a second is looked for in all that comes at least a second later. Without the low
    // notes, which are alike everywhere.
    const size_t N = 1023;
    vector<float> d(s.size());
    for (size_t i = 2; i < s.size(); ++i) d[i] = s[i] - 2 * s[i - 1] + s[i - 2];
    vector<double> before(s.size() + 1);
    for (size_t i = 0; i < s.size(); ++i) before[i + 1] = before[i] + (double)d[i] * d[i];
    for (size_t a = RATE / 2, tries = 0; tries < 2 && a + N + RATE < s.size(); a += RATE * 2, ++tries) {
        double ea = before[a + N] - before[a];
        for (size_t b = a + RATE; b + N < s.size() && b < a + RATE * 4; ++b) {
            double eb = before[b + N] - before[b];
            float c = 0;
            if (eb < ea * .25 || eb > ea * 4) continue;
            for (size_t i = 0; i < N; i += 3) c += d[a + i] * d[b + i];
            o.again = std::max(o.again, 3 * std::abs((double)c) / std::sqrt(ea * eb + 1e-20));
        }
    }
    return o;
}
vector<float> rendered(int k, double sec, uint64_t seed, float* both = nullptr) { // one kind alone, as loud as it gets
    auto m = maker(k, seed);
    vector<float> o;
    float L[BLOCK], R[BLOCK];
    double lr = 0, ll = 0, rr = 0;
    for (int i = 0; i < (int)(sec * 100); ++i) { m->go(L, R), o.insert(o.end(), L, L + BLOCK); for (int j = 0; j < BLOCK; ++j) lr += L[j] * R[j], ll += L[j] * L[j], rr += R[j] * R[j]; }
    if (both) *both = (float)(lr / std::sqrt(ll * rr + 1e-20));
    return o;
}
}
bool selftest_hum() {
    unsigned fz = _MM_GET_FLUSH_ZERO_MODE(), dz = _MM_GET_DENORMALS_ZERO_MODE();
    _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON), _MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_ON);
    bool ok = true;
    for (int k = 0; k < KINDS; ++k) {
        float both = 0;
        auto s = rendered(k, 6, 5 + k, &both);
        Seen_ m = measure(s);
        bool good = m.rms > .015 && m.rms < .22 && m.peak < 1.1 && std::abs(m.dc) < .012 && m.again < (k == CRICKETS ? .98 : .7) && both > -.1f && both < .97f;
        for (float x : s) good &= std::isfinite(x);
        if (k == BROWN) good &= m.low > .5 && m.high < .05;
        if (k == RAIN) good &= m.high > .3;
        if (k == CRICKETS) good &= m.high > .3;
        if (k == WIND || k == FIRE) good &= m.high < .3;
#ifdef BARQ_PROF
        printf("%s hum %ls: rms %.3f peak %.2f dc %.4f low %.2f mid %.2f high %.2f again %.2f ears %.2f\n", good ? "ok   " : "FAILED", kinds[k].id, m.rms, m.peak, m.dc, m.low, m.mid, m.high, m.again, both);
#endif
        ok &= good && rendered(k, .1, 77) != rendered(k, .1, 78);
    }
    auto loop = rendered(RAIN, 2.5, 9);     // and a real loop is found
    loop.insert(loop.end(), loop.begin(), loop.end()), ok &= measure(loop).again > .98;
    // all at once and as loud as possible: never over the top, a soft beginning and a soft end
    Live l;
    for (auto& x : l.level) x = 1;
    l.vol = 1;
    Mixer m(3);
    float b[BLOCK * 2], peak = 0, first = 0;
    double loud = 0;
    ULONGLONG t = 1000000;
    for (int i = 0; i < 400; ++i, t += 10) { ok &= m.go(b, l, t); for (float x : b) peak = std::max(peak, std::abs(x)), loud += x * x; if (!i) for (float x : b) first = std::max(first, std::abs(x)); }
    ok &= peak <= .961f && peak > .3f && first < .001f && loud > 1000;
    l.stop = true;
    int n = 0;
    bool on = true;
    while (on && n < 200) on = m.go(b, l, t += 10), ++n;
    ok &= !on && n > 30 && n < 60 && std::abs(b[BLOCK * 2 - 1]) < 1e-6f && std::abs(b[BLOCK * 2 - 2]) < 1e-6f;
    // the end by the clock: slower and slower, then nothing
    l.stop = false, l.end = t + 60000;
    Mixer q(4);
    auto power = [&](ULONGLONG at) { double e = 0; for (int i = 0; i < 150; ++i) { q.go(b, l, at); if (i > 110) for (float x : b) e += x * x; } return e; };
    double e0 = power(t), e1 = power(t + 40000), e2 = power(t + 56000);
    ok &= e1 < e0 * .3 && e2 < e1 * .1 && e2 > 0;
    on = true;
    for (n = 0; on && n < 200; ++n) on = q.go(b, l, t + 60001);
    ok &= !on;
    // a kind that is not wanted costs nothing, and comes in softly
    Live s;
    Mixer z(5);
    z.go(b, s, t);
    ok &= std::none_of(std::begin(z.m), std::end(z.m), [](auto& p) { return (bool)p; });
    s.level[WIND] = .5f, z.go(b, s, t), ok &= z.m[WIND] && !z.m[RAIN];
    s.level[WIND] = 0;
    for (int i = 0; i < 200; ++i) z.go(b, s, t);
    ok &= !z.m[WIND];
    // manners
    Polite p;
    ok &= p.step(0, true) == 0 && p.step(1, true) == -1 && p.step(1, false) == 0 && p.step(3, false) == 0 && p.step(2, false) == 0 && p.step(0, false) == 1 && p.held == 0;
    ok &= p.step(2, false) == 0 && p.step(2, true) == 0 && p.step(3, true) == -1 && p.step(2, false) == 1; // a song was there before: only the call counts
    p.held = 0, ok &= p.step(0, false) == 0;
    // mixes, also broken ones
    auto v = blends_read(L"Mine:rain=0.50,fire=0.25|:rain=1|Empty:|Odd:rain=7,what=1,wind=nan,brown=0.10|no");
    ok &= v.size() == 2 && v[0].name == L"Mine" && v[0].v[RAIN] == .5f && v[0].v[FIRE] == .25f && v[1].v[RAIN] == 0 && v[1].v[WIND] == 0 && v[1].v[BROWN] == .1f;
    ok &= blends_write({v[0]}) == L"Mine:rain=0.50,fire=0.25" && blends_read(blends_write(v)).size() == 2;
    _MM_SET_FLUSH_ZERO_MODE(fz), _MM_SET_DENORMALS_ZERO_MODE(dz);
    return ok;
}
#ifdef BARQ_PROF
void test_hum(int n) {
    if (n == 1) hum_play();
    if (n == 2) hum_stop();
    if (n >= 10 && n < 14) test_loud = n - 10;
    if (n == 3) write_file(data_dir() + L"\\hum.txt", utf8(fmt(L"on %d held %d focus %d: %s\n", live_ != nullptr, polite.held, by_focus, state_words().c_str())));
    if (n == 4) focus_start();
    if (n == 5) timer_start(0, false);
    if (n == 6) blend_use(ready_made()[0]);
    if (n == 7) bg([] { // a minute of each for looking at the numbers, and what it costs
        string o;
        _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON), _MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_ON);
        for (int k = 0; k <= KINDS; ++k) {
            FILETIME x0, a, b;
            GetThreadTimes(GetCurrentThread(), &x0, &x0, &x0, &a); // other programs work as well, so not by the clock
            vector<float> s;
            if (k < KINDS) s = rendered(k, 60, 99 + k);
            else { Live l; for (auto& x : l.level) x = .8f; Mixer m(9); float x[BLOCK * 2]; for (int i = 0; i < 6000; ++i) { m.go(x, l, 1000); for (int j = 0; j < BLOCK; ++j) s.push_back(x[2 * j]); } }
            GetThreadTimes(GetCurrentThread(), &x0, &x0, &x0, &b);
            double ms = (b.dwLowDateTime - a.dwLowDateTime) / 10000.;
            // the loudness of every tenth of a second against itself 2 to 25 seconds later
            vector<double> e(600);
            double mean = 0, var = 0, worst = 0, least = 1e9, most = 0;
            int lag_ = 0;
            for (int i = 0; i < 600; ++i) { for (int j = 0; j < RATE / 10; ++j) { double x = s[i * (RATE / 10) + j]; e[i] += x * x; } e[i] = std::log10(e[i] + 1e-9), mean += e[i] / 600; }
            for (auto x : e) var += (x - mean) * (x - mean), least = std::min(least, x), most = std::max(most, x);
            for (int lag = 20; lag < 250; ++lag) { double c = 0; for (int i = 0; i + lag < 600; ++i) c += (e[i] - mean) * (e[i + lag] - mean); c *= 600. / (600 - lag) / var; if (c > worst) worst = c, lag_ = lag; }
            Seen_ m = measure(s);
            o += utf8(fmt(L"%s: one minute in %.1f ms = %.3f %% of one core; rms %.3f peak %.2f low %.2f mid %.2f high %.2f; same samples %.2f; loudness moves over %.1f dB, most alike to itself %.2f after %.1f s\n", k < KINDS ? kinds[k].id : L"all", ms, ms / 600, m.rms, m.peak, m.low, m.mid, m.high, m.again, (most - least) * 10, worst, lag_ / 10.));
        }
        write_file(data_dir() + L"\\humcost.txt", o);
    });
}
#endif
