// Voice notes. The microphone is opened by a click and by nothing else, the island is red for as long as it
// listens, and it is let go before anything else happens at the end. The files stay on this PC.
#include "core.h"
#include <atomic>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <shobjidl.h>

template <class F> static F from(const wchar_t* dll, const char* name) { // Media Foundation comes only when it is needed
    HMODULE m = LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return m ? (F)GetProcAddress(m, name) : nullptr;
}
static bool mf_up() {
    static const bool ok = [] { auto f = from<HRESULT(WINAPI*)(ULONG, DWORD)>(L"mfplat.dll", "MFStartup"); return f && SUCCEEDED(f(MF_VERSION, MFSTARTUP_LITE)); }();
    return ok;
}
static ComPtr<IMFMediaType> type_of(GUID sub) {
    auto f = from<HRESULT(WINAPI*)(IMFMediaType**)>(L"mfplat.dll", "MFCreateMediaType");
    ComPtr<IMFMediaType> t;
    if (f && SUCCEEDED(f(&t))) t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio), t->SetGUID(MF_MT_SUBTYPE, sub);
    return t;
}
static const int RATE = 48000;

// ================================================================ samples to a small file, and back
namespace {
struct Writer { // AAC in .m4a, one channel, 96 kbit a second: ten minutes are 7 MB
    ComPtr<IMFSinkWriter> w;
    DWORD s = 0;
    LONGLONG n = 0;
    bool open(const wstring& file) {
        auto make = from<HRESULT(WINAPI*)(LPCWSTR, IMFByteStream*, IMFAttributes*, IMFSinkWriter**)>(L"mfreadwrite.dll", "MFCreateSinkWriterFromURL");
        if (!mf_up() || !make || FAILED(make(file.c_str(), nullptr, nullptr, &w))) return false;
        auto out = type_of(MFAudioFormat_AAC), in = type_of(MFAudioFormat_PCM);
        if (!out || !in) return false;
        for (auto* t : {out.Get(), in.Get()}) t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16), t->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, RATE), t->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 1);
        out->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 12000);
        in->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 2), in->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, RATE * 2);
        return SUCCEEDED(w->AddStream(out.Get(), &s)) && SUCCEEDED(w->SetInputMediaType(s, in.Get(), nullptr)) && SUCCEEDED(w->BeginWriting());
    }
    bool add(const short* p, size_t k) {
        static auto sample = from<HRESULT(WINAPI*)(IMFSample**)>(L"mfplat.dll", "MFCreateSample");
        static auto buffer = from<HRESULT(WINAPI*)(DWORD, IMFMediaBuffer**)>(L"mfplat.dll", "MFCreateMemoryBuffer");
        if (!k) return true;
        ComPtr<IMFSample> x;
        ComPtr<IMFMediaBuffer> b;
        BYTE* d = nullptr;
        if (!sample || !buffer || FAILED(sample(&x)) || FAILED(buffer((DWORD)k * 2, &b)) || FAILED(b->Lock(&d, nullptr, nullptr))) return false;
        memcpy(d, p, k * 2), b->Unlock(), b->SetCurrentLength((DWORD)k * 2), x->AddBuffer(b.Get());
        x->SetSampleTime(n * 10000000 / RATE), x->SetSampleDuration((LONGLONG)k * 10000000 / RATE), n += k;
        return SUCCEEDED(w->WriteSample(s, x.Get()));
    }
    bool close() { bool ok = w && SUCCEEDED(w->Finalize()); w.Reset(); return ok; }
};
struct Reader { // any sound file that Windows can play
    ComPtr<IMFSourceReader> r;
    WAVEFORMATEX f{};
    bool open(const wstring& file) {
        auto make = from<HRESULT(WINAPI*)(LPCWSTR, IMFAttributes*, IMFSourceReader**)>(L"mfreadwrite.dll", "MFCreateSourceReaderFromURL");
        if (!mf_up() || !make || FAILED(make(file.c_str(), nullptr, &r))) return false;
        auto t = type_of(MFAudioFormat_PCM);
        r->SetStreamSelection((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE), r->SetStreamSelection((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE);
        ComPtr<IMFMediaType> now;
        if (!t || FAILED(r->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, t.Get())) || FAILED(r->GetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, &now))) return false;
        UINT32 ch = 0, hz = 0, bits = 0;
        now->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &ch), now->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &hz), now->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits);
        f = {WAVE_FORMAT_PCM, (WORD)ch, hz, hz * ch * bits / 8, (WORD)(ch * bits / 8), (WORD)bits, 0};
        return ch && hz && bits == 16;
    }
    double seconds() {
        PROPVARIANT v;
        PropVariantInit(&v);
        double s = SUCCEEDED(r->GetPresentationAttribute((DWORD)MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &v)) ? v.uhVal.QuadPart / 1e7 : 0;
        PropVariantClear(&v);
        return s;
    }
    void seek(double s) { PROPVARIANT v; PropVariantInit(&v), v.vt = VT_I8, v.hVal.QuadPart = (LONGLONG)(s * 1e7), r->SetCurrentPosition(GUID_NULL, v); }
    bool next(vector<BYTE>& o, double& at) { // false: the end
        for (int i = 0; i < 100; ++i) {
            DWORD flags = 0;
            LONGLONG t = 0;
            ComPtr<IMFSample> x;
            if (FAILED(r->ReadSample((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &flags, &t, &x)) || flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) return false;
            if (!x) continue;
            ComPtr<IMFMediaBuffer> b;
            BYTE* d = nullptr;
            DWORD k = 0;
            if (FAILED(x->ConvertToContiguousBuffer(&b)) || FAILED(b->Lock(&d, nullptr, &k))) return false;
            o.assign(d, d + k), b->Unlock(), at = t / 1e7;
            return true;
        }
        return false;
    }
};

