// The space bar shows the file that is selected in Explorer or on the desktop, large. Space or Esc closes it, the arrows go on to the next one.
// The key is taken only while the list of files has the focus: in a name, the address or the search it stays a space.
#include "filewin.h"
#include <atomic>
#include <exdisp.h>
#include <servprov.h>
#include <shdispid.h>
#include <thread>

bool pic_load(const wstring& in, UINT side, vector<uint32_t>& px, UINT& w, UINT& h, UINT& fw, UINT& fh); // filetools.cpp
static void peek_ask(HWND top, int by);

// ================================================================ the key
static bool is_class(HWND h, std::initializer_list<const wchar_t*> names) {
    wchar_t c[64]{};
    GetClassNameW(h, c, 64);
    return std::any_of(names.begin(), names.end(), [&](auto n) { return !wcscmp(c, n); });
}
bool peek_list(HWND focus) { // the files themselves, and nothing one can type into
    return focus && is_class(focus, {L"DirectUIHWND", L"SysListView32"}) && is_class(GetParent(focus), {L"SHELLDLL_DefView"});
}
static HWND explorer_front() {
    HWND f = GetForegroundWindow();
    if (!f || !is_class(f, {L"CabinetWClass", L"ExploreWClass", L"Progman", L"WorkerW"})) return nullptr;
    GUITHREADINFO g{sizeof g};
    return GetGUIThreadInfo(GetWindowThreadProcessId(f, nullptr), &g) && !g.hwndCaret && peek_list(g.hwndFocus) ? f : nullptr;
}
bool peekfile_key(DWORD vk, bool down) {
    static bool held, ate;
    static ULONGLONG typed; // when another key was pressed, not which one
    if (vk != VK_SPACE) {
        if (down && ((vk >= '0' && vk <= 'Z') || vk >= VK_OEM_1)) typed = GetTickCount64();
        return false;
    }
    if (!down) { bool a = ate; held = ate = false; return a; }
    if (held) return ate; // it repeats
    held = true, ate = false;
    for (int k : {VK_CONTROL, VK_SHIFT, VK_MENU, VK_LWIN, VK_RWIN}) if (GetAsyncKeyState(k) < 0) return false;
    if (GetTickCount64() - typed < 1200) return false; // somebody types a name to jump to it: "my film"
    HWND f = explorer_front();
    if (!f) return false;
    ui([f] { peek_ask(f, 0); });
    return ate = true;
}

// ================================================================ asking Explorer
static ComPtr<IFolderView> view_of(HWND top) {
    ComPtr<IShellWindows> all;
    ComPtr<IFolderView> v;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&all)))) return v;
    auto of = [](IUnknown* d, HWND tab) {
        ComPtr<IServiceProvider> sp;
        ComPtr<IShellBrowser> b;
        ComPtr<IShellView> s;
        ComPtr<IFolderView> o;
        HWND w = nullptr;
        if (d && SUCCEEDED(d->QueryInterface(IID_PPV_ARGS(&sp))) && SUCCEEDED(sp->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&b))) && (!tab || (SUCCEEDED(b->GetWindow(&w)) && w == tab)) && SUCCEEDED(b->QueryActiveShellView(&s))) s.As(&o);
        return o;
    };
    if (is_class(top, {L"Progman", L"WorkerW"})) {
        VARIANT where{}, none{};
        where.vt = VT_I4, where.lVal = CSIDL_DESKTOP;
        long h = 0;
        ComPtr<IDispatch> d;
        if (all->FindWindowSW(&where, &none, SWC_DESKTOP, &h, SWFO_NEEDDISPATCH, &d) == S_OK) v = of(d.Get(), nullptr);
        return v;
    }
    HWND tab = FindWindowExW(top, nullptr, L"ShellTabWindowClass", nullptr); // the tab in front comes first
    long n = 0;
    all->get_Count(&n);
    for (long i = 0; i < n && !v; ++i) {
        VARIANT k{};
        k.vt = VT_I4, k.lVal = i;
        ComPtr<IDispatch> d;
        ComPtr<IWebBrowserApp> w;
        SHANDLE_PTR h = 0;
        if (all->Item(k, &d) == S_OK && d && SUCCEEDED(d.As(&w)) && SUCCEEDED(w->get_HWND(&h)) && (HWND)h == top) v = of(d.Get(), tab);
    }
    return v;
}
static wstring item_path(IFolderView* v, int i) {
    PITEMID_CHILD c = nullptr;
    ComPtr<IShellFolder> f;
    ComPtr<IShellItem> it;
    PWSTR p = nullptr;
    wstring o;
    if (SUCCEEDED(v->GetFolder(IID_PPV_ARGS(&f))) && SUCCEEDED(v->Item(i, &c)) && SUCCEEDED(SHCreateItemWithParent(nullptr, f.Get(), c, IID_PPV_ARGS(&it))) && SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) o = p;
    CoTaskMemFree(p), CoTaskMemFree(c);
    return o;
}
namespace { struct Spot { wstring path; int at = -1, of = 0; }; }
Spot peek_step(IFolderView* v, int by) { // 0: what is selected, otherwise the one so many further, which is then selected
    Spot s;
    int i = -1;
    ComPtr<IFolderView2> v2;
    int marked = 0;
    if (FAILED(v->ItemCount(SVGIO_SELECTION, &marked)) || !marked || FAILED(v->ItemCount(SVGIO_ALLVIEW, &s.of))) return s;
    if (FAILED(v->QueryInterface(IID_PPV_ARGS(&v2))) || v2->GetSelectedItem(-1, &i) != S_OK) v->GetFocusedItem(&i);
    if (i < 0) return s;
    for (int n = i + by, left = by ? 200 : 1; n >= 0 && n < s.of && left > 0; n += by, --left) {
        wstring p = item_path(v, n);
        if (p.empty()) { if (!by) break; continue; } // something that is no file, like the Recycle Bin
        s.path = p, s.at = n;
        if (by) v->SelectItem(n, SVSI_SELECT | SVSI_DESELECTOTHERS | SVSI_ENSUREVISIBLE | SVSI_FOCUSED);
        break;
    }
    return s;
}

