// Four more little characters: a dinosaur, a penguin, a ghost, and what turns the little guy into a ninja.
// Drawn as those in pets.cpp: 120 units wide, the feet at 114, looking to the right.
#include "core.h"

static const float PI = 3.14159265f;
void pet_eye(Pic& p, float x, float y, float r, const Pose& o, Col c); // pets.cpp
P2 pet_limb(Pic& p, float x, float y, float deg, float len, float w, Col c);
static const Col ink = rgb(0x1b1820);
static bool goes(const Pose& o) { return o.st == PET_WALK || o.st == PET_RUN; }
static bool flies(const Pose& o) { return o.st == PET_HELD || o.st == PET_FALL; }

// ---------------------------------------------------------------- dinosaur
void pet_dino(Pic& p, const Pose& o) {
    Col c = rgb(0x5cc46a), dark = rgb(0x3f9d52), light = rgb(0xe2f5bd), spike = rgb(0xff9a4a), claw = rgb(0xf4f0dc);
    float b = sinf(o.t * 2.1f);
    auto spikes = [&](std::initializer_list<P2> v, float z) { // along the back, each one points away from it
        P2 was{};
        bool first = true;
        for (P2 q : v) {
            if (!first) {
                float dx = q.x - was.x, dy = q.y - was.y, l = std::max(1.f, sqrtf(dx * dx + dy * dy)), nx = dy / l, ny = -dx / l;
                p.shape({was, {(was.x + q.x) / 2 + nx * z, (was.y + q.y) / 2 + ny * z}, q}, spike, false);
            }
            was = q, first = false;
        }
    };
    auto head = [&](float x, float y, float deg) {
        p.push(x, y, 1, 1, deg);
        spikes({{-20, 11}, {-23, 1}, {-20, -10}, {-11, -18}, {0, -20}}, 9);
        p.ell(0, 0, 23, 20, c), p.ell(17, 6, 19, 13.5f, c);
        p.shape({{-6, 12}, {8, 13}, {22, 13}, {35, 9}, {28, 18}, {14, 20}, {0, 18}}, light);
        bool wide_ = o.happy || o.st == PET_RUN || flies(o);
        if (wide_) {
            p.shape({{5, 11}, {18, 13}, {32, 9}, {27, 19}, {14, 21}}, rgb(0x7a2733)), p.ell(16, 18, 6, 2.6f, rgb(0xff8a94));
            for (float q : {11.f, 19.f, 26.f}) p.shape({{q - 2.4f, 12}, {q, 15.6f}, {q + 2.4f, 11.6f}}, claw, false);
        } else {
            p.curve({{5, 12}, {18, 14}, {32, 9.5f}}, 1.8f, rgb(0x2c6b3a));
            p.shape({{25, 12.2f}, {27, 16}, {29, 11}}, claw, false);
        }
        p.ell(29, 0, 1.5f, 1.3f, rgb(0x2c6b3a)), p.ell(33, 2, 1.2f, 1.1f, rgb(0x2c6b3a));
        pet_eye(p, 1, -5, 3.6f, o, ink), pet_eye(p, 16, -6, 3.4f, o, ink), p.ell(-6, 5, 4.4f, 2.8f, rgb(0xff9f7a, .55f));
        p.ell(-12, -8, 3, 2.4f, dark), p.ell(-16, -1, 2, 1.7f, dark);
        p.pop();
    };
    auto foot = [&](float x, float y, Col k) { p.ell(x + 3, y, 9, 5, k); for (int i = 0; i < 3; ++i) p.ell(x + 5 + i * 3.2f, y + 2.6f, 1.6f, 1.6f, claw); };
    if (o.st == PET_SLEEP) {
        p.shape({{40, 92}, {22, 100}, {4, 108}, {8, 113}, {34, 114}, {54, 112}}, c), p.ell(52, 99 - b * .8f, 27, 15 + b * .8f, c);
        spikes({{10, 105}, {20, 100}, {31, 93 - b * .5f}, {42, 86 - b}, {54, 84 - b * 1.4f}, {65, 87 - b}}, 9);
        p.ell(58, 108, 18, 5.5f, light), foot(66, 109, dark), head(85, 97 - b * .4f, 4);
        return;
    }
    bool sits = o.st == PET_SIT, held = flies(o);
    float sw = goes(o) ? sinf(o.phase) * (o.st == PET_RUN ? 38.f : 24.f) : o.st == PET_FALL ? 24.f : 0, y = goes(o) ? -std::abs(cosf(o.phase)) * 3.4f : sits ? 9.f : b * .5f;
    float lean = o.st == PET_RUN ? 9.f : goes(o) ? sinf(o.phase) * 2 : 0, w = held ? 16 + sinf(o.t * 6) * 8 : sinf(o.t * (o.happy ? 9.f : 2.2f)) * (o.happy ? 6.f : 3.f);
    auto leg = [&](float x, float deg, Col k) {
        if (sits) { p.curve({{x, 98}, {x + 10, 106}, {x + 17, 109}}, 13, k), foot(x + 19, 109, k); return; }
        P2 e = pet_limb(p, x, 93 + y, deg, 15, 13, k);
        foot(e.x, std::min(110.f, e.y + 2), k);
    };
    float dangle = o.st == PET_HELD ? sinf(o.t * 5) * 13 : 0;
    leg(66, held ? 14 + dangle : -sw, dark);
    p.push(58, 92 + y, 1, 1, lean), p.push(-58, -92);
    float up = sits ? -5.f : 0;
    p.shape({{52, 76}, {34, 92 + up}, {16, 96 + w * .6f + up}, {3, 88 + w + up}, {12, 105 + w * .5f + up}, {34, 108 + up}, {56, 105}}, c); // tail
    spikes({{9, 92 + w * .8f + up}, {21, 94 + w * .3f + up}, {33, 90 + up}, {41, 79}, {44, 66}, {49, 55}}, 9);
    P2 e = pet_limb(p, 76, 72, (held ? 130 + sinf(o.t * 14) * 18 : 52) + (goes(o) ? sw * .5f : 0), 11, 6, dark);
    p.ell(e.x, e.y, 3.4f, 3.4f, dark);
    p.shape({{54, 48}, {42, 70}, {39, 94}, {52, 106}, {72, 105}, {83, 92}, {82, 66}, {76, 48}}, c);
    p.shape({{70, 58}, {62, 74}, {60, 94}, {68, 103}, {78, 99}, {83, 88}, {81, 66}}, light);
    for (int i = 0; i < 3; ++i) p.curve({{62, 76 + i * 9.f}, {71, 78 + i * 9.f}, {81, 75 + i * 9.f}}, 1.4f, fade(dark, .35f));
    p.ell(49, 78, 3.4f, 2.8f, dark), p.ell(46, 89, 2.6f, 2.2f, dark), p.ell(54, 67, 2.4f, 2, dark);
    head(66, 34, held ? -6 : o.happy ? sinf(o.t * 8) * 5 : goes(o) ? sinf(o.phase * 2) * 2.5f - lean : b);
    e = pet_limb(p, 71, 74, (held ? 118 - sinf(o.t * 14) * 18 : o.happy ? 105 + sinf(o.t * 13) * 18 : 44) - (goes(o) ? sw * .5f : 0), 12, 6.5f, c);
    p.ell(e.x, e.y, 3.8f, 3.8f, c), p.ell(e.x + 2.6f, e.y + 1.4f, 1.3f, 1.3f, claw), p.ell(e.x + 1, e.y + 3, 1.3f, 1.3f, claw);
    p.pop(), p.pop();
    leg(52, held ? -10 + dangle : sw, c);
}