// ================================================================ who listens, and who plays
enum { FINE, NO_MIC, NOT_ALLOWED, MUTED, SILENT, NO_FILE, GONE };
struct Ears { // the microphone Windows uses by default
    ComPtr<IAudioClient> c;
    ComPtr<IAudioCaptureClient> cap;
    ComPtr<IAudioEndpointVolume> vol;
    ULONGLONG heard = 0;
    int open() {
        ComPtr<IMMDeviceEnumerator> e;
        ComPtr<IMMDevice> d;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e))) || FAILED(e->GetDefaultAudioEndpoint(eCapture, eConsole, &d))) return NO_MIC;
        if (SUCCEEDED(d->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, (void**)vol.GetAddressOf())) && muted()) return MUTED;
        HRESULT hr = d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)c.GetAddressOf());
        WAVEFORMATEX f{WAVE_FORMAT_PCM, 1, RATE, RATE * 2, 2, 16, 0};
        if (SUCCEEDED(hr)) hr = c->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 5000000, 0, &f, nullptr);
        if (hr == E_ACCESSDENIED) return NOT_ALLOWED;
        if (FAILED(hr) || FAILED(c->GetService(IID_PPV_ARGS(&cap))) || FAILED(c->Start())) return NO_MIC;
        heard = GetTickCount64();
        return FINE;
    }
    bool muted() { BOOL m = FALSE; return vol && SUCCEEDED(vol->GetMute(&m)) && m; }
    int read(vector<short>& o) {
        o.clear();
        Sleep(20);
        UINT32 n = 0;
        for (;;) {
            HRESULT hr = cap->GetNextPacketSize(&n);
            if (FAILED(hr)) return GONE;
            if (!n) break;
            BYTE* d = nullptr;
            DWORD flags = 0;
            if (FAILED(cap->GetBuffer(&d, &n, &flags, nullptr, nullptr))) return GONE;
            size_t at = o.size();
            o.resize(at + n);
            if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT)) memcpy(o.data() + at, d, n * 2);
            cap->ReleaseBuffer(n), heard = GetTickCount64();
        }
        if (muted()) return MUTED;
        return GetTickCount64() - heard > 4000 ? SILENT : FINE;
    }
    void close() { if (c) c->Stop(); cap.Reset(), c.Reset(), vol.Reset(); }
};
struct Mouth {
    ComPtr<IAudioClient> c;
    ComPtr<IAudioRenderClient> r;
    UINT32 size = 0;
    WORD block = 2;
    bool open(WAVEFORMATEX f) {
        ComPtr<IMMDeviceEnumerator> e;
        ComPtr<IMMDevice> d;
        block = f.nBlockAlign;
        return SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e))) && SUCCEEDED(e->GetDefaultAudioEndpoint(eRender, eConsole, &d)) &&
            SUCCEEDED(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)c.GetAddressOf())) && SUCCEEDED(c->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 3000000, 0, &f, nullptr)) &&
            SUCCEEDED(c->GetBufferSize(&size)) && SUCCEEDED(c->GetService(IID_PPV_ARGS(&r))) && SUCCEEDED(c->Start());
    }
    bool put(const BYTE* p, UINT32 n, const std::atomic<bool>& stop) { // waits until there is room
        while (n && !stop) {
            UINT32 full = 0;
            if (FAILED(c->GetCurrentPadding(&full))) return false;
            UINT32 k = std::min(n, size - full);
            if (!k) { Sleep(15); continue; }
            BYTE* d = nullptr;
            if (FAILED(r->GetBuffer(k, &d))) return false;
            memcpy(d, p, (size_t)k * block), r->ReleaseBuffer(k, 0), p += (size_t)k * block, n -= k;
        }
        return true;
    }
    void rest(const std::atomic<bool>& stop) { UINT32 full = 1; while (!stop && c && SUCCEEDED(c->GetCurrentPadding(&full)) && full) Sleep(15); if (c) c->Stop(); }
};
#ifdef BARQ_PROF // tests neither listen nor play: a voice that is computed, and nobody who hears it
struct FakeEars {
    LONGLONG n = 0;
    ULONGLONG t0 = 0;
    int open() { t0 = GetTickCount64(); return FINE; }
    int read(vector<short>& o) {
        Sleep(20);
        LONGLONG want = (LONGLONG)(GetTickCount64() - t0) * RATE / 1000;
        o.clear();
        for (; n < want; ++n) { double s = (double)n / RATE; o.push_back((short)(9000 * std::abs(sin(s * 2.1) * sin(s * 7)) * sin(s * 6.2831853 * 220))); }
        return FINE;
    }
    void close() {}
};
struct FakeMouth {
    WAVEFORMATEX f{};
    bool open(WAVEFORMATEX x) { f = x; return true; }
    bool put(const BYTE*, UINT32 n, const std::atomic<bool>& stop) { if (!stop) Sleep(n * 1000 / f.nSamplesPerSec); return true; }
    void rest(const std::atomic<bool>&) {}
};
using EARS = FakeEars;
using MOUTH = FakeMouth;
#else
using EARS = Ears;
using MOUTH = Mouth;
#endif
namespace {
struct Take {
    std::atomic<bool> stop{false}, listens{false}, over{false};
    std::atomic<int> ms{0}, why{FINE};
    std::atomic<float> loud{0};
    wstring file;
    int most = 600;
};
}
struct Heard { std::atomic<bool> stop{false}; std::atomic<float> at{0}, to{-1}; wstring file; };
struct Kept_ { wstring file, name; double sec = -1; FILETIME t{}; };
}
static std::shared_ptr<Take> take;
static std::shared_ptr<Heard> sound_;

