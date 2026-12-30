// The little characters that walk about on the screen. They stand on the dock, on the floor and on
// the upper edges of windows, can be picked up and thrown, and cost next to nothing while they rest.
#include "core.h"

const vector<PetKind> pet_kinds = {{L"cat", L"Cat", L"قطة"}, {L"dog", L"Dog", L"كلب"}, {L"chick", L"Chick", L"صوص"}, {L"man", L"Little guy", L"زلمة صغير"}, {L"robot", L"Toy robot", L"روبوت لعبة"}, {L"zombie", L"Little zombie", L"زومبي صغير"}};

static const float PI = 3.14159265f;
static float rnd(float a = 0, float b = 1) {
    static unsigned seed = GetTickCount() | 1;
    seed = seed * 1664525u + 1013904223u;
    return a + (b - a) * ((seed >> 8) & 0xffff) / 65535.f;
}

// ================================================================ how they look, 120 units wide, the feet at 114
static void eye(Pic& p, float x, float y, float r, const Pose& o, Col c = rgb(0x1b1820)) {
    if (o.st == PET_SLEEP || (o.blink && !o.happy)) p.curve({{x - r, y}, {x, y + r * .7f}, {x + r, y}}, 2, c);
    else if (o.happy) p.curve({{x - r, y + r * .5f}, {x, y - r * .7f}, {x + r, y + r * .5f}}, 2.4f, c);
    else {
        float z = o.st == PET_HELD || o.st == PET_FALL ? 1.25f : 1; // big eyes when there is no floor
        p.ell(x, y, r * z, r * 1.15f * z, c), p.ell(x + r * .3f, y - r * .4f, r * .36f, r * .36f, rgb(0xffffff));
    }
}
static P2 limb(Pic& p, float x, float y, float deg, float len, float w, Col c) { // 0: straight down, more: forward
    float a = deg * PI / 180;
    P2 e{x + sinf(a) * len, y + cosf(a) * len};
    p.line(x, y, e.x, e.y, w, c);
    return e;
}
static bool goes(const Pose& o) { return o.st == PET_WALK || o.st == PET_RUN; }