// ================================================================ what a file looks like
enum { LK_PIC, LK_TEXT, LK_THING };
struct Look {
    int kind = LK_THING, pages = 0;
    wstring path, sub;
    bool dir = false, cut = false, cloud = false;
    vector<uint32_t> px; // later given to bmp
    UINT w = 0, h = 0, fw = 0, fh = 0;
    vector<wstring> lines;
    ComPtr<ID2D1Bitmap> bmp;
    double size = 0;
    int items = 0;
    bool counting = false;
};
static bool read_words(const string& b, wstring& o) { // false: it is no text
    auto at = [&](size_t i) { return i < b.size() ? (unsigned char)b[i] : 0; };
    if (b.empty()) return true;
    if (at(0) == 0xff && at(1) == 0xfe) { o.assign((const wchar_t*)(b.data() + 2), (b.size() - 2) / 2); return true; }
    if (at(0) == 0xfe && at(1) == 0xff) { for (size_t i = 2; i + 1 < b.size(); i += 2) o += (wchar_t)(at(i) << 8 | at(i + 1)); return true; }
    size_t odd = 0;
    for (unsigned char c : b) { if (!c) return false; odd += c < 32 && c != '\n' && c != '\r' && c != '\t' && c != '\f' && c != 27; }
    if (odd > b.size() / 50) return false;
    size_t from = at(0) == 0xef && at(1) == 0xbb && at(2) == 0xbf ? 3 : 0, end = b.size();
    size_t lead = end; // the last letter may be cut in half
    for (int i = 0; i < 4 && lead > from; ++i) if ((at(--lead) & 0xc0) != 0x80) break;
    if (int c = at(lead); c >= 0xc0 && lead + (c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : 2) > end) end = lead;
    for (UINT cp : {CP_UTF8, CP_ACP}) {
        int n = MultiByteToWideChar(cp, cp == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0, b.data() + from, (int)(end - from), nullptr, 0);
        if (n <= 0) continue;
        o.resize(n), MultiByteToWideChar(cp, 0, b.data() + from, (int)(end - from), o.data(), n);
        return true;
    }
    return false;
}
static vector<wstring> lines_of(const wstring& t) {
    vector<wstring> v;
    wstring l;
    for (size_t i = 0; i <= t.size() && v.size() < 20000; ++i) {
        wchar_t c = i < t.size() ? t[i] : L'\n';
        if (c == L'\n' || (c == L'\r' && (i + 1 >= t.size() || t[i + 1] != L'\n'))) { v.push_back(l), l.clear(); if (i == t.size()) break; }
        else if (c == L'\t') l.append(4 - l.size() % 4, L' ');
        else if (c >= 32) l += c;
    }
    return v;
}
static vector<wstring> wrapped(const vector<wstring>& in, size_t cols) {
    vector<wstring> o;
    for (auto& l : in) {
        size_t i = 0;
        do {
            size_t n = std::min(cols, l.size() - i);
            if (i + n < l.size()) if (size_t sp = l.rfind(L' ', i + n); sp != wstring::npos && sp > i + cols / 2) n = sp + 1 - i;
            o.push_back(l.substr(i, n)), i += n;
        } while (i < l.size());
    }
    return o;
}
static bool thumb(const wstring& p, bool only_ready, bool dir, Look& k) { // the picture Explorer would show, or the icon
    ComPtr<IShellItemImageFactory> f;
    HBITMAP b = nullptr;
    if (FAILED(SHCreateItemFromParsingName(p.c_str(), nullptr, IID_PPV_ARGS(&f)))) return false;
    if (dir || FAILED(f->GetImage({640, 640}, SIIGBF_THUMBNAILONLY | SIIGBF_BIGGERSIZEOK | (only_ready ? SIIGBF_INCACHEONLY : 0), &b))) f->GetImage({160, 160}, SIIGBF_ICONONLY, &b);
    BITMAP m{};
    if (!b || !GetObjectW(b, sizeof m, &m) || m.bmWidth < 1 || m.bmHeight < 1 || m.bmWidth > 2000 || m.bmHeight > 2000) { if (b) DeleteObject(b); return false; }
    BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), m.bmWidth, -m.bmHeight, 1, 32, BI_RGB}};
    k.w = m.bmWidth, k.h = m.bmHeight, k.px.resize((size_t)k.w * k.h);
    HDC dc = GetDC(nullptr);
    bool ok = GetDIBits(dc, b, 0, k.h, k.px.data(), &bi, DIB_RGB_COLORS) == (int)k.h;
    ReleaseDC(nullptr, dc), DeleteObject(b);
    uint32_t any = 0;
    bool straight = false;
    for (uint32_t q : k.px) { uint32_t a = q >> 24; any |= a; straight |= ((q >> 16) & 255) > a || ((q >> 8) & 255) > a || (q & 255) > a; }
    if (!any) for (auto& q : k.px) q |= 0xff000000; // of a video: without any alpha
    else if (straight) for (auto& q : k.px) { uint32_t a = q >> 24; q = a << 24 | ((q >> 16) & 255) * a / 255 << 16 | ((q >> 8) & 255) * a / 255 << 8 | (q & 255) * a / 255; }
    return ok;
}
static wstring when_text(FILETIME f) {
    SYSTEMTIME u{}, t{};
    wchar_t d[80]{}, h[40]{};
    FileTimeToSystemTime(&f, &u), SystemTimeToTzSpecificLocalTime(nullptr, &u, &t);
    GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &t, L"d MMM yyyy", d, 80, nullptr), GetTimeFormatEx(ar ? L"ar-JO" : L"en-GB", TIME_NOSECONDS, &t, nullptr, h, 40);
    return wstring(d) + L"  " + h;
}
static std::atomic<unsigned> peek_job{0}; // another number: nobody waits for it any more
static void count_dir(const wstring& dir, double& size, int& files, unsigned job, int depth, const std::function<void()>& say) {
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..") || ((f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && IsReparseTagNameSurrogate(f.dwReserved0))) continue;
        if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) size += (double)((ULONGLONG)f.nFileSizeHigh << 32 | f.nFileSizeLow), ++files, say();
        else if (depth < 100 && !(f.dwFileAttributes & FILE_ATTRIBUTE_RECALL_ON_OPEN)) count_dir(dir + L"\\" + f.cFileName, size, files, job, depth + 1, say);
    } while (peek_job == job && FindNextFileW(h, &f));
    FindClose(h);
}
static bool has_ext(const wstring& p, const wchar_t* list) {
    size_t d = p.find_last_of(L'.');
    return d != wstring::npos && p.size() - d < 9 && p.find(L'\\', d) == wstring::npos && wcsstr(list, (L" " + lower(p.substr(d + 1)) + L" ").c_str());
}
Look look_at(const wstring& path) { // on a thread of its own
    Look k;
    k.path = path;
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d)) { k.sub = T(L"The file is not there", L"الملف مش موجود"); return k; }
    k.dir = d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
    k.size = (double)((ULONGLONG)d.nFileSizeHigh << 32 | d.nFileSizeLow);
    k.cloud = (d.dwFileAttributes & (FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_OFFLINE)) != 0;
    wstring when = when_text(d.ftLastWriteTime);
    if (k.dir) { k.counting = true, k.sub = when, thumb(path, true, true, k); return k; }
    k.sub = sz(k.size) + L"  ·  " + when;
    if (k.cloud) { k.sub += T(L"  ·  only in the cloud", L"  ·  بس بالسحابة"), thumb(path, true, false, k); return k; } // reading it would fetch it
    if (has_ext(path, L" jpg jpeg jfif png gif bmp tif tiff webp heic heif avif ico jxr dng ") && pic_load(path, 1600, k.px, k.w, k.h, k.fw, k.fh)) {
        k.kind = LK_PIC, k.sub = ltr(fmt(L"%u × %u", k.fw, k.fh)) + L"  ·  " + k.sub;
        return k;
    }
    if (has_ext(path, L" pdf ")) {
        string png;
        if (pdf_page(path, 1400, png, k.pages)) {
            ComPtr<IWICStream> st;
            ComPtr<IWICBitmapDecoder> de;
            ComPtr<IWICBitmapFrameDecode> f;
            ComPtr<IWICFormatConverter> c;
            if (SUCCEEDED(wic->CreateStream(&st)) && SUCCEEDED(st->InitializeFromMemory((BYTE*)png.data(), (DWORD)png.size())) && SUCCEEDED(wic->CreateDecoderFromStream(st.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &de)) && SUCCEEDED(de->GetFrame(0, &f)) &&
                SUCCEEDED(wic->CreateFormatConverter(&c)) && SUCCEEDED(c->Initialize(f.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) && SUCCEEDED(c->GetSize(&k.w, &k.h)) && k.w <= 4000 && k.h <= 4000) {
                k.px.resize((size_t)k.w * k.h);
                if (SUCCEEDED(c->CopyPixels(nullptr, k.w * 4, (UINT)k.px.size() * 4, (BYTE*)k.px.data()))) { k.kind = LK_PIC, k.sub = (k.pages == 1 ? wstring(T(L"One page", L"صفحة وحدة")) : fmt(T(L"Page 1 of %d", L"صفحة 1 من %d"), k.pages)) + L"  ·  " + k.sub; return k; }
            }
        }
    }
    // text of any kind: it is one if it reads like one
    if (!has_ext(path, L" exe dll zip rar 7z mp4 mkv avi mov wmv webm mp3 m4a wav flac ogg docx xlsx pptx pdf iso msi cab lnk url ")) {
        const DWORD MOST = 256 << 10;
        string b(MOST, 0);
        DWORD n = 0;
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        wstring t;
        if (h != INVALID_HANDLE_VALUE) {
            bool ok = ReadFile(h, b.data(), MOST, &n, nullptr);
            CloseHandle(h), b.resize(n);
            if (ok && read_words(b, t)) {
                k.kind = LK_TEXT, k.lines = lines_of(t), k.cut = k.size > n;
                if (k.cut) k.sub += T(L"  ·  only its beginning", L"  ·  بس أوله");
                return k;
            }
        }
    }
    thumb(path, false, false, k);
    return k;
}