static void record(const std::shared_ptr<Take>& t) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    EARS e;
    Writer w;
    vector<short> v;
    int why = w.open(t->file) ? FINE : NO_FILE;
    if (!why) why = e.open();
    t->listens = !why;
    LONGLONG most = (LONGLONG)t->most * RATE;
    while (!why && !t->stop && w.n < most) {
        why = e.read(v);
        if (w.n + (LONGLONG)v.size() > most) v.resize((size_t)(most - w.n));
        int top = 0;
        for (short x : v) top = std::max(top, std::abs((int)x));
        t->loud = std::max(top / 32768.f, t->loud * .8f);
        if (!w.add(v.data(), v.size())) why = NO_FILE;
        t->ms = (int)(w.n * 1000 / RATE);
    }
    e.close(), t->listens = false; // first of all the microphone is let go
    bool ok = w.n > RATE / 2 && w.close();
    w.w.Reset();
    if (!ok) DeleteFileW(t->file.c_str()), t->ms = 0;
    if (why) t->why = why; // or what the rest of Barq has said already
    t->over = true;
}

// ================================================================ the files
wstring voice_dir() {
    if (wstring d = trim(cfg.s("voice.dir")); !d.empty()) return d;
#ifdef BARQ_PROF
    return data_dir() + L"\\voice";
#else
    PWSTR p = nullptr;
    wstring d;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Music, 0, nullptr, &p))) d = p;
    CoTaskMemFree(p);
    return d + L"\\Barq";