// ---------------------------------------------------------------- cat and dog
static void beast(Pic& p, const Pose& o, bool dog) {
    Col c = rgb(dog ? 0xc98f5a : 0xf2a04a), dark = rgb(dog ? 0xa06c3e : 0xd17a28), light = rgb(dog ? 0xf6e6d0 : 0xffe6c4), nose = rgb(dog ? 0x2b2326 : 0xe8707c);
    float b = sinf(o.t * 2.2f);
    auto head = [&](float x, float y, float deg = 0) {
        p.push(x, y, 1, 1, deg);
        if (dog) p.ell(-15, 0, 7, 15, dark, 14); // the far ear
        else p.shape({{-19, -8}, {-17, -29}, {-3, -17}}, dark, false), p.shape({{3, -17}, {15, -30}, {19, -9}}, c, false), p.shape({{8, -17}, {14, -24}, {16, -13}}, rgb(0xf7b3a8), false), p.shape({{-15, -13}, {-14, -23}, {-7, -17}}, rgb(0xf7b3a8), false);
        p.ell(0, 0, 21, 19, c);
        if (!dog) for (int i = -1; i < 2; ++i) p.line(i * 5.f, -17 + std::abs(i) * 1.f, i * 3.8f, -10, 2.6f, dark);
        p.ell(9, 8, dog ? 12.f : 10.f, dog ? 9.f : 7.f, light);
        if (dog) p.ell(-5, -4, 8, 9, dark, 10);
        eye(p, -4, -2, 3.3f, o), eye(p, 13, -2, 3.3f, o);
        p.ell(10, 4.5f, dog ? 4.f : 2.6f, dog ? 3.f : 2.f, nose);
        Col m = rgb(0x5a3a30);
        if (o.happy || o.st == PET_RUN) { p.shape({{4, 9}, {10, 10}, {16, 9}, {10, 16}}, rgb(0x7a2733)); if (dog) p.ell(11, 15, 3.4f, 5, rgb(0xff8a94)); }
        else p.curve({{5, 9}, {8, 11}, {10, 8.5f}, {13, 11}, {16, 9}}, 1.5f, m);
        if (!dog) for (int i = 0; i < 2; ++i) p.line(19, 5 + i * 4.f, 29, 3 + i * 6.f, 1, fade(m, .5f)), p.line(-3, 7 + i * 3.f, -13, 7 + i * 5.f, 1, fade(m, .5f));
        if (dog) p.shape({{15, -14}, {25, -10}, {25, 9}, {18, 10}, {14, -4}}, dark);
        p.pop();
    };
    auto leg = [&](float x, float y, float deg, Col k, float len = 24) { P2 e = limb(p, x, y, deg, len, 9.5f, k); p.ell(e.x + 2, e.y + .5f, 6.5f, 4.6f, k.r == dark.r ? dark : light); };
    if (o.st == PET_SLEEP) {
        p.curve({{26, 100}, {12, 108}, {24, 113}, {58, 112}}, dog ? 8.f : 9.f, dark);
        p.ell(56, 98 - b * .8f, 36, 16 + b * .8f, c), p.ell(52, 106, 24, 7, light);
        if (!dog) for (int i = 0; i < 3; ++i) p.curve({{36 + i * 11.f, 85 - (i == 1) * 2.f - b}, {39 + i * 11.f, 91}, {37 + i * 11.f, 97}}, 3, dark);
        p.ell(78, 110, 9, 4.6f, light), head(88, 96 - b * .4f, 6);
        return;
    }
    if (o.st == PET_SIT) {
        float w = sinf(o.t * (o.happy ? 9 : 1.7f)) * 5;
        p.curve({{40, 108}, {22, 111}, {14, 102 + w}, {18, 92 + w}}, 8, dark);
        p.shape({{50, 60}, {34, 84}, {32, 108}, {50, 114}, {74, 113}, {80, 96}, {74, 68}}, c);
        p.ell(68, 86, 9, 17, light), p.ell(46, 104, 14, 10, dark), p.ell(47, 103, 12, 8.5f, c), p.ell(56, 112, 8, 4, light);
        limb(p, 66, 88, 2, 21, 8.5f, dark), limb(p, 74, 88, 2, 21, 8.5f, c), p.ell(69, 111.5f, 6, 4, light), p.ell(77, 111.5f, 6, 4, light);
        head(66, 46 + b * .6f, o.happy ? sinf(o.t * 7) * 5 : 0);
        return;
    }
    if (o.st == PET_HELD) { // hangs down and is not amused
        float w = sinf(o.t * 5) * 9;
        p.curve({{60, 98}, {48, 106 + w * .3f}, {52 + w, 118}}, 7, dark);
        leg(52, 92, -14 + w, dark, 20), leg(68, 92, 12 + w, c, 20);
        p.ell(60, 72, 17, 28, c), p.ell(63, 76, 10, 20, light);
        leg(50, 58, -30 - w, dark, 18), leg(72, 58, 34 - w, c, 18), head(62, 34);
        return;
    }
    float amp = o.st == PET_RUN ? 42.f : 25.f, sw = goes(o) ? sinf(o.phase) * amp : o.st == PET_FALL ? 30.f : 0, y = goes(o) ? -std::abs(cosf(o.phase)) * 3 : b * .5f;
    float w = sinf(o.t * (dog ? 8.f : 2.4f)) * (dog ? 7 : 4);
    leg(38, 86 + y, -sw, dark), leg(76, 86 + y, sw, dark);
    if (dog) p.curve({{28, 74 + y}, {17, 64 + y}, {14 + w, 50 + y}}, 8, dark);
    else p.curve({{28, 76 + y}, {12, 66 + y}, {15 + w * .5f, 46 + y}, {25 + w, 36 + y}}, 8, dark);
    p.push(58, 78 + y, 1, 1, o.st == PET_FALL ? -8.f : 0), p.ell(0, 0, 35, 17.5f, c), p.ell(4, 8, 24, 8, light);
    if (!dog) for (int i = 0; i < 3; ++i) p.curve({{-20 + i * 11.f, -14 - (i == 1) * 2.f}, {-17 + i * 11.f, -8}, {-19 + i * 11.f, -2}}, 3, dark);
    else p.ell(-14, -5, 12, 9, dark, -14);
    p.pop();
    leg(44, 88 + y, sw, c), leg(83, 88 + y, -sw, c);
    if (dog) p.curve({{76, 66 + y}, {84, 74 + y}, {92, 74 + y}}, 5, rgb(0xd8474f)); // collar
    head(90, 54 + y * 1.4f, goes(o) ? sinf(o.phase * 2) * 3 : 0);
}

// ---------------------------------------------------------------- chick
static void chick(Pic& p, const Pose& o) {
    Col c = rgb(0xffd84a), dark = rgb(0xf0b52a), orange = rgb(0xff8b2e);
    float b = sinf(o.t * 2.6f), y = goes(o) ? -std::abs(sinf(o.phase)) * 4 : o.st == PET_SIT ? 3.5f : o.st == PET_SLEEP ? 2.f : b * .5f;
    float flap = o.st == PET_HELD || o.st == PET_FALL || o.happy ? sinf(o.t * 30) * 38 - 30 : o.st == PET_RUN ? sinf(o.phase * 2) * 20 - 20 : 0;
    if (o.st != PET_SIT && o.st != PET_SLEEP) for (int i = 0; i < 2; ++i) {
        float sw = goes(o) ? sinf(o.phase + i * PI) * 7 : o.st == PET_HELD ? sinf(o.t * 6 + i) * 4 : 0, up = goes(o) ? std::max(0.f, cosf(o.phase + i * PI)) * 5 : 0, x = 52 + i * 16 + sw;
        p.line(54 + i * 12.f, 102 + y, x, 112 - up, 3.4f, orange), p.line(x - 3, 113 - up, x + 8, 113 - up, 3.6f, orange);
    }
    p.push(60, 84 + y, 1, 1, goes(o) ? sinf(o.phase) * 6 : 0);
    p.shape({{-24, -4}, {-40, -14}, {-36, 4}, {-26, 12}}, dark);
    p.ell(0, o.st == PET_SLEEP ? 1.f : 0.f, 29, 26 + b * .5f, c), p.ell(7, 10, 17, 13, rgb(0xffeb9a));
    float hy = o.st == PET_SLEEP ? -16.f : -28.f;
    for (int i = -1; i < 2; ++i) p.curve({{8 + i * 2.f, hy - 16}, {8 + i * 5.f, hy - 24}, {5 + i * 8.f, hy - 28}}, 3, dark);
    p.ell(10, hy, 21, 19.5f, c);
    p.shape({{27, hy - 3}, {42, hy + 2}, {27, hy + 7}}, orange, false);
    if (o.happy || o.st == PET_HELD) p.shape({{27, hy + 4}, {39, hy + 5}, {28, hy + 12}}, rgb(0xd8611c), false);
    eye(p, 4, hy - 2, 3.4f, o), eye(p, 20, hy - 2, 3.4f, o), p.ell(0, hy + 7, 4.4f, 2.8f, rgb(0xff9f7a, .7f)), p.ell(23, hy + 8, 3.6f, 2.6f, rgb(0xff9f7a, .7f));
    p.push(-12, -4, 1, 1, -flap), p.shape({{2, -8}, {-16, 0}, {-18, 10}, {-2, 12}, {8, 4}}, dark), p.pop();
    p.pop();
}