// ---------------------------------------------------------------- penguin
void pet_penguin(Pic& p, const Pose& o) {
    Col c = rgb(0x2f3a5c), dark = rgb(0x232b47), light = rgb(0xf7f8ff), orange = rgb(0xffa12e), scarf = rgb(0xe8505b), scarf2 = rgb(0xc23c48);
    float b = sinf(o.t * 2.3f);
    bool slides = o.st == PET_RUN, sleeps = o.st == PET_SLEEP, held = flies(o);
    auto body = [&](float flap) { // upright, its feet are painted elsewhere
        p.push(-23, 62, 1, 1, flap), p.shape({{2, -6}, {-7, 6}, {-11, 24}, {-6, 28}, {3, 16}, {6, 2}}, dark), p.pop();
        p.shape({{0, 6}, {-20, 14}, {-26, 38}, {-30, 72}, {-20, 98}, {0, 104}, {21, 98}, {30, 74}, {27, 40}, {20, 14}}, c);
        p.shape({{8, 44}, {-12, 56}, {-17, 78}, {-9, 96}, {6, 101}, {20, 95}, {27, 76}, {23, 54}}, light);
        p.push(4, 32, 1, 1, slides ? -62.f : 0), p.push(-4, -32); // it looks where it goes
        p.shape({{2, 22}, {-8, 18}, {-14, 28}, {-9, 42}, {8, 48}, {23, 42}, {25, 28}, {18, 18}, {9, 20}}, light); // the face
        pet_eye(p, -1, 29, 3.4f, o, ink), pet_eye(p, 16, 29, 3.4f, o, ink);
        p.ell(-6, 37, 4.2f, 2.6f, rgb(0xff9f9a, .65f)), p.ell(21, 37, 3, 2.4f, rgb(0xff9f9a, .65f));
        if (o.happy || held) p.shape({{4, 36}, {13, 37}, {9, 43}}, rgb(0xd8611c), false);
        p.shape({{2, 34}, {8, 31}, {17, 35}, {9, 38}}, orange), p.pop(), p.pop();
        p.shape({{-25, 46}, {-10, 52}, {8, 53}, {25, 48}, {26, 55}, {8, 61}, {-12, 60}, {-27, 53}}, scarf); // keeps it warm
        float w = slides ? 8 + sinf(o.t * 16) * 4 : sinf(o.t * 2) * 2;
        p.shape({{-16, 55}, {-24 - w, 66}, {-26 - w, 80}, {-17 - w, 80}, {-9, 60}}, scarf2);
        p.push(23, 60, 1, 1, slides ? 12 + flap * .4f : -flap), p.shape({{-4, -5}, {5, 4}, {9, 22}, {5, 28}, {-3, 16}, {-6, 2}}, dark), p.pop();
    };
    auto foot = [&](float x, float y) { p.shape({{x - 6, y - 4}, {x + 3, y - 5}, {x + 11, y}, {x + 9, y + 4}, {x - 6, y + 4}}, orange); };
    if (slides) { // on the belly, that is quicker
        float r = sinf(o.phase) * 2;
        p.push(111, 84, .94f, .94f, 85 + r);
        foot(-9, 107), foot(3, 108), body(24 + sinf(o.phase * 2) * 16), p.pop();
        for (int i = 0; i < 3; ++i) { float k = fmodf(o.t * 3 + i * .33f, 1.f); p.ell(18 - k * 14, 111 - k * 9, 3 - k * 2, 3 - k * 2, rgb(0xffffff, .7f * (1 - k))); }
        return;
    }
    float roll = goes(o) ? sinf(o.phase) * 9 : 0, y = goes(o) ? -std::abs(sinf(o.phase)) * 2 : b * .4f;
    if (o.st == PET_SIT || sleeps) y = 7;
    if (o.st == PET_SIT || sleeps) foot(50, 109.5f), foot(72, 109.5f);
    else for (int i = 0; i < 2; ++i) {
        float s = goes(o) ? sinf(o.phase + i * PI) * 7 : 0, up = goes(o) ? std::max(0.f, cosf(o.phase + i * PI)) * 6 : 0, d = o.st == PET_HELD ? sinf(o.t * 6 + i * 2) * 4 : 0;
        foot(49 + i * 19 + s + d, 109.5f - up);
    }
    p.push(60, 110, 1, sleeps ? .90f + b * .01f : 1, roll);
    p.push(0, -106 + y);
    body(held ? 62 + sinf(o.t * 26) * 26 : o.happy ? 48 + sinf(o.t * 20) * 24 : goes(o) ? 16 + sinf(o.phase * 2) * 8 : 6 + b * 2);
    p.pop(), p.pop();
}

