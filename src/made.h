// A wallpaper somebody put together from layers: made.cpp reads and paints it, workshop.cpp is the window for it.
#pragma once
#include "core.h"

enum { L_SKY, L_SUN, L_STARS, L_CLOUDS, L_MOUNTAINS, L_HILLS, L_CITY, L_TREES, L_SEA, L_RAIN, L_SNOW, L_FLIES, L_SHOOT, L_WALK, L_WORDS, L_CLOCK, L_KINDS };
enum { U_X = 1, U_Y = 2, U_SIZE = 4, U_COL = 8, U_MANY = 16, U_SPEED = 32, U_DEPTH = 64, U_SEED = 128, U_COL2 = 256, U_TEXT = 512 }; // what a layer of this kind has
struct LayerKind {
    const wchar_t *id, *en, *arb;
    wchar_t icon;
    int uses;
    float x, y, amount, speed, depth, big;  // how it begins; big: the largest size
    const wchar_t *looks, *looks_en, *looks_ar;
};
extern const LayerKind layer_kinds[L_KINDS];
static constexpr unsigned NO_COL = 0xff000000;
struct WallLayer {
    int kind = L_SKY;
    float x = 50, y = 50, size = 100, amount = 5, speed = 5, depth = 0;
    unsigned col = NO_COL, col2 = NO_COL;
    int look = 0, seed = 1;
    bool off = false;
    wstring t;
    bool operator==(const WallLayer&) const = default;
};
struct Made { wstring name; vector<WallLayer> v; bool operator==(const Made&) const = default; };
static constexpr size_t MOST_LAYERS = 14, MOST_MOVING = 100, MOST_MADE = 24;

WallLayer layer_new(int kind);
bool made_ok(const Made& m);
bool made_read(const string& bytes, Made& m, int& bad);
string made_write(const Made& m);
wstring made_path(int n);
bool made_load(int n, Made& m);             // false: it is not there, or broken
Made made_random(unsigned seed);
vector<Made> made_starts();                 // ready ones to begin with
std::unique_ptr<Scene> made_scene(const Made& m, int w, int h);
int made_moving(const Scene& s);            // how many things on it move