#endif
}
static wstring clean(wstring n) { // as the name of a file
    for (auto& c : n) if (c < 32 || wcschr(L"\\/:*?\"<>|", c)) c = L' ';
    for (size_t i; (i = n.find(L"  ")) != wstring::npos;) n.erase(i, 1);
    n = trim(n).substr(0, 80);
    while (!n.empty() && (n.back() == L'.' || n.back() == L' ')) n.pop_back();
    static const wchar_t* no[] = {L"con", L"prn", L"aux", L"nul"};
    for (auto* x : no) if (lower(n) == x) n += L"_";
    return n;
}
static wstring free_name(const wstring& n) { // of a file that is not there yet
    wstring b = voice_dir() + L"\\" + n, f = b + L".m4a";
    for (int i = 2; PathFileExistsW(f.c_str()) && i < 1000; ++i) f = b + fmt(L" (%d)", i) + L".m4a";
    return f;
}
static vector<Kept_> notes;
static std::map<wstring, double> lens; // how long each one is, by its name and size
static void look() {
    vector<Kept_> v;
    WIN32_FIND_DATAW d;
    wstring dir = voice_dir();
    vector<std::pair<wstring, wstring>> ask;
    if (HANDLE h = FindFirstFileW((dir + L"\\*.m4a").c_str(), &d); h != INVALID_HANDLE_VALUE) {
        do {
            if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            Kept_ n{dir + L"\\" + d.cFileName, d.cFileName, -1, d.ftLastWriteTime};
            if (take && take->file == n.file) continue;
            n.name.resize(n.name.size() - 4);
            wstring k = n.file + fmt(L"|%u", d.nFileSizeLow);
            if (auto i = lens.find(k); i != lens.end()) n.sec = i->second; else ask.push_back({k, n.file});
            v.push_back(n);
        } while (v.size() < 500 && FindNextFileW(h, &d));
        FindClose(h);
    }
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return CompareFileTime(&a.t, &b.t) > 0; });
    notes = std::move(v);
    voice_touch();
    if (!ask.empty()) bg([ask] {
        std::map<wstring, double> m;
        for (auto& [k, f] : ask) { Reader r; m[k] = r.open(f) ? r.seconds() : 0; }
        ui([m] { lens.insert(m.begin(), m.end()), look(); });
    });
}
static void sound_stop() { if (sound_) sound_->stop = true, sound_ = nullptr; }
static void sound_play(const wstring& file, float from_ = 0) {
    sound_stop();
    if (take) return; // it would hear itself
    auto p = std::make_shared<Heard>();
    p->file = file, sound_ = p;
    if (from_ > 0) p->to = from_;
    bg([p] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
        Reader r;
        MOUTH m;
        vector<BYTE> b;
        double at = 0;
        bool ok = r.open(p->file) && m.open(r.f);
        while (ok && !p->stop) {
            if (float t = p->to.exchange(-1); t >= 0) r.seek(t);
            if (!r.next(b, at)) break;
            p->at = (float)at, ok = m.put(b.data(), (UINT32)(b.size() / r.f.nBlockAlign), p->stop);
        }
        if (ok) m.rest(p->stop);
        ui([p] { if (sound_ == p) sound_ = nullptr; voice_touch(); });
    });
    voice_touch();
}
static void drop(const wstring& f) { // into the Recycle Bin
    if (sound_ && sound_->file == f) sound_stop(), Sleep(60);
#ifdef BARQ_PROF
    CreateDirectoryW((data_dir() + L"\\bin").c_str(), nullptr), MoveFileW(f.c_str(), (data_dir() + L"\\bin\\" + PathFindFileNameW(f.c_str())).c_str());
#else
    wstring two = f + L'\0';
    SHFILEOPSTRUCTW o{nullptr, FO_DELETE, two.c_str(), nullptr, FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI | FOF_WANTNUKEWARNING}; // it asks where there is no bin
    SHFileOperationW(&o);
#endif
    look();
}