// ---------------------------------------------------------------- ghost
void pet_ghost(Pic& p, const Pose& o) {
    Col c = rgb(0xf3f5ff), edge = rgb(0xc3cbf2);
    float b = sinf(o.t * 1.9f), high = o.st == PET_SLEEP ? 5.f : o.st == PET_SIT ? 8.f : 15.f; // it does not touch the floor
    bool held = flies(o);
    if (!held) { float z = 24 - high * .5f + b * 1.5f; p.ell(60, 111, z, 3.4f, rgb(0x141a33, .26f)), p.ell(60, 111, z * .66f, 2.2f, rgb(0x141a33, .22f)); }
    float y = held ? 2.f : -high - b * (o.st == PET_SLEEP ? 1.2f : 3), lean = o.st == PET_RUN ? 13.f : o.st == PET_WALK ? 6.f : held ? 0 : sinf(o.t * 1.1f) * 2, lazy = o.st == PET_SLEEP ? .88f : o.st == PET_SIT ? .94f : held ? 1.06f : 1;
    p.push(60, 108 + y, 1, lazy, lean);
    auto shape = [&](float out, Col k) {
        vector<P2> v = {{-28 - out, -28}, {-28 - out, -58}, {-18 - out * .7f, -84 - out * .6f}, {0, -93 - out}, {18 + out * .7f, -84 - out * .6f}, {28 + out, -58}, {28 + out, -28}};
        float back = o.st == PET_RUN ? 16.f : o.st == PET_WALK ? 8.f : 0; // the hem is left behind
        for (int i = 0; i <= 6; ++i) { float f = 1 - i / 6.f; v.push_back({(f * 2 - 1) * (29 + out) - back * (.5f + .5f * f), (i % 2 ? -9.f : 2.f) + out + sinf(o.t * 5 + i * 1.7f) * 2.6f}); }
        p.shape(v, k);
    };
    shape(2, edge), shape(0, c);
    p.ell(-14, -58, 6, 22, fade(edge, .28f), 6);
    float a = o.happy ? 128 + sinf(o.t * 12) * 18 : held ? 138 + sinf(o.t * 15) * 16 : goes(o) ? 74 + sinf(o.phase) * 14 : 52 + b * 7; // little arms
    for (int i = 0; i < 2; ++i) {
        float s = i ? 1.f : -1.f, x = s * 24, q = (i ? a : a * .92f) * PI / 180;
        P2 e{x + s * sinf(q) * 13, -46 + cosf(q) * 13};
        p.line(x, -46, e.x, e.y, 14, edge), p.line(x, -46, e.x, e.y, 11, c);
    }
    if (o.st == PET_SLEEP || o.blink || o.happy) pet_eye(p, -3, -60, 4, o, ink), pet_eye(p, 15, -60, 4, o, ink);
    else for (float x : {-3.f, 15.f}) { float z = held ? 1.3f : 1; face_eye(p, x, -60); p.ell(x, -60, 4.3f * z, 6.4f * z, ink), p.ell(x + 1.4f, -62.6f, 1.5f, 1.9f, rgb(0xffffff)); }
    p.ell(-11, -49, 4.8f, 3, rgb(0xff9fb8, .6f)), p.ell(22, -49, 3.8f, 2.8f, rgb(0xff9fb8, .6f));
    if (o.happy) p.shape({{0, -50}, {6, -48.5f}, {12, -50}, {6, -41}}, rgb(0x7a2747));
    else if (held) p.ell(6, -45, 4, 5.4f, rgb(0x7a2747));
    else if (o.st == PET_SLEEP) p.ell(6, -48, 2.2f, 2.4f + b * .5f, rgb(0x7a2747, .8f));
    else p.curve({{1, -49}, {6, -46.5f}, {11, -49}}, 2, ink);
    if (o.st == PET_SLEEP) { // a nightcap
        p.shape({{-19, -83}, {-8, -98}, {4, -104}, {18, -101}, {30, -90}, {22, -92}, {20, -84}}, rgb(0x6f7fe0));
        p.line(-20, -82, 21, -83, 7, rgb(0xffffff)), p.ell(31, -88, 5, 5, rgb(0xffffff));
    }
    p.pop();
}

