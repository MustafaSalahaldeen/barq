// Soft sounds, calculated here: no files, nothing of anybody else. A few bells and a drop, each with a switch of its own.
#include "core.h"
#include <mmsystem.h>

static constexpr UINT_PTR T_TONE = 243;
static constexpr int RATE = 48000;
static const char* const tone_keys[TONES] = {"tone.wheel", "tone.panel", "tone.note", "tone.remind", "tone.timer"};

struct Bell { float at, hz, len, a, over; }; // when, how high, how long it rings, how loud, how much of the overtones
static const vector<Bell>& tune(int which) {
    static const vector<Bell> v[TONES] = {
        {{0, 1318.5f, .055f, .30f, 0}},                                                               // a tick
        {{0, 392.f, .16f, .34f, .1f}, {.045f, 587.3f, .20f, .26f, .1f}},                              // something opens
        {{0, 659.3f, .42f, .42f, .25f}, {.09f, 987.8f, .55f, .34f, .2f}},                             // a note
        {{0, 523.3f, .6f, .40f, .3f}, {.17f, 659.3f, .6f, .38f, .3f}, {.34f, 784.f, .95f, .40f, .3f}}, // a reminder
        {{0, 880.f, .5f, .42f, .35f}, {.20f, 698.5f, .5f, .38f, .35f}, {.62f, 880.f, .5f, .42f, .35f}, {.82f, 698.5f, .9f, .38f, .35f}}, // time is up
    };
    return v[which];
}
static vector<short> tone_make(int which, float vol) { // one channel
    float end = 0;
    for (auto& b : tune(which)) end = std::max(end, b.at + b.len);
    const int n = (int)(end * RATE);
    vector<float> f(n);
    for (auto& b : tune(which)) {
        int from = (int)(b.at * RATE), len = std::min((int)(b.len * RATE), n - from);
        for (int i = 0; i < len; ++i) {
            float t = i / (float)RATE, z = i / (float)len, up = std::min(1.f, t / .006f);
            float e = up * up * (3 - 2 * up) * std::exp(-4.2f * z) * (1 - z) * (1 - z), w = 6.2831853f * b.hz * t; // begins softly, rings out to nothing
            f[from + i] += b.a * e * (sinf(w) + b.over * std::exp(-5 * z) * (.5f * sinf(2 * w) + .22f * sinf(3.01f * w)));
        }
    }
    vector<short> o(n);
    for (int i = 0; i < n; ++i) o[i] = (short)std::lround(std::clamp(f[i], -1.f, 1.f) * std::clamp(vol, 0.f, 1.f) * 32767);
    return o;
}
static string wav_of(const vector<short>& s) {
    string o;
    auto u32 = [&](unsigned v) { o.append((char*)&v, 4); };
    auto u16 = [&](unsigned short v) { o.append((char*)&v, 2); };
    unsigned n = (unsigned)s.size() * 2;
    o += "RIFF", u32(36 + n), o += "WAVEfmt ", u32(16), u16(1), u16(1), u32(RATE), u32(RATE * 2), u16(2), u16(16), o += "data", u32(n), o.append((const char*)s.data(), n);
    return o;
}

