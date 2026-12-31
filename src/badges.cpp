// Small marks for things that were really done. They come quietly, count from the day they are switched on, and stay
// on this PC. Nothing about prayer or the Quran is ever one of them.
#include "core.h"

struct Badge { const wchar_t *id, *emo, *en, *arb, *en2, *arb2; int need; unsigned col; };
static const Badge badges[] = {
    {L"first", L"\U0001F3AF", L"First turn", L"أول جولة", L"One finished turn of focus", L"جولة تركيز كاملة", 1, 0xf0645a},
    {L"four", L"\U0001F525", L"In the flow", L"مندمج", L"Four turns of focus in one day", L"أربع جولات تركيز بيوم واحد", 4, 0xff9559},
    {L"week", L"\U0001F4C5", L"A week of focus", L"أسبوع تركيز", L"Focus on seven different days", L"تركيز بسبع أيام مختلفة", 7, 0x5b9bff},
    {L"fifty", L"\U0001F3D4️", L"Fifty turns", L"خمسين جولة", L"Fifty turns of focus altogether", L"خمسين جولة تركيز بالمجموع", 50, 0x7c93ff},
    {L"ten", L"\U0001F331", L"It took root", L"مسكت", L"One habit, ten days in a row", L"عادة وحدة، عشر أيام ورا بعض", 10, 0x59c36a},
    {L"thirty", L"\U0001F333", L"Part of you", L"صارت منك", L"One habit, thirty days in a row", L"عادة وحدة، ثلاثين يوم ورا بعض", 30, 0x2f9a70},
    {L"all", L"\U0001F308", L"A round day", L"يوم كامل", L"All your habits in one day, three or more", L"كل عاداتك بيوم واحد، ثلاثة أو أكثر", 1, 0xe07bd0},
    {L"tidy", L"\U0001F9F9", L"Tidy place", L"مرتّب", L"Downloads put in order", L"رتّبت التنزيلات", 1, 0x5cc8b2},
    {L"looks", L"\U0001F3A8", L"Many faces", L"كل يوم بشكل", L"Five different themes tried", L"جرّبت خمس أشكال مختلفة", 5, 0xb765d6},
    {L"lights", L"\U0001F4A1", L"Lights out", L"طفّى الأضواء", L"The lights of the day on seven days", L"أضواء اليوم بسبع أيام", 7, 0xffc94f},
    {L"tile", L"\U0001F9CA", L"Strong push", L"دفشة قوية", L"A 512 in the game 2048", L"وصلت 512 بلعبة 2048", 1, 0x35bcc4},
    {L"mines", L"\U0001F33C", L"Sure steps", L"خطوات واثقة", L"One field of mines cleared", L"نظّفت حقل ألغام", 1, 0xf2a65a}};