// ================================================================ begin and end
bool voice_on() { return take != nullptr; }
static void tell(const wchar_t* t, const wstring& sub) { note_say({L"", 0xE720, t, sub, {0, 0, 0, 0}, true}, 5000); }
static void sign_sync();
static void done(const std::shared_ptr<Take>& t) {
    if (take != t) return;
    take = nullptr, sign_sync(), shell_update(), panels_touch(), look();
    int why = t->why, s = t->ms / 1000;
    wstring name = PathFindFileNameW(t->file.c_str());
    if (why == NO_MIC) tell(T(L"No microphone", L"ما في مايك"), T(L"Windows knows of none right now", L"ويندوز مش شايف ولا واحد هسا"));
    else if (why == NOT_ALLOWED) note_ask({L"", 0xE720, T(L"Windows does not allow the microphone", L"ويندوز مانع المايك"), T(L"For programs of the desktop", L"عن برامج سطح المكتب")}, 12000, {{T(L"Settings", L"الإعدادات"), [] { note_drop(), run(L"ms-settings:privacy-microphone"); }, true}, {T(L"Later", L"بعدين"), [] { note_drop(); }}}, nullptr);
    else if (why == MUTED && !s) tell(T(L"The microphone is muted in Windows", L"المايك مكتوم من ويندوز"), T(L"Nothing was recorded", L"ما تسجّل إشي"));
    else if (why == NO_FILE && !s) tell(T(L"This could not be saved", L"ما زبط الحفظ"), T(L"Choose another folder for voice notes", L"اختار مجلد ثاني للملاحظات الصوتية"));
    else if (!s && t->ms < 500) tell(T(L"Too short", L"قصيرة كثير"), T(L"Nothing was kept", L"ما انحفظ إشي"));
    else {
        wstring sub = why == MUTED ? T(L"It ended because the microphone was muted", L"وقفت لأنه المايك انكتم") : why == GONE || why == SILENT ? T(L"It ended because the microphone went away", L"وقفت لأنه المايك راح") : why == NO_FILE ? T(L"It ended early, the disk may be full", L"وقفت بكير، يمكن القرص مليان") : s >= t->most - 1 ? T(L"The longest time is reached", L"وصلت لأطول مدة") : name.substr(0, name.size() - 4);
        note_ask({L"", 0xE720, T(L"Voice note saved  ·  ", L"انحفظت الملاحظة  ·  ") + mmss(s), sub}, 9000, {{T(L"Listen", L"اسمعها"), [f = t->file] { note_drop(), voice_open(), sound_play(f); }, true}, {T(L"All of them", L"كلهم"), [] { note_drop(), voice_open(); }}}, [] { note_drop(), voice_open(); });
    }
}
static void start_() {
    if (take || demo) return;
    sound_stop();
    auto t = std::make_shared<Take>();
    SYSTEMTIME n;
    GetLocalTime(&n);
    SHCreateDirectoryExW(nullptr, voice_dir().c_str(), nullptr);
    t->file = free_name(fmt(T(L"Note %04d-%02d-%02d %02d.%02d", L"ملاحظة %04d-%02d-%02d %02d.%02d"), n.wYear, n.wMonth, n.wDay, n.wHour, n.wMinute));
    t->most = (int)(std::clamp(cfg.f("voice.max", 10), 1.f, 10.f) * 60);
    take = t, sign_sync(), shell_update(), panels_touch(), voice_touch();
    bg([t] { record(t); ui([t] { done(t); }); });
}
void voice_stop() { if (take) take->stop = true; }
void voice_start() { // only ever from a click
    if (take) return voice_stop();
    if (mic_muted()) {
        note_ask({L"", 0xF781, T(L"Your microphone is muted", L"المايك مكتوم"), T(L"Only silence would be recorded", L"ما رح يتسجّل غير السكوت")}, 12000, {{T(L"Unmute and record", L"افتحه وسجّل"), [] { note_drop(); if (mic_muted()) mic_toggle(); if (!mic_muted()) start_(); }, true}, {T(L"No", L"لأ"), [] { note_drop(); }}}, nullptr);
        return;
    }
    start_();
}
void voice_tick(bool locked) {
    if (!take) return;
    if (locked || mic_muted()) { if (!locked) take->why = MUTED; voice_stop(); }
    sign_sync(), voice_touch();
}
void voice_end() { // Barq closes: what was said until now is kept
    sound_stop();
    if (!take) return;
    voice_stop();
    for (int i = 0; i < 150 && !take->over; ++i) Sleep(20);
}

