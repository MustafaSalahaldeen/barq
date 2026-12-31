// The microphone: muted and heard again from anywhere. Windows does the muting, so it holds for every
// program; Barq only asks for it and shows it. It never listens.
#include "core.h"
#include <mmdeviceapi.h>
#include <endpointvolume.h>

// What is done to which device, apart from the devices themselves, so that it can be checked without one.
namespace {
struct Hands {
    std::function<vector<wstring>()> devs;                 // the ones programs use by default: for calls and for the rest
    std::function<int(const wstring&)> get;                // 1 muted, 0 heard, -1 gone
    std::function<void(const wstring&, bool)> set;
};
struct Mic {
    bool any = false, muted = false;
    bool want = false;                                     // muted by us: that also holds for a microphone plugged in later
    vector<wstring> ours;                                  // those we muted
    void look(Hands& w, bool other) {                      // other: another device is the default now
        auto v = w.devs();
        if (want && other) for (auto& d : v) if (w.get(d) == 0) w.set(d, true), ours.push_back(d);
        any = false, muted = true;
        for (auto& d : v) if (int g = w.get(d); g >= 0) any = true, muted &= g == 1;
        muted &= any;
        if (!muted && any) want = false, ours.clear();     // somebody opened it in Windows
    }
    void toggle(Hands& w) {
        auto v = w.devs();
        bool m = !muted;
        if (m) { for (auto& d : v) if (w.get(d) == 0) w.set(d, true), ours.push_back(d); }
        else {
            for (auto& d : v) if (w.get(d) == 1) w.set(d, false);
            for (auto& d : ours) if (w.get(d) == 1) w.set(d, false); // and the one that was the default before
            ours.clear();
        }
        want = m, look(w, false);
    }
};
}
static Mic mic;
static Hands real;

// ---------------------------------------------------------------- the real ones
static ComPtr<IMMDeviceEnumerator> en;
namespace { struct Dev { wstring id; ComPtr<IAudioEndpointVolume> v; }; }
static vector<Dev> open_;
static void changed(bool other);
namespace {
struct MicEvents : IAudioEndpointVolumeCallback, IMMNotificationClient {
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID i, void** o) override {
        if (i == __uuidof(IAudioEndpointVolumeCallback) || i == __uuidof(IUnknown)) *o = (IAudioEndpointVolumeCallback*)this;
        else if (i == __uuidof(IMMNotificationClient)) *o = (IMMNotificationClient*)this;
        else return *o = nullptr, E_NOINTERFACE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA) override { ui([] { changed(false); }); return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow f, ERole, LPCWSTR) override { if (f == eCapture) ui([] { changed(true); }); return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};
}
static MicEvents events;
static Dev* dev(const wstring& id) {
    for (auto& d : open_) if (d.id == id) return &d;
    ComPtr<IMMDevice> m;
    Dev d{id};
    if (!en || FAILED(en->GetDevice(id.c_str(), &m)) || FAILED(m->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, (void**)d.v.GetAddressOf()))) return nullptr;
    d.v->RegisterControlChangeNotify(&events), open_.push_back(d);
    return &open_.back();
}
static void shut() {
    for (auto& d : open_) d.v->UnregisterControlChangeNotify(&events);
    open_.clear();
}
static void changed(bool other) {
    if (!en) return;
    bool a = mic.any, m = mic.muted;
    if (other) shut();
    mic.look(real, other);
    if (a != mic.any || m != mic.muted) shell_update(), island_touch(), panels_touch();
}
void mic_init() {
    bool on = cfg.b("mic.on", true) && !demo;
    if (on == !!en) return;
    if (!on) { shut(), en->UnregisterEndpointNotificationCallback(&events), en.Reset(), mic = {}, shell_update(), panels_touch(); return; }
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&en)))) return;
    real.devs = [] {
        vector<wstring> v;
        for (ERole r : {eCommunications, eConsole}) {
            ComPtr<IMMDevice> d;
            PWSTR w = nullptr;
            if (SUCCEEDED(en->GetDefaultAudioEndpoint(eCapture, r, &d)) && SUCCEEDED(d->GetId(&w)) && std::find(v.begin(), v.end(), w) == v.end()) v.push_back(w);
            CoTaskMemFree(w);
        }
        return v;
    };
    real.get = [](const wstring& id) { BOOL m = FALSE; Dev* d = dev(id); return d && SUCCEEDED(d->v->GetMute(&m)) ? (int)!!m : -1; };
    real.set = [](const wstring& id, bool m) { if (Dev* d = dev(id)) d->v->SetMute(m, nullptr); };
