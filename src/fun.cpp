// What the little characters say and when, what falls on the screen as it does outside, and the
// shortcuts of drawing on the screen and of the GIF recorder.
#include "core.h"

// ================================================================ what they say (in the process of the characters)
enum { TALK_MORNING = 1, TALK_NIGHT, TALK_SONG, TALK_CPU, TALK_BAT, TALK_PRAY, TALK_SIT, TALK_RAIN, TALK_SNOW, TALK_CHAT, TALK_END };
wstring talk_text(int what, int n, unsigned pick) {
    using V = vector<std::pair<const wchar_t*, const wchar_t*>>;
    static const std::map<int, V> all = {
        {TALK_MORNING, {{L"Good morning!", L"صباح الخير!"}, {L"Morning! Coffee or tea?", L"صباح الورد! قهوة ولا شاي؟"}, {L"A new day. I like it already.", L"يوم جديد، وأنا متفائل فيه"}, {L"Good morning! I slept on the dock.", L"صباح الفل! أنا نمت على الدوك"}}},
        {TALK_NIGHT, {{L"So quiet at night. Lovely.", L"ما أحلى هدوء الليل"}, {L"The moon is up, and so are we.", L"القمر سهران، وإحنا معه"}, {L"I'm getting a little sleepy...", L"بلّشت أنعس شوي..."}, {L"Good night, whenever you go.", L"تصبح على خير، وقت ما تنام"}}},
        {TALK_SONG, {{L"Ooh, I like this one!", L"الله! حلوة هاي"}, {L"This one makes me dance.", L"هاي بترقّصني"}, {L"Good taste!", L"ذوقك بيجنن!"}, {L"La la laaa...", L"يا لا لااا..."}}},
        {TALK_CPU, {{L"Phew, the processor is working hard.", L"أوف، المعالج شادّ حيله اليوم"}, {L"It's getting warm down here!", L"صارت الدنيا دافية هون تحت!"}, {L"Something big is going on in there.", L"في إشي كبير عم يصير جوّا"}}},
        {TALK_BAT, {{L"Battery at %d%%. Where's the charger?", L"البطارية %d%%، وين الشاحن؟"}, {L"%d%% left. A little snack for the battery?", L"ضل %d%%، شو رأيك نطعم البطارية شوي؟"}}},
        {TALK_PRAY, {{L"%s in %d minutes", L"%s بعد %d %s"}, {L"Almost time for %s: %d minutes", L"قرّب وقت %s، باقي %d %s"}}},
        {TALK_SIT, {{L"Shall we stretch our legs?", L"شو رأيك نمدّ رجلينا شوي؟"}, {L"A glass of water sounds good now.", L"كاسة مي هسا بتكون بوقتها"}, {L"Come on, one round of the room. I'll guard the screen!", L"خدلك لفّة بالغرفة، وأنا بحرس الشاشة!"}, {L"Look out of the window for a moment. I'll wait here.", L"طلّ من الشباك شوي، أنا بستناك هون"}}},
        {TALK_RAIN, {{L"It's raining outside. Cosy in here!", L"عم تشتي برّا، وما أحلى الجلسة هون!"}, {L"Can you hear the rain?", L"سامع صوت الشتا؟"}}},
        {TALK_SNOW, {{L"Snow! It's snowing outside!", L"ثلج! ثلج! عم تثلج برّا!"}}},
        {TALK_CHAT, {{L"What a big screen this is.", L"ما أوسع هالشاشة!"}, {L"I like it here with you.", L"بنبسط هون معك"}, {L"I ran after the mouse pointer once. It won.", L"مرة ركضت ورا الماوس، وهو اللي فاز"}, {L"If you click me I get happy.", L"إذا كبست عليّ بنبسط"}, {L"You're doing great.", L"يعطيك العافية، شغلك مرتب"}, {L"I counted the icons. Twice.", L"عدّيت الأيقونات، مرتين كمان"}, {L"Have you eaten something nice today?", L"أكلت إشي زاكي اليوم؟"}, {L"I'd like to be a wallpaper one day.", L"نفسي أصير خلفية شاشة بيوم من الأيام"}}},
    };
    auto i = all.find(what);
    if (i == all.end()) return L"";
    auto& q = i->second[pick % i->second.size()];
    const wchar_t* t = T(q.first, q.second);
    if (what == TALK_BAT) return fmt(t, n);
    if (what != TALK_PRAY) return t;
    int min = std::max(1, n >> 8);
    if (min < 3) return fmt(T(L"%s in a moment", L"%s كمان شوي"), pray_name(n & 255));
    return ar ? fmt(t, pray_name(n & 255), min, min < 11 ? L"دقايق" : L"دقيقة") : fmt(t, pray_name(n & 255), min);
}

