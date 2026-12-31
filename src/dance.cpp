// The characters move to the song that plays. Nothing is listened to: Windows keeps one number, how loud it is just now,
// and the beat is found from how that number jumps. The number is only asked for while a song plays and somebody dances.
#include "core.h"
#include <set>

void live_post(UINT m, WPARAM w, LPARAM l); // live.cpp
static const float PI = 3.14159265f;
static float frac(float f) { return f - std::floor(f); }
static float smooth(float t) { t = std::clamp(t, 0.f, 1.f); return t * t * (3 - 2 * t); }

// ================================================================ the beat
bool Beat::step(float v, float dt) {
    dt = std::clamp(dt, .001f, .25f), v = std::clamp(v, 0.f, 1.f);
    auto near_ = [&](float& f, float to, float secs) { f += (to - f) * std::min(1.f, dt / secs); };
    top = std::max({v, top * (1 - dt / 9), .02f}); // quiet songs count as much as loud ones
    float n = v / top, rise = n - was;
    bool hit = since > .24f && v > .004f && rise > .05f && n > slow + .5f * dev + .06f;
    near_(slow, n, .45f), near_(dev, std::abs(n - slow), .8f), near_(energy, v > .004f ? n : 0.f, .7f);
    was = n > was ? n : std::max(n, was - dt * 2.2f); // sinks slowly: one beat is not counted twice
    since += dt;
    if (hit) {
        float t = since;
        since = 0;
        const bool half = t < period * .62f; // it beats twice as often as they step
        if (t < 2.5f) {
            while (t > .88f) t /= 2; // the same beat, heard only every second time
            while (t < .44f) t *= 2;
            if (sure > .4f) for (float q : {t / 2, t * 2}) if (q > .42f && q < .92f && std::abs(q - period) < std::abs(t - period)) { t = q; break; } // no jumping between half and double
            last[n_++ % 9] = t;
            int have = std::min(n_, 9);
            if (have >= 4) { // the one that most others agree with
                float best = period, votes = 0;
                for (int i = 0; i < have; ++i) {
                    float sum = 0, w = 0;
                    for (int j = 0; j < have; ++j) if (std::abs(last[j] - last[i]) < .045f) sum += last[j], ++w;
                    if (w > votes) votes = w, best = sum / w;
                }
                sure = votes / have, period += (best - period) * (sure > .5f ? .5f : .15f);
            }
        } else n_ = 0; // after a long rest it begins again
        float off = phase > .5f ? phase - 1 : phase; // how far from a whole beat we were
        if (half) off = off > .25f ? off - .5f : off < -.25f ? off + .5f : off;
        pull = -off * (sure > .5f ? .55f : .3f);
    }
    if (since > 4) sure = 0, near_(period, .62f, 2);
    float q = pull * std::min(1.f, dt * 7);
    pull -= q;
    phase += std::max(0.f, dt / period + q); // never backwards
    while (phase >= 1) phase -= 1, ++count;
    return hit;
}

