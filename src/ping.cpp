// How good the line is: to the router, which is at home, and to an address on the internet, which is not.
// It asks only while somebody looks at it, or where it was switched on: with games, in the bar, in the monitor.
#include "core.h"
#include <iphlpapi.h>
#include <icmpapi.h>

static constexpr int N = 60;
enum { GOOD, SOSO, BAD, DEAD, NONE };
namespace {
struct Line {
    vector<int> v;                         // ms, -1: lost
    void add(int ms) { v.push_back(ms); if (v.size() > N) v.erase(v.begin()); }
    int last() const { return v.empty() ? -2 : v.back(); }
    void sums(float& avg, float& jit, float& loss) const {
        int n = 0, lost = 0, was = -1, js = 0;
        float a = 0, j = 0;
        for (int x : v) {
            if (x < 0) { ++lost; continue; }
            a += x, ++n;
            if (was >= 0) j += (float)std::abs(x - was), ++js;
            was = x;
        }
        avg = n ? a / n : 0, jit = js ? j / js : 0, loss = v.empty() ? 0 : 100.f * lost / v.size();
    }
    int how(float fine, float ok, float jfine, float jok) const {
        if (v.empty()) return NONE;
        float a, j, l;
        sums(a, j, l);
        if (l >= 99.9f) return DEAD;
        // one lost out of a few says little
        bool much = v.size() >= 10;
        if (a > ok || j > jok || (much && l > 6)) return BAD;
        return a > fine || j > jfine || (much && l > 2) ? SOSO : GOOD;
    }
};
}
static Line home, out_;
static ULONG router_ip = 0;
static bool busy = false;
static ULONGLONG asked = 0;

static bool ip_read(const wstring& s, ULONG& o) { // as IcmpSendEcho wants it
    BYTE b[4]{};
    int part = 0, digits = 0, v = 0;
    for (size_t i = 0; i <= s.size(); ++i) {
        wchar_t c = i < s.size() ? s[i] : L'.';
        if (c >= L'0' && c <= L'9') { if (++digits > 3) return false; v = v * 10 + (c - L'0'); continue; }
        if (c != L'.' || !digits || v > 255 || part > 3) return false;
        b[part++] = (BYTE)v, digits = v = 0;
    }
    if (part != 4 || !b[0] || b[0] >= 224) return false; // nobody, and everybody at once
    memcpy(&o, b, 4);
    return true;
}
static wstring ip_text(ULONG a) { auto* b = (BYTE*)&a; return fmt(L"%d.%d.%d.%d", b[0], b[1], b[2], b[3]); }
static wstring target() { wstring t = cfg.s("ping.to", L"1.1.1.1"); ULONG a; return ip_read(t, a) ? t : wstring(L"1.1.1.1"); }
static int ask_one(HANDLE h, ULONG to) { // ms, -1: nothing came back
    char data[32] = "Barq";
    struct { ICMP_ECHO_REPLY r; char more[64]; } b{};
    if (!IcmpSendEcho(h, to, data, sizeof data, nullptr, &b, sizeof b, 1000) || b.r.Status != IP_SUCCESS) return -1;
    return (int)b.r.RoundTripTime;
}

// Whose fault it is, in words.
static int verdict(int h, int o) { // 0 good, 1 so-so, 2 bad, 3 no connection; +10: the trouble is at home
    if (o == GOOD || o == NONE) return 0;
    bool here = h == SOSO || h == BAD;
    if (o == DEAD) return h == GOOD || h == SOSO || h == BAD ? 3 : 13;
    return (o == SOSO ? 1 : 2) + (here ? 10 : 0);
}
static int now_verdict() { return verdict(home.how(8, 25, 6, 20), out_.how(60, 120, 15, 35)); }

static bool on_bar_() {
    for (const char* k : {"bar.left", "bar.right"}) for (auto& e : cfg.list(k)) if (e == L"ping") return cfg.b("bar.on", true);
    return false;
}
static bool in_monitor() {
    if (!cfg.b("overlay.on", false)) return false;
    auto v = cfg.list("overlay.items");
    return std::find(v.begin(), v.end(), L"ping") != v.end();
}
static bool seen = false;    // its window is open
static int every() { return seen ? 1000 : (play.on && cfg.b("ping.game", false)) || in_monitor() ? 2000 : on_bar_() ? 5000 : 0; } // 0: nobody wants to know