// ---------------------------------------------------------------- who walks on two legs
static void biped(Pic& p, const Pose& o, int who) { // 0 little guy, 1 robot, 2 zombie
    static const struct { unsigned skin, top, top2, legs, shoes; } look[] = {{0xf3c29b, 0x4a7dff, 0x365fd0, 0x2e3a5c, 0xf4f4f8}, {0xc3ccd9, 0xe9edf4, 0xb3bdcc, 0x8a95a8, 0x5c677a}, {0x9cc27c, 0x6d5487, 0x4f3c66, 0x4d5a4a, 0x33291f}};
    auto& l = look[who];
    Col skin = rgb(l.skin), top = rgb(l.top), top2 = rgb(l.top2), legs = rgb(l.legs), shoes = rgb(l.shoes), ink = rgb(0x1b1820);
    float b = sinf(o.t * 2.1f);
    bool lies = o.st == PET_SLEEP;
    if (lies) p.push(10, 94, .9f, .9f, 90), p.push(-60, -114); // on the back, the head to the right
    float amp = o.st == PET_RUN ? 48.f : who == 2 ? 20.f : 28.f, sw = goes(o) ? sinf(o.phase) * amp : 0, y = goes(o) ? -std::abs(cosf(o.phase)) * 3 : o.st == PET_SIT ? 17.f : b * .4f;
    auto foot = [&](P2 e) { p.shape({{e.x - 6, e.y - 4}, {e.x + 3, e.y - 5}, {e.x + 11, e.y}, {e.x + 10, e.y + 4}, {e.x - 6, e.y + 4}}, shoes); };
    auto leg = [&](float x, float deg, bool far_) {
        Col c = far_ ? mix(legs, ink, .3f) : legs;
        if (o.st == PET_SIT) { p.curve({{x, 88 + y}, {x + 13, 104}, {x + 24, 110}}, 10, c), foot({x + 27, 110}); return; }
        foot(limb(p, x, 88 + y, deg, 22, who == 1 ? 7.f : 10.f, c));
    };
    float dangle = o.st == PET_HELD ? sinf(o.t * 5) * 16 : o.st == PET_FALL ? 20.f : 0;
    leg(54, o.st == PET_HELD ? dangle : -sw - (o.st == PET_FALL ? 20 : 0), true), leg(66, o.st == PET_HELD ? dangle * .7f : sw + (o.st == PET_FALL ? 20 : 0), false);
    // arms: behind, body, in front
    float a1 = sw, a2 = -sw;
    if (o.st == PET_IDLE) a1 = 8, a2 = -6;
    if (o.st == PET_SIT) a1 = 32, a2 = 20;
    if (o.st == PET_HELD || o.st == PET_FALL) a1 = 208 + sinf(o.t * 14) * 14, a2 = 152 - sinf(o.t * 14) * 14;
    if (o.happy) a2 = 140 + sinf(o.t * 13) * 16; // waves
    if (who == 2 && (goes(o) || o.st == PET_IDLE)) a1 = 84 + b * 5, a2 = 74 - b * 6; // reaches for you
    auto arm = [&](float x, float deg, Col c) {
        P2 e = limb(p, x, 66 + y, deg, 21, 9, c);
        if (who == 2) limb(p, e.x, e.y, deg, 5, 7, skin), e = {e.x + sinf(deg * PI / 180) * 5, e.y + cosf(deg * PI / 180) * 5};
        p.ell(e.x, e.y, 5.6f, 5.6f, who == 1 ? shoes : skin);
    };
    arm(47, a1, top2);
    if (who == 1) {
        p.rect({42, 58 + y, 36, 33}, rgb(0x9aa6b8), 9), p.rect({43.5f, 59 + y, 33, 30}, top, 8);
        for (int i = 0; i < 3; ++i) p.ell(52 + i * 9.f, 68 + y, 2.6f, 2.6f, rgb(i == (int)(o.t * 2) % 3 ? 0xff5f6d : 0x9aa6b8));
        p.rect({49, 75 + y, 23, 8}, rgb(0x55d6c2), 3), p.rect({54, 50 + y, 12, 10}, rgb(0x8a95a8), 3);
    } else {
        p.rect({44, 57 + y, 32, 34}, top, 12);
        if (!who) p.curve({{56, 60 + y}, {62, 70 + y}, {70, 60 + y}}, 3, top2), p.line(63, 71 + y, 63, 78 + y, 2, rgb(0xffffff, .7f));
        else p.shape({{44, 84 + y}, {50, 92 + y}, {55, 85 + y}, {61, 94 + y}, {67, 86 + y}, {76, 92 + y}, {75, 78 + y}, {45, 78 + y}}, top, false), p.shape({{55, 68 + y}, {66, 72 + y}, {58, 79 + y}}, mix(skin, ink, .3f), false);
    }
    // head
    p.push(60, 38 + y, 1, 1, who == 2 ? sinf(o.t * 1.3f) * 6 : goes(o) ? sinf(o.phase * 2) * 2 : 0);
    if (who == 1) {
        p.line(0, -20, 0, -30, 3, rgb(0x8a95a8)), p.ell(0, -32, 4.6f, 4.6f, rgb(fmodf(o.t, 1.6f) < .8f && !lies ? 0xff5f6d : 0xb04450));
        p.rect({-28, -8, 8, 15}, rgb(0x8a95a8), 3), p.rect({20, -8, 8, 15}, rgb(0x8a95a8), 3), p.rect({-25, -21, 50, 40}, rgb(0x9aa6b8), 13), p.rect({-23, -19.5f, 46, 37}, top, 12), p.rect({-15, -13, 36, 24}, rgb(0x1d2740), 8);
        Col e = rgb(0x62f0ff);
        for (float x : {-3.f, 11.f}) {
            if (lies || (o.blink && !o.happy)) p.line(x - 4, -1, x + 4, -1, 2.4f, e);
            else if (o.happy) p.curve({{x - 4, 1}, {x, -4}, {x + 4, 1}}, 2.6f, e);
            else p.rect({x - 3.4f, -6, 6.8f, o.st == PET_HELD || o.st == PET_FALL ? 11.f : 8.f}, e, 3);
        }
        if (o.happy) p.curve({{-1, 5}, {4, 8}, {9, 5}}, 2, e);
    } else {
        p.ell(-7, 3, 5, 6, mix(skin, ink, .18f)), p.ell(0, 0, 23, 22, skin);
        if (!who) {
            Col hair = rgb(0x4a2f22);
            p.shape({{-23, 2}, {-25, -12}, {-13, -26}, {8, -27}, {23, -14}, {21, -7}, {10, -13}, {-4, -12}, {-13, -6}, {-15, 6}}, hair), p.shape({{2, -25}, {14, -33}, {13, -22}}, hair);
            p.ell(-6, 8, 4.4f, 2.6f, rgb(0xff8f7a, .55f)), p.ell(18, 8, 3.2f, 2.4f, rgb(0xff8f7a, .55f));
        } else {
            Col hair = rgb(0x3c3a2a);
            for (int i = 0; i < 6; ++i) p.line(-15 + i * 6.f, -18 - (i % 2) * 2.f, -19 + i * 7.6f, -28 - (i * 5 % 3) * 2.f, 4.4f, hair);
            p.line(-13, -13, -6, -4, 2, rgb(0x5d7a48)), p.line(-13, -7, -8, -11, 1.6f, rgb(0x5d7a48));
        }
        if (who == 2 && !lies && !o.blink && !o.happy) {
            p.ell(2, -1, 7, 7, rgb(0xf6f0c6)), p.ell(16, -1, 5, 5, rgb(0xf6f0c6)), p.ell(4, 0, 2.4f, 2.4f, rgb(0x9c2a2a)), p.ell(17.4f, -.5f, 2, 2, rgb(0x9c2a2a));
        } else eye(p, 2, 0, 3.4f, o), eye(p, 15, 0, 3.4f, o);
        if (who == 2) p.shape({{0, 9}, {17, 8}, {15, 15}, {3, 16}}, rgb(0x4a1a1e)), p.rect({4, 8.5f, 3.4f, 3.6f}, rgb(0xefe9c8), 1), p.rect({11, 11.5f, 3.4f, 3.6f}, rgb(0xefe9c8), 1);
        else if (o.happy) p.shape({{3, 8}, {9, 9}, {15, 8}, {9, 15}}, rgb(0x7a2733));
        else if (o.st == PET_HELD || o.st == PET_FALL) p.ell(9, 11, 3.2f, 4.2f, rgb(0x7a2733));
        else p.curve({{5, 9.5f}, {9, 11.5f}, {13, 9.5f}}, 1.8f, rgb(0x8a4a3a));
    }
    p.pop();
    arm(74, a2, top);
    if (lies) p.pop(), p.pop();
}