static BOOL(WINAPI* play_)(LPCWSTR, HMODULE, DWORD) = nullptr;
static string sound_; // Windows plays from here, so it stays
static bool now_off = false;
static void sound_now(int which) {
#ifdef BARQ_PROF
    only_said(fmt(L"tone %d", which)); // tests are never heard
    return;
#endif
    if (!play_) if (HMODULE m = LoadLibraryExW(L"winmm.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) play_ = (decltype(play_))GetProcAddress(m, "PlaySoundW");
    if (!play_) return;
    play_(nullptr, nullptr, 0); // what still rings ends, before its memory changes
    sound_ = wav_of(tone_make(which, cfg.f("tone.vol", .4f)));
    play_((LPCWSTR)sound_.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}
static bool tone_quiet() { return demo || play.on || calm_on || hushed() || (timer_.on && timer_.focus) || waves_hold; }
static int waiting = -1;
bool tone(int which) {
    if (!cfg.b(tone_keys[which], false)) return false;
    if (tone_quiet()) return true; // silence is what was asked for then
    static ULONGLONG last[TONES];
    ULONGLONG n = GetTickCount64();
    if (n - last[which] < (which == TONE_WHEEL ? 40u : which == TONE_NOTE ? 1500u : 250u)) return true;
    last[which] = n;
    if (which == TONE_WHEEL) return sound_now(which), true;
    waiting = std::max(waiting, which); // a reminder is also a note: only one of them is heard
    SetTimer(host, T_TONE, 40, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i); int w = waiting; waiting = -1; if (w >= 0) sound_now(w); });
    return true;
}
void tones_end() { KillTimer(host, T_TONE); if (play_) play_(nullptr, nullptr, 0); }
void tones_rows(Surface& u, Rows& s) {
    s.head(T(L"Soft sounds", L"أصوات خفيفة"));
    static const struct { int t; const wchar_t *en, *arb; } l[] = {{TONE_NOTE, L"For a note", L"لما ييجي إشعار"}, {TONE_REMIND, L"For a reminder", L"للتذكير"}, {TONE_TIMER, L"When the timer is over", L"لما يخلص المؤقت"}, {TONE_PANEL, L"When a panel opens", L"لما تفتح قائمة"}, {TONE_WHEEL, L"In the quick wheel", L"بالدولاب السريع"}};
    bool any = false;
    for (auto& e : l) {
        any |= cfg.b(tone_keys[e.t], false);
        float y = s.y;
        s.sw(T(e.en, e.arb), L"", tone_keys[e.t], false);
        u.iconbtn(id("tonetry", e.t), {s.x + s.w - 110, y + (s.y - y - 8) / 2 - 16, 34, 34}, 0xE768, [t = e.t] { sound_now(t); }, T(L"Listen", L"اسمعه"), 13);
    }
    s.num(T(L"How loud", L"قديش عالي"), T(L"Silent in games, while you focus and when it should be quiet", L"بتسكت بالألعاب ووقت التركيز ولما بدك هدوء"), "tone.vol", .05f, 1, .4f, L"%.0f %%", .05f, 100);
}

bool selftest_tones() {
    bool ok = !tone(TONE_NOTE); // nothing is on unless it was asked for
    for (int t = 0; t < TONES; ++t) {
        auto s = tone_make(t, 1);
        int peak = 0, jump = 0;
        for (size_t i = 0; i < s.size(); ++i) { peak = std::max(peak, std::abs((int)s[i])); if (i) jump = std::max(jump, std::abs(s[i] - s[i - 1])); }
        float sec = s.size() / (float)RATE, p = peak / 32767.f;
        ok &= sec > .04f && sec < (t == TONE_WHEEL ? .1f : t == TONE_PANEL ? .4f : 2.f) && p > .08f && p < .7f;
        ok &= std::abs(s.front()) < 8 && std::abs(s[1]) < 40 && std::abs(s.back()) < 8 && std::abs(s[s.size() - 2]) < 40; // no click where it begins and ends
        ok &= jump < 32767 * .16f; // and none in between
        double sum = 0;
        for (short v : s) sum += v;
        ok &= std::abs(sum / s.size()) < 60; // around zero
        auto q = tone_make(t, .4f);
        int pq = 0;
        for (short v : q) pq = std::max(pq, std::abs((int)v));
        ok &= std::abs(pq - peak * .4f) < 3 && wav_of(q).size() == 44 + q.size() * 2;
#ifdef BARQ_PROF
        printf("ok    tone %d: %.2f s, peak %.2f, steepest %.3f\n", t, sec, p, jump / 32767.f);
#endif
    }
    return ok;
}
#ifdef BARQ_PROF
void test_tones(int n) { if (n < TONES) tone(n); else sound_now(n - TONES); }
#endif
