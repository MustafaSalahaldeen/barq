// Copy several things one after another, then paste them one after another, in the same order. While it is on, Ctrl+V belongs to
// Barq: it lays the next thing into the clipboard and presses the keys itself. All of it stays in memory, and it ends by itself.
#include "core.h"

static constexpr int HK_LINE = 441, HK_V = 442;
static constexpr UINT_PTR T_LINE = 442;
static constexpr size_t MOST = 50, ROOM = 96u << 20;
static constexpr ULONGLONG REST = 10 * 60000; // without a copy or a paste for so long it ends

namespace { struct Thing { ClipBox box; wstring says; }; }
static vector<Thing> things;
static size_t next_ = 0;
static bool on_ = false, has_v = false, key_free_ = true, pressed = false;
static int more_ = 0;                      // pressed again while one is still on its way
static ULONGLONG used = 0, last_copy = 0, ended = 0;
static DWORD ours = 0;                     // the number of the clipboard after we have filled it
static int turn = 0;

bool line_on() { return on_; }
bool line_busy() { return ours && GetClipboardSequenceNumber() == ours; } // what is in the clipboard now comes from here
int line_left() { return (int)(things.size() - next_); }
wstring line_next() { return next_ < things.size() ? things[next_].says : L""; }
static void say(wchar_t g, const wstring& t, const wstring& sub, int ms) { note_say({L"", g, t, sub, {0, 0, 0, 0}, true}, ms); }
static wstring one_line(wstring t) { for (auto& c : t) if (c < 32) c = L' '; t = trim(t); return t.size() > 60 ? t.substr(0, 60) + L"…" : t; }
static wstring words(const ClipBox& b) {
    for (auto& [f, d] : b.v) if (f == CF_UNICODETEXT) if (wstring t((const wchar_t*)d.data(), wcsnlen((const wchar_t*)d.data(), d.size() / 2)); !trim(t).empty()) return one_line(t.substr(0, 400));
    for (auto& [f, d] : b.v) if (f == CF_HDROP) return T(L"Files", L"ملفات");
    for (auto& [f, d] : b.v) if (f == CF_DIB || f == CF_DIBV5) return T(L"A picture", L"صورة");
    return T(L"Something", L"إشي");
}
static size_t weight(const ClipBox& b) { size_t n = 0; for (auto& [f, d] : b.v) n += d.size(); return n; }
static bool same(const ClipBox& a, const ClipBox& b) { return a.v == b.v; }
static void take_v() { // Ctrl+V only as long as there is something to paste, and never from a program of an administrator: Windows would not take our keys there
    bool want = on_ && !pressed && next_ < things.size() && keys_ours() && !(fg && win_higher(fg));
    if (want && !has_v) has_v = RegisterHotKey(host, HK_V, MOD_CONTROL | MOD_NOREPEAT, 'V') != 0;
    if (!want && has_v) UnregisterHotKey(host, HK_V), has_v = false;
}
static void forget() { things.clear(), things.shrink_to_fit(), next_ = 0, ended = 0; }
void line_stop() { on_ = false, pressed = false, more_ = turn = 0, KillTimer(host, T_LINE), take_v(), forget(), panels_touch(); }
void line_flip() {
    if (!cfg.b("line.on", true)) return;
    if (on_) { bool had = !things.empty(); line_stop(); return say(0xE8FD, T(L"One after another", L"نسخ ورا بعض"), had ? T(L"Off, and the list is empty again", L"طفّيناه، والقائمة فضيت") : T(L"Off", L"طفّيناه"), 2000); }
    forget(), on_ = true, used = GetTickCount64(), last_copy = 0, panels_touch();
    say(0xE8FD, T(L"Copy one after another", L"انسخ ورا بعض"), T(L"Then every Ctrl+V pastes the next one", L"وبعدها كل Ctrl+V بتلصق اللي بعده"), 4000);
}
void line_again() { // the same ones once more, for the next form
    if (things.empty()) return;
    on_ = true, next_ = 0, ended = 0, used = GetTickCount64(), take_v(), panels_touch();
    say(0xE8FD, T(L"From the first one again", L"من الأول كمان مرة"), line_next(), 2200);
}
void line_copied() { // the clipboard is another one, and it was not us
    if (!on_ || pressed) return;
    Thing t;
    bool secret = false;
    if (!clip_box(t.box, secret)) { if (secret) say(0xE72E, T(L"Marked as secret, so not kept", L"عليه علامة سري، فما انحفظ"), L"", 2200); return; }
    ULONGLONG now = GetTickCount64();
    bool twice = now - last_copy < 350 && things.size() > next_; // some programs fill the clipboard in two steps
    if (twice || (!things.empty() && now - last_copy < 900 && same(things.back().box, t.box))) things.pop_back();
    size_t all = weight(t.box);
    for (auto& x : things) all += weight(x.box);
    used = last_copy = now;
    if (things.size() >= MOST || all > ROOM) return say(0xE7BA, T(L"No more room in the list", L"القائمة امتلت"), T(L"Paste these first", L"الصق هدول أول"), 3000);
    t.says = words(t.box), things.push_back(std::move(t));
    take_v(), panels_touch();
    say(0xE8FD, fmt(T(L"%d in the list", L"بالقائمة: %d"), line_left()), things.back().says, 1600);
}
static void over() { // the last one is pasted
    on_ = false, take_v(), ended = GetTickCount64(), panels_touch();
    note_ask({L"", 0xE73E, fmt(T(L"All %d pasted", L"انلصقوا كلهم: %d"), (int)things.size()), L"", {0, 0, 0, 0}, true}, 6000, {{T(L"The same ones again", L"نفسهم كمان مرة"), [] { note_drop(), line_again(); }, true}, {T(L"Done", L"خلص"), [] { note_drop(), forget(); }}}, nullptr);
}
static void CALLBACK step(HWND h, UINT, UINT_PTR t, DWORD) {
    ++turn;
    if (pressed) { // the finger is off the key: pressed while it is down it would be a second time
#ifndef BARQ_PROF
        if (GetAsyncKeyState('V') < 0 && turn < 200) return;
#endif
        used = GetTickCount64();
        if (!clip_put(things[next_].box)) { // another program holds the clipboard
            if (turn < 220) return;
            pressed = false, more_ = 0, turn = 0, KillTimer(h, t), take_v();
            return say(0xE7BA, T(L"The clipboard is busy", L"الحافظة مشغولة"), T(L"Press again", L"اكبس كمان مرة"), 2500);
        }
        ++next_, ours = GetClipboardSequenceNumber();
        if (has_v) UnregisterHotKey(host, HK_V), has_v = false;
#ifdef BARQ_PROF
        if (wstring to = cfg.s("plain.to"); !to.empty()) PostMessageW((HWND)_wtoi64(to.c_str()), WM_PASTE, 0, 0); // for tests: no keys, only this window
#else
        if (GetAsyncKeyState(VK_CONTROL) < 0) send_keys({'V'}); else send_keys({VK_CONTROL, 'V'}); // Ctrl that is still held stays held
#endif
        pressed = false, turn = 0;
        return;
    }
    if (turn < 12) { if (turn == 4) take_v(); return; } // the program reads it; quick fingers may press again already
    KillTimer(h, t), turn = 0;
    if (next_ >= things.size()) return more_ = 0, over();
    if (more_) { --more_; line_key(HK_V); return; }
    say(0xE8FD, fmt(T(L"%d of %d", L"%d من %d"), (int)next_, (int)things.size()), T(L"Next: ", L"اللي بعده: ") + line_next(), 1500), panels_touch();
}
void line_key(int n) {
    if (n == HK_LINE) return line_flip();
    if (n != HK_V || !on_ || next_ >= things.size()) return;
    if (pressed || turn) { if (next_ + more_ + (pressed ? 1 : 0) < things.size()) ++more_; return; }
    pressed = true, turn = 0, SetTimer(host, T_LINE, 15, step);
}
void line_tick() {
    if (ended && GetTickCount64() - ended > 20000) forget();
    if (!on_) return;
    take_v();
    if (GetTickCount64() - used > REST) line_stop(), say(0xE8FD, T(L"One after another", L"نسخ ورا بعض"), T(L"Switched itself off: nothing happened for ten minutes", L"طفّى لحاله: صارله عشر دقايق بدون ولا حركة"), 3500);
}
void line_sync() {
    UnregisterHotKey(host, HK_LINE), key_free_ = true;
    if (!cfg.b("line.on", true)) { if (on_) line_stop(); return; }
    if (Combo c = combo_read(cfg.s("line.key", L"CA:74")); c.vk && keys_ours()) key_free_ = RegisterHotKey(host, HK_LINE, c.mods | MOD_NOREPEAT, c.vk) != 0;
}
void line_end() { KillTimer(host, T_LINE), on_ = false, pressed = false, take_v(), forget(); }
void line_rows(Surface& u, Rows& s) {
    s.head(T(L"Copy one after another", L"نسخ ورا بعض"));
    if (!key_row(u, s, T(L"Copy several things, then paste them in the same order", L"انسخ كم إشي، والصقهم بنفس الترتيب"), T(L"Text, pictures and files. This switches it on; then every Ctrl+V pastes the next one, and after the last it ends.", L"نصوص وصور وملفات. هاد بيشغّله، وبعدها كل Ctrl+V بتلصق اللي بعده، وبيخلص لحاله بعد آخر واحد."), "line.on", "line.key", L"CA:74", key_free_)) return;
}