void pet_draw(Pic& p, const wstring& kind, const Pose& o) {
    float q = o.squash;
    p.push(60, 114, 1 + q * .22f, 1 - q * .26f), p.push(-60, -114);
    if (kind == L"dog") beast(p, o, true);
    else if (kind == L"chick") chick(p, o);
    else if (kind == L"man") biped(p, o, 0);
    else if (kind == L"robot") biped(p, o, 1);
    else if (kind == L"zombie") biped(p, o, 2);
    else beast(p, o, false);
    p.pop(), p.pop();
}

// ================================================================ a picture of one's own
void cut_out(vector<uint32_t>& px, int w, int h) { // a plain background around it goes away; what is see-through already stays
    if (w < 3 || h < 3) return;
    for (uint32_t p : px) if (p >> 24 < 250) return;
    auto far_ = [](uint32_t a, uint32_t b) { int d = 0; for (int c = 0; c < 24; c += 8) d = std::max(d, std::abs((int)(a >> c & 255) - (int)(b >> c & 255))); return d; };
    uint32_t back = px[0];
    for (uint32_t c : {px[w - 1], px[(size_t)w * (h - 1)], px[(size_t)w * h - 1]}) if (far_(c, back) > 26) return;
    vector<int> todo;
    vector<uint8_t> seen((size_t)w * h);
    auto look = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= w || y >= h || seen[(size_t)y * w + x]) return;
        size_t i = (size_t)y * w + x;
        seen[i] = 1;
        int d = far_(px[i], back);
        if (d < 30) px[i] = 0, todo.push_back((int)i);
        else if (d < 80) { // the edge fades
            unsigned a = (d - 30) * 255 / 50, o = a << 24;
            for (int c = 0; c < 24; c += 8) o |= (px[i] >> c & 255) * a / 255 << c;
            px[i] = o;
        }
    };
    for (int x = 0; x < w; ++x) look(x, 0), look(x, h - 1);
    for (int y = 0; y < h; ++y) look(0, y), look(w - 1, y);
    while (!todo.empty()) { int i = todo.back(); todo.pop_back(); look(i % w - 1, i / w), look(i % w + 1, i / w), look(i % w, i / w - 1), look(i % w, i / w + 1); }
}
wstring pet_file(const wstring& kind) { return kind.rfind(L"own:", 0) == 0 ? data_dir() + L"\\pets\\" + kind.substr(4) : L""; }