// ================================================================ when they say it (in Barq itself)
struct TalkNow { // how things are
    int hour = 12, day = 0;
    bool song = false;          // a new one, that has been playing for some seconds
    int hot = 0;                // for how many seconds the processor has been busy
    int bat = -1;               // percent, -1: plugged in, or there is none
    int pray = -1, pray_min = 0;
    int sat = 0;                // seconds in front of the screen without a break
    int fall = 0;               // 1 rain, 2 snow
};
struct Talker {
    double last = -1e9, began = 0;
    std::map<int, double> said; // when it was about this the last time
    int morning = -1, night = -1, prayed = -1;
    bool bat = false;
    int pick(double t, const TalkNow& w, double gap, float luck, int& n) { // what there is to say now, or 0; in seconds
        auto rest = [&](int what, double secs) { auto i = said.find(what); return i == said.end() || t - i->second >= secs; };
        auto say = [&](int what, int n_ = 0) { n = n_, last = t, said[what] = t; return what; };
        if (w.bat < 0 || w.bat > 30) bat = false;
        if (w.pray < 0) prayed = -1;
        if (t - last < 120 || t - began < 60) return 0;
        // what has its own moment does not wait for the pause to be over
        if (w.pray >= 0 && prayed != w.pray) return prayed = w.pray, say(TALK_PRAY, w.pray | w.pray_min << 8);
        if (w.bat >= 0 && w.bat <= 20 && !bat) return bat = true, say(TALK_BAT, w.bat);
        if (w.hour >= 5 && w.hour < 11 && morning != w.day) return morning = w.day, say(TALK_MORNING);
        if (t - last < gap) return 0;
        if ((w.hour >= 23 || w.hour < 3) && night != w.day && w.hour >= 23) return night = w.day, say(TALK_NIGHT);
        if (w.sat > 3600 && rest(TALK_SIT, 5400)) return say(TALK_SIT);
        if (w.hot > 40 && rest(TALK_CPU, 7200)) return say(TALK_CPU);
        if (w.song && rest(TALK_SONG, 2400)) return say(TALK_SONG);
        if (w.fall && rest(w.fall == 2 ? TALK_SNOW : TALK_RAIN, 21600)) return say(w.fall == 2 ? TALK_SNOW : TALK_RAIN);
        if (t - last > gap * 1.6 && luck < .004f) return say(TALK_CHAT); // some minutes later, or earlier
        return 0;
    }
};
static int falls(int code) { // the weather code: 1 rain, 2 snow
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return 2;
    return (code >= 51 && code <= 67) || (code >= 80 && code <= 82) || code >= 95 ? 1 : 0;
}
static int how_much(int code) { // 1 to 3
    if (code == 51 || code == 56 || code == 61 || code == 66 || code == 71 || code == 77 || code == 80 || code == 85) return 1;
    return code == 55 || code == 57 || code == 65 || code == 67 || code == 75 || code == 82 || code == 86 || code >= 96 ? 3 : 2;
}
void live_post(UINT m, WPARAM w, LPARAM l); // live.cpp
static void talk_tick() {
    static Talker who;
    static TalkNow now;
    static wstring song;
    static double t = 0;
    ++t;
    if (!cfg.b("pet.on", false) || !cfg.b("pet.talk", false)) { who.began = t, now.sat = now.hot = 0; return; }
    LASTINPUTINFO li{sizeof li};
    GetLastInputInfo(&li);
    DWORD idle = GetTickCount() - li.dwTime;
    now.sat = idle > 180000 ? 0 : now.sat + 1;
    now.hot = stats.cpu > .85f ? now.hot + 1 : 0;
    if (play.on || calm_on || hushed() || idle > 120000 || full_screen(MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY))) return; // not now
    if ((int)t % 5) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    now.hour = st.wHour, now.day = st.wDay;
    bool plays = media.any && media.playing && !media.quick && GetTickCount64() - media.since > 6000;
    now.song = plays && !song.empty() && media.title != song;
    if (plays) song = media.title;
    SYSTEM_POWER_STATUS p{};
    now.bat = GetSystemPowerStatus(&p) && p.ACLineStatus == 0 && p.BatteryLifePercent <= 100 ? p.BatteryLifePercent : -1;
    now.pray = -1;
    if (cfg.b("pray.on", pray_home()) && pray_ready()) if (PrayNow q = pray_now(); !q.stage && q.next != 1 && q.left > 240 && q.left < 720) now.pray = q.next, now.pray_min = (q.left + 59) / 60;
    now.fall = weather.ok ? falls(weather.code) : 0;
    wstring often = cfg.s("pet.often", L"some");
    int n = 0;
    if (int what = who.pick(t, now, often == L"rare" ? 3600 : often == L"often" ? 720 : 1800, (rand() % 1000) / 1000.f, n)) live_post(WM_APP + 63, what, n);
}

