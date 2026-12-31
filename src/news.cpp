// The notifications of Windows, told by the island. Off until the user wants it, because messages pass through here:
// they are shown and forgotten, nothing of them is written down. Only the names of the programs are kept, for the switches.
#include "core.h"
#include <atomic>
#include <mutex>
#include <set>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Notifications.h>
#include <winrt/Windows.UI.Notifications.Management.h>

namespace wn = winrt::Windows::UI::Notifications;
namespace nm = winrt::Windows::UI::Notifications::Management;

int news_state = 0; // 0 off, 1 runs, 2 Windows does not allow it, 3 being asked
static nm::UserNotificationListener ear{nullptr};
static winrt::event_token token{};
static std::atomic<bool> busy, more, events;
static std::mutex lock;
static std::set<uint32_t> seen;
static bool first = true;

News news_words(const vector<wstring>& lines, const wstring& app, bool all) { // what the island writes
    News n;
    vector<wstring> v;
    for (auto l : lines) {
        for (auto& c : l) if (c < 32) c = L' ';
        if (l = trim(l); !l.empty()) v.push_back(l);
    }
    if (!all || v.empty()) return n.title = app, n.text = T(L"New notification", L"إشعار جديد"), n;
    n.title = v[0];
    for (size_t i = 1; i < v.size(); ++i) n.text += (i > 1 ? L"  ·  " : L"") + v[i];
    if (n.text.empty()) n.text = app;
    if (n.text.size() > 160) n.text.resize(160);
    return n;
}
bool news_wants(const wstring& id) {
    auto m = cfg.list("news.mute", L"", L'|');
    return std::find(m.begin(), m.end(), id) == m.end();
}
static void told(const wstring& id, const wstring& app, vector<wstring> lines, int waits = 0) { // on the UI thread
    if (news_state != 1 || hushed()) return;
    if (note_busy() && waits < 8) { bg([=] { Sleep(2500), ui([=] { told(id, app, lines, waits + 1); }); }); return; } // one after the other
    auto a = cfg.list("news.apps", L"", L'|');
    if (!id.empty() && std::none_of(a.begin(), a.end(), [&](auto& e) { return e.rfind(id + L">", 0) == 0; }) && a.size() < 80) {
        wstring n = app;
        for (auto& c : n) if (c == L'|' || c == L'>') c = L' ';
        a.push_back(id + L">" + n), cfg.setlist("news.apps", a, L'|');
    }
    if (!news_wants(id) || (play.on && !cfg.b("news.game", false))) return;
    News n = news_words(lines, app, cfg.b("news.text", true));
    Note o{L"", 0xEA8F, n.title, n.text};
    o.pic = id;
    if (!id.empty()) o.act = [id] { ShellExecuteW(nullptr, nullptr, (L"shell:AppsFolder\\" + id).c_str(), nullptr, nullptr, SW_SHOWNORMAL); };
    note_say(o, (int)(1000 * std::clamp(cfg.f("news.secs", 5), 2.f, 15.f)));
}
#ifdef BARQ_PROF
void test_news() { news_state = 1, told(L"Microsoft.WindowsCalculator_8wekyb3d8bbwe!App", T(L"Calculator", L"الحاسبة"), {T(L"Sara", L"سارة"), T(L"Lunch at two?", L"نتغدى الساعة ثنتين؟")}); }
#endif
static void look() { // which ones are new
    more = true;
    if (busy.exchange(true)) return;
    bg([] {
        while (more.exchange(false)) try {
            nm::UserNotificationListener e{nullptr};
            { std::lock_guard l(lock); e = ear; }
            if (!e) break;
            auto op = e.GetNotificationsAsync(wn::NotificationKinds::Toast);
            if (!op) break;
            auto list = op.get();
            if (!list) break;
            std::set<uint32_t> now;
            for (auto&& u : list) {
                if (!u) continue;
                uint32_t i = u.Id();
                now.insert(i);
                bool fresh;
                { std::lock_guard l(lock); fresh = !first && !seen.count(i); }
                if (!fresh) continue;
                wstring id, app;
                vector<wstring> lines;
                try { if (auto a = u.AppInfo()) { id = a.AppUserModelId(); if (auto d = a.DisplayInfo()) app = d.DisplayName(); } } catch (...) {}
                try {
                    if (auto n = u.Notification()) if (auto v = n.Visual()) if (auto b = v.GetBinding(wn::KnownNotificationBindings::ToastGeneric()))
                        for (auto&& t : b.GetTextElements()) lines.push_back(wstring(t.Text()));
                } catch (...) {}
                ui([=] { told(id, app.empty() ? id : app, lines); });
            }
            std::lock_guard l(lock);
            seen = now, first = false;
        } catch (...) {}
        busy = false;
        if (more) ui(look); // one came just now
    });
}
static void stop() {
    std::lock_guard l(lock);
    try { if (ear && events) ear.NotificationChanged(token); } catch (...) {}
    ear = nullptr, events = false, seen.clear(), first = true, news_state = 0;
}
static void allowed(bool yes) {
    if (!cfg.b("news.on", false)) return stop();
    if (!yes) { stop(), news_state = 2, settings_touch(); return; }
    news_state = 1;
    try { token = ear.NotificationChanged([](auto&&, auto&&) { ui(look); }), events = true; } catch (...) { events = false; } // without them it is asked every few seconds
    look(), settings_touch();
}
void news_sync() { // after a start and after a change in the settings
    bool on = cfg.b("news.on", false) && !demo;
#ifdef BARQ_PROF
    if (on) { news_state = cfg.b("test.deny", false) ? 2 : 1; return; } // tests never look at the notifications of the user
#endif
    if (!on) { if (news_state) stop(); return; }
    if (news_state) return;
    news_state = 3;
    try {
        { std::lock_guard l(lock); ear = nm::UserNotificationListener::Current(); }
        if (!ear) return allowed(false);
        auto op = ear.RequestAccessAsync(); // Windows may ask the user, so it has to be called here
        op.Completed([](auto&& o, auto&& s) {
            bool yes = false;
            try { yes = s == winrt::Windows::Foundation::AsyncStatus::Completed && o.GetResults() == nm::UserNotificationListenerAccessStatus::Allowed; } catch (...) {}
            ui([yes] { allowed(yes); });
        });
    } catch (...) { allowed(false); }
}
void news_again() { news_state = 0, news_sync(); }
void news_tick() {
    static int n;
    if (news_state == 1 && !events && ++n % 4 == 0) look();
}
bool selftest_news() {
    News a = news_words({L" Sara ", L"", L"Lunch at\n two?"}, L"Chat", true), b = news_words({L"Sara", L"secret"}, L"Chat", false), c = news_words({L"Only this"}, L"Chat", true);
    return a.title == L"Sara" && a.text == L"Lunch at  two?" && b.title == L"Chat" && b.text.find(L"secret") == wstring::npos && c.text == L"Chat";
}
