// The text of the clipboard without colours, sizes and links, into the window in front. For a moment the
// clipboard holds only the text; as soon as the program has taken it, what was there before comes back.
#include "core.h"

static constexpr UINT_PTR T_KEYS = 223, T_BACK = 224;
bool plain_key_free = true;

namespace { struct Piece { UINT f; string b; }; }
static vector<Piece> before; // what was in the clipboard
static bool ours = false;
static wstring lent;         // the text that lies there for a moment
static ULONGLONG put_at = 0, read_at = 0;
static HWND owner = nullptr; // it says when the text is taken

static UINT reg(const wchar_t* n) { return RegisterClipboardFormatW(n); }
static bool can_copy(UINT f) { // plain memory that means the same afterwards; handles and links into another program do not
    if (f == CF_TEXT || f == CF_OEMTEXT || f == CF_UNICODETEXT || f == CF_LOCALE || f == CF_DIB || f == CF_DIBV5 || f == CF_HDROP) return true;
    if (f < 0xC000) return false;
    wchar_t n[128]{};
    GetClipboardFormatNameW(f, n, 128);
    for (const wchar_t* k : {L"HTML Format", L"Rich Text Format", L"Rich Text Format Without Objects", L"PNG", L"JFIF", L"GIF", L"Csv", L"XML Spreadsheet", L"Preferred DropEffect", L"UniformResourceLocatorW", L"UniformResourceLocator",
                             L"Chromium internal source URL", L"Chromium internal source RFH token", L"Chromium Web Custom MIME Data Format", L"chromium/x-renderer-taint", L"WebKit Smart Paste Format", L"text/html", L"text/_moz_htmlcontext", L"text/_moz_htmlinfo",
                             L"ExcludeClipboardContentFromMonitorProcessing", L"Clipboard Viewer Ignore", L"CanIncludeInClipboardHistory", L"CanUploadToCloudClipboard"}) if (!wcscmp(n, k)) return true;
    return false;
}
static bool grab(vector<Piece>& o) { // the clipboard is open. False: too much of it, or nothing that can come back
    size_t all = 0;
    o.clear();
    for (UINT f = 0; (f = EnumClipboardFormats(f));) {
        if (!can_copy(f)) continue;
        HANDLE h = GetClipboardData(f);
        size_t n = h ? GlobalSize(h) : 0;
        if (!n) continue;
        if ((all += n) > 48u << 20) return o.clear(), false;
        if (auto* p = (const char*)GlobalLock(h)) o.push_back({f, string(p, n)}), GlobalUnlock(h);
    }
    return !o.empty();
}
static void give(UINT f, const void* p, size_t n) {
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, std::max<size_t>(n, 1));
    if (!g) return;
    if (void* q = GlobalLock(g)) memcpy(q, p, n), GlobalUnlock(g);
    if (!SetClipboardData(f, g)) GlobalFree(g);
}
static void not_for_history() { // neither Win+V nor other collectors shall keep the moment in between
    DWORD no = 0;
    give(reg(L"ExcludeClipboardContentFromMonitorProcessing"), &no, 4), give(reg(L"CanIncludeInClipboardHistory"), &no, 4), give(reg(L"CanUploadToCloudClipboard"), &no, 4);
}
static bool open_clip(HWND h) { for (int i = 0; i < 8; ++i) { if (OpenClipboard(h)) return true; Sleep(8); } return false; }
static wstring tidy(const wstring& t) { // one kind of line end, no hard spaces
    wstring o;
    for (size_t i = 0; i < t.size(); ++i) {
        wchar_t c = t[i];
        if (c == L'\r') { if (i + 1 < t.size() && t[i + 1] == L'\n') ++i; o += L"\r\n"; }
        else if (c == L'\n' || c == 0x2028 || c == 0x2029) o += L"\r\n";
        else if (c == 0xa0 || c == 0x202f) o += L' ';
        else if (c == 0xad || c == 0xfeff || c == 0xfffc) continue; // soft hyphens, marks and the place of a picture
        else o += c;
    }
    return o;
}
static void put_back() {
    KillTimer(host, T_BACK);
    if (!ours) return;
    if (!open_clip(owner)) { if (GetTickCount64() - put_at < 6000) SetTimer(host, T_BACK, 200, [](HWND, UINT, UINT_PTR, DWORD) { put_back(); }); return; }
    if (GetClipboardOwner() == owner) { // nobody copied something new
        ours = false, EmptyClipboard();
        DWORD no = 0;
        bool marked = false;
        UINT mark = reg(L"CanIncludeInClipboardHistory");
        for (auto& p : before) give(p.f, p.b.data(), p.b.size()), marked |= p.f == mark;
        if (!marked && !before.empty()) give(mark, &no, 4); // it is in the history already
    }
    CloseClipboard();
    ours = false, before.clear(), before.shrink_to_fit(), lent.clear();
}
static LRESULT CALLBACK owner_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_RENDERFORMAT && w == CF_UNICODETEXT) { read_at = GetTickCount64(), give(CF_UNICODETEXT, lent.c_str(), (lent.size() + 1) * 2); return 0; }
    if (m == WM_DESTROYCLIPBOARD) { if (ours) ours = false, before.clear(), lent.clear(), KillTimer(host, T_BACK); return 0; } // somebody copied: that counts now
    return DefWindowProcW(h, m, w, l);
}
static void press() { // once the fingers are off the shortcut: Ctrl+V with Alt held is something else
    SetTimer(host, T_KEYS, 20, [](HWND h, UINT, UINT_PTR i, DWORD) {
        static int n = 0;
        bool held = false;
#ifndef BARQ_PROF
        for (int k : {VK_CONTROL, VK_MENU, VK_SHIFT, VK_LWIN, VK_RWIN, (int)'V'}) held |= (GetAsyncKeyState(k) & 0x8000) != 0;
#endif
        if (held && ++n < 100) return;
        KillTimer(h, i), n = 0;
        if (held) { if (ours) put_back(); return; } // held for two seconds: given up
        put_at = GetTickCount64(), read_at = 0;
#ifdef BARQ_PROF
        if (wstring t = cfg.s("plain.to"); !t.empty()) PostMessageW((HWND)_wtoi64(t.c_str()), WM_PASTE, 0, 0); // for tests: no keys, only this window
#else
        send_keys({VK_CONTROL, 'V'});
#endif
        if (ours) SetTimer(host, T_BACK, 50, [](HWND, UINT, UINT_PTR, DWORD) {
            ULONGLONG now = GetTickCount64();
            if ((read_at && now - read_at > 300) || now - put_at > 2500) put_back();
        });
    });
}
// The text alone lies in the clipboard until it is taken. False: better not, then nothing has changed.
static vector<Piece> held;    // from before something else was copied for a moment (twist.cpp)
static bool holding = false;
static bool lend(const wstring& t) {
    if (!owner) {
        WNDCLASSW c{};
        c.lpfnWndProc = owner_proc, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"BarqPlain";
        RegisterClassW(&c), owner = CreateWindowExW(0, L"BarqPlain", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, c.hInstance, nullptr);
    }
    if (ours) put_back();
    if (ours || !open_clip(owner)) return false;
    if (holding) before = std::move(held), held.clear(), holding = false;
    else if (bool had = CountClipboardFormats() > 0, ok = grab(before); had && !ok) return CloseClipboard(), false; // it could not come back
    lent = t;
    EmptyClipboard();
    ours = true;
    SetClipboardData(CF_UNICODETEXT, nullptr); // handed over when somebody asks for it
    not_for_history(), CloseClipboard();
    return true;
}
static void no(const wchar_t* why) { note_say({L"", 0xE8C8, T(L"Paste plain text", L"الصق نص عادي"), why, {0, 0, 0, 0}, true}, 2600); }
void plain_key() {
    wstring t;
    bool only = true;
    if (!open_clip(host)) return;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (auto* p = (const wchar_t*)GlobalLock(h)) t.assign(p, wcsnlen(p, GlobalSize(h) / 2)), GlobalUnlock(h);
    for (UINT f = 0; (f = EnumClipboardFormats(f));) only &= f == CF_TEXT || f == CF_OEMTEXT || f == CF_UNICODETEXT || f == CF_LOCALE;
    CloseClipboard();
    if (t.empty()) return no(T(L"There is no text in the clipboard", L"ما في نص بالحافظة"));
    wstring n = tidy(t);
    if (!only || n != t) if (!lend(n)) return no(T(L"The clipboard holds something that could not come back, so it was left alone", L"بالحافظة إشي ما بيرجع بعدها، فتركناه زي ما هو"));
    press();
}
bool clip_box(ClipBox& o, bool& secret) { // all of the clipboard that can be put back later. secret: a password manager has marked it
    if (ours || !open_clip(host)) return false;
    secret = IsClipboardFormatAvailable(reg(L"ExcludeClipboardContentFromMonitorProcessing")) || IsClipboardFormatAvailable(reg(L"Clipboard Viewer Ignore"));
    bool may = !secret;
    if (HANDLE h = GetClipboardData(reg(L"CanIncludeInClipboardHistory"))) if (auto* p = (const DWORD*)GlobalLock(h)) may &= *p != 0, GlobalUnlock(h);
    vector<Piece> v;
    if (may) may = grab(v);
    CloseClipboard();
    o.v.clear();
    for (auto& p : v) o.v.push_back({p.f, std::move(p.b)});
    return may;
}
bool clip_put(const ClipBox& b) {
    if (ours) put_back();
    if (ours || !open_clip(host)) return false;
    EmptyClipboard();
    for (auto& [f, d] : b.v) give(f, d.data(), d.size());
    if (DWORD no = 0; true) give(reg(L"CanIncludeInClipboardHistory"), &no, 4); // it is in the history already
    return CloseClipboard(), true;
}
bool plain_hold() {
    if (ours) put_back();
    if (ours || !open_clip(host)) return false;
    bool had = CountClipboardFormats() > 0, ok = grab(held);
    CloseClipboard();
    return holding = !had || ok;
}
void plain_unhold() {
    if (!holding) return;
    holding = false;
    if (open_clip(host)) {
        EmptyClipboard();
        for (auto& p : held) give(p.f, p.b.data(), p.b.size());
        if (DWORD no = 0; !held.empty() && std::none_of(held.begin(), held.end(), [](auto& p) { return p.f == reg(L"CanIncludeInClipboardHistory"); })) give(reg(L"CanIncludeInClipboardHistory"), &no, 4);
        CloseClipboard();
    }
    held.clear(), held.shrink_to_fit();
}
bool plain_swap(const wstring& t) { return lend(t) && (press(), true); }
void plain_text(const wstring& t) {
    if (!lend(tidy(t))) { clip_use(t, true); return; } // as a click on it does
    if (fg) activate(fg);
    press();
}
void plain_sync() {
    UnregisterHotKey(host, 220);
    if (try_mode || demo || !cfg.b("plain.key", true)) { plain_key_free = true; return; }
    plain_key_free = RegisterHotKey(host, 220, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'V');
}
void plain_rows(Surface& u, Rows& s) {
    s.sw(T(L"Paste as plain text: Ctrl+Alt+V", L"الصق كنص عادي: Ctrl+Alt+V"), T(L"Without colours, sizes and links. What you copied stays as it was", L"بدون ألوان وأحجام وروابط. واللي نسخته بضل زي ما هو"), "plain.key", true);
    if (!plain_key_free) u.text(T(L"Another program has this shortcut", L"في برنامج ثاني ماخذ هالاختصار"), {s.x + 4, s.y, s.w, 22}, 12.5f, rgb(0xf5a524)), s.y += 28;
}
#ifdef BARQ_PROF
void test_plain(int n) { if (n == 1) plain_key(); if (n == 2) plain_text(L"one from the panel"); }
#endif

void plain_end() { put_back(); }
bool selftest_plain() {
    bool ok = tidy(L"a\u00a0b\nc\r\nd\re\u2028f\u00ad\ufeffg") == L"a b\r\nc\r\nd\r\ne\r\nfg" && tidy(L"") == L"" && tidy(L"سلام\r\n") == L"سلام\r\n";
    ok &= can_copy(CF_UNICODETEXT) && can_copy(CF_DIB) && can_copy(reg(L"HTML Format")) && can_copy(reg(L"Rich Text Format"));
    return ok && !can_copy(CF_BITMAP) && !can_copy(CF_ENHMETAFILE) && !can_copy(CF_METAFILEPICT) && !can_copy(CF_OWNERDISPLAY) && !can_copy(reg(L"Embed Source")) && !can_copy(reg(L"DataObject")) && !can_copy(0x0201) && !can_copy(0x0301);
}