// ================================================================ from everywhere
static void snow_look() { // in the settings, so that the other process finds it when it starts
    if (!cfg.b("snow.on", false) || cfg.s("snow.what", L"snow") != L"auto") return;
    int f = weather.ok ? falls(weather.code) : 0;
    wstring now = !f ? L"" : fmt(L"%s:%d", f == 2 ? L"snow" : L"rain", how_much(weather.code));
    if (now != cfg.s("snow.now")) cfg.keep("snow.now", now);
}
void fun_tick() { // once a second
    static unsigned n = 0;
    talk_tick(), photo_tick();
    if (n++ % 10 == 0) snow_look();
}
bool fun_key_free[2] = {true, true};
void fun_keys() {
    if (try_mode || demo) return; // beside another Barq they belong to that one
    int n = 0;
    for (auto& [k, c] : {std::pair{"ink.key", 'X'}, std::pair{"gif.key", 'G'}}) {
        UnregisterHotKey(host, 210 + n);
        fun_key_free[n] = !cfg.b(k, true) || RegisterHotKey(host, 210 + n, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, c), ++n;
    }
}
void fun_key(int n) { if (n == 0) ink_open(); if (n == 1) gif_open(); }
void fun_soon(int n) { // after the panel it was started from is gone
    static int want;
    want = n, panels_close();
    SetTimer(host, 210, 260, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), fun_key(want); });
}
bool fun_go(const wstring& w) {
    if (w == L"draw") return fun_soon(0), true;
    if (w == L"gif") return fun_soon(1), true;
    if (w.rfind(L"qr:", 0) == 0) return qr_open(w.substr(3)), true;
    return false;
}
void fun_config(const string& k) {
    auto is = [&](const char* p) { return k.empty() || k.rfind(p, 0) == 0; };
    if (is("ink.key") || is("gif.key")) fun_keys();
    if (is("photo.")) photo_again();
    if (is("snow.")) snow_look();
}

bool selftest_talk() {
    bool ok = true, was = ar;
    for (int l = 0; l < 2; ++l) for (int w = TALK_MORNING; w < TALK_END; ++w) for (unsigned i = 0; i < 8; ++i) {
        ar = l != 0;
        wstring t = talk_text(w, w == TALK_PRAY ? 3 | (i + 5) << 8 : 17, i);
        ok &= !t.empty() && t.size() < 80 && t.find(L"%d") == wstring::npos && t.find(L"%s") == wstring::npos && (w != TALK_BAT || t.find(L"17%") != wstring::npos);
    }
    ar = was;
    Talker k;
    TalkNow w;
    int n = 0;
    ok &= !k.pick(10, w, 1800, 1, n);                                 // not right after the start
    w.hour = 8, ok &= k.pick(100, w, 1800, 1, n) == TALK_MORNING && !k.pick(300, w, 1800, 1, n); // once a day
    w.hot = 60, w.song = true, w.sat = 4000, ok &= !k.pick(1000, w, 1800, 1, n) && k.pick(1901, w, 1800, 1, n) == TALK_SIT; // only after the pause
    ok &= !k.pick(2000, w, 1800, 1, n) && k.pick(3702, w, 1800, 1, n) == TALK_CPU && k.pick(5503, w, 1800, 1, n) == TALK_SONG;
    w = {}, w.pray = 3, w.pray_min = 9;
    ok &= !k.pick(5600, w, 1800, 0, n) && k.pick(5700, w, 1800, 0, n) == TALK_PRAY && n == (3 | 9 << 8) && !k.pick(5900, w, 1800, 0, n); // the prayer does not wait, but is told once
    w = {}, ok &= !k.pick(7505, w, 1800, 0, n) && k.pick(8700, w, 1800, 0, n) == TALK_CHAT;
    int said = 0;
    for (double t = 9000; t < 9000 + 36000; t += 5) { w.hour = 14, w.song = ((int)t / 200) % 2, said += k.pick(t, w, 1800, .5f, n) != 0; }
    ok &= said > 5 && said <= 20; // in ten hours
    ok &= falls(0) == 0 && falls(3) == 0 && falls(45) == 0 && falls(61) == 1 && falls(73) == 2 && falls(86) == 2 && falls(95) == 1 && how_much(65) == 3 && how_much(71) == 1 && how_much(63) == 2;
    return ok;
}