// ================================================================ the moves: everybody has their own
DanceMove dance_move(const wstring& kind, float b, float energy) {
    DanceMove m;
    const float a = .5f + .5f * std::clamp(energy, 0.f, 1.f), one = sinf(b * PI), half = sinf(b * PI / 2), hop = std::abs(one), four = fmodf(b, 4), eight = fmodf(b, 8);
    auto spin = [&](float from, float len) { float t = (four - from) / len; return t > 0 && t < 1 ? cosf(smooth(t) * 2 * PI) : 1.f; }; // once round
    m.happy = eight >= 6;
    if (kind == L"cat") m.turn = 7 * a * one, m.x = 5 * a * one, m.sy = 1 - .05f * a * hop, m.st = fmodf(b, 32) < 16 ? PET_SIT : PET_IDLE;
    else if (kind == L"dog") m.y = 13 * a * hop, m.sx = spin(3, 1), m.turn = 4 * a * half;
    else if (kind == L"chick") { float q = std::abs(sinf(b * 2 * PI)); m.y = 7 * a * q, m.sy = 1 - .10f * a * (1 - q), m.sx = 1 + .07f * a * (1 - q), m.turn = 6 * half; }
    else if (kind == L"man") { m.x = 11 * a * half, m.st = PET_WALK, m.phase = b * PI; if (four >= 3) m.y = 15 * a * sinf((four - 3) * PI); }
    else if (kind == L"robot") { float q = std::floor(b), t = smooth(frac(b) * 4), k_ = fmodf(q, 2) ? 1.f : -1.f; float w = -k_ + 2 * k_ * t; m.turn = 6 * a * w, m.x = 6 * a * w, m.y = 4 * a * sinf(std::min(1.f, frac(b) * 4) * PI); } // it knows only two places
    else if (kind == L"zombie") m.turn = 8 * a * half, m.x = 6 * a * sinf(b * PI / 2 - .6f), m.st = PET_WALK, m.phase = b * PI / 2, m.y = 2 * a * hop;
    else if (kind == L"dino") { m.y = 9 * a * hop, m.sy = 1 - .09f * a * (1 - hop), m.sx = 1 + .05f * a * (1 - hop), m.turn = 3.5f * a * half; }
    else if (kind == L"penguin") m.turn = 9 * a * one, m.x = 5 * a * one, m.y = 3 * a * hop;
    else if (kind == L"ninja") { float t = fmodf(b, 2) / 2, up = std::max(0.f, sinf(t * 2 * PI)); m.y = 20 * a * up, m.sx = spin(0, 1), m.sy = 1 - .08f * a * std::max(0.f, -sinf(t * 2 * PI)); }
    else if (kind == L"ghost") m.y = (6 + 5 * one) * a, m.x = 9 * a * half, m.turn = 5 * a * cosf(b * PI / 2);
    else m.y = 9 * a * hop, m.turn = 5 * a * half, m.sy = 1 - .06f * a * (1 - hop);
    return m;
}
void dance_notes(Pic& p, float t, unsigned who) {
    for (int i = 0; i < 2; ++i) {
        float q = fmodf(t + who * 1.7f + i * 5.9f, 13) / 2.3f; // some seconds without any
        if (q >= 1) continue;
        float a = sinf(q * PI), x = 75 + (i ? -34.f : 36.f) + sinf(q * 6 + i) * 4, y = 50 - q * 34;
        unsigned c = (who + i) % 3 == 0 ? 0xffd166 : (who + i) % 3 == 1 ? 0x8fd3ff : 0xff9ac1;
        for (int n = 0; n < 2; ++n) { // dark around it, then its colour
            float w = n ? 0.f : 1.3f;
            Col k = n ? rgb(c, a) : rgb(0x1a2038, a * .7f);
            p.line(x + 3.6f, y + 6, x + 3.6f, y - 7, 2 + 2 * w, k);
            if (i) p.line(x + 3.6f, y - 7, x + 11, y - 9, 3 + 2 * w, k), p.line(x + 11, y - 9, x + 11, y + 4, 2 + 2 * w, k), p.ell(x + 7.6f, y + 5, 4.2f + w, 3.2f + w, k);
            else p.line(x + 3.6f, y - 7, x + 8.5f, y - 2.5f, 2.4f + 2 * w, k);
            p.ell(x, y + 7, 4.2f + w, 3.2f + w, k);
        }
    }
}

// ================================================================ there, in the process of the characters
Beat dance_beat;
static ULONGLONG told_at = 0;
static float gone_ = 0; // for tests: seconds of the made-up song
void dance_hear(bool on) { if (on && !told_at) dance_beat = {}; told_at = on ? GetTickCount64() : 0; }
static float level() {
#ifdef BARQ_PROF // never the real sound in tests
    float bpm = cfg.f("test.beat", 120), t = fmodf(gone_, 60 / bpm);
    return .1f + .6f * expf(-t * 11);
#else
    return loud_now();
#endif
}
bool dancing(float dt) {
    if (!told_at || !cfg.b("pet.dance", false)) return false;
    if (GetTickCount64() - told_at > 3500) return told_at = 0, false; // nobody says any more that there is a song
    if (dt > 0) gone_ += dt, dance_beat.step(level(), dt);
    return true;
}

// ================================================================ here: is it a song?
void dance_tick(bool locked) {
    static bool told = false;
    bool on = !locked && !play.on && !calm_on && cfg.b("pet.dance", false) && cfg.b("pet.on", false) && song_like(media, GetTickCount64());
#ifdef BARQ_PROF
    on = cfg.f("test.beat", 0) > 0 && !locked && !play.on && cfg.b("pet.dance", false) && cfg.b("pet.on", false);
#endif
    if (on || told) live_post(WM_APP + 65, on, 0);
    told = on;
}
void dance_rows(Rows& s) {
    s.sw(T(L"Dance to the song", L"بيرقصوا على الأغنية"), T(L"While music plays, not in games. Only how loud it is counts, nothing is recorded.", L"لما تكون في أغنية شغالة، مش وقت اللعب. بس قوة الصوت بتنحسب، وما بيتسجل إشي."), "pet.dance", false);
}