static bool on() { return cfg.b("badge.on", false); }
static int from() { return _wtoi(cfg.s("badge.from").c_str()); }
static int days_since(int stamp) { // how many days it has been on, with today
    int n = 1;
    for (SYSTEMTIME d = today(); n < 400 && day_stamp(d) > stamp; ++n) d = day_plus(d, -1);
    return n;
}
static int have(const Badge& b, int from_) {
    wstring k = b.id;
    int days = 0, most = 0;
    if (k == L"first" || k == L"fifty") return deeds_sum(L"focus", from_);
    if (k == L"four") return deeds_sum(L"focus", from_, nullptr, &most), most;
    if (k == L"week") return deeds_sum(L"focus", from_, &days), days;
    if (k == L"ten" || k == L"thirty") return std::min(habit_run(), days_since(from_)); // not what was before
    if (k == L"all") return habit_all() && deeds_sum(L"habit", from_) > 0;
    if (k == L"tidy") return deeds_sum(L"tidy", from_);
    if (k == L"looks") return deeds_kinds(L"theme:", from_);
    if (k == L"lights") return deeds_sum(L"lights", from_);
    if (k == L"mines") return deeds_sum(L"mines", from_);
    return deeds_kinds(L"tile:", from_);
}
static wstring got(const wchar_t* k) { // the day it came, 20261231
    if (demo) return wcslen(k) % 3 ? L"20261224" : L"";
    for (auto& e : split(cfg.s("badge.got"), L',')) if (e.rfind(wstring(k) + L":", 0) == 0) return e.substr(wcslen(k) + 1);
    return L"";
}
static void touch_();
void badges_look() {
    if (!on() || demo) return;
    if (!from()) cfg.keep("badge.from", std::to_wstring(day_stamp(today())));
    int f = from();
    for (auto& b : badges) if (got(b.id).empty() && have(b, f) >= b.need) {
        wstring o = cfg.s("badge.got");
        cfg.keep("badge.got", o + (o.empty() ? L"" : L",") + b.id + L":" + std::to_wstring(day_stamp(today())));
        if (cfg.b("badge.say", false)) note_say({b.emo, 0, T(b.en, b.arb), T(b.en2, b.arb2), rgb(b.col), false, badges_open}, 4200);
    }
    touch_();
}
namespace {
struct BadgeWin : WinFrame {
    BadgeWin() : WinFrame(0xE734, T(L"Badges", L"الشارات")) {}
    void closed() override;
    void medal(Rc r, const Badge& b, bool there) {
        Col c = rgb(b.col), rim = mix(c, rgb(0xffffff), .45f);
        pic(r, 100, [&](Pic& p) {
            if (!there) { p.ell(50, 48, 37, 37, th.fill2), p.ell(50, 48, 31, 31, th.fill); return; }
            p.glow(50, 50, 50, fade(c, .30f));
            for (float q : {-1.f, 1.f}) p.shape({{50 + q * 4, 72}, {50 + q * 24, 68}, {50 + q * 27, 97}, {50 + q * 17, 90}, {50 + q * 9, 98}}, mix(c, rgb(0x10121e), q < 0 ? .30f : .18f), false);
            vector<P2> v;
            for (int i = 0; i < 48; ++i) { float a = i * 6.2831853f / 48, d = 38 + 2.4f * cosf(i * 3.1415927f * .5f); v.push_back({50 + cosf(a) * d, 46 + sinf(a) * d}); }
            p.shape(v, rim), p.ell(50, 46, 34, 34, c), p.ell(50, 46, 29, 29, mix(c, rgb(0xffffff), .22f)), p.ell(43, 33, 15, 8, rgb(0xffffff, .22f), -24);
        });
        if (there) emoji(b.emo, {r.x, r.y + r.h * .16f, r.w, r.h * .6f}, r.w * .32f);
        else glyph(0xE72E, {r.x, r.y, r.w, r.h * .96f}, 16, fade(th.dim, .7f));
    }
    void paint() override {
        Rc r = frame_();
        bool is = on() || demo;
        int n = 0;
        for (auto& b : badges) n += !got(b.id).empty();
        text(!is ? wstring(T(L"Small marks for things you really did. They come quietly, and count from the day you switch them on.", L"علامات صغيرة لأشياء عملتها عن جد. بتيجي بهدوء، وبتنحسب من يوم ما تشغّلها.")) : n ? fmt(T(L"%d so far. There is no hurry with the others.", L"عندك %d لهسا. والباقي عمهله."), n) : wstring(T(L"Just go on as always. They come by themselves.", L"ضلك زي ما إنت. بتيجي لحالها.")), {r.x + 2, r.y - 4, r.w - (is ? 0 : 160), 44}, 14, th.dim, LEFT, 500, TF_WRAP);
        if (!is) button(id("bon"), {r.r() - 150, r.y, 150, 38}, 0xE768, T(L"Switch on", L"شغّلها"), [this] { cfg.set("badge.on", true), touch(); }, true);
        float y0 = r.y + 50, w = r.w / 4, hh = (r.b() - y0) / 3;
        for (int i = 0; i < (int)std::size(badges); ++i) {
            auto& b = badges[i];
            wstring d = got(b.id);
            bool there = !d.empty();
            Rc q = Rc{r.x + i % 4 * w, y0 + i / 4 * hh, w, hh}.in(5);
            uint64_t k = id("badge", i);
            fill(q, 18 * th.radius, mix(th.fill, th.fill2, hov(k)));
            float z = 78 + 4 * hov(k);
            medal({q.cx() - z / 2, q.y + 49 - z / 2, z, z}, b, there);
            text(T(b.en, b.arb), {q.x + 6, q.y + 92, q.w - 12, 22}, 14, there ? th.text : th.dim, CENTER, 700);
            text(T(b.en2, b.arb2), {q.x + 8, q.y + 113, q.w - 16, 34}, 11.5f, th.dim, CENTER, 400, TF_WRAP);
            int v = _wtoi(d.c_str()), c = is && !demo ? std::min(b.need, have(b, from())) : 1;
            if (there) text(fmt(L"%d/%d/%d", v % 100, v / 100 % 100, v / 10000), {q.x, q.b() - 25, q.w, 18}, 11, fade(th.dim, .8f), CENTER);
            else if (is && b.need > 1) fill({q.x + 24, q.b() - 18, q.w - 48, 5}, 2.5f, th.fill2), c ? fill({q.x + 24, q.b() - 18, std::max(5.f, (q.w - 48) * c / b.need), 5}, 2.5f, rgb(b.col)) : void();
            hit(k, q, nullptr, CLICK, !there && is && b.need > 1 ? fmt(T(L"%d of %d", L"%d من %d"), c, b.need) : L"");
        }
    }
};
}
static BadgeWin* win = nullptr;
void BadgeWin::closed() { dead = true; if (win == this) win = nullptr; }
static void touch_() { if (win && !win->dead) win->touch(); }
void badges_open() {
    if (!win) win = new BadgeWin, win->start(760, 712, T(L"Badges", L"الشارات"));
    win->show(true), activate(win->h);
}
void badges_changed(const string& k) {
    if (k == "badge.on") cfg.keep("badge.from", on() ? std::to_wstring(day_stamp(today())) : L""); // what was got stays
    if (k.empty() || k == "badge.on") badges_look();
}
void badges_rows(Surface& u, Rows& s) {
    s.head(T(L"Badges", L"الشارات"));
    s.sw(T(L"Small marks for things you did", L"علامات صغيرة لأشياء عملتها"), T(L"Focus, habits, tidying, small games. Nothing leaves this PC.", L"تركيز وعادات وترتيب وألعاب صغيرة. ما في إشي بيطلع من جهازك."), "badge.on", false);
    if (cfg.b("badge.on", false)) s.sw(T(L"Tell me about a new one", L"خبّرني لما تيجي وحدة"), T(L"One short word in the island", L"كلمة قصيرة بالجزيرة"), "badge.say", false);
    u.button(id("bopen"), {s.x, s.y, 200, 38}, 0xE734, T(L"Show them", L"افتح الشارات"), badges_open);
    u.button(id("mopen"), {s.x + 210, s.y, 200, 38}, 0xE7FC, T(L"Small games", L"ألعاب صغيرة"), [] { minis_open(L""); }), s.y += 48;
}
bool selftest_badges() {
    bool ok = days_since(day_stamp(today())) == 1 && days_since(day_stamp(day_plus(today(), -9))) == 10;
    for (auto& a : badges) {
        ok &= a.need > 0 && wcslen(a.id) && !wcschr(a.id, L',') && !wcschr(a.id, L':');
        for (auto& b : badges) ok &= &a == &b || wcscmp(a.id, b.id);
        ok &= have(a, 99999999) <= 1; // nothing counts before the day it was switched on
        for (auto* w : {L"rayer", L"uran", L"صلا", L"قرآن", L"ورد"}) for (auto* t : {a.en, a.en2, a.arb, a.arb2}) ok &= !wcsstr(t, w);
    }
    return ok;
}