// ================================================================ how they live
bool pets_now = false;
struct Ledge { HWND h; RECT r; };
static vector<Ledge> ledges; // windows somebody can stand on
static bool resting = false, away = false; // away: nobody has touched the PC for some minutes
static RECT frame_of(HWND h) {
    RECT r{};
    if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) GetWindowRect(h, &r);
    return r;
}
static HWND dock_of(HMONITOR m, RECT* r) { // our dock says where its upper edge is
    for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"BarqSurface", L"Barq dock"));) {
        if (!IsWindowVisible(h) || MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST) != m) continue;
        auto get = [&](const wchar_t* n) { return (int)(INT_PTR)GetPropW(h, n) - 100000; };
        *r = {get(L"BarqL"), get(L"BarqT"), get(L"BarqR"), 0};
        return h;
    }
    return nullptr;
}
struct Pet : Surface {
    wstring kind;
    std::unique_ptr<Gif> gif; // a picture of the user's own
    ComPtr<ID2D1Bitmap> own;
    float iw = 1, ih = 1;
    ULONGLONG own_at = 0, at = 0, due = 0;
    Pose o;
    int dir = 1;
    float x = 0, y = 0, vx = 0, vy = 0, goal = 0, left = 1, tilt = 0, happy = 0;
    HWND on = nullptr;
    RECT on_r{};
    bool grabbed = false;
    POINT from{}, was{};
    MONITORINFO mi{sizeof mi};

    float k() const { return .78f * cfg.f("pet.size", 1) * s; } // pixels of the screen for one unit
    void act(int st, float secs) { o.st = st, left = secs; }
    void home(HMONITOR m) { mon = m, s = dpi_of(m), GetMonitorInfoW(m, &mi); }
    void put() { dirty = true, place((int)std::lround(x - 75 * k()), (int)std::lround(y - 154 * k()), (int)(150 * k()), (int)(160 * k())); }

    // ------------------------------------------------------------ the ground
    float ground(float at_) const {
        RECT d;
        if (HWND h_ = dock_of(mon, &d)) {
            if (d.top < mi.rcMonitor.bottom - 8 && at_ > d.left - 6 && at_ < d.right + 6) return (float)d.top;
            return (float)mi.rcMonitor.bottom;
        }
        return (float)mi.rcWork.bottom;
    }
    void leap(float tx, float ty) { // so that it comes down there
        float g = 2600 * s, up = std::max(0.f, y - ty) + 26 * s, t = sqrtf(2 * up / g) + sqrtf(2 * std::max(26 * s, up + ty - y) / g);
        vy = -sqrtf(2 * g * up), vx = (tx - x) / t, on = nullptr, act(PET_FALL, 9);
        if (std::abs(vx) > 5) dir = vx > 0 ? 1 : -1;
    }
    void choose() {
        float lo = (on ? on_r.left : mi.rcMonitor.left) + 36 * k(), hi = (on ? on_r.right : mi.rcMonitor.right) - 36 * k(), r = rnd();
        auto walk = [&](float to, int st) { goal = std::clamp(to, lo, std::max(lo, hi)), dir = goal > x ? 1 : -1, act(st, 40); };
        if (away) return act(PET_SLEEP, 30);
        if (cfg.b("pet.follow", false)) {
            POINT c;
            GetCursorPos(&c);
            float d = c.x - x;
            if (!on && MonitorFromPoint(c, MONITOR_DEFAULTTONEAREST) == mon && std::abs(d) > 150 * k()) return walk(c.x - (d > 0 ? 60 : -60) * k(), std::abs(d) > 520 * k() ? PET_RUN : PET_WALK);
            return act(r < .5f ? PET_SIT : PET_IDLE, rnd(1.5f, 4));
        }
        if (r < .12f && cfg.b("pet.climb", true)) { // up to a window, or down again
            if (on) return leap(x + rnd(-120, 120) * k(), y);
            vector<Ledge> v;
            for (auto& l : ledges) if (l.r.top < y - 60 * k() && l.r.top > y - 780 * s && MonitorFromRect(&l.r, MONITOR_DEFAULTTONEAREST) == mon && l.r.top > mi.rcMonitor.top + 130 * k()) v.push_back(l);
            if (!v.empty()) {
                auto& l = v[(size_t)rnd(0, v.size() - .01f)];
                float a = std::max(l.r.left, mi.rcMonitor.left) + 40 * k(), b = std::min(l.r.right, mi.rcMonitor.right) - 40 * k();
                if (b > a) return leap(std::clamp(x + rnd(-260, 260) * s, a, b), (float)l.r.top);
            }
        }
        if (r < .60f) return walk(rnd() < .5f ? x + rnd(-420, 420) * k() : rnd(lo, hi), PET_WALK);
        if (r < .70f) return walk(rnd(lo, hi), PET_RUN);
        if (r < .90f) return act(PET_SIT, rnd(6, 18));
        act(PET_SLEEP, rnd(18, 50));
    }
    void land(float top, HWND w) {
        y = top, on = w, vx = vy = 0, o.squash = 1;
        if (w) on_r = frame_of(w);
        act(PET_IDLE, rnd(.6f, 1.6f));
    }
    void fall() { on = nullptr, vy = 0, act(PET_FALL, 9); }