bool selftest_dance() {
    bool ok = true;
#ifdef BARQ_PROF
#define SAY(...) wprintf(__VA_ARGS__)
#else
#define SAY(...) (void)0
#endif
    unsigned seed = 7;
    auto rnd = [&] { return (seed = seed * 1664525u + 1013904223u) >> 8 & 0xffff; };
    for (int bpm : {75, 84, 92, 100, 110, 120, 128, 140, 150, 160, 174}) for (int loud = 0; loud < 2; ++loud) {
        Beat b;
        float t = 0, T_ = 60.f / bpm, good = 0, all = 0;
        float before = 0;
        while (t < 40) { // drums, something quieter between them, and noise; asked for unevenly, as it happens
            float dt = .034f + rnd() % 14 / 1000.f;
            t += dt;
            float v = .12f + .7f * expf(-fmodf(t, T_) * 10) + .16f * expf(-fmodf(t + T_ / 2, T_) * 16) + rnd() % 100 / 1400.f;
            b.step(v * (loud ? .9f : .06f), dt);
            if (b.beats() < before) ok = false, SAY(L"  dance: goes backwards\n");
            before = b.beats();
            if (t > 14) { // is a whole beat of ours at one of the song?
                float ours = b.phase > .5f ? b.phase - 1 : b.phase, theirs = fmodf(t, T_) / T_;
                if (std::abs(ours) < .08f) ++all, good += theirs < .24f || theirs > .80f;
            }
        }
        float r = b.period / T_;
        if ((std::abs(r - 1) > .06f && std::abs(r - 2) > .12f && std::abs(r - .5f) > .04f) || good < all * .8f || all < 10) ok = false, SAY(L"  dance: %d bpm (%d) heard as %.0f, %.0f of %.0f in time\n", bpm, loud, 60 / b.period, good, all);
    }
    for (int what = 0; what < 3; ++what) { // silence, one long tone, noise: it goes on gently and does not run away
        Beat b;
        int hits = 0;
        for (int i = 0; i < 1500; ++i) hits += b.step(what == 0 ? 0 : what == 1 ? .5f : rnd() % 1000 / 1000.f, .04f);
        if ((what < 2 && hits > 1) || b.period < .35f || b.period > .95f || (what == 0 && b.energy > .01f) || !(b.beats() > 40 && b.beats() < 170)) ok = false, SAY(L"  dance: %d: %d heard, period %.2f, %.0f beats\n", what, hits, b.period, b.beats());
    }
    vector<wstring> kinds{L"own:x"};
    for (auto& k : pet_kinds) kinds.push_back(k.id);
    std::set<wstring> seen;
    for (auto& k : kinds) {
        wstring how;
        DanceMove was = dance_move(k, 0, 1);
        for (int i = 1; i <= 3200; ++i) { // no jumps from one moment to the next
            DanceMove m = dance_move(k, i * .01f, 1);
            if (std::abs(m.x - was.x) > 1.2f || std::abs(m.y - was.y) > 1.2f || std::abs(m.turn - was.turn) > 1.2f || std::abs(m.sx - was.sx) > .12f || std::abs(m.sy - was.sy) > .05f) { ok = false; SAY(L"  dance: %s jumps at %.2f\n", k.c_str(), i * .01f); break; }
            if (i % 40 == 0) how += fmt(L"%.0f,%.0f,%.0f;", m.x, m.y, m.turn);
            was = m;
        }
        if (!seen.insert(how).second) ok = false, SAY(L"  dance: %s dances like somebody else\n", k.c_str());
        if (k == L"own:x") continue;
        for (int i = 0; i < 80; ++i) { // stays inside its window
            DanceMove m = dance_move(k, i * .11f, 1);
            Pose o;
            o.st = m.st, o.phase = m.phase, o.happy = m.happy, o.t = i * .05f;
            auto v = pic_pixels(190, 200, [&](Pic& p) { p.push(20 + 75 + m.x, 20 + 154 - m.y, m.sx, m.sy, m.turn), p.push(-60, -114), pet_draw(p, k, o), p.pop(), p.pop(); });
            int out = 0;
            for (int y = 0; y < 200; ++y) for (int x = 0; x < 190; ++x) if ((x < 20 || x >= 170 || y < 20 || y >= 180) && v[y * 190 + x] >> 24 > 40) ++out;
            if (out > 6) { ok = false; SAY(L"  dance: %s is cut at %.2f, %d dots\n", k.c_str(), i * .11f, out); break; }
        }
    }
    return ok;
}
#ifdef BARQ_PROF
void test_dance(int l) { live_post(WM_APP + 65, l, 0); }
#endif