// ---------------------------------------------------------------- the clothes of the ninja, on the body of the little guy
void pet_ninja_back(Pic& p, const Pose& o, float y) { // behind everything: the sword, and the ends of the headband
    p.line(34, 92 + y, 82, 48 + y, 5.4f, rgb(0x15161f)), p.line(70, 59 + y, 86, 44.5f + y, 5, rgb(0xb99055));
    for (float k : {.25f, .6f, .95f}) p.line(70 + 16 * k - 1.6f, 59 - 14.5f * k + y - 1.8f, 70 + 16 * k + 1.6f, 59 - 14.5f * k + y + 1.8f, 1.3f, rgb(0x5b4426));
    p.line(66, 57 + y, 74, 65 + y, 3.6f, rgb(0xd6b25e));
    bool quick = o.st == PET_RUN || flies(o);
    float w = sinf(o.t * (quick ? 15.f : 3)) * (quick ? 5.f : 2.5f), l = quick ? 9.f : 0, d = quick ? -10.f : 0;
    p.shape({{42, 28 + y}, {26 - l, 32 + y + w + d}, {15 - l, 42 + y + w * 1.6f + d}, {23 - l, 45 + y + w + d}, {43, 35 + y}}, rgb(0xb8323e));
    p.shape({{42, 29 + y}, {30 - l, 41 + y - w + d * .5f}, {25 - l, 53 + y - w + d * .5f}, {33 - l, 52 + y - w + d * .5f}, {44, 36 + y}}, rgb(0xe8505b));
}
void pet_ninja_head(Pic& p, const Pose& o) { // around 0, 0
    Col suit = rgb(0x2b2e40), skin = rgb(0xf3c29b);
    p.ell(0, 0, 23.5f, 22.5f, suit), p.ell(-8, -12, 8, 4.5f, rgb(0x3d4159), -28);
    p.shape({{-12, -4}, {-4, -7}, {12, -7}, {22, -5}, {23, 2}, {20, 7}, {8, 8.5f}, {-6, 8}, {-12, 4}}, skin);
    p.ell(-7, 5, 3.6f, 2, rgb(0xff8f7a, .5f)), p.ell(19, 5, 2.6f, 1.9f, rgb(0xff8f7a, .5f));
    pet_eye(p, 1, 1, 3.4f, o, ink), pet_eye(p, 14, 1, 3.4f, o, ink);
    if (!o.happy && o.st != PET_SLEEP && !flies(o)) p.line(-4, -5.6f, 4.5f, -3.4f, 2.2f, ink), p.line(18.5f, -5.4f, 11, -3.4f, 2.2f, ink); // means business
    p.shape({{-22.6f, -8}, {-8, -13}, {10, -13.5f}, {22, -10}, {22.6f, -5}, {10, -7.6f}, {-8, -7}, {-23.4f, -2}}, rgb(0xe8505b));
    p.rect({1, -13.6f, 13, 6.6f}, rgb(0xd9dee8), 2), p.ell(7.5f, -10.3f, 1.7f, 1.7f, rgb(0x8a93a6));
}