    int step_on(float d) { // how it goes on; returns when it wants to be asked again, in ms
        o.t += d, left -= d;
        o.blink = fmodf(o.t + (float)((uintptr_t)this >> 6 & 7), 3.9f) < .15f;
        happy = std::max(0.f, happy - d), o.happy = happy > 0, o.squash = std::max(0.f, o.squash - d * 4.5f);
        float speed = cfg.f("pet.speed", 1) * k();
        if (o.st == PET_HELD) {
            POINT c;
            GetCursorPos(&c);
            float q = std::min(1.f, d * 12);
            vx += ((c.x - was.x) / std::max(.008f, d) - vx) * q, vy += ((c.y - was.y) / std::max(.008f, d) - vy) * q, was = c;
            tilt += (std::clamp(vx * .02f / s, -48.f, 48.f) - tilt) * std::min(1.f, d * 9);
            x = (float)c.x, y = c.y + 98 * k();
            return 15;
        }
        tilt = 0;
        if (o.st == PET_FALL) {
            if (HMONITOR m = MonitorFromPoint({(int)x, (int)(y - 20 * k())}, MONITOR_DEFAULTTONEAREST); m != mon) home(m);
            float old = y;
            vy += 2600 * s * d, y += vy * d, x += vx * d;
            if (x < mi.rcMonitor.left + 30 * k() && !MonitorFromPoint({(int)(x - 40 * k()), (int)y - 9}, MONITOR_DEFAULTTONULL)) x = mi.rcMonitor.left + 30 * k(), vx = std::abs(vx) * .5f;
            if (x > mi.rcMonitor.right - 30 * k() && !MonitorFromPoint({(int)(x + 40 * k()), (int)y - 9}, MONITOR_DEFAULTTONULL)) x = mi.rcMonitor.right - 30 * k(), vx = -std::abs(vx) * .5f;
            if (vy > 0) {
                if (cfg.b("pet.climb", true)) for (auto& l : ledges)
                    if (old <= l.r.top + 1 && y >= l.r.top && x > l.r.left + 8 && x < l.r.right - 8 && l.r.top > mi.rcMonitor.top + 90 * k() && GetAncestor(WindowFromPoint({(int)x, l.r.top + (int)(9 * s)}), GA_ROOT) == l.h) { land((float)l.r.top, l.h); return 15; }
                if (float g = ground(x); y >= g) land(g, nullptr);
            }
            return 15;
        }
        if (on) { // goes where the window goes
            RECT r = frame_of(on);
            if (!IsWindowVisible(on) || IsIconic(on) || IsZoomed(on)) fall();
            else if (!EqualRect(&r, &on_r)) x += r.left - on_r.left, y += r.top - on_r.top, goal += r.left - on_r.left, on_r = r;
            if (on && (x < r.left + 4 || x > r.right - 4 || r.top < mi.rcMonitor.top + 40 * k())) fall();
        } else if (float g = ground(x); g > y + 3) fall(); // the dock has gone
        else if (g < y - 3) leap(x, g);                     // it comes up from below
        if (o.st == PET_FALL) return 15;
        if (goes(o)) {
            bool runs = o.st == PET_RUN;
            float v = (runs ? 170.f : 52.f) * speed;
            x += dir * v * d, o.phase += d * (runs ? 15.f : 8.5f) * cfg.f("pet.speed", 1);
            if ((goal - x) * dir <= 0 || left <= 0) x = (goal - x) * dir <= 0 ? goal : x, act(rnd() < .4f ? PET_SIT : PET_IDLE, rnd(1.5f, 7));
            else if (!on) { // the dock begins or ends here
                float g = ground(x + dir * 8 * k());
                if (g < y - 3) leap(x + dir * 46 * k(), g);
                else if (g > y + 3) x += dir * 10 * k(), fall(), vx = dir * v;
            }
            return runs ? 30 : 40;
        }
        if (away && o.st != PET_SLEEP) act(PET_SLEEP, 30);
        if (left <= 0) choose();
        if (o.squash > 0 || o.happy) return 30;
        int ms = o.st == PET_SLEEP ? 420 : o.st == PET_SIT ? 190 : goes(o) ? 30 : 130;
        return on ? std::min(ms, 90) : ms;
    }