#ifdef BARQ_PROF // tests never touch the real one
    static std::map<wstring, bool> made_up = {{L"a", false}};
    real.devs = [] { return vector<wstring>{L"a"}; };
    real.get = [](const wstring& id) { return (int)made_up[id]; };
    real.set = [](const wstring& id, bool m) { made_up[id] = m; };
#endif
    en->RegisterEndpointNotificationCallback(&events), mic.look(real, true);
}
bool mic_any() { return demo || mic.any; }
bool mic_muted() { return mic.muted; }
void mic_toggle() {
    if (!cfg.b("mic.on", true) || !en) return;
    changed(false);
    if (!mic.any) { note_say({L"", 0xE720, T(L"No microphone", L"ما في مايك"), T(L"Windows knows of none right now", L"ويندوز مش شايف ولا واحد هسا"), {0, 0, 0, 0}, true}, 2500); return; }
    mic.toggle(real);
    bool m = mic.muted;
    const wchar_t *t = m ? T(L"Microphone muted", L"المايك مكتوم") : T(L"Microphone is on", L"المايك شغّال"), *s = m ? T(L"Nobody hears you", L"ما حدا سامعك") : T(L"You can be heard", L"صوتك مسموع");
    note_say({L"", (wchar_t)(m ? 0xF781 : 0xE720), t, s, {0, 0, 0, 0}, true}, 1800);
    banner_show(m ? L"\U0001F507" : L"\U0001F3A4", t, s, 1800, false); // over a full screen game, where the island is hidden
    shell_update(), panels_touch();
}
void mic_mark(Surface* s, Rc r, float a) {
    uint64_t k = id("micmark");
    s->fill(r, r.h / 2, fade(mix(rgb(0xe5484d), rgb(0xff7378), s->hov(k)), a)), s->glyph(0xF781, r, 13, rgb(0xffffff, a));
    s->hit(k, r, [](const Ev&) { mic_toggle(); }, CLICK, T(L"Nobody hears you. Click to speak.", L"ما حدا سامعك. اكبس لتحكي."));
}

bool selftest_mic() {
    std::map<wstring, int> d = {{L"desk", 0}, {L"head", 0}};
    vector<wstring> def = {L"desk"};
    Hands w{[&] { return def; }, [&](const wstring& i) { return d.count(i) ? d[i] : -1; }, [&](const wstring& i, bool m) { if (d.count(i)) d[i] = m; }};
    Mic m;
    m.look(w, true);
    bool ok = m.any && !m.muted && !d[L"desk"];             // looking changes nothing
    m.toggle(w), ok &= m.muted && d[L"desk"] == 1 && d[L"head"] == 0;
    def = {L"head"}, m.look(w, true), ok &= m.muted && d[L"head"] == 1; // headphones plugged in while muted: still nobody hears
    m.toggle(w), ok &= !m.muted && !d[L"head"] && !d[L"desk"];
    m.toggle(w), d[L"head"] = 0, m.look(w, false), ok &= !m.muted && !m.want; // opened in Windows: that counts
    def = {L"desk"}, m.look(w, true), ok &= !m.muted;        // and nothing is muted behind anybody's back
    def = {L"desk", L"head"}, d[L"desk"] = 1, m.look(w, false), ok &= !m.muted; // one of two is still heard
    m.toggle(w), ok &= m.muted && d[L"head"] == 1;
    def.clear(), m.look(w, true), ok &= !m.any && !m.muted;
    def = {L"gone"}, m.look(w, true), ok &= !m.any;
    return ok;
}
