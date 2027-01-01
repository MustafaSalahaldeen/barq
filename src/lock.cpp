// A PIN in front of a program. A window of Barq lies over the program until the PIN is typed. That keeps
// curious eyes away, nothing more: the files are open to anybody, and without Barq there is no cover.
// Of the PIN only a salted slow hash is kept.
#include "core.h"
#include <bcrypt.h>
#include <dwmapi.h>

static constexpr UINT_PTR T_LOCK = 221; // new windows of a program come in a row

// ---------------------------------------------------------------- the PIN
namespace {
struct Crypt { // loaded only by those who use it
    HMODULE m = LoadLibraryExW(L"bcrypt.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    decltype(&BCryptOpenAlgorithmProvider) open = (decltype(open))GetProcAddress(m, "BCryptOpenAlgorithmProvider");
    decltype(&BCryptCloseAlgorithmProvider) shut = (decltype(shut))GetProcAddress(m, "BCryptCloseAlgorithmProvider");
    decltype(&BCryptDeriveKeyPBKDF2) derive = (decltype(derive))GetProcAddress(m, "BCryptDeriveKeyPBKDF2");
    decltype(&BCryptGenRandom) rnd = (decltype(rnd))GetProcAddress(m, "BCryptGenRandom");
    bool ok() const { return m && open && shut && derive && rnd; }
};
}
static Crypt& crypt() { static Crypt c; return c; }
static constexpr unsigned ROUNDS = 600000; // about a third of a second
static wstring hex(const BYTE* p, size_t n) { wstring o; for (size_t i = 0; i < n; ++i) o += fmt(L"%02x", p[i]); return o; }
static bool unhex(const wstring& s, vector<BYTE>& o) {
    o.clear();
    if (s.size() % 2) return false;
    for (size_t i = 0; i < s.size(); i += 2) {
        int v = 0;
        for (int k = 0; k < 2; ++k) { wchar_t c = s[i + k]; int d = c >= L'0' && c <= L'9' ? c - L'0' : c >= L'a' && c <= L'f' ? c - L'a' + 10 : -1; if (d < 0) return false; v = v * 16 + d; }
        o.push_back((BYTE)v);
    }
    return true;
}
static bool derive(const wstring& pin, const vector<BYTE>& salt, unsigned rounds, BYTE out[32]) {
    auto& c = crypt();
    BCRYPT_ALG_HANDLE a = nullptr;
    if (!c.ok() || c.open(&a, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0) return false;
    string p = utf8(pin);
    bool ok = c.derive(a, (PUCHAR)p.data(), (ULONG)p.size(), (PUCHAR)salt.data(), (ULONG)salt.size(), rounds, out, 32, 0) >= 0;
    c.shut(a, 0), SecureZeroMemory(p.data(), p.size());
    return ok;
}
static wstring pin_make(const wstring& pin, unsigned rounds = ROUNDS) { // nothing: it did not work
    vector<BYTE> salt(16);
    BYTE h[32];
    if (!crypt().ok() || crypt().rnd(nullptr, salt.data(), 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0 || !derive(pin, salt, rounds, h)) return L"";
    return fmt(L"pbkdf2-sha256$%u$", rounds) + hex(salt.data(), 16) + L"$" + hex(h, 32);
}
static bool pin_split(const wstring& kept, unsigned& rounds, vector<BYTE>& salt, vector<BYTE>& hash) {
    auto v = split(kept, L'$');
    if (v.size() != 4 || v[0] != L"pbkdf2-sha256" || !unhex(v[2], salt) || !unhex(v[3], hash)) return false;
    rounds = (unsigned)wcstoul(v[1].c_str(), nullptr, 10);
    return salt.size() == 16 && hash.size() == 32 && rounds >= 1000 && rounds <= 10000000;
}
static bool pin_fits(const wstring& pin, const wstring& kept) {
    unsigned n;
    vector<BYTE> salt, hash;
    BYTE h[32];
    if (!pin_split(kept, n, salt, hash) || !derive(pin, salt, n, h)) return false;
    BYTE d = 0;
    for (int i = 0; i < 32; ++i) d |= h[i] ^ hash[i];
    return !d;
}
static wstring digits(const wstring& s) { // Arabic digits are the same number
    wstring o;
    for (wchar_t c : s) {
        if (c >= 0x660 && c <= 0x669) c = L'0' + (c - 0x660);
        if (c >= 0x6f0 && c <= 0x6f9) c = L'0' + (c - 0x6f0);
        if (c >= L'0' && c <= L'9' && o.size() < 12) o += c;
    }
    return o;
}
static int wait_after(int wrong) { return wrong < 4 ? 0 : std::min(300, 5 << std::min(6, wrong - 4)); } // seconds: 5, 10, 20 ... 5 minutes

// ---------------------------------------------------------------- which ones
static bool may_lock(const wstring& key) { // lower case. Without these nobody could work, or get out
    if (key.empty() || key.starts_with(L"windows.") || key.starts_with(L"microsoftwindows.") || key.find(L"sechealthui") != wstring::npos) return false;
    if (key.starts_with(L"microsoft.windows.") && !key.starts_with(L"microsoft.windows.photos")) return false;
    wchar_t w[MAX_PATH]{};
    GetWindowsDirectoryW(w, MAX_PATH);
    if (key.starts_with(lower(w) + L"\\")) return false;
    wstring n = key.substr(key.find_last_of(L'\\') + 1);
    for (const wchar_t* no : {L"barq.exe", L"explorer.exe", L"taskmgr.exe", L"lockapp.exe", L"logonui.exe", L"applicationframehost.exe", L"systemsettings.exe"}) if (n == no) return false;
    return key != lower(exe_path());
}
static bool has_pin() { return !cfg.s("lock.pin").empty(); }
static bool active() { return !demo && has_pin() && cfg.b("lock.on", false); }
static std::map<wstring, ULONGLONG> opened; // which are open now, and when they were last in front
static vector<wstring> apps_;               // the list, read once
static bool locked_key(const wstring& k) { return std::find(apps_.begin(), apps_.end(), k) != apps_.end() && may_lock(k); }
static bool is_shut(const wstring& k) { return locked_key(k) && !opened.count(k); }

// ---------------------------------------------------------------- asking for it
static bool asking = false;     // the hash is slow: on a thread of its own, one at a time
static int left_sec() { return (int)std::clamp(_wtoi64(cfg.s("lock.until").c_str()) - (long long)time(nullptr), 0ll, 300ll); } // a clock that was set back does not lock anybody out for years
static void ask(const wstring& pin, std::function<void(bool)> done) {
    if (asking || left_sec()) return;
    asking = true;
    bg([pin, kept = cfg.s("lock.pin"), done] {
        bool ok = pin_fits(pin, kept);
        ui([ok, done] {
            asking = false;
            if (ok) cfg.v.erase("lock.wrong"), cfg.v.erase("lock.until"), cfg.dirty = true, config_soon();
            else { // written down: starting Barq again does not help
                int n = (int)cfg.f("lock.wrong", 0) + 1;
                cfg.keep("lock.wrong", fmt(L"%d", n));
                if (int w = wait_after(n)) cfg.keep("lock.until", fmt(L"%lld", (long long)time(nullptr) + w));
            }
            done(ok);
        });
    });
}

// ---------------------------------------------------------------- the cover
static void sync_all();
static void CALLBACK moved(HWINEVENTHOOK, DWORD e, HWND h, LONG obj, LONG, DWORD, DWORD);
namespace {
struct Cover : Surface {
    HWND of = nullptr;
    wstring key_, name, path;
    HWINEVENTHOOK hook = nullptr;
    Edit pin;
    bool wrong = false;
    Cover() { focusable = true, rtl = ar, pin.mask = true; }
    ~Cover() { if (hook) UnhookWinEvent(hook); SecureZeroMemory(pin.t.data(), pin.t.size() * 2); }
    void closed() override { dead = true; }
    void away() { if (IsWindow(of)) ShowWindowAsync(of, SW_MINIMIZE); }
    bool key(WPARAM k) override {
        if (k == VK_ESCAPE) return away(), true;
        return false;
    }
    LRESULT message(UINT m, WPARAM w, LPARAM, bool& done) override {
        if (m == WM_CHAR && (asking || left_sec())) done = true;           // nothing gathers while it waits
        if (m == WM_CLOSE) done = true;                                   // Alt+F4 does not take it away
        if (m == WM_ACTIVATE && LOWORD(w) != WA_INACTIVE) focus = &pin, ui([] { sync_all(); });
        return 0;
    }
    void go() {
        wstring p = digits(pin.t);
        if (p.size() < 4 || asking || left_sec()) return;
        pin.put(L""), pin.undo.clear();
        ask(p, [k = key_, me = h, t = of](bool ok) {
            if (ok) { opened[k] = GetTickCount64(), sync_all(), activate(t); return; }
            for (auto* s : surfaces) if (s->h == me) ((Cover*)s)->wrong = true, s->touch();
        });
        touch();
    }
    void paint() override {
        Rc all{0, 0, W(), H()};
        fill(all, 0, th.light ? rgb(0xf2f3f7) : rgb(0x101016)); // solid: nothing shines through
        hit(id("all"), all, [this](const Ev&) { focus = &pin; }, DOWN);
        float cy = all.cy() - 20, w = std::min(300.f, all.w - 24);
        Rc f{all.cx() - w / 2, cy + 22, w, 44};
        bool big = all.h > 250;
        if (big) {
            Rc i{all.cx() - 28, cy - 100, 56, 56};
            if (auto* p = icon(path)) img(p, i);
            else fill(i, 16 * th.radius, th.fill2), glyph(0xE72E, i, 24, th.text);
            text(name, {12, cy - 36, all.w - 24, 28}, 18, th.text, CENTER, 700);
            text(T(L"Locked. Type your PIN.", L"مقفول. اكتب رقمك السري."), {12, cy - 8, all.w - 24, 22}, 13, th.dim, CENTER);
        } else f.y = std::max(4.f, all.cy() - 22);
        int left = left_sec();
        if (left) text(fmt(T(L"Too many wrong tries. Again in %s.", L"محاولات غلط كثيرة. جرّب بعد %s."), mmss(left).c_str()), {12, f.y, all.w - 24, 44}, 14, rgb(0xf5a524), CENTER, 600);
        else if (asking) text(T(L"One moment...", L"لحظة..."), {12, f.y, all.w - 24, 44}, 14, th.dim, CENTER, 600);
        else field(id("pin"), f, pin, T(L"PIN", L"الرقم السري"), 0xE72E);
        if (wrong && !left && !asking) text(T(L"That was not it", L"مش هاد"), {12, f.b() + 4, all.w - 24, 22}, 13, rgb(0xff6b6b), CENTER, 600);
        if (all.h > 340) {
            button(id("open"), {all.cx() - w / 2, f.b() + 32, w / 2 - 5, 38}, 0xE785, T(L"Open", L"افتح"), [this] { go(); }, true);
            button(id("away"), {all.cx() + 5, f.b() + 32, w / 2 - 5, 38}, 0, T(L"Not now", L"مش هسا"), [this] { away(); });
        }
    }
};
}
static vector<Cover*> covers;
static HWND main_of(HWND h, const std::function<bool(HWND)>& ends) { // the window it belongs to. GA_ROOTOWNER only knows the owner of a popup
    h = GetAncestor(h, GA_ROOT);
    for (int i = 0; h && i < 8; ++i, h = GetWindow(h, GW_OWNER)) if (ends(h)) return h;
    return nullptr;
}
static HWND covered(HWND h) { return main_of(h, [](HWND x) { return std::any_of(covers.begin(), covers.end(), [&](auto* c) { return c->of == x; }); }); }
static HWINEVENTHOOK front_hook = nullptr;

static bool cloaked(HWND h) { DWORD c = 0; DwmGetWindowAttribute(h, DWMWA_CLOAKED, &c, sizeof c); return c != 0; }
static void fit(Cover* c) { // over the window and the small ones that belong to it, right in front of them
    struct Q { HWND of, top; RECT r; } q{c->of, nullptr, {}};
    EnumWindows([](HWND h, LPARAM l) -> BOOL {
        auto& q = *(Q*)l;
        if (!IsWindowVisible(h) || covered(h) != q.of) return TRUE;
        RECT r, n;
        if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) GetWindowRect(h, &r);
        if (r.right <= r.left || r.bottom <= r.top || (h != q.of && cloaked(h))) return TRUE;
        if (!q.top) q.top = h; // from front to back
        UnionRect(&n, &q.r, &r), q.r = n;
        return TRUE;
    }, (LPARAM)&q);
    if (!q.top || IsIconic(c->of) || cloaked(c->of)) { // minimised, or on another desktop
        if (c->shown) c->hide(false), c->dead = false; // it comes back with it
        return;
    }
    c->mon = MonitorFromWindow(c->of, MONITOR_DEFAULTTONEAREST), c->s = dpi_of(c->mon);
    int w = q.r.right - q.r.left, h = q.r.bottom - q.r.top;
    if (c->px != q.r.left || c->py != q.r.top || c->pw != w || c->ph != h) c->place(q.r.left, q.r.top, w, h);
    auto topmost = [](HWND h) { return (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0; };
    if (!c->shown) c->quiet = true, c->show(), c->quiet = false;
    if (GetForegroundWindow() == c->h) { // somebody clicked on the cover: what is under it comes along
        if (GetWindow(c->h, GW_HWNDNEXT) != q.top) SetWindowPos(c->of, c->h, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
        return;
    }
    HWND before = GetWindow(q.top, GW_HWNDPREV);
    if (before != c->h) SetWindowPos(c->h, topmost(q.top) ? HWND_TOPMOST : before && !topmost(before) ? before : HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    HWND f = GetForegroundWindow();
    if (covered(f) == c->of) activate(c->h), c->focus = &c->pin; // what is typed now is not for the program
}
static void drop(Cover* c) { std::erase(covers, c), c->hide(false), c->dead = true, PostMessageW(host, WM_NULL, 0, 0); }
static void sync_all() {
    if (!active()) { while (!covers.empty()) drop(covers.back()); return; }
    for (size_t i = covers.size(); i-- > 0;)
        if (auto* c = covers[i]; !IsWindow(c->of) || !is_shut(c->key_)) drop(c);
    for (auto& w : wins) {
        if (!is_shut(w.key) || w.min || std::any_of(covers.begin(), covers.end(), [&](auto* c) { return c->of == w.h; })) continue;
        auto* c = new Cover;
        c->of = w.h, c->key_ = w.key, c->path = w.path, c->name = app_name(w);
        c->pin.enter = [c] { c->go(); };
        c->create(false, L"Barq"), covers.push_back(c);
        DWORD pid = 0;
        GetWindowThreadProcessId(w.h, &pid);
        c->hook = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_LOCATIONCHANGE, nullptr, moved, pid, 0, WINEVENT_OUTOFCONTEXT);
    }
    for (size_t i = 0; i < covers.size(); ++i) fit(covers[i]);
}
static void CALLBACK moved(HWINEVENTHOOK, DWORD e, HWND h, LONG obj, LONG, DWORD, DWORD) {
    if (obj != OBJID_WINDOW || !h) return;
    if (e == EVENT_OBJECT_LOCATIONCHANGE) { for (auto* c : covers) if (c->of == h) { fit(c); return; } return; }
    if (e <= EVENT_OBJECT_REORDER && GetAncestor(h, GA_ROOT) == h) SetTimer(host, T_LOCK, 25, [](HWND w, UINT, UINT_PTR i, DWORD) { KillTimer(w, i), sync_all(); });
}
static void CALLBACK front(HWINEVENTHOOK, DWORD, HWND h, LONG, LONG, DWORD, DWORD) { // sooner than the list of windows
    HWND m = main_of(h, [](HWND x) { return std::any_of(wins.begin(), wins.end(), [&](auto& w) { return w.h == x; }); });
    for (auto& w : wins) if (w.h == m && is_shut(w.key)) { w.min = IsIconic(m), sync_all(); return; }
}
bool lock_key(const wstring& key) { return active() && is_shut(key); }
bool lock_hides(HWND h) {
    if (!active()) return false;
    for (auto& w : wins) if (w.h == h) return is_shut(w.key);
    return false;
}
static void read_list() {
    apps_ = cfg.list("lock.apps", L"", L'|');
    bool on = active() && !apps_.empty();
    if (on && !front_hook) front_hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, front, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    if (!on && front_hook) UnhookWinEvent(front_hook), front_hook = nullptr;
}
void lock_init() { read_list(), sync_all(); }
void lock_windows() { read_list(); if (front_hook || !covers.empty()) sync_all(); }
static bool runs(const wstring& k) { return std::any_of(wins.begin(), wins.end(), [&](auto& w) { return w.key == k; }); }
static bool may_change = false; // the PIN was typed in the settings
static ULONGLONG change_at = 0;
void lock_tick(bool locked) {
    if (locked) { if (!opened.empty() || may_change) lock_all(); return; }
    if (may_change && GetTickCount64() - change_at > 180000) may_change = false, settings_touch();
    if (!opened.empty()) {
        ULONGLONG now = GetTickCount64(), keep = (ULONGLONG)cfg.f("lock.mins", 5) * 60000;
        bool less = false;
        for (auto& w : wins) if (w.h == fg && opened.count(w.key)) opened[w.key] = now; // while it is used the time does not run
        std::erase_if(opened, [&](auto& o) { bool out = !runs(o.first) || (keep && now - o.second > keep); less |= out; return out; });
        if (less) sync_all();
    }
    static int was = 0;
    if (int n = left_sec(); n != was) { was = n, settings_touch(); for (auto* c : covers) c->touch(); }
}
void lock_all() { opened.clear(), may_change = false, sync_all(), settings_touch(); }
void lock_end() {
    if (front_hook) UnhookWinEvent(front_hook), front_hook = nullptr;
    while (!covers.empty()) drop(covers.back());
}

// ---------------------------------------------------------------- in the settings
static Edit one, two, old;
static int said = 0; // 1 too short, 2 not the same, 3 wrong, 4 it did not work
static void set_pin() {
    wstring a = digits(one.t), b = digits(two.t);
    said = a.size() < 4 ? 1 : a != b ? 2 : 0;
    if (said || asking) return;
    asking = true;
    for (Edit* e : {&one, &two}) e->put(L""), e->undo.clear();
    bg([a] {
        wstring k = pin_make(a);
        ui([k] {
            asking = false, said = k.empty() ? 4 : 0;
            if (!k.empty()) may_change = true, change_at = GetTickCount64(), cfg.set("lock.pin", k), cfg.set("lock.on", true);
            settings_touch();
        });
    });
}
void lock_rows(Surface& u, Rows& s) {
    s.head(T(L"A PIN in front of programs", L"رقم سري قدام البرامج"));
    u.text(T(L"This only stops curious people, it is not real protection: whoever knows Windows gets around it (without Barq there is no cover), your files stay open to other programs, and the previews of Alt+Tab still show the window.",
             L"هاد بس بيوقّف الفضولي، ومش حماية حقيقية: اللي بيعرف بالويندوز بيلاقي طريقة (لأنه بدون برق ما في غطا)، وملفاتك بتضل مفتوحة لباقي البرامج، وصور Alt+Tab بتضل تبيّن النافذة."),
        {s.x + 4, s.y, s.w - 8, 54}, 12.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP), s.y += 58;
    auto say = [&] {
        const wchar_t* w[] = {L"", T(L"At least four digits", L"أقل إشي أربع أرقام"), T(L"The two are not the same", L"الرقمين مش زي بعض"), T(L"That was not it", L"مش هاد"), T(L"It did not work", L"ما زبطت")};
        if (said) u.text(w[said], {s.x + 4, s.y, s.w, 20}, 13, rgb(0xff6b6b), LEFT, 600), s.y += 24;
    };
    one.mask = two.mask = old.mask = true;
    auto new_pin = [&](const wchar_t* label) {
        float fw = (s.w - 190) / 2;
        one.enter = two.enter = set_pin;
        u.field(id("lk1"), {s.x, s.y, fw, 42}, one, T(L"New PIN, 4 to 12 digits", L"رقم جديد، من 4 لـ 12"), 0xE72E);
        u.field(id("lk2"), {s.x + fw + 8, s.y, fw, 42}, two, T(L"Once more", L"كمان مرة"), 0xE72E);
        u.button(id("lkset"), {s.x + s.w - 174, s.y, 174, 42}, 0, asking ? T(L"One moment...", L"لحظة...") : label, set_pin, !has_pin()), s.y += 50;
        say();
    };
    if (!has_pin()) { new_pin(T(L"Set the PIN", L"ثبّت الرقم")); return; }
    if (!may_change) {
        int left = left_sec();
        auto go = [] {
            wstring p = digits(old.t);
            old.put(L""), old.undo.clear();
            if (p.size() >= 4) ask(p, [](bool ok) { may_change = ok, change_at = GetTickCount64(), said = ok ? 0 : 3, settings_touch(); });
        };
        old.enter = go;
        if (left) old.put(L""), u.text(fmt(T(L"Too many wrong tries. Again in %s.", L"محاولات غلط كثيرة. جرّب بعد %s."), mmss(left).c_str()), {s.x + 4, s.y, s.w, 42}, 14, rgb(0xf5a524), LEFT, 600);
        else {
            u.field(id("lkold"), {s.x, s.y, s.w - 182, 42}, old, T(L"Type your PIN to change something here", L"اكتب رقمك السري عشان تغيّر إشي هون"), 0xE72E);
            u.button(id("lkgo"), {s.x + s.w - 174, s.y, 174, 42}, 0, asking ? T(L"One moment...", L"لحظة...") : T(L"Open", L"افتح"), go, true);
        }
        s.y += 50;
        say();
    } else {
        s.sw(T(L"Ask for the PIN", L"اطلب الرقم السري"), T(L"For the programs below, whenever one of their windows is seen", L"للبرامج اللي تحت، كل ما ظهرت نافذة منهم"), "lock.on", false);
        s.pick(T(L"Stays open after you leave it", L"بضل مفتوح بعد ما تتركه"), T(L"Locking the PC locks them too", L"وقفل الجهاز بيقفلهم كمان"), "lock.mins", L"5", {{L"1", T(L"1 min", L"دقيقة")}, {L"5", T(L"5 min", L"5 د")}, {L"30", T(L"30 min", L"30 د")}, {L"0", T(L"Until closed", L"لحد ما يتسكر")}}, 400);
        auto v = cfg.list("lock.apps", L"", L'|');
        vector<std::pair<wstring, std::function<void()>>> c;
        vector<wstring> had = v;
        for (size_t i = 0; i < v.size(); ++i) {
            wstring n = v[i].substr(v[i].find_last_of(L'\\') + 1);
            for (auto& w : wins) if (w.key == v[i]) { n = app_name(w); break; }
            s.drop_row(id("lkx", i), n, L"", 0xE72E, [v, i]() mutable { v.erase(v.begin() + i), cfg.setlist("lock.apps", v, L'|'); });
        }
        for (auto& w : wins) if (may_lock(w.key) && w.key.find(L'|') == wstring::npos && std::find(had.begin(), had.end(), w.key) == had.end())
            had.push_back(w.key), c.push_back({app_name(w), [v, k = w.key]() mutable { v.push_back(k), opened[k] = GetTickCount64(), cfg.setlist("lock.apps", v, L'|'); }}); // not into the face of the one who adds it
        if (c.empty()) u.text(T(L"Open the program that you want to lock, then add it here.", L"افتح البرنامج اللي بدك تقفله، وبعدين ضيفه من هون."), {s.x + 4, s.y, s.w, 22}, 12.5f, th.dim), s.y += 28;
        s.chips(c, 2200);
        new_pin(T(L"Change the PIN", L"غيّر الرقم"));
        u.button(id("lknow"), {s.x, s.y, 170, 38}, 0xE72E, T(L"Lock them now", L"اقفلهم هسا"), lock_all);
        u.button(id("lkoff"), {s.x + 178, s.y, 230, 38}, 0xE74D, T(L"Remove the PIN and the list", L"شيل الرقم والقائمة"), [] { opened.clear(), may_change = false, cfg.erase("lock."); }), s.y += 46;
    }
    u.text(T(L"Forgot it? Quit Barq and delete the lines that begin with \"lock.\" from this file:", L"نسيته؟ سكّر برق وامسح السطور اللي بتبدا بـ \"lock.\" من هالملف:") + (L" \u200E" + (demo ? wstring(L"%APPDATA%\\Barq") : data_dir()) + L"\\barq.ini"), {s.x + 4, s.y, s.w - 8, 38}, 12, th.dim, LEFT, 400, TF_WRAP | TF_TOP), s.y += 42;
}
#ifdef BARQ_PROF
void test_lock(int n) {
    if (n == 1) lock_all();
    if (n == 2) opened.clear();
    if (n >= 10) { // what is covered
        wstring o;
        for (auto* c : covers) o += fmt(L"%lld %d %d,%d %dx%d next=%lld\n", (long long)c->of, c->shown, c->px, c->py, c->pw, c->ph, (long long)GetWindow(c->h, GW_HWNDNEXT));
        write_file(data_dir() + L"\\covers.txt", utf8(o + fmt(L"n=%d opened=%d asking=%d wait=%d", (int)covers.size(), (int)opened.size(), asking, left_sec())));
    }
}
#endif

bool selftest_lock() {
    // RFC 7914, test vector for PBKDF2-HMAC-SHA256: "passwd", "salt", one round
    BYTE h[32];
    vector<BYTE> salt = {'s', 'a', 'l', 't'}, b;
    bool ok = derive(L"passwd", salt, 1, h) && hex(h, 32) == L"55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc";
    wstring a = pin_make(L"2580", 2000), c = pin_make(L"2580", 2000);
    ok &= !a.empty() && a != c && a.find(L"2580$") == wstring::npos && pin_fits(L"2580", a) && pin_fits(L"2580", c) && !pin_fits(L"2581", a) && !pin_fits(L"", a);
    ok &= !pin_fits(L"2580", L"") && !pin_fits(L"2580", L"pbkdf2-sha256$2000$00$00") && !pin_fits(L"2580", a.substr(0, a.size() - 2)) && !pin_fits(L"2580", L"pbkdf2-sha256$1$" + a.substr(19));
    ok &= digits(L"٢٥٨0") == L"2580" && digits(L" 12-34a") == L"1234" && digits(L"1234567890123456").size() == 12 && !unhex(L"0g", b);
    ok &= !wait_after(3) && wait_after(4) == 5 && wait_after(5) == 10 && wait_after(9) == 160 && wait_after(10) == 300 && wait_after(100000) == 300;
    wchar_t w[MAX_PATH]{};
    GetWindowsDirectoryW(w, MAX_PATH);
    for (const wstring& k : {lower(w) + L"\\explorer.exe", lower(w) + L"\\system32\\taskmgr.exe", lower(w) + L"\\system32\\cmd.exe", wstring(L"d:\\x\\barq.exe"), lower(exe_path()), wstring(L"windows.immersivecontrolpanel_cw5n1h2txyewy!microsoft.windows.immersivecontrolpanel"), wstring(L"microsoft.windows.startmenuexperiencehost_cw5n1h2txyewy!app"), wstring(L"microsoft.sechealthui_8wekyb3d8bbwe!sechealthui"), wstring()}) ok &= !may_lock(k);
    return ok && may_lock(L"c:\\program files\\x\\chat.exe") && may_lock(L"microsoft.windows.photos_8wekyb3d8bbwe!app");
}