namespace {
struct PingWin : WinFrame {
    Edit to;
    PingWin() : WinFrame(0xEC05, T(L"Connection check", L"فحص النت")) {
        to.put(target());
        to.enter = [this] { ULONG a; if (ip_read(trim(to.t), a)) out_ = {}, cfg.set("ping.to", trim(to.t)); else to.put(target()); };
    }
    void closed() override;
    void graph(Rc c) {
        fill(c, 14 * th.radius, th.fill);
        Rc g{c.x + 46, c.y + 14, c.w - 60, c.h - 30};
        int top = 20;
        for (auto* l : {&home, &out_}) for (int x : l->v) top = std::max(top, x);
        int step_ = top <= 40 ? 10 : top <= 100 ? 25 : top <= 200 ? 50 : top <= 500 ? 100 : 250;
        top = (top + step_ - 1) / step_ * step_;
        for (int v = 0; v <= top; v += step_ * (top / step_ > 5 ? 2 : 1)) {
            float y = g.b() - g.h * v / top;
            line(g.x, y, g.r(), y, fade(th.line, .7f)), text(fmt(L"%d", v), {c.x + 4, y - 9, 34, 18}, 11, th.dim, RIGHT);
        }
        auto draw = [&](const Line& l, Col k, float w) {
            float px_ = 0, py_ = 0;
            bool was = false;
            for (size_t i = 0; i < l.v.size(); ++i) {
                float x = g.r() - (l.v.size() - 1 - i) * g.w / (N - 1);
                if (l.v[i] < 0) { fill({x - 1.5f, g.y, 3, g.h}, 1.5f, rgb(0xff5d5d, k.a * .55f)); was = false; continue; }
                float y = g.b() - g.h * l.v[i] / top;
                if (was) line(px_, py_, x, y, k, w); else fill({x - 1.5f, y - 1.5f, 3, 3}, 1.5f, k);
                px_ = x, py_ = y, was = true;
            }
        };
        draw(home, fade(th.text, .55f), 1.6f), draw(out_, th.accent, 2.4f);
    }
    void half(Rc r, const wchar_t* t, const wstring& sub, const Line& l, int how, Col k) {
        fill(r, 14 * th.radius, th.fill), fill({r.x + 16, r.y + 18, 10, 10}, 5, k);
        text(t, {r.x + 34, r.y + 10, r.w - 48, 24}, 14, th.text, LEFT, 650), text(sub, {r.x + 34, r.y + 31, r.w - 48, 18}, 11.5f, th.dim);
        float a, j, p;
        l.sums(a, j, p);
        wstring v[] = {how == NONE ? L"-" : how == DEAD ? T(L"none", L"ما في") : a < 1 ? T(L"\u200E< 1 ms", L"\u200F< 1 مث") : fmt(T(L"%.0f ms", L"%.0f مث"), a), how == NONE || how == DEAD ? L"-" : fmt(T(L"%.0f ms", L"%.0f مث"), j), how == NONE ? L"-" : fmt(L"%.0f%%", p)};
        const wchar_t* n[] = {T(L"Ping", L"البنج"), T(L"Jitter", L"التذبذب"), T(L"Lost", L"الضايع")};
        for (int i = 0; i < 3; ++i) {
            float cw = (r.w - 32) / 3;
            text(v[i], {r.x + 16 + i * cw, r.y + 58, cw, 26}, 17, th.text, LEFT, 700), text(n[i], {r.x + 16 + i * cw, r.y + 82, cw, 18}, 12, th.dim);
        }
    }
    void paint() override {
        Rc r = frame_();
        int h = home.how(8, 25, 6, 20), o = out_.how(60, 120, 15, 35), v = now_verdict();
        const wchar_t *big = T(L"Good", L"منيح"), *sub = T(L"Nothing that a game or a call would notice", L"لا لعبة ولا مكالمة بتحس بإشي");
        Col c = rgb(0x4cc38a);
        if (o == NONE) big = T(L"One moment...", L"لحظة..."), sub = L"", c = th.dim;
        else if (v % 10 == 1) big = T(L"So-so", L"نص نص"), c = rgb(0xf5a524);
        else if (v % 10 == 2) big = T(L"Bad", L"سيئ"), c = rgb(0xff6b6b);
        else if (v % 10 == 3) big = T(L"No connection", L"ما في نت"), c = rgb(0xff6b6b);
        if (v == 13) sub = T(L"Neither the router nor the internet answers: look at the cable or the Wi-Fi", L"لا الراوتر ولا النت بيرد: شوف الكيبل أو الواي فاي");
        else if (v == 3) sub = T(L"The router answers, the internet does not: the trouble is outside", L"الراوتر بيرد والنت لأ: المشكلة من برّا");
        else if (v > 10) sub = T(L"The trouble is at home, between this PC and the router. A cable, or sitting closer, helps", L"المشكلة بالبيت، بين الجهاز والراوتر. كيبل أو تقرّب عالراوتر بيساعد");
        else if (v) sub = h == DEAD ? T(L"The router does not answer such questions, so it is not clear where the trouble is", L"الراوتر ما بيرد على هيك سؤال، فمش واضح وين المشكلة") : T(L"At home everything is fine, the trouble is outside: the provider or the way there", L"بالبيت كله تمام، المشكلة من برّا: الشركة أو الطريق");
        fill({r.x, r.y + 6, 44, 44}, 22, fade(c, .22f)), glyph(v ? 0xE7BA : 0xE73E, {r.x, r.y + 6, 44, 44}, 19, c);
        text(big, {r.x + 58, r.y + 2, r.w - 60, 30}, 21, th.text, LEFT, 700), text(sub, {r.x + 58, r.y + 30, r.w - 60, 22}, 13, th.dim);
        float hw = (r.w - 12) / 2;
        half({r.x, r.y + 64, hw, 108}, T(L"To the router (at home)", L"للراوتر (بالبيت)"), router_ip ? h == DEAD && o != DEAD && o != NONE ? wstring(T(L"does not answer pings, some routers do that", L"ما بيرد على البنج، في راوترات هيك")) : L"\u200E" + ip_text(router_ip) : wstring(T(L"not found", L"مش موجود")), home, h, fade(th.text, .55f));
        half({r.x + hw + 12, r.y + 64, hw, 108}, T(L"To the internet (outside)", L"للنت (برّا)"), L"\u200E" + target(), out_, o, th.accent);
        graph({r.x, r.y + 184, r.w, r.h - 184 - 92});
        text(T(L"The last minute, in milliseconds. A red line is one that got lost.", L"آخر دقيقة، بالميلي ثانية. والخط الأحمر واحد ضاع."), {r.x + 4, r.b() - 88, r.w, 20}, 12, th.dim);
        text(T(L"Address to ask", L"العنوان اللي بنسأله"), {r.x + 4, r.b() - 52, 150, 42}, 13, th.text, LEFT, 600);
        field(id("to"), {r.x + 156, r.b() - 52, 190, 42}, to, L"1.1.1.1", 0xE774);
        text(T(L"Four numbers. A server of your game gives the truest answer.", L"أربع أرقام. وسيرفر لعبتك بيعطيك أصدق جواب."), {r.x + 358, r.b() - 52, r.w - 358, 42}, 12, th.dim, LEFT, 400, TF_WRAP);
    }
};
}
static PingWin* win = nullptr;
void PingWin::closed() { dead = true; if (win == this) win = nullptr; seen = false; if (!every()) home = {}, out_ = {}; }
void ping_open() {
    if (!win) win = new PingWin, win->start(700, 620, T(L"Connection check", L"فحص النت"));
    seen = true, ping_tick(), win->show(true), activate(win->h);
}
void ping_tick() {
    int ms = demo ? 0 : every();
    ULONGLONG now = GetTickCount64();
    if (!ms) { if (!out_.v.empty() && !busy) home = {}, out_ = {}; return; }
    if (busy || now - asked < (ULONGLONG)ms - 100) return;
    busy = true, asked = now;
    ULONG to = 0;
    ip_read(target(), to);
    bg([to] {
        MIB_IPFORWARDROW w{};
        ULONG gate = 0;
        if (GetBestRoute(to, 0, &w) == NO_ERROR && w.dwForwardNextHop) gate = w.dwForwardNextHop;
        HANDLE h = IcmpCreateFile();
        int a = -1, b = -1;
        if (h != INVALID_HANDLE_VALUE) {
            if (gate) a = ask_one(h, gate);
            b = ask_one(h, to), IcmpCloseHandle(h);
        }
        ui([a, b, gate, to] {
            busy = false;
            ULONG t2 = 0;
            if (ip_read(target(), t2), t2 != to) return; // changed meanwhile
            if (gate != router_ip) router_ip = gate, home = {};
            if (gate) home.add(a);
            out_.add(b);
            if (win) win->touch();
            if (on_bar_()) shell_update();
        });
    });
}
void ping_end() {}
wstring ping_text() { int l = out_.last(); return l == -2 ? L"" : l == -1 ? L"---" : l < 1 ? L"<1 ms" : fmt(L"%d ms", l); }
wstring ping_tip() {
    static const struct { int v; const wchar_t *en, *arb; } w[] = {{0, L"The connection is good", L"النت منيح"}, {1, L"So-so, the trouble is outside", L"نص نص، والمشكلة من برّا"}, {2, L"Bad, the trouble is outside", L"سيئ، والمشكلة من برّا"}, {3, L"No internet, the router answers", L"ما في نت، بس الراوتر بيرد"},
        {11, L"So-so, the trouble is at home", L"نص نص، والمشكلة بالبيت"}, {12, L"Bad, the trouble is at home", L"سيئ، والمشكلة بالبيت"}, {13, L"No connection", L"ما في نت"}};
    int v = now_verdict();
    for (auto& x : w) if (x.v == v) return T(x.en, x.arb);
    return L"";
}
bool ping_bad() { return now_verdict() != 0; }
void ping_rows(Surface& u, Rows& s) {
    s.head(T(L"Connection check (ping)", L"فحص النت (بنج)"));
    s.sw(T(L"Measure during games", L"قيس وقت اللعب"), T(L"One small question every two seconds. The game monitor and the bar can show it too", L"سؤال صغير كل ثانيتين. وبيقدر يبين كمان بمراقب الألعاب وبالبار"), "ping.game", false);
    u.button(id("pingopen"), {s.x, s.y, 220, 38}, 0xEC05, T(L"Check it now", L"افحصه هسا"), ping_open), s.y += 46;
}