    // ------------------------------------------------------------ picture
    bool load() {
        wstring f = pet_file(kind);
        if (f.empty()) return true;
        gif = std::make_unique<Gif>();
        return gif->open(f) && (picture(), own != nullptr);
    }
    int picture() { // the next frame
        int ms = gif->next();
        auto px_ = gif->px;
        cut_out(px_, gif->w, gif->h);
        iw = (float)gif->w, ih = (float)gif->h, own = make_bitmap(px_.data(), gif->w, gif->h);
        return ms;
    }
    void paint() override {
        pic({0, 0, W(), H()}, 150, [&](Pic& p) {
            bool held_ = o.st == PET_HELD;
            float hold = held_ ? 56.f : 154.f;
            p.push(75, hold, (float)dir, 1, tilt), p.push(-60, held_ ? -16.f : -114.f);
            if (own) {
                float z = std::min(116 / iw, 106 / ih), w = iw * z, h_ = ih * z, hop = 0, turn = 0;
                if (gif->n == 1 && goes(o)) hop = std::abs(sinf(o.phase * .5f)) * 7, turn = sinf(o.phase * .5f) * 5;
                if (o.happy) hop = std::abs(sinf(o.t * 9)) * 10;
                p.push(60, 114 - hop, 1 + o.squash * .22f, 1 - o.squash * .26f + (o.st == PET_SLEEP || o.st == PET_IDLE ? sinf(o.t * 2) * .012f : 0), o.st == PET_SLEEP && gif->n == 1 ? 0 : turn);
                p.img(own.Get(), {-w / 2, -h_, w, h_}), p.pop();
            } else pet_draw(p, kind, o);
            p.pop(), p.pop();
            if (o.happy) for (int i = 0; i < 3; ++i) { // hearts
                float t = fmodf(o.t * .8f + i * .33f, 1), X = 75 + (i - 1) * 24 + sinf(o.t * 4 + i) * 4, Y = 46 - t * 34, z = 5 + 3 * sinf(t * PI);
                Col c = rgb(0xff5c7c, sinf(t * PI));
                p.shape({{X, Y + z * 1.3f}, {X - z * 1.15f, Y - z * .1f}, {X - z * .6f, Y - z * .85f}, {X, Y - z * .3f}, {X + z * .6f, Y - z * .85f}, {X + z * 1.15f, Y - z * .1f}}, c);
            }
            if (o.st == PET_SLEEP) for (int i = 0; i < 2; ++i) {
                float t = fmodf(o.t * .35f + i * .5f, 1), z = 4 + t * 5, X = 75 + dir * (36 + t * 14), Y = 104 - t * 40;
                for (int n = 0; n < 2; ++n) p.curve({{X - z, Y - z}, {X + z, Y - z}, {X - z, Y + z}, {X + z, Y + z}}, n ? 2.f : 4.4f, fade(rgb(n ? 0xffffff : 0x2a3150), sinf(t * PI)), false);
            }
        });
    }
    // ------------------------------------------------------------ the mouse
    LRESULT message(UINT m, WPARAM w, LPARAM l, bool& done) override {
        switch (m) {
        case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, grabbed ? IDC_SIZEALL : IDC_HAND)); done = true; return TRUE;
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: grabbed = true, SetCapture(h), GetCursorPos(&from), was = from, done = true; break;
        case WM_MOUSEMOVE: {
            done = true;
            POINT c;
            GetCursorPos(&c);
            if (grabbed && o.st != PET_HELD && std::abs(c.x - from.x) + std::abs(c.y - from.y) > 6) on = nullptr, vx = vy = 0, was = c, act(PET_HELD, 9e9f), due = 0, pets_now = true;
            break;
        }
        case WM_LBUTTONUP:
            done = true;
            if (!grabbed) break;
            grabbed = false, ReleaseCapture();
            if (o.st == PET_HELD) vx = std::clamp(vx, -1500 * s, 1500 * s), vy = std::clamp(vy, -1500 * s, 900 * s), act(PET_FALL, 9);
            else happy = 1.9f, act(o.st == PET_FALL ? PET_FALL : PET_SIT, 2.6f);
            due = 0, pets_now = true;
            break;
        case WM_CAPTURECHANGED: if (grabbed) grabbed = false, act(PET_FALL, 9), vx = vy = 0, due = 0, pets_now = true; break;
        case WM_RBUTTONUP: {
            done = true;
            POINT c;
            GetCursorPos(&c);
            bool asleep = o.st == PET_SLEEP;
            wstring who = kind;
            int r = popup(host, c, {{1, asleep ? T(L"Wake up", L"صحّيه") : T(L"Go to sleep", L"نيّمه")}, {2, T(L"Go for a run", L"خلّيه يركض")}, {0, L""}, {3, T(L"Put this one away", L"خبّي هاد")}, {4, T(L"Character settings", L"إعدادات الشخصيات")}});
            if (r == 1) act(asleep ? PET_IDLE : PET_SLEEP, asleep ? 1.f : 120.f);
            if (r == 2 && !on) goal = x < (mi.rcMonitor.left + mi.rcMonitor.right) / 2 ? mi.rcMonitor.right - 60 * k() : mi.rcMonitor.left + 60 * k(), dir = goal > x ? 1 : -1, act(PET_RUN, 40);
            if (r == 3) live_say(L"-pet:" + who);
            if (r == 4) live_say(L"pets");
            due = 0, pets_now = true;
            break;
        }
        case WM_WINDOWPOSCHANGING: if (!cfg.b("pet.top", true)) ((WINDOWPOS*)l)->hwndInsertAfter = HWND_BOTTOM; break;
        }
        return 0;
    }
};
static vector<Pet*> pets;