// ================================================================ the window
static float mono_w = 0;
static IDWriteTextFormat* mono(bool right) {
    static ComPtr<IDWriteFactory> dw;
    static ComPtr<IDWriteTextFormat> f[2];
    if (!dw) DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.GetAddressOf());
    if (!f[right]) {
        dw->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13.5f, L"en", &f[right]);
        f[right]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP), f[right]->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, 19, 14); // Arabic comes from another font and must not sit lower
        if (right) f[right]->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
        ComPtr<IDWriteTextLayout> l;
        DWRITE_TEXT_METRICS m{};
        dw->CreateTextLayout(L"0000000000", 10, f[right].Get(), 1000, 100, &l), l->GetMetrics(&m), mono_w = std::max(1.f, m.width / 10);
    }
    return f[right].Get();
}
struct PeekFile : Surface {
    static constexpr float M = 18, ROW = 19;
    HWND top = nullptr;
    Look k;
    Spot spot;
    vector<wstring> rows;
    float scroll = 0, most = 0;
    PeekFile() { panel = focusable = true, rtl = ar; }
    void closed() override;
    void wheel(int d) override { scroll = std::clamp(scroll - d * 3 * ROW, 0.f, most); }
    LRESULT message(UINT m, WPARAM w, LPARAM l, bool& done) override {
        if (m == WM_KEYDOWN && w == VK_SPACE && (l & (1 << 30))) done = true; // still the same press
        return 0;
    }
    bool key(WPARAM w) override {
        float page = std::max(ROW, H() - 2 * M - 120);
        auto to_ = [&](float v) { scroll = std::clamp(v, 0.f, most); return true; };
        switch (w) {
        case VK_SPACE: hide(true); return true;
        case VK_RETURN: { wstring p = k.path; hide(true), run(p); return true; }
        case VK_UP: return most > 0 ? to_(scroll - ROW * 3) : (go(-1), true);
        case VK_DOWN: return most > 0 ? to_(scroll + ROW * 3) : (go(1), true);
        case VK_LEFT: return go(rtl ? 1 : -1), true;
        case VK_RIGHT: return go(rtl ? -1 : 1), true;
        case VK_PRIOR: return to_(scroll - page);
        case VK_NEXT: return to_(scroll + page);
        case VK_HOME: return to_(0);
        case VK_END: return to_(most);
        }
        return false;
    }
    void go(int by) { if (top) peek_ask(top, by); }
    void take(Look&& l) {
        k = std::move(l), rows.clear(), scroll = 0, set_to(id("scroll"), 0);
        if (!k.px.empty()) k.bmp = make_bitmap(k.px.data(), k.w, k.h), vector<uint32_t>().swap(k.px);
        mon = MonitorFromWindow(top ? top : h, MONITOR_DEFAULTTONEAREST), s = dpi_of(mon);
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(mon, &mi);
        RECT& a = mi.rcWork;
        float mw = (a.right - a.left) / s * .82f - 2 * M, mh = (a.bottom - a.top) / s * .86f - 2 * M, w = 620, hh = 400;
        if (k.kind == LK_TEXT) w = std::min(mw, 880.f), hh = std::min(mh, 700.f);
        if (k.kind == LK_PIC) {
            float z = std::min({(mw - 24) / k.w, (mh - 120) / k.h, std::max(1 / s, std::min(2.f, 240.f / std::max(k.w, k.h)))}); // never larger than it is, tiny ones a little
            w = std::max(460.f, k.w * z + 24), hh = std::max(240.f, k.h * z + 120);
        }
        w = std::min(w, mw), hh = std::min(hh, mh);
        int W_ = (int)((w + 2 * M) * s), H_ = (int)((hh + 2 * M) * s);
        place((a.left + a.right - W_) / 2, (a.top + a.bottom - H_) / 2, W_, H_);
        if (!shown) show(true), activate(h);
        touch();
    }
    void paint() override {
        Rc r = Rc{0, 0, W(), H()}.in(M);
        shadow(r, 24 * th.radius, M, .12f), glass(r, 24 * th.radius, .5f), hit(id("pfback"), r, nullptr);
        if (auto* p = icon(k.path)) img(p, {r.x + 16, r.y + 14, 26, 26}); else glyph(k.dir ? 0xE8B7 : 0xE8A5, {r.x + 16, r.y + 14, 26, 26}, 18, th.dim);
        text(name_of(k.path), {r.x + 54, r.y + 11, r.w - 54 - 104, 32}, 15, th.text, LEFT, 650);
        iconbtn(id("pfopen"), {r.r() - 86, r.y + 11, 32, 32}, 0xE8A7, [this] { key(VK_RETURN); }, T(L"Open it (Enter)", L"افتحه (Enter)"), 14);
        iconbtn(id("pfx"), {r.r() - 48, r.y + 11, 32, 32}, 0xE711, [this] { hide(true); }, T(L"Space or Esc", L"المسطرة أو Esc"), 12);
        Rc b{r.x + 12, r.y + 54, r.w - 24, r.h - 54 - 54};
        most = 0;
        if (k.kind == LK_PIC && k.bmp) {
            float z = std::min(b.w / k.w, b.h / k.h);
            Rc q{b.cx() - k.w * z / 2, b.cy() - k.h * z / 2, k.w * z, k.h * z};
            img(k.bmp.Get(), q, k.pages ? 0.f : 10 * th.radius);
        } else if (k.kind == LK_TEXT) {
            fill(b, 14 * th.radius, th.fill), b = b.in(16, 10), mono(false);
            if (rows.empty()) rows = wrapped(k.lines, (size_t)std::max(20.f, b.w / mono_w));
            most = std::max(0.f, rows.size() * ROW - b.h), scroll = std::min(scroll, most);
            float y0 = to(id("scroll"), scroll, 26);
            clip(b);
            pic(b, b.w, [&](Pic& p) { // code reads from left to right, a line that begins in Arabic from the right
                for (size_t i = (size_t)(y0 / ROW); i < rows.size() && i * ROW - y0 < b.h; ++i) {
                    auto& l = rows[i];
                    if (l.empty()) continue;
                    WORD t[64]{};
                    bool right = false;
                    int n = (int)std::min<size_t>(64, l.size());
                    GetStringTypeW(CT_CTYPE2, l.c_str(), n, t);
                    for (int j = 0; j < n; ++j) if (!wcschr(L" -•(\"0123456789.", l[j])) { right = t[j] == C2_RIGHTTOLEFT; break; } // a remark in code stays where the code is
                    p.t->DrawTextW(l.c_str(), (UINT32)l.size(), mono(right), D2D1::RectF(0, i * ROW - y0, b.w, i * ROW - y0 + ROW), p.ink(th.text), D2D1_DRAW_TEXT_OPTIONS_CLIP | D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
                }
            });
            unclip();
            if (rows.size() == 1 && rows[0].empty()) text(T(L"Empty", L"فاضي"), b, 14, th.dim, CENTER);
            if (most > 0) { float hh = std::max(24.f, b.h * b.h / (b.h + most)); fill({r.r() - 9, b.y + (b.h - hh) * std::min(1.f, y0 / most), 4, hh}, 2, th.fill2); }
        } else {
            Rc q = b;
            if (k.dir) q.h -= 70;
            if (k.bmp) {
                float z = std::min({q.w / k.w, q.h / k.h, k.w <= 256 ? 1 / s : 4.f});
                img(k.bmp.Get(), {q.cx() - k.w * z / 2, q.cy() - k.h * z / 2, k.w * z, k.h * z});
            } else glyph(k.dir ? 0xE8B7 : 0xE8A5, q, 72, th.dim);
            if (k.dir) text(sz(k.size) + (k.counting ? L" ..." : L""), {b.x, b.b() - 66, b.w, 34}, 22, th.text, CENTER, 700), text(fmt(k.items == 1 ? T(L"One file", L"ملف واحد") : T(L"%d files, subfolders included", L"\u200F%d ملف مع المجلدات الفرعية"), k.items), {b.x, b.b() - 32, b.w, 22}, 13, th.dim, CENTER);
        }
        bool many = spot.of > 1 && top;
        text(k.sub, {r.x + 20, r.b() - 46, r.w - (many ? 190 : 40), 32}, 12.5f, th.dim);
        if (many) {
            iconbtn(id("pfp"), {r.r() - 158, r.b() - 46, 32, 32}, rtl ? 0xE76C : 0xE76B, [this] { go(-1); }, L"", 11), iconbtn(id("pfn"), {r.r() - 48, r.b() - 46, 32, 32}, rtl ? 0xE76B : 0xE76C, [this] { go(1); }, L"", 11);
            text(fmt(T(L"%d of %d", L"%d من %d"), spot.at + 1, spot.of), {r.r() - 126, r.b() - 46, 78, 32}, 12.5f, th.dim, CENTER);
        }
    }
};
static PeekFile* win = nullptr;
void PeekFile::closed() { dead = true, ++peek_job; if (win == this) win = nullptr; if (top && GetForegroundWindow() == h) SetForegroundWindow(top); }

static void peek_show(HWND top, const Spot& s) {
    unsigned j = ++peek_job;
    bg([top, s, j] {
        auto l = std::make_shared<Look>(look_at(s.path));
        if (peek_job != j) return;
        bool count = l->counting;
        ui([=] {
            if (peek_job != j) return;
            if (!win) win = new PeekFile, win->create(true);
            win->top = top, win->spot = s, win->take(std::move(*l));
        });
        if (!count) return;
        double size = 0;
        int files = 0;
        ULONGLONG at = GetTickCount64();
        auto tell = [&](bool done) { ui([=] { if (win && peek_job == j) win->k.size = size, win->k.items = files, win->k.counting = !done, win->touch(); }); };
        count_dir(s.path, size, files, j, 0, [&] { if (ULONGLONG n = GetTickCount64(); n - at > 200) at = n, tell(false); });
        tell(true);
    });
}
void peekfile_show(const wstring& file) { peek_show(nullptr, {file, 0, 1}); }
static void peek_ask(HWND top, int by) {
    static bool busy = false;
    if (busy) return; // Explorer has not answered yet
    busy = true;
    std::thread([top, by] { // Explorer is another program and may take its time: our own thread does not wait for it
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        Spot s;
        if (auto v = view_of(top)) s = peek_step(v.Get(), by);
        if (SUCCEEDED(hr)) CoUninitialize();
        ui([=] {
            busy = false;
            if (!s.path.empty()) peek_show(top, s);
            else if (!by && explorer_front() == top) send_keys({VK_SPACE}); // nothing is selected: the key does what it always did
        });
    }).detach();
}

bool selftest_peekfile() {
    wstring t;
    bool ok = read_words("a\r\nb", t) && t == L"a\r\nb" && lines_of(t) == vector<wstring>{L"a", L"b"};
    ok &= read_words("\xd9\x85\xd8\xb1", t) && t == L"مر" && read_words("\xef\xbb\xbfx", t) && t == L"x" && read_words("ab\xd9", t) && t == L"ab"; // cut in the middle of a letter
    ok &= !read_words(string("MZ\0\0", 4), t) && lines_of(L"\tx") == vector<wstring>{L"    x"};
    ok &= wrapped({L"one two three", L""}, 8) == vector<wstring>{L"one two ", L"three", L""} && wrapped({L"abcdefghij"}, 4).size() == 3;
    ok &= has_ext(L"C:\\x\\a.JPG", L" jpg ") && !has_ext(L"C:\\x.jpg\\a", L" jpg ") && !has_ext(L"C:\\a.jp", L" jpg ");
    return ok;
}
#ifdef BARQ_PROF
void test_peek(int n) { // for tests: a list of files of our own instead of Explorer
    wstring p = trim(wide(read_file(data_dir() + L"\\type.txt")));
    if (n == 0) return peekfile_show(p);
    if (n == 1 && win) { win->key(VK_SPACE); return; }
    static ComPtr<IExplorerBrowser> eb;
    static HWND hw;
    auto view = [&] { ComPtr<IFolderView> v; if (eb) eb->GetCurrentView(IID_PPV_ARGS(&v)); return v; };
    if (n == 2) {
        hw = CreateWindowExW(0, L"Static", L"test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 700, 500, nullptr, nullptr, nullptr, nullptr);
        RECT r{0, 0, 680, 460};
        FOLDERSETTINGS f{FVM_DETAILS, 0};
        CoCreateInstance(CLSID_ExplorerBrowser, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&eb));
        PIDLIST_ABSOLUTE id_ = ILCreateFromPathW(p.c_str());
        if (eb && id_) eb->Initialize(hw, &r, &f), eb->BrowseToIDList(id_, SBSP_ABSOLUTE);
        ILFree(id_);
    }
    if (n >= 3 && eb) { // 3: selects the first and reads it, 4: one further, 5: one back, 6: end
        auto v = view();
        wstring o;
        ComPtr<IShellView> sv;
        if (v && n == 3) v->SelectItem(0, SVSI_SELECT | SVSI_FOCUSED), v.As(&sv), sv->UIActivate(SVUIA_ACTIVATE_FOCUS);
        if (v && n < 6) { Spot s = peek_step(v.Get(), n - 3 > 1 ? -1 : n - 3); o = name_of(s.path) + fmt(L" %d of %d", s.at, s.of); }
        HWND c = GetFocus();
        wchar_t cn[64]{}, pn[64]{};
        GetClassNameW(c, cn, 64), GetClassNameW(GetParent(c), pn, 64);
        o += fmt(L" | focus %s in %s, ours %d\n", cn, pn, peek_list(c));
        write_file(data_dir() + L"\\peek.txt", read_file(data_dir() + L"\\peek.txt") + utf8(o));
        if (n == 6) eb->Destroy(), eb.Reset(), DestroyWindow(hw);
    }
}
#endif