bool selftest_ping() {
    ULONG a = 0;
    bool ok = ip_read(L"192.168.1.254", a) && ip_text(a) == L"192.168.1.254" && ip_read(L"1.1.1.1", a);
    for (const wchar_t* b : {L"", L"1.1.1", L"1.1.1.1.1", L"256.1.1.1", L"1..1.1", L"1.1.1.1 ", L"0.0.0.0", L"255.255.255.255", L"224.0.0.1", L"a.b.c.d", L"1.1.1.-1", L"0001.1.1.1", L"1.1.1."}) ok &= !ip_read(b, a);
    Line l;
    for (int x : {20, 30, 20, -1}) l.add(x);
    float m, j, p;
    l.sums(m, j, p), ok &= std::abs(m - 23.33f) < .1f && j == 10 && p == 25 && l.how(60, 120, 15, 35) == GOOD; // four are too few to speak of loss
    for (int i = 0; i < 20; ++i) l.add(i % 5 ? 20 : -1);
    ok &= l.how(60, 120, 15, 35) == BAD;
    Line d, g;
    for (int i = 0; i < 100; ++i) d.add(-1), g.add(12);
    ok &= d.v.size() == N && d.how(60, 120, 15, 35) == DEAD && g.how(60, 120, 15, 35) == GOOD && Line().how(1, 1, 1, 1) == NONE;
    return ok && !verdict(BAD, GOOD) && verdict(GOOD, SOSO) == 1 && verdict(BAD, BAD) == 12 && verdict(GOOD, DEAD) == 3 && verdict(DEAD, DEAD) == 13 && verdict(NONE, DEAD) == 13 && verdict(DEAD, BAD) == 2;
}