// ================================================================ the red sign
static wstring time_() { return take ? mmss(std::floor(take->ms / 1000.)) : L""; }
static float beat() { return .62f + .38f * std::abs(sinf(GetTickCount64() % 100000 / 1000.f * 1.5708f)); }
float voice_mark(Surface* s, float right, float cy, float a) { // in the island
    if (!take) return 0;
    float w = 74;
    if (!s) return w + 4;
    Rc r{right - w, cy - 11, w, 22};
    uint64_t k = id("voicemark");
    s->fill(r, 11, fade(mix(rgb(0xe5484d), rgb(0xff7378), s->hov(k)), a)), s->fill({r.x + 9, r.cy() - 4, 8, 8}, s->over(k) ? 2.f : 4.f, rgb(0xffffff, a * beat()));
    s->text(time_(), {r.x + 21, r.y, r.w - 26, r.h - 1}, 12.5f, rgb(0xffffff, a), CENTER, 650);
    s->hit(k, r, [](const Ev&) { voice_stop(); }, CLICK, T(L"Barq is recording. Click to stop.", L"برق عم يسجّل. اكبس ليوقف."));
    return w + 4;
}
namespace {
struct Sign : Surface { // where no island is to be seen
    Sign() { rtl = ar; }
    void closed() override { dead = true; }
    void paint() override {
        Rc r{8, 8, W() - 16, H() - 16};
        shadow(r, r.h / 2, 8, .2f), fill(r, r.h / 2, rgb(0xe5484d)), fill({r.x + 14, r.cy() - 5, 10, 10}, 5, rgb(0xffffff, beat()));
        text(wstring(T(L"Recording  ", L"عم يسجّل  ")) + time_(), {r.x + 32, r.y, r.w - 42, r.h - 1}, 13.5f, rgb(0xffffff), LEFT, 650);
        hit(id("vs"), r, [](const Ev&) { voice_stop(); }, CLICK, T(L"Click to stop", L"اكبس ليوقف"));
    }
};
}
static Sign* sign = nullptr;
static void sign_sync() {
    bool want = take && !island_seen();
    if (sign && !want) sign->hide(true), sign = nullptr;
    if (want && !sign) {
        POINT p;
        GetCursorPos(&p);
        HMONITOR m = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(m, &mi);
        sign = new Sign, sign->create(true), sign->mon = m, sign->s = dpi_of(m);
        int w = (int)(180 * sign->s), h = (int)(50 * sign->s);
        sign->place((mi.rcMonitor.left + mi.rcMonitor.right - w) / 2, mi.rcMonitor.top + (int)(4 * sign->s), w, h), sign->show(true);
    }
    if (sign) sign->touch();
    if (take) island_touch_all();
}

