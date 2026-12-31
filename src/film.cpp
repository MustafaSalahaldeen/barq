// A film as wallpaper, and how loud it is right now. Only the process of the wallpapers uses this, and
// the parts of Windows that read films are loaded when there is one. It is read without its sound, and
// only as many pictures of it are painted as the settings say.
#include "core.h"
#include <emmintrin.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <shobjidl.h>
#pragma comment(lib, "mfuuid.lib") // only names

template <class F> static F from(const wchar_t* dll, const char* name) {
    HMODULE m = LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return m ? (F)GetProcAddress(m, name) : nullptr;
}
struct Film::In {
    ComPtr<IMFSourceReader> r;
    LONG high = 0;                         // rows in the buffer, often more than can be seen
    int x0 = 0, y0 = 0;
    bool hd = true, full = false;
    ULONGLONG start = 0;
    LONGLONG shown = -1;
    vector<int> xs, ys;                    // where each dot of the screen comes from, in 1/256
};
Film::Film() {}
Film::~Film() {}

static bool shape_of(Film& f, Film::In& in) { // what size it has; it may only be known after the first picture
    ComPtr<IMFMediaType> t;
    UINT32 w = 0, h = 0;
    if (FAILED(in.r->GetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, &t)) || FAILED(MFGetAttributeSize(t.Get(), MF_MT_FRAME_SIZE, &w, &h)) || !w || !h || w > 8192 || h > 8192) return false;
    in.high = h, in.x0 = in.y0 = 0, f.w = w, f.h = h;
    MFVideoArea a{};
    if (SUCCEEDED(t->GetBlob(MF_MT_MINIMUM_DISPLAY_APERTURE, (UINT8*)&a, sizeof a, nullptr)) && a.Area.cx > 0 && a.Area.cy > 0 && a.OffsetX.value >= 0 && a.OffsetY.value >= 0 &&
        a.OffsetX.value + a.Area.cx <= (LONG)w && a.OffsetY.value + a.Area.cy <= (LONG)h) f.w = a.Area.cx, f.h = a.Area.cy, in.x0 = a.OffsetX.value, in.y0 = a.OffsetY.value;
    in.hd = f.h >= 700, in.full = MFGetAttributeUINT32(t.Get(), MF_MT_VIDEO_NOMINAL_RANGE, 0) == MFNominalRange_0_255;
    in.xs.clear();
    return true;
}
bool Film::open(const wstring& file) {
    in.reset();
    auto start = from<HRESULT(WINAPI*)(ULONG, DWORD)>(L"mfplat.dll", "MFStartup");
    auto attrs = from<HRESULT(WINAPI*)(IMFAttributes**, UINT32)>(L"mfplat.dll", "MFCreateAttributes");
    auto type = from<HRESULT(WINAPI*)(IMFMediaType**)>(L"mfplat.dll", "MFCreateMediaType");
    auto reader = from<HRESULT(WINAPI*)(LPCWSTR, IMFAttributes*, IMFSourceReader**)>(L"mfreadwrite.dll", "MFCreateSourceReaderFromURL");
    if (!start || !attrs || !type || !reader) return false; // the N editions of Windows come without it
    static bool on = SUCCEEDED(start(MF_VERSION, MFSTARTUP_LITE));
    if (!on || GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    auto n = std::make_unique<In>();
    ComPtr<IMFAttributes> a;
    ComPtr<IMFMediaType> t;
    const DWORD all = (DWORD)MF_SOURCE_READER_ALL_STREAMS, pic = (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    if (FAILED(attrs(&a, 1)) || FAILED(a->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE)) || FAILED(reader(file.c_str(), a.Get(), &n->r)) ||
        FAILED(n->r->SetStreamSelection(all, FALSE)) || FAILED(n->r->SetStreamSelection(pic, TRUE)) || FAILED(type(&t)) ||
        FAILED(t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video)) || FAILED(t->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12)) ||
        FAILED(n->r->SetCurrentMediaType(pic, nullptr, t.Get())) || !shape_of(*this, *n)) return false;
    in = std::move(n);
    return true;
}
// Brightness and colour lie apart in the file. This puts them together, at the size of the screen, and cuts off what sticks out.
static void unfold(const BYTE* yy, LONG pitch, Film& f, Film::In& in, int W, int H) {
    if (in.xs.size() != (size_t)W || in.ys.size() != (size_t)H) {
        double k = std::min((double)f.w / W, (double)f.h / H), l = (f.w - W * k) / 2, t = (f.h - H * k) / 2;
        in.xs.resize(W), in.ys.resize(H);
        for (int x = 0; x < W; ++x) in.xs[x] = std::clamp((int)((l + (x + .5) * k - .5) * 256), 0, (int)(f.w - 1) * 256);
        for (int y = 0; y < H; ++y) in.ys[y] = std::clamp((int)((t + (y + .5) * k - .5) * 256), 0, (int)(f.h - 1) * 256);
        f.px.assign((size_t)W * H, 0xff000000);
    }
    PROF("film unfold");
    const BYTE* uv = yy + (size_t)pitch * in.high;
    const bool same = (int)f.w == W && (int)f.h == H; // dot onto dot
    static vector<BYTE> ry, rc;
    ry.resize(W + 32), rc.resize(W + 32);
    // in 1/64, eight dots at a time; what gets too large stays at the largest
    const __m128i z = _mm_setzero_si128(), m8 = _mm_set1_epi16(255), mid = _mm_set1_epi16(128), low = _mm_set1_epi16(in.full ? 0 : 16), ky = _mm_set1_epi16(in.full ? 64 : 75), half = _mm_set1_epi16(32),
        rv = _mm_set1_epi16(in.hd ? 115 : 102), gu = _mm_set1_epi16(in.hd ? 14 : 25), gv = _mm_set1_epi16(in.hd ? 34 : 52), bu = _mm_set1_epi16(in.hd ? 135 : 129), solid = _mm_set1_epi8((char)255);
    for (int y = 0; y < H; ++y) {
        int sy = in.ys[y], y1 = sy >> 8, fy = sy & 255;
        const BYTE *a = yy + (size_t)(y1 + in.y0) * pitch + in.x0, *b = fy ? a + pitch : a, *c = uv + (size_t)((y1 + in.y0) / 2) * pitch + (in.x0 & ~1);
        if (same) memcpy(ry.data(), a, W), memcpy(rc.data(), c, (W + 1) & ~1);
        else for (int x = 0; x < W; ++x) {
            int sx = in.xs[x], x1 = sx >> 8, fx = sx & 255, x2 = x1 + (fx != 0);
            ry[x] = (BYTE)(((a[x1] * (256 - fx) + a[x2] * fx) * (256 - fy) + (b[x1] * (256 - fx) + b[x2] * fx) * fy) >> 16);
            if (!(x & 1)) rc[x] = c[x1 & ~1], rc[x + 1] = c[x1 | 1];
        }
        uint32_t* o = f.px.data() + (size_t)y * W;
        alignas(16) uint32_t end[16];
        for (int x = 0; x < W; x += 16) {
            __m128i yv = _mm_loadu_si128((const __m128i*)(ry.data() + x)), cv = _mm_loadu_si128((const __m128i*)(rc.data() + x));
            __m128i u = _mm_sub_epi16(_mm_and_si128(cv, m8), mid), v = _mm_sub_epi16(_mm_srli_epi16(cv, 8), mid);
            __m128i r = _mm_mullo_epi16(v, rv), g = _mm_add_epi16(_mm_mullo_epi16(u, gu), _mm_mullo_epi16(v, gv)), bl = _mm_mullo_epi16(u, bu);
            auto light = [&](__m128i q) { return _mm_adds_epi16(_mm_mullo_epi16(_mm_sub_epi16(q, low), ky), half); };
            __m128i l0 = light(_mm_unpacklo_epi8(yv, z)), l1 = light(_mm_unpackhi_epi8(yv, z));
            auto both = [&](__m128i d0, __m128i d1) { return _mm_packus_epi16(_mm_srai_epi16(d0, 6), _mm_srai_epi16(d1, 6)); };
            __m128i R = both(_mm_adds_epi16(l0, _mm_unpacklo_epi16(r, r)), _mm_adds_epi16(l1, _mm_unpackhi_epi16(r, r)));
            __m128i G = both(_mm_subs_epi16(l0, _mm_unpacklo_epi16(g, g)), _mm_subs_epi16(l1, _mm_unpackhi_epi16(g, g)));
            __m128i B = both(_mm_adds_epi16(l0, _mm_unpacklo_epi16(bl, bl)), _mm_adds_epi16(l1, _mm_unpackhi_epi16(bl, bl)));
            __m128i bg0 = _mm_unpacklo_epi8(B, G), bg1 = _mm_unpackhi_epi8(B, G), ra0 = _mm_unpacklo_epi8(R, solid), ra1 = _mm_unpackhi_epi8(R, solid);
            __m128i* to = (__m128i*)(x + 16 <= W ? o + x : end);
            _mm_storeu_si128(to, _mm_unpacklo_epi16(bg0, ra0)), _mm_storeu_si128(to + 1, _mm_unpackhi_epi16(bg0, ra0));
            _mm_storeu_si128(to + 2, _mm_unpacklo_epi16(bg1, ra1)), _mm_storeu_si128(to + 3, _mm_unpackhi_epi16(bg1, ra1));
            if (x + 16 > W) memcpy(o + x, end, (W - x) * 4);
        }
    }
}
int Film::next(int W, int H, int least) {
    if (!in) return 0;
    ULONGLONG now = GetTickCount64();
    if (!in->start) in->start = now, in->shown = -1;
    LONGLONG due = (LONGLONG)(now - in->start) * 10000;
    ComPtr<IMFSample> last;
    LONGLONG at = 0, len = 0;
    for (int tries = 0, ends = 0; tries < 12; ++tries) { // the pictures in between are read, but not painted
        ComPtr<IMFSample> s;
        DWORD how = 0;
        PROF("film read");
        if (FAILED(in->r->ReadSample((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &how, &at, &s)) || (how & MF_SOURCE_READERF_ERROR)) return in.reset(), 0;
        if ((how & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) && !shape_of(*this, *in)) return in.reset(), 0;
        if (how & MF_SOURCE_READERF_ENDOFSTREAM) { // from the start again
            PROPVARIANT v;
            PropVariantInit(&v), v.vt = VT_I8, v.hVal.QuadPart = 0;
            if (++ends > 1 || FAILED(in->r->SetCurrentPosition(GUID_NULL, v))) return in.reset(), 0;
            in->start = now, due = 0;
            continue;
        }
        if (!s) continue;
        last = s, len = 333333, s->GetSampleDuration(&len);
        if (at + len > due) break;
    }
    if (!last) return least;
    if (at + len < due - 5000000) in->start = now - at / 10000, due = at; // it can not keep up: rather slower than jumping
    ComPtr<IMFMediaBuffer> b;
    ComPtr<IMF2DBuffer> d;
    BYTE* p = nullptr;
    LONG pitch = 0;
    if (FAILED(last->ConvertToContiguousBuffer(&b))) return least;
    if (SUCCEEDED(b.As(&d)) && SUCCEEDED(d->Lock2D(&p, &pitch))) {
        if (pitch > 0) unfold(p, pitch, *this, *in, W, H);
        d->Unlock2D();
    } else {
        DWORD n = 0;
        if (FAILED(b->Lock(&p, nullptr, &n))) return least;
        pitch = in->high ? (LONG)(n * 2 / 3 / in->high) : 0;
        if (pitch >= (LONG)w) unfold(p, pitch, *this, *in, W, H);
        b->Unlock();
    }
    return std::max(least, (int)((at + len - due) / 10000));
}
// The picture Explorer shows for a film. Windows makes it in a process of its own.
bool film_still(const wstring& file, int w, int h, vector<uint32_t>& out) {
    ComPtr<IShellItemImageFactory> f;
    HBITMAP b = nullptr;
    BITMAP m{};
    if (FAILED(SHCreateItemFromParsingName(file.c_str(), nullptr, IID_PPV_ARGS(&f))) || FAILED(f->GetImage({std::max(w, 256), std::max(h, 256)}, SIIGBF_THUMBNAILONLY | SIIGBF_BIGGERSIZEOK, &b))) return false;
    GetObjectW(b, sizeof m, &m);
    vector<uint32_t> px((size_t)m.bmWidth * m.bmHeight);
    BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), m.bmWidth, -m.bmHeight, 1, 32, BI_RGB}};
    HDC dc = GetDC(nullptr);
    bool ok = m.bmWidth && m.bmHeight && GetDIBits(dc, b, 0, m.bmHeight, px.data(), &bi, DIB_RGB_COLORS);
    ReleaseDC(nullptr, dc), DeleteObject(b);
    if (!ok) return false;
    out.resize((size_t)w * h);
    double k = std::min((double)m.bmWidth / w, (double)m.bmHeight / h);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        int sx = (int)((m.bmWidth - w * k) / 2 + (x + .5) * k), sy = (int)((m.bmHeight - h * k) / 2 + (y + .5) * k);
        out[(size_t)y * w + x] = 0xff000000 | px[(size_t)std::clamp(sy, 0, (int)m.bmHeight - 1) * m.bmWidth + std::clamp(sx, 0, (int)m.bmWidth - 1)];
    }
    return true;
}
// How loud the output is, 0 to 1. Windows keeps this number anyway; the sound itself is not listened to.
float loud_now() {
    static ComPtr<IAudioMeterInformation> meter;
    static ULONGLONG asked = 0;
    static float was = 0;
    ULONGLONG now = GetTickCount64();
    if (!asked || (now - asked > 5000 && was < .001f)) { // perhaps there are other speakers by now
        asked = now, meter.Reset();
        ComPtr<IMMDeviceEnumerator> e;
        ComPtr<IMMDevice> d;
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e))) && SUCCEEDED(e->GetDefaultAudioEndpoint(eRender, eMultimedia, &d))) d->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr, (void**)meter.GetAddressOf());
    }
    float v = 0;
    if (meter && FAILED(meter->GetPeakValue(&v))) meter.Reset(), asked = 0, v = 0;
    return was = v;
}

