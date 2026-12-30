// The parts of Windows that are only reachable through WinRT: what is playing, Wi-Fi and
// Bluetooth switches, and a JSON reader for the weather.
#include "core.h"
#include <atomic>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Devices.Radios.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.Storage.Streams.h>

namespace wf = winrt::Windows::Foundation;
namespace mc = winrt::Windows::Media::Control;
namespace rd = winrt::Windows::Devices::Radios;
namespace js = winrt::Windows::Data::Json;

Media media;
Radios radios;
Weather weather;

// ---------------------------------------------------------------- what is playing
static mc::GlobalSystemMediaTransportControlsSessionManager mgr{nullptr};
static mc::GlobalSystemMediaTransportControlsSession cur{nullptr};
static winrt::event_token t1, t2, t3;
static std::atomic<bool> pending, again;

static void media_read();
static void media_soon() {
    if (pending.exchange(true)) { again = true; return; }
    bg([] {
        do {
            again = false;
            try { media_read(); } catch (...) {}
        } while (again);
        pending = false;
    });
}
static void media_read() {
    auto s = mgr.GetCurrentSession();
    if (s != cur) {
        if (cur) try { cur.MediaPropertiesChanged(t1), cur.PlaybackInfoChanged(t2), cur.TimelinePropertiesChanged(t3); } catch (...) {}
        cur = s;
        if (s) {
            t1 = s.MediaPropertiesChanged([](auto&&, auto&&) { media_soon(); });
            t2 = s.PlaybackInfoChanged([](auto&&, auto&&) { media_soon(); });
            t3 = s.TimelinePropertiesChanged([](auto&&, auto&&) { media_soon(); });
        }
    }
    Media m;
    string pic;
    if (s) {
        auto p = s.TryGetMediaPropertiesAsync().get();
        m.title = p.Title(), m.artist = p.Artist(), m.app = s.SourceAppUserModelId();
        m.any = !m.title.empty();
        m.playing = s.GetPlaybackInfo().PlaybackStatus() == mc::GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
        auto t = s.GetTimelineProperties();
        m.pos = t.Position().count() / 1e7, m.dur = (t.EndTime() - t.StartTime()).count() / 1e7;
        if (m.playing && m.dur > 0) m.pos += std::clamp((winrt::clock::now() - t.LastUpdatedTime()).count() / 1e7, 0., m.dur);
        if (auto th_ = p.Thumbnail()) {
            auto st = th_.OpenReadAsync().get();
            uint32_t n = (uint32_t)std::min<uint64_t>(st.Size(), 8 << 20);
            winrt::Windows::Storage::Streams::Buffer b(n);
            auto got = st.ReadAsync(b, n, winrt::Windows::Storage::Streams::InputStreamOptions::None).get();
            pic.assign((char*)got.data(), got.Length());
        }
    }
    m.at = GetTickCount64();
    ui([m, pic]() mutable {
        bool other = m.title != media.title || m.artist != media.artist;
        static size_t had = 0;
        size_t now = std::hash<string>{}(pic);
        if (!other && now == had && media.art) m.art = media.art, m.tint = media.tint;
        else m.art = decode_image(pic, 160, &m.tint);
        had = now;
        bool flip = m.playing != media.playing;
        media = m;
        if (other && m.any && m.playing) island_say(1);
        if (other || flip) shell_update();
        panels_touch(), cards_tick(false);
    });
}
void media_init() {
    bg([] {
        try {
            mgr = mc::GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
            mgr.CurrentSessionChanged([](auto&&, auto&&) { media_soon(); });
            mgr.SessionsChanged([](auto&&, auto&&) { media_soon(); });
            media_soon();
        } catch (...) {}
    });
}
void media_cmd(int c) {
    if (c == 0) media.pos = media.now(), media.at = GetTickCount64(), media.playing = !media.playing, touch_all();
    bg([=] {
        try {
            if (!mgr) return;
            auto s = mgr.GetCurrentSession();
            if (!s) return;
            if (c < 0) s.TrySkipPreviousAsync().get();
            else if (c > 0) s.TrySkipNextAsync().get();
            else s.TryTogglePlayPauseAsync().get();
        } catch (...) {}
    });
}
void media_seek(double sec) {
    media.pos = sec, media.at = GetTickCount64();
    bg([=] { try { if (auto s = mgr ? mgr.GetCurrentSession() : nullptr) s.TryChangePlaybackPositionAsync((int64_t)(sec * 1e7)).get(); } catch (...) {} });
}