// ================================================================ the window
namespace {
struct VoiceWin : WinFrame {
    vector<float> wave;
    Edit name_;
    wstring edits; // the file that gets another name
    VoiceWin() : WinFrame(0xE720, T(L"Voice notes", L"ملاحظات صوتية")) { name_.enter = [this] { rename(); }; }
    void closed() override;
    void rename() {
        wstring n = clean(name_.t), f = edits;
        edits.clear(), focus = nullptr;
        if (n.empty() || f.empty() || f == voice_dir() + L"\\" + n + L".m4a") return;
        if (sound_ && sound_->file == f) sound_stop(), Sleep(60);
        MoveFileW(f.c_str(), free_name(n).c_str()), look();
    }
    bool key(WPARAM k) override {
        if (k == VK_ESCAPE && !edits.empty()) return edits.clear(), focus = nullptr, true;
        return WinFrame::key(k);
    }
    void paint() override {
        Rc r = frame_(), c{r.x, r.y, r.w, 132};
        bool on = take != nullptr;
        fill(c, 20 * th.radius, th.fill);
        uint64_t k = id("rec");
        Rc b{c.x + 26, c.cy() - 40, 80, 80};
        ring(b.cx(), b.cy(), 38, 4, on ? std::min(1.f, take->ms / 1000.f / take->most) : 0, rgb(0xe5484d), th.fill2);
        float q = to(id("rq"), on ? 26.f : 58.f, 22), rad = to(id("rr"), on ? 7.f : 29.f, 22);
        fill({b.cx() - q / 2, b.cy() - q / 2, q, q}, rad, mix(rgb(0xe5484d), rgb(0xff7378), hov(k)));
        hit(k, b, [](const Ev&) { voice_start(); }, CLICK, on ? T(L"Stop", L"وقّف") : T(L"Record", L"سجّل"));
        float x = b.r() + 24, w = c.r() - x - 22;
        if (on) {
            wave.push_back(take->loud);
            if (wave.size() > 80) wave.erase(wave.begin());
            text(time_(), {x, c.y + 20, 130, 40}, 30, th.text, LEFT, 650), text(fmt(T(L"until %s at most", L"لحد %s على الأكثر"), mmss(take->most).c_str()), {x, c.y + 28, w, 26}, 12.5f, th.dim, RIGHT);
            float bw = w / 80;
            for (size_t i = 0; i < wave.size(); ++i) { float h = std::max(3.f, std::min(1.f, sqrtf(wave[i])) * 48); fill({x + w - (wave.size() - i) * bw, c.y + 92 - h / 2, bw * .6f, h}, bw * .3f, rgb(0xe5484d, .35f + .65f * i / 80)); }
        } else {
            wave.clear();
            text(T(L"Click to record", L"اكبس لتسجّل"), {x, c.y + 32, w, 32}, 20, th.text, LEFT, 650);
            text(T(L"Nothing is ever recorded without this click. The island stays red until you stop, and the notes stay on this PC.", L"ما بتسجّل إشي أبدًا بدون هالكبسة. الجزيرة بتضل حمرا لحد ما توقّف، والملاحظات بتضل على جهازك."), {x, c.y + 64, w, 46}, 12.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP);
        }
        Rc l{r.x, r.y + 146, r.w, r.h - 146 - 50};
        if (notes.empty()) text(T(L"No notes yet", L"لسا ما في ملاحظات"), l, 14, th.dim, CENTER, 500);
        const float H = 62;
        most = std::max(0.f, notes.size() * H - l.h), scroll = std::min(scroll, most);
        float at = to(id("y"), scroll, 24), y = l.y - at;
        clip(l);
        size_t from_ = hits.size();
        for (size_t i = 0; i < notes.size(); ++i, y += H) {
            if (y > l.b() || y < l.y - H) continue;
            auto& n = notes[i];
            Rc a{l.x, y, l.w, H - 6};
            uint64_t kn = idw("vn", n.file);
            bool now = sound_ && sound_->file == n.file, edit = edits == n.file;
            fill(a, 14 * th.radius, mix(th.fill, th.fill2, now ? .7f : hov(kn) * .6f));
            Rc p{a.x + 11, a.cy() - 17, 34, 34};
            fill(p, 17, now ? th.accent : th.fill2), glyph(now ? 0xE71A : 0xE768, p, 13, now ? th.on_accent : th.text);
            if (!edit) hit(kn, {a.x, a.y, a.w - 86, a.h}, [f = n.file, now](const Ev&) { if (now) sound_stop(); else sound_play(f); }, CLICK, now ? T(L"Stop", L"وقّف") : T(L"Listen", L"اسمعها"));
            if (edit) field(id("vname"), {a.x + 54, a.y + 8, a.w - 150, 40}, name_, T(L"Name", L"الاسم"));
            else {
                text(n.name, {a.x + 58, a.y + 8, a.w - 150, 22}, 14, th.text, LEFT, 600);
                SYSTEMTIME u, t;
                FileTimeToSystemTime(&n.t, &u), SystemTimeToTzSpecificLocalTime(nullptr, &u, &t);
                wchar_t d[64]{};
                GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &t, ar ? L"dddd d MMMM" : L"dddd d MMMM", d, 64, nullptr);
                if (now && n.sec > 0) {
                    Rc g{a.x + 58, a.y + 38, a.w - 226, 5};
                    float f = std::clamp((float)(sound_->at / n.sec), 0.f, 1.f);
                    fill(g, 3, th.fill2), fill({g.x, g.y, std::max(5.f, g.w * f), g.h}, 3, th.accent);
                    text(L"\u200E" + mmss(std::floor(sound_->at)) + L" / " + mmss(std::floor(n.sec)) + L"\u200E", {g.r() + 6, g.y - 8, 74, 20}, 11.5f, th.dim, RIGHT);
                    hit(kn + 5, g.in(0, -6), [sec = n.sec](const Ev& e) { if (sound_) sound_->to = (float)(e.fx * sec); });
                } else text((n.sec < 0 ? L"" : n.sec == 0 ? wstring(T(L"damaged", L"خربانة")) + L"  ·  " : mmss(std::floor(n.sec)) + L"  ·  ") + d + L"  ·  " + clock_text(t.wHour * 60 + t.wMinute), {a.x + 58, a.y + 29, a.w - 150, 19}, 12, th.dim);
            }
            iconbtn(kn + 1, {a.r() - 82, a.cy() - 17, 34, 34}, edit ? 0xE73E : 0xE70F, [this, f = n.file, m = n.name, edit] { if (edit) rename(); else edits = f, name_.put(m), focus = &name_; }, edit ? T(L"Keep", L"احفظ") : T(L"Another name", L"غيّر الاسم"), 13);
            iconbtn(kn + 2, {a.r() - 45, a.cy() - 17, 34, 34}, 0xE74D, [f = n.file] { drop(f); }, T(L"To the Recycle Bin", L"لسلة المحذوفات"), 13);
        }
        trim_hits(from_, l), unclip(), bar_(l, at);
        button(id("vd"), {r.x, r.b() - 38, 150, 38}, 0xE838, T(L"Open folder", L"افتح المجلد"), [] { SHCreateDirectoryExW(nullptr, voice_dir().c_str(), nullptr), run(voice_dir()); });
        text(L"\u200E" + voice_dir(), {r.x + 164, r.b() - 38, r.w - 164, 38}, 12, th.dim, LEFT);
    }
};
}
static VoiceWin* win = nullptr;
void VoiceWin::closed() { dead = true; if (win == this) win = nullptr; if (!take) sound_stop(); }
void voice_open() {
    if (!win) win = new VoiceWin, win->start(640, 640, T(L"Voice notes", L"ملاحظات صوتية"));
    look(), win->show(true), activate(win->h);
}
void voice_touch() {
    static bool runs = false;
    bool seen = win && !win->dead && IsWindowVisible(win->h) && !IsIconic(win->h);
    if (seen) win->touch();
    bool want = seen && (take || sound_);
    if (want == runs) return;
    if (runs = want; !want) { KillTimer(host, 271); return; }
    SetTimer(host, 271, 80, [](HWND, UINT, UINT_PTR, DWORD) { voice_touch(); });
}
void voice_rows(Surface& u, Rows& s) {
    s.head(T(L"Voice notes", L"ملاحظات صوتية"));
    s.sw(T(L"A button in the home panel", L"كبسة بلوحة اليوم"), T(L"It records from that click until the next one. The island stays red all the while", L"بتسجّل من الكبسة لحد الكبسة الجاية، والجزيرة بتضل حمرا طول الوقت"), "voice.home", true);
    s.num(T(L"Ends by itself after", L"بتوقف لحالها بعد"), T(L"Minutes", L"دقايق"), "voice.max", 1, 10, 10, L"%.0f", 1);
    Rc r = s.row(T(L"Folder", L"المجلد"), L"\u200E" + voice_dir(), 58, 150, 0xE838);
    u.button(id("vdir"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Choose", L"اختار"), [h = u.h] {
        ComPtr<IFileOpenDialog> d;
        ComPtr<IShellItem> i;
        PWSTR p = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return;
        d->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR);
        if (SUCCEEDED(d->Show(h)) && SUCCEEDED(d->GetResult(&i)) && SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &p))) cfg.set("voice.dir", wstring(p)), look();
        CoTaskMemFree(p);
    });
    u.button(id("vopen"), {s.x, s.y, 220, 38}, 0xE720, T(L"All voice notes", L"كل الملاحظات"), voice_open), s.y += 46;
}