void pets_build() {
    vector<wstring> want = cfg.b("pet.on", false) ? cfg.list("pet.list", L"cat") : vector<wstring>{};
    if (want.size() > 8) want.resize(8);
    wstring where = cfg.s("pet.screen", L"main");
    auto ms = screens_all();
    if (where == L"main" && ms.size() > 1) ms.resize(1);
    if (where == L"side" && ms.size() > 1) ms.erase(ms.begin());
    static wstring built;
    static bool on_top = true;
    bool top = cfg.b("pet.top", true);
    if (built != where || on_top != top) { for (auto* p : pets) delete p; pets.clear(); }
    built = where, on_top = top;
    vector<Pet*> now;
    for (auto& k : want) { // who is there already stays where it is
        auto i = std::find_if(pets.begin(), pets.end(), [&](Pet* p) { return p->kind == k; });
        if (i != pets.end()) { now.push_back(*i), pets.erase(i); continue; }
        auto* p = new Pet;
        p->kind = k;
        if (ms.empty() || !p->load()) { delete p; continue; }
        p->home(ms[now.size() % ms.size()]);
        p->create(top);
        auto& r = p->mi.rcMonitor;
        p->x = rnd(r.left + (r.right - r.left) * .2f, r.left + (r.right - r.left) * .8f), p->y = r.top - 10.f, p->dir = rnd() < .5f ? -1 : 1; // it falls from the sky
        p->act(PET_FALL, 9), p->put();
        now.push_back(p);
    }
    for (auto* p : pets) delete p;
    pets = now;
    for (auto* p : pets) p->due = 0;
    pets_now = true;
}
UINT pets_tick() {
    pets_now = false;
    if (pets.empty()) return 0;
    if (resting) return 1000;
    ULONGLONG now = GetTickCount64();
    UINT next = 1000;
    for (auto* p : pets) {
        if (p->gif && p->gif->n > 1 && now >= p->own_at && p->o.st != PET_SLEEP) p->own_at = now + std::max(40, p->picture()), p->dirty = true;
        if (now >= p->due) {
            float d = p->at ? (now - p->at) / 1000.f : .015f;
            p->at = now;
            bool quick = goes(p->o) || p->o.st == PET_FALL || p->o.st == PET_HELD;
            p->due = now + p->step_on(std::min(d, quick ? .05f : 1.f));
            p->put();
        }
        if (!p->shown && !full_screen(p->mon)) p->show();
        next = std::min(next, (UINT)std::max<LONGLONG>(1, (LONGLONG)p->due - (LONGLONG)now));
        if (p->gif && p->gif->n > 1 && p->o.st != PET_SLEEP) next = std::min(next, (UINT)std::max<LONGLONG>(1, (LONGLONG)p->own_at - (LONGLONG)now));
    }
    return next;
}
void pets_slow(const vector<std::pair<HWND, RECT>>& open, bool rest) { // once a second
    LASTINPUTINFO li{sizeof li};
    GetLastInputInfo(&li);
    away = GetTickCount() - li.dwTime > 180000;
#ifdef BARQ_PROF
    if (cfg.b("test.here", false)) away = false;
#endif
    ledges.clear();
    for (auto& [h, r] : open) if (r.right - r.left > 220 && !IsZoomed(h)) ledges.push_back({h, r});
    if (rest != resting) resting = rest, pets_now = true;
    for (auto* p : pets) {
        GetMonitorInfoW(p->mon, &p->mi);
        bool gone = rest || full_screen(p->mon); // a game or a film
        if (gone && p->shown) p->hide();
        else if (!gone && !p->shown && !rest) p->show(), p->put();
        if (p->shown && cfg.b("pet.top", true)) SetWindowPos(p->h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}
bool selftest_pets() {
    vector<uint32_t> px(20 * 20, 0xffffffff);
    for (int y = 6; y < 14; ++y) for (int x = 6; x < 14; ++x) px[y * 20 + x] = 0xff2040c0;
    px[9 * 20 + 9] = 0xffffffff; // white inside stays
    cut_out(px, 20, 20);
    bool ok = !px[0] && !px[5 * 20 + 5] && px[7 * 20 + 7] == 0xff2040c0 && px[9 * 20 + 9] == 0xffffffff;
    for (auto& k : pet_kinds) for (int st = 0; st <= PET_FALL; ++st) { // everybody is there in every pose, and stands on the floor
        Pose o;
        o.st = st, o.t = 1, o.phase = 1;
        auto v = pic_pixels(150, 160, [&](Pic& p) { p.push(15, 40), pet_draw(p, k.id, o), p.pop(); });
        int n = 0, low = 0;
        for (int y = 0; y < 160; ++y) for (int x = 0; x < 150; ++x) if (v[y * 150 + x] >> 24) ++n, low = y;
        if (n < 1500 || (st < PET_HELD && (low < (st == PET_RUN ? 143 : 148) || low > 159))) {
            ok = false;
#ifdef BARQ_PROF
            wprintf(L"  %s pose %d: %d dots, down to %d\n", k.id, st, n, low);
#endif
        }
    }
    return ok;
}
