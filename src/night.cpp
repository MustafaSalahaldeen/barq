// Night light: the screens get warmer after Maghrib and go back before the morning.
// It works with the colour tables of the graphics card, so it costs nothing while it is on. What was there before is
// kept in night.bin before anything is changed, and put back when Barq quits, by the guard after a crash, or at the next start.
#include "core.h"
#include <array>

using Ramp = std::array<WORD, 768>; // red, green, blue
struct Old { wstring dev; Ramp r; };
static vector<Old> old; // what the screens had before, also a calibration of their own
static float level = 0; // now, 0..1
static ULONGLONG try_until = 0;

// ---------------------------------------------------------------- the maths
struct Tone { float r, g, b; };
static Tone tone_of(float v) { // 0: as it is, 1: like a warm lamp. Below 3400 K Windows refuses the table.
    auto at = [](double k) { // the colour of a glowing body, after Tanner Helland
        double t = k / 100;
        return Tone{255, (float)(99.4708 * std::log(t) - 161.1196), (float)(138.5177 * std::log(t - 10) - 305.0448)};
    };
    Tone a = at(6500), b = at(6500 - 3100. * std::clamp(v, 0.f, 1.f));
    return {1, std::clamp(b.g / a.g, .51f, 1.f), std::clamp(b.b / a.b, .51f, 1.f)};
}
static Ramp warm(const Ramp& in, Tone t) {
    Ramp o;
    for (int i = 0; i < 768; ++i) o[i] = (WORD)std::min(65535.f, in[i] * (i < 256 ? t.r : i < 512 ? t.g : t.b) + .5f);
    return o;
}
static float night_level(float min, int from, int to, float slow) { // minutes after midnight; it is back at "to", not only on its way
    float gone, left;
    if (min >= from) gone = min - from, left = to + 1440 - min;
    else if (min < to) gone = min + 1440 - from, left = to - min;
    else return 0;
    float v = std::clamp(std::min(gone, left) / std::max(1.f, slow), 0.f, 1.f);
    return v * v * (3 - 2 * v);
}
static Ramp straight() { Ramp r; for (int i = 0; i < 768; ++i) r[i] = (WORD)((i & 255) * 257); return r; }