bool selftest_line() {
    auto text = [](const wchar_t* t) { return ClipBox{{{CF_UNICODETEXT, string((const char*)t, (wcslen(t) + 1) * 2)}}}; };
    bool ok = words(text(L"  hello\r\nworld ")) == L"hello  world" && words(text(L"سلام")) == L"سلام" && words(text(wstring(500, L'x').c_str())).size() == 61;
    ok &= words({{{CF_HDROP, "x"}}}) == T(L"Files", L"ملفات") && words({{{CF_DIB, "x"}}}) == T(L"A picture", L"صورة") && words({}) == T(L"Something", L"إشي");
    return ok && same(text(L"a"), text(L"a")) && !same(text(L"a"), text(L"b")) && weight(text(L"ab")) == 6;
}
#ifdef BARQ_PROF
void test_line(int l) { // 1 on or off, 2 the keys, 3 again, 0 what there is
    if (l == 1) line_flip();
    if (l == 2) line_key(HK_V);
    if (l == 3) line_again();
    if (l) return;
    string o = utf8(fmt(L"on %d next %d of %d\n", on_, (int)next_, (int)things.size()));
    for (auto& t : things) o += utf8(t.says) + " (" + std::to_string(t.box.v.size()) + ")\n";
    write_file(data_dir() + L"\\line.txt", o);
}
#endif