// ---------------------------------------------------------------- Wi-Fi and Bluetooth
void radios_get() {
    bg([] {
        Radios r;
        try {
            for (auto&& x : rd::Radio::GetRadiosAsync().get()) {
                int on = x.State() == rd::RadioState::On;
                if (x.Kind() == rd::RadioKind::WiFi) r.wifi = std::max(r.wifi, on);
                if (x.Kind() == rd::RadioKind::Bluetooth) r.bt = std::max(r.bt, on);
            }
        } catch (...) {}
        try { // the name of the network, without asking for the location
            if (auto p = winrt::Windows::Networking::Connectivity::NetworkInformation::GetInternetConnectionProfile()) r.net = p.ProfileName(), r.wired = !p.IsWlanConnectionProfile(), r.online = true;
        } catch (...) {}
        ui([r] { radios = r, shell_update(), panels_touch(); });
    });
}
void radio_set(bool bluetooth, bool on) {
    (bluetooth ? radios.bt : radios.wifi) = on;
    bg([=] {
        try {
            rd::Radio::RequestAccessAsync().get();
            for (auto&& x : rd::Radio::GetRadiosAsync().get())
                if (x.Kind() == (bluetooth ? rd::RadioKind::Bluetooth : rd::RadioKind::WiFi)) x.SetStateAsync(on ? rd::RadioState::On : rd::RadioState::Off).get();
        } catch (...) {}
        Sleep(600);
        radios_get();
    });
}

// ---------------------------------------------------------------- weather: open-meteo.com, free, no account
void weather_load() {
    if (demo) return;
    wstring city = cfg.s("weather.city", L"Amman"), unit = cfg.s("weather.unit", L"c");
    float lat = cfg.f("weather.lat", 31.955f), lon = cfg.f("weather.lon", 35.945f);
    bg([=] {
        Weather w;
        w.city = city;
        string s = http_get(fmt(L"https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f&current=temperature_2m,apparent_temperature,weather_code,is_day"
                                L"&daily=weather_code,temperature_2m_max,temperature_2m_min&forecast_days=6&timezone=auto%s", lat, lon, unit == L"f" ? L"&temperature_unit=fahrenheit" : L""));
        try {
            auto o = js::JsonObject::Parse(wide(s));
            auto c = o.GetNamedObject(L"current"), d = o.GetNamedObject(L"daily");
            w.t = (float)c.GetNamedNumber(L"temperature_2m"), w.feels = (float)c.GetNamedNumber(L"apparent_temperature");
            w.code = (int)c.GetNamedNumber(L"weather_code"), w.day = c.GetNamedNumber(L"is_day") > 0;
            auto t = d.GetNamedArray(L"time"), k = d.GetNamedArray(L"weather_code"), hi = d.GetNamedArray(L"temperature_2m_max"), lo = d.GetNamedArray(L"temperature_2m_min");
            for (uint32_t i = 0; i < t.Size(); ++i) {
                SYSTEMTIME st{};
                int y, m, a;
                if (swscanf_s(t.GetStringAt(i).c_str(), L"%d-%d-%d", &y, &m, &a) != 3) continue;
                st.wYear = (WORD)y, st.wMonth = (WORD)m, st.wDay = (WORD)a;
                wchar_t b[40];
                GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &st, ar ? L"dddd" : L"ddd", b, 40, nullptr);
                w.days.push_back({b, (int)k.GetNumberAt(i), (float)hi.GetNumberAt(i), (float)lo.GetNumberAt(i)});
            }
            w.ok = true;
        } catch (...) { return; } // offline: what we know stays
        ui([w] { weather = w, shell_update(), panels_touch(), cards_tick(true); });
    });
}
void city_find(const wstring& q, std::function<void(vector<City>)> done) {
    bg([=] {
        vector<City> v;
        try {
            auto o = js::JsonObject::Parse(wide(http_get(L"https://geocoding-api.open-meteo.com/v1/search?count=5&language=" + wstring(ar ? L"ar" : L"en") + L"&name=" + url_encode(q))));
            for (auto&& x : o.GetNamedArray(L"results")) {
                auto c = x.GetObject();
                v.push_back({wstring(c.GetNamedString(L"name")) + L", " + wstring(c.GetNamedString(L"country", L"")), (float)c.GetNamedNumber(L"latitude"), (float)c.GetNamedNumber(L"longitude")});
            }
        } catch (...) {}
        ui([=] { done(v); });
    });
}
const wchar_t* weather_emoji(int c, bool day) {
    if (c == 0) return day ? L"\u2600\ufe0f" : L"\U0001F319";
    if (c <= 2) return day ? L"\u26C5" : L"\u2601\ufe0f";
    if (c == 3) return L"\u2601\ufe0f";
    if (c <= 48) return L"\U0001F32B\ufe0f";
    if (c <= 57) return L"\U0001F326\ufe0f";
    if (c <= 67 || (c >= 80 && c <= 82)) return L"\U0001F327\ufe0f";
    if (c <= 77 || c == 85 || c == 86) return L"\u2744\ufe0f";
    return L"\u26C8\ufe0f";
}
wstring weather_text(int c) {
    if (c == 0) return T(L"Clear", L"صافي");
    if (c <= 2) return T(L"Partly cloudy", L"غائم جزئياً");
    if (c == 3) return T(L"Cloudy", L"غائم");
    if (c <= 48) return T(L"Fog", L"ضباب");
    if (c <= 57) return T(L"Drizzle", L"رذاذ");
    if (c <= 67 || (c >= 80 && c <= 82)) return T(L"Rain", L"مطر");
    if (c <= 77 || c == 85 || c == 86) return T(L"Snow", L"ثلج");
    return T(L"Thunderstorm", L"عاصفة رعدية");
}