// ---------------------------------------------------------------- the screens
#ifdef BARQ_PROF // the test build never touches the colours of a real screen, it only writes down what it would do
static string would;
static bool gamma_get(const wstring&, Ramp& r) { r = straight(); return true; }
static void gamma_put(const wstring& dev, const Ramp& r) {
    would += utf8(dev) + " white " + std::to_string(r[255] >> 8) + " " + std::to_string(r[511] >> 8) + " " + std::to_string(r[767] >> 8) + "\n";
    write_file(data_dir() + L"\\night-would.txt", would);
}
#else
static bool gamma_get(const wstring& dev, Ramp& r) {
    HDC dc = CreateDCW(dev.c_str(), nullptr, nullptr, nullptr);
    bool ok = dc && GetDeviceGammaRamp(dc, r.data());
    if (dc) DeleteDC(dc);
    return ok;
}
static void gamma_put(const wstring& dev, const Ramp& r) {
    if (HDC dc = CreateDCW(dev.c_str(), nullptr, nullptr, nullptr)) {
        Ramp is; // some drivers blink when they are told the same again
        if (!GetDeviceGammaRamp(dc, is.data()) || is != r) SetDeviceGammaRamp(dc, (void*)r.data());
        DeleteDC(dc);
    }
}
#endif
static wstring file_() { return data_dir() + L"\\night.bin"; }
static string pack(const vector<Old>& v) {
    string o;
    for (auto& x : v) { wchar_t n[32]{}; wcsncpy_s(n, x.dev.c_str(), 31), o.append((char*)n, sizeof n).append((char*)x.r.data(), sizeof(Ramp)); }
    return o;
}
static vector<Old> unpack(const string& s) {
    vector<Old> v;
    const size_t z = 32 * sizeof(wchar_t) + sizeof(Ramp);
    for (size_t i = 0; i + z <= s.size(); i += z) {
        wchar_t n[33]{};
        Old x;
        memcpy(n, s.data() + i, 64), memcpy(x.r.data(), s.data() + i + 64, sizeof(Ramp)), x.dev = n, v.push_back(x);
    }
    return v;
}
bool night_changed() { return !old.empty(); }
void night_restore() { // after a crash
    for (auto& x : unpack(read_file(file_()))) gamma_put(x.dev, x.r);
    DeleteFileW(file_().c_str());
}
static void apply() {
    if (level < .002f) {
        if (old.empty()) return;
        for (auto& x : old) gamma_put(x.dev, x.r);
        old.clear(), DeleteFileW(file_().c_str()), mark_restore();
        return;
    }
    Tone t = tone_of(level);
    for (HMONITOR m : screens_all()) {
        MONITORINFOEXW i{};
        i.cbSize = sizeof i;
        if (!GetMonitorInfoW(m, &i)) continue;
        auto o = std::find_if(old.begin(), old.end(), [&](auto& x) { return x.dev == i.szDevice; });
        if (o == old.end()) { // first written down, then changed
            Old x{i.szDevice};
            if (!gamma_get(x.dev, x.r)) continue; // this screen can not do it
            old.push_back(x), o = old.end() - 1;
            if (!write_file(file_(), pack(old))) { old.pop_back(); continue; }
            mark_restore();
        }
        gamma_put(o->dev, warm(o->r, t));
    }
}
static float target() {
    float k = cfg.f("night.k", .5f);
    if (GetTickCount64() < try_until) return k;
    if (!cfg.b("night.on", false) || (play.on && cfg.b("night.game", true))) return 0;
    int m[6];
    sun_times(m);
    SYSTEMTIME t = today();
    return k * night_level(t.wHour * 60 + t.wMinute + t.wSecond / 60.f, m[4], m[cfg.s("night.end", L"fajr") == L"rise"], cfg.f("night.slow", 45));
}
static void CALLBACK glide(HWND h, UINT, UINT_PTR i, DWORD) { // a second from one to the other when somebody moves a switch
    float t = target(), d = t - level;
    if (std::abs(d) <= .04f) level = t, KillTimer(h, i);
    else level += d > 0 ? .04f : -.04f;
    apply();
}
void night_tick() { // once a second; the slow change is a tiny step about every ten seconds
    static ULONGLONG again = 0;
    if (demo) return;
    float t = target();
    if (!t && !level) return;
    if (!t && play.on) { level = 0, KillTimer(host, 110), apply(); return; } // the game gets its colours at once
    ULONGLONG now = GetTickCount64();
    if (std::abs(t - level) > .05f) SetTimer(host, 110, 40, glide);
    else if (std::abs(t - level) > .004f || (!t && level)) level = t, apply(), again = now;
    else if (now - again > 30000) again = now, apply(); // a new screen, or somebody else has put them back
}
void night_try() { try_until = GetTickCount64() + 5000, SetTimer(host, 110, 40, glide); }
void night_end() { KillTimer(host, 110), try_until = 0, level = 0, apply(); }

bool selftest_night() {
    bool ok = night_level(1000, 1066, 369, 45) == 0 && night_level(1066, 1066, 369, 45) == 0 && night_level(1111, 1066, 369, 45) == 1 && night_level(0, 1066, 369, 45) == 1 && night_level(369, 1066, 369, 45) == 0 && night_level(700, 1066, 369, 45) == 0;
    ok &= std::abs(night_level(1066 + 22.5f, 1066, 369, 45) - .5f) < .01f && std::abs(night_level(369 - 22.5f, 1066, 369, 45) - .5f) < .01f;
    float was = 0, most = 0;
    for (int s = 0; s <= 86400; ++s) { // nothing jumps, not even at midnight
        float v = night_level((s % 86400) / 60.f, 1066, 369, 45);
        if (s) most = std::max(most, std::abs(v - was));
        was = v, ok &= v >= 0 && v <= 1;
    }
    ok &= most < .002f;
    Ramp a = straight();
    Tone z = tone_of(0);
    ok &= z.r == 1 && z.g == 1 && z.b == 1 && warm(a, z) == a;
    float g = 1, b = 1;
    for (int i = 1; i <= 20; ++i) { // always a little warmer, the order of the steps stays, and Windows accepts it
        Tone t = tone_of(i / 20.f);
        Ramp r = warm(a, t);
        ok &= t.r == 1 && t.g < g && t.b < b && t.b < t.g && t.b > .5f, g = t.g, b = t.b;
        for (int n = 0; n < 768; ++n) ok &= (n % 256 == 0 || r[n] >= r[n - 1]) && a[n] - r[n] < 32768;
    }
    vector<Old> v = {{L"\\\\.\\DISPLAY1", a}, {L"\\\\.\\DISPLAY2", warm(a, tone_of(1))}};
    auto w = unpack(pack(v));
    return ok && w.size() == 2 && w[0].dev == v[0].dev && w[0].r == a && w[1].r == v[1].r && unpack("x").empty();
}