// ================================================================ a picture for each part of the day
int day_part(int min, const int m[6]) { // 0: morning, 1: day, 2: evening, 3: night
    return min < m[0] || min >= m[5] ? 3 : min < m[1] + 180 ? 0 : min < m[3] ? 1 : 2;
}
void hours_tick() {
    if (demo || !cfg.b("wall.hours", false)) return;
    int m[6];
    sun_times(m);
    SYSTEMTIME t = today();
    int part = day_part(t.wHour * 60 + t.wMinute, m);
    wstring f = cfg.s(("wall.h" + std::to_string(part)).c_str()), key = std::to_wstring(part) + L"|" + f;
    if (f.empty() || cfg.s("wall.hours.at") == key) return;
    cfg.keep("wall.hours.at", key);
    if (GetFileAttributesW(f.c_str()) != INVALID_FILE_ATTRIBUTES) wall_set(nullptr, f);
}
bool selftest_film() {
    const int m[] = {300, 390, 720, 930, 1080, 1170};
    bool ok = day_part(100, m) == 3 && day_part(310, m) == 0 && day_part(600, m) == 1 && day_part(1000, m) == 2 && day_part(1200, m) == 3;
    // a grey, a red and a white dot out of what a film keeps
    Film f;
    Film::In in;
    f.w = 4, f.h = 2, in.high = 2;
    BYTE raw[] = {126, 126, 63, 63, 126, 126, 63, 63, 128, 128, 102, 240};
    unfold(raw, 4, f, in, 4, 2);
    auto near_ = [](uint32_t p, int r, int g, int b) { return std::abs((int)(p >> 16 & 255) - r) < 6 && std::abs((int)(p >> 8 & 255) - g) < 6 && std::abs((int)(p & 255) - b) < 6; };
    ok &= f.px.size() == 8 && near_(f.px[0], 128, 128, 128) && near_(f.px[7], 255, 0, 0);
    return ok;
}