bool selftest_voice() { // a tone is written, read back and compared; no microphone is opened
    wstring f = data_dir() + L"\\t.m4a";
    SHCreateDirectoryExW(nullptr, data_dir().c_str(), nullptr), DeleteFileW(f.c_str());
    Writer w;
    if (!w.open(f)) return printf("  no writer\n"), false;
    vector<short> v(RATE / 50);
    LONGLONG n = 0;
    for (int i = 0; i < 100; ++i) { // two seconds: 440 Hz, then 880 Hz
        for (auto& x : v) x = (short)(12000 * sin(6.283185307 * (i < 50 ? 440 : 880) * n++ / RATE));
        if (!w.add(v.data(), v.size())) return false;
    }
    if (!w.close()) return false;
    vector<short> back;
    bool ok;
    {
        Reader r;
        ok = r.open(f) && r.f.nSamplesPerSec == (DWORD)RATE && std::abs(r.seconds() - 2) < .12;
        vector<BYTE> b;
        double at;
        while (ok && r.next(b, at)) for (size_t i = 0; i + 1 < b.size(); i += r.f.nBlockAlign) back.push_back(*(short*)&b[i]);
        if (ok) r.seek(1.5), ok = r.next(b, at) && at > 1.3 && at < 1.6;
    }
    auto power = [&](double hz, double from_, double to_) { // how much of this tone is in there
        double c = 2 * cos(6.283185307 * hz / RATE), a = 0, b = 0;
        size_t i = (size_t)(from_ * RATE), e = (size_t)(to_ * RATE);
        for (; i < e; ++i) { double x = back[i] + c * a - b; b = a, a = x; }
        return 2 * sqrt(std::max(0., a * a + b * b - c * a * b)) / ((to_ - from_) * RATE);
    };
    ok = ok && back.size() > RATE * 1.9 && std::abs(power(440, .2, .8) - 12000) < 1200 && power(880, .2, .8) < 300 && std::abs(power(880, 1.2, 1.8) - 12000) < 1200 && power(440, 1.2, 1.8) < 300;
    WIN32_FILE_ATTRIBUTE_DATA d{};
    GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &d), ok = ok && d.nFileSizeLow > 5000 && d.nFileSizeLow < 60000;
    DeleteFileW(f.c_str());
    return ok && clean(L" a/b:c?. ") == L"a b c" && clean(L"nul") == L"nul_" && clean(L"...").empty() && clean(L"درس الفيزياء") == L"درس الفيزياء";
}
#ifdef BARQ_PROF
void test_voice(int n) {
    if (n == 0) voice_start();
    else if (n == 1) voice_open();
    else if (n == 2) mic_toggle();
}
#endif
