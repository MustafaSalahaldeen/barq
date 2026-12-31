// What the windows for files have in common: the frame, a list one can scroll, files that are dropped or chosen.
#pragma once
#include "core.h"
#include <shobjidl.h>

struct FileWin : Window {
    float scroll = 0, most = 0;
    Rc r, list;
    FileWin() { focusable = true, rtl = ar; }
    virtual void files(vector<wstring>) {}
    void open_as(int w, int h_, const wchar_t* title, bool takes) { start(w, h_, title); if (takes) DragAcceptFiles(h, TRUE); }
    bool key(WPARAM k) override {
        if (k != VK_ESCAPE) return false;
        if (focus) focus = nullptr; else hide(true);
        return true;
    }
    void wheel(int d) override { scroll = std::clamp(scroll - d * 88.f, 0.f, most); }
    LRESULT message(UINT m, WPARAM w, LPARAM l, bool& done) override {
        if (m != WM_DROPFILES) return Window::message(m, w, l, done);
        vector<wstring> v;
        auto d = (HDROP)w;
        for (UINT i = 0, n = DragQueryFileW(d, 0xffffffff, nullptr, 0); i < n; ++i) {
            wstring s_(DragQueryFileW(d, i, nullptr, 0) + 1, 0);
            DragQueryFileW(d, i, s_.data(), (UINT)s_.size()), s_.pop_back(), v.push_back(s_);
        }
        DragFinish(d), done = true, files(v), touch();
        return 0;
    }
    void face(wchar_t ic, const wchar_t* name, const wstring& sub) {
        const float M = 18;
        r = Rc{0, 0, W(), H()}.in(M);
        shadow(r, 26 * th.radius, M, .10f), glass(r, 26 * th.radius, .45f);
        hit(id("back"), r, [this](const Ev&) { focus = nullptr; });
        hit(id("drag"), {r.x, r.y, r.w, 66}, [this](const Ev&) { drag(); }, DOWN);
        Rc lg{r.x + 22, r.y + 18, 34, 34};
        fill(lg, 11 * th.radius, th.accent), glyph(ic, lg, 18, th.on_accent);
        text(name, {r.x + 68, r.y + 13, r.w - 130, 26}, 18, th.text, LEFT, 700), text(sub, {r.x + 68, r.y + 38, r.w - 130, 20}, 12.5f, th.dim);
        iconbtn(id("x"), {r.r() - 50, r.y + 18, 34, 34}, 0xE711, [this] { hide(true); }, L"", 12);
    }
    void rows(Rc at, size_t n, float rh, const std::function<void(size_t, Rc)>& f) { // only what can be seen is painted
        list = at, most = std::max(0.f, n * rh - at.h), scroll = std::min(scroll, most);
        size_t from = hits.size();
        clip(at);
        float y = to(id("scroll"), scroll, 24);
        for (size_t i = (size_t)std::max(0.f, y / rh); i < n && i * rh - y < at.h; ++i) f(i, {at.x, at.y + i * rh - y, at.w, rh});
        unclip(), trim_hits(from, at);
        if (most > 0) {
            float hh = std::max(24.f, at.h * at.h / (at.h + most));
            fill({r.r() - 12, at.y + (at.h - hh) * std::min(1.f, y / most), 4, hh}, 2, th.fill2);
        }
    }
};
// The dialog of Windows. more: several files, otherwise one folder.
vector<wstring> files_ask(HWND h, bool more, const COMDLG_FILTERSPEC* only = nullptr);
vector<wstring> files_inside(const vector<wstring>& v, size_t most); // a folder stands for the files right in it
inline wstring name_of(const wstring& p) { return shelf_name(p); }
inline wstring dir_of(const wstring& p) { auto i = p.find_last_of(L'\\'); return i == wstring::npos ? L"" : p.substr(0, i); }
inline wstring ltr(const wstring& s) { return L"\u200E" + s + (ar ? L"\u200E\u200F" : L"\u200E"); } // names and paths inside Arabic text; a number after it belongs to the Arabic again
inline wstring sz(double b) { return ltr(size_text(b)); } // or it reads "KB 57"
void split_name(const wstring& n, wstring& stem, wstring& ext);           // ext with its point
