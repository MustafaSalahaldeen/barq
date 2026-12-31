// Folders in the dock: a click shows what is in them, right above the dock. They are kept among the pinned programs.
#include "filewin.h"
#include <ole2.h>

bool dockdir_is(const App& a) { return a.key.rfind(L"dir:", 0) == 0; }
void dockdir_pin(const wstring& dir) {
    wstring d = dir;
    while (d.size() > 3 && d.back() == L'\\') d.pop_back();
    if (!PathIsDirectoryW(d.c_str()) || pinned(L"dir:" + lower(d))) return;
    pin({name_of(d), d, L"", L"dir:" + lower(d), lower(name_of(d))}, true), shell_update(true), settings_touch();
}
void dockdir_ask(HWND h) { for (auto& d : files_ask(h, false)) dockdir_pin(d); }

// ================================================================ dropped onto the dock
struct DockBasket : IDropTarget {
    LONG n = 1;
    Surface* dock;
    bool fits = false;
    explicit DockBasket(Surface* d) : dock(d) {}
    STDMETHODIMP QueryInterface(REFIID i, void** o) override {
        if (i != IID_IUnknown && i != IID_IDropTarget) return *o = nullptr, E_NOINTERFACE;
        return *o = (IDropTarget*)this, AddRef(), S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return ++n; }
    STDMETHODIMP_(ULONG) Release() override { ULONG r = --n; if (!r) delete this; return r; }
    static vector<wstring> dirs(IDataObject* d) { // only if there is nothing but folders
        vector<wstring> o;
        FORMATETC f{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        STGMEDIUM m{};
        if (!d || FAILED(d->GetData(&f, &m))) return o;
        auto h = (HDROP)m.hGlobal;
        UINT c = DragQueryFileW(h, 0xffffffff, nullptr, 0);
        for (UINT i = 0; i < c && c <= 8; ++i) {
            wstring s(DragQueryFileW(h, i, nullptr, 0) + 1, 0);
            DragQueryFileW(h, i, s.data(), (UINT)s.size()), s.pop_back();
            if (!PathIsDirectoryW(s.c_str())) { o.clear(); break; }
            o.push_back(s);
        }
        ReleaseStgMedium(&m);
        return o;
    }
    // Only a link is offered: nothing is moved or copied, and the program it comes from must not think so.
    DWORD how(DWORD may) const { return !fits ? DROPEFFECT_NONE : may & DROPEFFECT_LINK ? DROPEFFECT_LINK : may & DROPEFFECT_COPY ? DROPEFFECT_COPY : DROPEFFECT_NONE; }
    STDMETHODIMP DragEnter(IDataObject* d, DWORD, POINTL p, DWORD* e) override {
        fits = cfg.b("dock.folders", true) && !dirs(d).empty();
        if (fits) tip_show(T(L"Keep this folder in the dock", L"خلّي هالمجلد بالدوك"), {p.x - 10, dock->py + dock->ph - (int)((cfg.f("dock.size", 44) + 30) * dock->s), p.x + 10, dock->py + dock->ph}, true);
        return *e = how(*e), S_OK;
    }
    STDMETHODIMP DragOver(DWORD, POINTL, DWORD* e) override { return *e = how(*e), S_OK; }
    STDMETHODIMP DragLeave() override { return tip_hide(), S_OK; }
    STDMETHODIMP Drop(IDataObject* d, DWORD, POINTL, DWORD* e) override {
        *e = how(*e), tip_hide();
        if (*e != DROPEFFECT_NONE) for (auto& s : dirs(d)) dockdir_pin(s);
        return S_OK;
    }
};
void dockdir_take(Surface* s) {
    static bool ole = SUCCEEDED(OleInitialize(nullptr));
    if (!ole || demo) return;
    auto* b = new DockBasket(s);
    RegisterDragDrop(s->h, b), b->Release();
}
void dockdir_leave(Surface* s) { if (s->h && !demo) RevokeDragDrop(s->h); }

// ================================================================ what is in it
struct Entry { wstring name; bool dir; ULONGLONG when; double size; };
static const size_t MOST = 600;
static vector<Entry> inside(const wstring& dir, bool newest, int& more) {
    vector<Entry> v;
    more = 0;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return more = -1, v;
    do {
        if (f.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM) || !wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        v.push_back({f.cFileName, (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, (ULONGLONG)f.ftLastWriteTime.dwHighDateTime << 32 | f.ftLastWriteTime.dwLowDateTime, (double)((ULONGLONG)f.nFileSizeHigh << 32 | f.nFileSizeLow)});
    } while (FindNextFileW(h, &f));
    FindClose(h);
    std::sort(v.begin(), v.end(), [&](auto& a, auto& b) {
        if (newest && a.when != b.when) return a.when > b.when;
        if (!newest && a.dir != b.dir) return a.dir;
        return StrCmpLogicalW(a.name.c_str(), b.name.c_str()) < 0;
    });
    if (v.size() > MOST) more = (int)(v.size() - MOST), v.resize(MOST);
    return v;
}
struct DirPanel : Surface {
    static constexpr float M = 20;
    wstring root, at;
    RECT anchor{};
    vector<Entry> v;
    int more = 0;
    bool busy = true;
    float scroll = 0, most = 0, down_x = 0, down_y = 0;
    static inline unsigned job = 0; // never the same again, not even for the next panel
    DirPanel() { panel = focusable = true, rtl = ar; }
    void closed() override;
    static bool listed() { return cfg.b("dock.dirlist", false); }
    static bool newest() { return cfg.b("dock.dirnew", false); }
    void wheel(int d) override { scroll = std::clamp(scroll - d * 80.f, 0.f, most); }
    bool key(WPARAM k) override { if (k == VK_BACK && at != root) return go(dir_of(at)), true; return false; }
    void put() {
        int rows = listed() ? (int)v.size() : ((int)v.size() + 4) / 5;
        float cell = listed() ? 36.f : 92.f, h_ = 62 + 14 + std::max(cell, std::min(rows * cell, listed() ? 432.f : 414.f)) + (more > 0 ? 24 : 0);
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(mon, &mi);
        RECT& q = mi.rcMonitor;
        h_ = std::min(h_, (anchor.top - q.top) / s - 20);
        int w_ = (int)((470 + 2 * M) * s), hh = (int)((h_ + 2 * M) * s), e = (int)((M - 8) * s);
        int x = std::clamp((int)(anchor.left + anchor.right - w_) / 2, (int)q.left - e, std::max((int)q.left - e, (int)q.right - w_ + e));
        place(x, anchor.top - hh + e, w_, hh);
    }
    void go(const wstring& d);
    void open_it(const wstring& p) { hide(true), run(p); }
    wstring path(const Entry& e) const { return at + (at.ends_with(L'\\') ? L"" : L"\\") + e.name; }
    void item(uint64_t k, Rc c, const Entry& e) {
        wstring p = path(e);
        wstring tip = e.dir ? e.name : e.name + L"  ·  " + sz(e.size);
        hit(k, c, [this, p, dir = e.dir](const Ev& ev) {
            if (ev.kind == DOWN) { down_x = ev.x, down_y = ev.y; return; }
            if (ev.kind == DRAG) { // far enough: it goes along with the mouse
                if (std::abs(ev.x - down_x) + std::abs(ev.y - down_y) < 8) return;
                held = 0, files_drag(h, {p}, [] { extern void dockdir_again(); dockdir_again(); });
                return;
            }
            if (ev.kind == RCLICK) { hide(true), run(L"explorer.exe", L"/select,\"" + p + L"\""); return; }
            if (ev.kind == CLICK) { if (dir) go(p); else open_it(p); }
        }, CLICK | DOWN | DRAG | RCLICK, tip);
    }
    void paint() override {
        Rc r = Rc{0, 0, W(), H()}.in(M);
        shadow(r, 24 * th.radius, M, .10f), glass(r, 24 * th.radius, .22f), hit(id("ddback"), r, nullptr);
        float x = r.x + 14;
        if (at != root) iconbtn(id("ddup"), {x, r.y + 14, 32, 32}, rtl ? 0xE72A : 0xE72B, [this] { go(dir_of(at)); }, T(L"Back", L"رجوع"), 13), x += 38;
        else if (auto* p = icon(root)) img(p, {x + 4, r.y + 18, 24, 24}), x += 38;
        else x += 6;
        text(name_of(at), {x, r.y + 14, r.r() - x - 128, 32}, 16, th.text, LEFT, 650);
        float bx = r.r() - 12;
        iconbtn(id("ddopen"), {bx -= 34, r.y + 14, 32, 32}, 0xE838, [this] { open_it(at); }, T(L"Open in Explorer", L"افتحه بالملفات"), 14);
        iconbtn(id("ddview"), {bx -= 36, r.y + 14, 32, 32}, listed() ? 0xF0E2 : 0xE8FD, [this] { cfg.keep("dock.dirlist", listed() ? L"0" : L"1"), scroll = 0, put(); }, listed() ? T(L"As icons", L"أيقونات") : T(L"As a list", L"قائمة"), 14);
        iconbtn(id("ddsort"), {bx -= 36, r.y + 14, 32, 32}, newest() ? 0xE823 : 0xE8CB, [this] { cfg.keep("dock.dirnew", newest() ? L"0" : L"1"), go(at); }, newest() ? T(L"The newest first. Click: by name", L"الأجدد أول. اكبس: حسب الاسم") : T(L"By name. Click: the newest first", L"حسب الاسم. اكبس: الأجدد أول"), 14);
        Rc b{r.x + 10, r.y + 58, r.w - 20, r.h - 58 - 14 - (more > 0 ? 24 : 0)};
        if (v.empty()) text(busy ? L"" : more < 0 ? T(L"The folder is not there", L"المجلد مش موجود") : T(L"Empty", L"فاضي"), b, 13.5f, th.dim, CENTER);
        bool l = listed();
        int cols = l ? 1 : 5;
        float ch = l ? 36.f : 92.f, cw = b.w / cols;
        most = std::max(0.f, ((int)v.size() + cols - 1) / cols * ch - b.h), scroll = std::min(scroll, most);
        size_t from = hits.size();
        clip(b);
        float y0 = to(id("scroll"), scroll, 24);
        for (size_t i = (size_t)(y0 / ch) * cols; i < v.size(); ++i) {
            Rc c{b.x + (i % cols) * cw, b.y + (i / cols) * ch - y0, cw, ch};
            if (c.y > b.b()) break;
            auto& e = v[i];
            wstring p = path(e);
            uint64_t k = idw("dd", e.name);
            c = c.in(2);
            fill(c, 12 * th.radius, fade(th.fill2, hov(k)));
            Rc q = l ? Rc{c.x + 8, c.cy() - 11, 22, 22} : Rc{c.cx() - 20, c.y + 7, 40, 40};
            if (auto* g = icon(p)) img(g, q);
            else glyph(e.dir ? 0xE8B7 : 0xE8A5, q, l ? 16.f : 26.f, th.dim);
            if (l) {
                text(e.name, {c.x + 40, c.y, c.w - 40 - 96, c.h - 1}, 13, th.text, LEFT, 500);
                if (e.dir) glyph(rtl ? 0xE76B : 0xE76C, {c.r() - 26, c.y, 18, c.h}, 10, th.dim);
                else text(sz(e.size), {c.r() - 92, c.y, 82, c.h - 1}, 12, th.dim, RIGHT);
            } else text(e.name, {c.x + 3, c.y + 50, c.w - 6, 34}, 11.5f, th.text, CENTER, 500, TF_WRAP | TF_TOP);
            item(k, c, e);
        }
        unclip(), trim_hits(from, b);
        if (more > 0) text(fmt(T(L"and %d more in Explorer", L"وكمان %d بالملفات"), more), {r.x, r.b() - 30, r.w, 20}, 12, th.dim, CENTER);
        if (most > 0) {
            float hh = std::max(24.f, b.h * b.h / (b.h + most));
            fill({r.r() - 8, b.y + (b.h - hh) * std::min(1.f, y0 / most), 4, hh}, 2, th.fill2);
        }
    }
};
static DirPanel* box = nullptr;
void DirPanel::closed() { dead = true; if (box == this) box = nullptr; icons_trim(); }
void DirPanel::go(const wstring& d) {
    bool same = at == d;
    at = d, busy = true, ++job;
    if (!same) scroll = 0, set_to(id("scroll"), 0);
    bg([this, d, j = job, n = newest()] {
        int m = 0;
        auto f = inside(d, n, m);
        ui([this, f, m, j] {
            if (box != this || job != j) return;
            v = f, more = m, busy = false, put(), touch();
            if (!shown && !closing) show(true), activate(h);
        });
    });
}
void dockdir_again() { if (box) box->go(box->at); } // something was taken out
void dockdir_open(const App& a, RECT anchor, HMONITOR m) {
    bool same = box && box->root == a.target && box->shown && !box->closing;
    if (box) box->hide(true), box = nullptr;
    if (same) return;
    panels_close(), tip_hide();
    box = new DirPanel;
    box->root = a.target, box->mon = m, box->s = dpi_of(m), box->anchor = anchor;
    box->create(true), box->go(a.target);
}

bool selftest_dockdirs() {
    wstring d = data_dir() + L"\\dd";
    SHCreateDirectoryExW(nullptr, (d + L"\\Zoo").c_str(), nullptr);
    write_file(d + L"\\a10.txt", "x"), write_file(d + L"\\a9.txt", "xy"), write_file(d + L"\\hid", "x"), SetFileAttributesW((d + L"\\hid").c_str(), FILE_ATTRIBUTE_HIDDEN);
    int more = 0, gone = 0;
    auto v = inside(d, false, more);
    bool ok = v.size() == 3 && v[0].name == L"Zoo" && v[0].dir && v[1].name == L"a9.txt" && v[1].size == 2 && v[2].name == L"a10.txt" && !more;
    ok &= inside(d + L"\\none", false, gone).empty() && gone == -1;
    ok &= dockdir_is({L"x", L"C:\\x", L"", L"dir:c:\\x", L""}) && !dockdir_is({L"x", L"C:\\x.exe", L"", L"c:\\x.exe", L""});
    SetFileAttributesW((d + L"\\hid").c_str(), FILE_ATTRIBUTE_NORMAL);
    for (auto* n : {L"\\a10.txt", L"\\a9.txt", L"\\hid"}) DeleteFileW((d + n).c_str());
    RemoveDirectoryW((d + L"\\Zoo").c_str()), RemoveDirectoryW(d.c_str());
    return ok;
}
#ifdef BARQ_PROF
void test_dockdirs() { // drops what type.txt names, as if it had been dragged here
    wstring p = trim(wide(read_file(data_dir() + L"\\type.txt")));
    ComPtr<IShellItem> it;
    ComPtr<IDataObject> d;
    if (FAILED(SHCreateItemFromParsingName(p.c_str(), nullptr, IID_PPV_ARGS(&it))) || FAILED(it->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&d)))) return;
    for (auto* s : surfaces) if (s->shown) {
        auto* b = new DockBasket(s);
        DWORD e = DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK;
        b->DragEnter(d.Get(), 0, {0, 0}, &e);
        write_file(data_dir() + L"\\drop.txt", std::to_string(e));
        e = DROPEFFECT_COPY | DROPEFFECT_LINK, b->Drop(d.Get(), 0, {0, 0}, &e), b->Release();
        break;
    }
}
#endif
