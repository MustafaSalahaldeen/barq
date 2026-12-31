// Three windows for files: smaller pictures, new names for many files, and order in Downloads.
// Nothing here deletes or overwrites. What was renamed or moved is written down first, so that it can go back.
#include "filewin.h"
#include <atomic>

// ================================================================ common
vector<wstring> files_ask(HWND h, bool more, const COMDLG_FILTERSPEC* only) {
    vector<wstring> o;
    ComPtr<IFileOpenDialog> d;
    ComPtr<IShellItemArray> a;
    DWORD n = 0;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return o;
    d->SetOptions((more ? FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST : FOS_PICKFOLDERS) | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR);
    if (only) d->SetFileTypes(1, only);
    if (FAILED(d->Show(h)) || FAILED(d->GetResults(&a))) return o;
    a->GetCount(&n);
    for (DWORD i = 0; i < n; ++i) {
        ComPtr<IShellItem> it;
        PWSTR p = nullptr;
        if (SUCCEEDED(a->GetItemAt(i, &it)) && SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) o.push_back(p);
        CoTaskMemFree(p);
    }
    return o;
}
static ULONGLONG ft(FILETIME f) { return (ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime; }
struct Found { wstring name; double size; FILETIME when; DWORD attr; };
static vector<Found> list_dir(const wstring& dir) { // the visible files right in it
    vector<Found> v;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return v;
    do if (!(f.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM))) v.push_back({f.cFileName, (double)((ULONGLONG)f.nFileSizeHigh << 32 | f.nFileSizeLow), f.ftLastWriteTime, f.dwFileAttributes});
    while (FindNextFileW(h, &f));
    FindClose(h);
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return StrCmpLogicalW(a.name.c_str(), b.name.c_str()) < 0; });
    return v;
}
vector<wstring> files_inside(const vector<wstring>& v, size_t most) {
    vector<wstring> o;
    for (auto& p : v) {
        if (o.size() >= most) break;
        DWORD a = GetFileAttributesW(p.c_str());
        if (a == INVALID_FILE_ATTRIBUTES) continue;
        if (!(a & FILE_ATTRIBUTE_DIRECTORY)) { o.push_back(p); continue; }
        for (auto& f : list_dir(p)) if (o.size() < most) o.push_back(p + (p.ends_with(L'\\') ? L"" : L"\\") + f.name);
    }
    return o;
}
void split_name(const wstring& n, wstring& stem, wstring& ext) {
    size_t d = n.find_last_of(L'.');
    if (d == wstring::npos || d == 0 || n.size() - d > 12) d = n.size(); // ".gitignore" is a name, not an ending
    stem = n.substr(0, d), ext = n.substr(d);
}
static bool there(const wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
static wstring free_name(const wstring& dir, const wstring& stem, const wstring& ext) { // "x (2).jpg" when "x.jpg" is taken
    wstring p = dir + L"\\" + stem + ext;
    for (int i = 2; there(p) && i < 10000; ++i) p = dir + L"\\" + stem + fmt(L" (%d)", i) + ext;
    return p;
}
static bool same(const wstring& a, const wstring& b) { return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL; }

// ---------------------------------------------------------------- the diary
// One line for every step, written before the step is done: "from<tab>to". A line "!" says that the one before did not happen,
// "+folder" that a folder was made. Going back reads it from the end, and never overwrites anything either.
struct Diary {
    HANDLE f;
    explicit Diary(const wstring& file) { f = CreateFileW(file.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr); }
    ~Diary() { if (ok()) CloseHandle(f); }
    bool ok() const { return f != INVALID_HANDLE_VALUE; }
    bool line(const wstring& s) { string u = utf8(s) + "\n"; DWORD n; return ok() && WriteFile(f, u.data(), (DWORD)u.size(), &n, nullptr) && n == u.size(); }
    bool move(const wstring& from, const wstring& to) {
        if (!line(from + L"\t" + to)) return false; // what can not be written down is not done
        if (MoveFileExW(from.c_str(), to.c_str(), 0)) return true; // without the flag that would replace
        return line(L"!"), false;
    }
};
struct Back { int done = 0, left = 0; };
static Back diary_back(const wstring& file) {
    Back b;
    vector<wstring> v = split(wide(read_file(file)), L'\n'), keep;
    for (size_t i = 0; i < v.size(); ++i) if (v[i] == L"!" && i) v[i].clear(), v[i - 1].clear();
    for (size_t i = v.size(); i-- > 0;) {
        auto& l = v[i];
        if (l.empty()) continue;
        if (l[0] == L'+') { RemoveDirectoryW(l.c_str() + 1); continue; } // works only if it is empty
        size_t t = l.find(L'\t');
        if (t == wstring::npos) continue;
        wstring from = l.substr(0, t), to = l.substr(t + 1);
        if (MoveFileExW(to.c_str(), from.c_str(), 0)) ++b.done;
        else if (there(to)) ++b.left, keep.insert(keep.begin(), l);
    }
    if (keep.empty()) DeleteFileW(file.c_str());
    else { string o; for (auto& l : keep) o += utf8(l) + "\n"; write_file(file, o); }
    return b;
}
static wstring diary_file(const wchar_t* what) { return data_dir() + L"\\undo-" + what + L".txt"; }
static wstring back_words(Back b) {
    if (!b.done && !b.left) return T(L"Nothing to bring back: the files are gone or were moved since", L"ما في إشي يرجع: الملفات انحذفت أو انتقلت بعدها");
    return b.left ? fmt(T(L"%d are back, %d could not go back: the old place is taken", L"رجع %d، و%d ما زبط يرجعوا: مكانهم القديم مش فاضي"), b.done, b.left) : fmt(T(L"%d files are back as they were", L"رجعوا زي ما كانوا: %d"), b.done);
}

// ================================================================ pictures
struct PicOpt { bool png = false; UINT side = 0; float q = .85f; };
static const wchar_t* const pic_ext[] = {L".jpg", L".jpeg", L".jfif", L".png", L".bmp", L".gif", L".tif", L".tiff", L".webp", L".heic", L".heif", L".avif", L".jxr", L".dng"};
static UINT turned(IWICBitmapFrameDecode* f, IWICBitmapDecoder* d) { // how the camera was held, 1 to 8
    GUID g{};
    d->GetContainerFormat(&g);
    ComPtr<IWICMetadataQueryReader> q;
    PROPVARIANT v;
    PropVariantInit(&v);
    UINT o = 1;
    if (g != GUID_ContainerFormatHeif && SUCCEEDED(f->GetMetadataQueryReader(&q)) && SUCCEEDED(q->GetMetadataByName(L"System.Photo.Orientation", &v)) && v.vt == VT_UI2 && v.uiVal >= 1 && v.uiVal <= 8) o = v.uiVal;
    PropVariantClear(&v);
    return o;
}
static WICBitmapTransformOptions turn_of(UINT o) {
    static const int t[] = {0, 0, WICBitmapTransformFlipHorizontal, WICBitmapTransformRotate180, WICBitmapTransformFlipVertical, WICBitmapTransformRotate90 | WICBitmapTransformFlipHorizontal, WICBitmapTransformRotate90, WICBitmapTransformRotate270 | WICBitmapTransformFlipHorizontal, WICBitmapTransformRotate270};
    return (WICBitmapTransformOptions)t[o];
}
// Upright, never larger than side; side 0: as it is. w and h: the size of the picture before.
static HRESULT pic_source(const wstring& in, UINT side, ComPtr<IWICBitmapSource>& out, ComPtr<IWICBitmapFrameDecode>& f, UINT& w, UINT& h) {
    ComPtr<IWICBitmapDecoder> d;
    HRESULT hr = wic->CreateDecoderFromFilename(in.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d);
    if (FAILED(hr) || FAILED(hr = d->GetFrame(0, &f)) || FAILED(hr = f->GetSize(&w, &h))) return hr;
    if (!w || !h) return E_FAIL;
    out = f;
    UINT o = turned(f.Get(), d.Get());
    if (UINT big = std::max(w, h); side && big > side) {
        ComPtr<IWICBitmapScaler> s;
        wic->CreateBitmapScaler(&s);
        // the scaler refuses pictures of 48 bits and the like: they are made simple first
        ComPtr<IWICFormatConverter> c;
        wic->CreateFormatConverter(&c);
        if (FAILED(hr = c->Initialize(f.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return hr;
        if (FAILED(hr = s->Initialize(c.Get(), std::max(1u, (UINT)std::lround((double)w * side / big)), std::max(1u, (UINT)std::lround((double)h * side / big)), WICBitmapInterpolationModeFant))) return hr;
        out = s;
    }
    if (o != 1) { // turning asks for the dots in another order: from memory, not again and again from the file
        ComPtr<IWICBitmap> b;
        ComPtr<IWICBitmapFlipRotator> r;
        if (FAILED(hr = wic->CreateBitmapFromSource(out.Get(), WICBitmapCacheOnLoad, &b)) || FAILED(hr = wic->CreateBitmapFlipRotator(&r)) || FAILED(hr = r->Initialize(b.Get(), turn_of(o)))) return hr;
        out = r;
        if (o >= 5) std::swap(w, h);
    }
    return S_OK;
}
bool pic_load(const wstring& in, UINT side, vector<uint32_t>& px, UINT& w, UINT& h, UINT& fw, UINT& fh) { // for the preview
    ComPtr<IWICBitmapSource> s;
    ComPtr<IWICBitmapFrameDecode> f;
    ComPtr<IWICFormatConverter> c;
    if (FAILED(pic_source(in, side, s, f, fw, fh)) || FAILED(wic->CreateFormatConverter(&c)) || FAILED(c->Initialize(s.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) || FAILED(c->GetSize(&w, &h))) return false;
    px.resize((size_t)w * h);
    return SUCCEEDED(c->CopyPixels(nullptr, w * 4, (UINT)px.size() * 4, (BYTE*)px.data()));
}
static HRESULT pic_convert(const wstring& in, IStream* to, const PicOpt& o, UINT& w, UINT& h) {
    ComPtr<IWICBitmapSource> s;
    ComPtr<IWICBitmapFrameDecode> f;
    ComPtr<IWICBitmapEncoder> en;
    ComPtr<IWICBitmapFrameEncode> fr;
    ComPtr<IPropertyBag2> bag;
    ComPtr<IWICFormatConverter> c;
    UINT nw = 0, nh = 0;
    HRESULT hr = pic_source(in, o.side, s, f, w, h);
    if (FAILED(hr) || FAILED(hr = s->GetSize(&nw, &nh))) return hr;
    WICPixelFormatGUID was{};
    f->GetPixelFormat(&was);
    bool clear = false; // something shines through
    {
        ComPtr<IWICComponentInfo> i;
        ComPtr<IWICPixelFormatInfo2> p;
        ComPtr<IWICPalette> pal;
        BOOL t = FALSE;
        if (SUCCEEDED(wic->CreateComponentInfo(was, &i)) && SUCCEEDED(i.As(&p))) p->SupportsTransparency(&t);
        clear = t;
        if (!t && SUCCEEDED(wic->CreatePalette(&pal)) && SUCCEEDED(f->CopyPalette(pal.Get())) && SUCCEEDED(pal->HasAlpha(&t))) clear = t;
    }
    if (FAILED(hr = wic->CreateEncoder(o.png ? GUID_ContainerFormatPng : GUID_ContainerFormatJpeg, nullptr, &en)) || FAILED(hr = en->Initialize(to, WICBitmapEncoderNoCache)) || FAILED(hr = en->CreateNewFrame(&fr, &bag))) return hr;
    if (!o.png) {
        PROPBAG2 k{};
        k.pstrName = (LPOLESTR)L"ImageQuality";
        VARIANT v;
        VariantInit(&v), v.vt = VT_R4, v.fltVal = o.q;
        bag->Write(1, &k, &v);
    }
    if (FAILED(hr = fr->Initialize(bag.Get())) || FAILED(hr = fr->SetSize(nw, nh))) return hr;
    double dx = 96, dy = 96;
    if (SUCCEEDED(f->GetResolution(&dx, &dy)) && dx > 1 && dy > 1) fr->SetResolution(dx, dy);
    if (was != GUID_WICPixelFormat32bppCMYK) { // the colours a phone means, or they would look pale
        ComPtr<IWICColorContext> cc;
        UINT n = 0;
        WICColorContextType t{};
        wic->CreateColorContext(&cc);
        if (IWICColorContext* one = cc.Get(); one && SUCCEEDED(f->GetColorContexts(1, &one, &n)) && n && SUCCEEDED(cc->GetType(&t)) && t == WICColorContextProfile) fr->SetColorContexts(1, &one);
    }
    WICPixelFormatGUID pf = o.png && clear ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat24bppBGR, want = pf;
    if (FAILED(hr = fr->SetPixelFormat(&pf)) || pf != want) return FAILED(hr) ? hr : E_FAIL;
    wic->CreateFormatConverter(&c);
    if (o.png || !clear) {
        if (FAILED(hr = c->Initialize(s.Get(), pf, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) || FAILED(hr = fr->WriteSource(c.Get(), nullptr))) return hr;
    } else { // a JPG has no holes: white is behind them
        if (FAILED(hr = c->Initialize(s.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return hr;
        const UINT B = 32, st = (nw * 3 + 3) & ~3u;
        vector<uint32_t> px((size_t)nw * B);
        vector<BYTE> row((size_t)st * B);
        for (UINT y = 0; y < nh; y += B) {
            UINT n = std::min(B, nh - y);
            WICRect rc{0, (INT)y, (INT)nw, (INT)n};
            if (FAILED(hr = c->CopyPixels(&rc, nw * 4, nw * 4 * n, (BYTE*)px.data()))) return hr;
            for (UINT j = 0; j < n; ++j) for (UINT i = 0; i < nw; ++i) {
                uint32_t p = px[(size_t)j * nw + i], a = 255 - (p >> 24);
                for (int k = 0; k < 3; ++k) row[(size_t)j * st + i * 3 + k] = (BYTE)std::min(255u, ((p >> (8 * k)) & 255) + a);
            }
            if (FAILED(hr = fr->WritePixels(n, st, st * n, row.data()))) return hr;
        }
    }
    if (FAILED(hr = fr->Commit())) return hr;
    return en->Commit();
}
static double pic_would_be(const wstring& in, const PicOpt& o, UINT& w, UINT& h) { // tried in memory, -1: can not be read
    ComPtr<IStream> m;
    m.Attach(SHCreateMemStream(nullptr, 0));
    STATSTG st{};
    if (!m || FAILED(pic_convert(in, m.Get(), o, w, h)) || FAILED(m->Stat(&st, STATFLAG_NONAME))) return -1;
    return (double)st.cbSize.QuadPart;
}
static wstring pic_make(const wstring& in, const PicOpt& o) { // the name of the new file beside it, or nothing
    wstring stem, ext;
    split_name(name_of(in), stem, ext);
    const wchar_t* e = o.png ? L".png" : L".jpg";
    wstring to = there(dir_of(in) + L"\\" + stem + e) ? free_name(dir_of(in), stem + T(L" - small", L" - مصغرة"), e) : dir_of(in) + L"\\" + stem + e;
    ComPtr<IStream> f;
    if (FAILED(SHCreateStreamOnFileEx(to.c_str(), STGM_READWRITE | STGM_FAILIFTHERE | STGM_SHARE_EXCLUSIVE, FILE_ATTRIBUTE_NORMAL, TRUE, nullptr, &f))) return L"";
    UINT w, h;
    HRESULT hr = pic_convert(in, f.Get(), o, w, h);
    f.Reset();
    if (FAILED(hr)) return DeleteFileW(to.c_str()), L""; // our own, half written
    return to;
}
static double size_of(const wstring& p) {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    return GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d) ? (double)((ULONGLONG)d.nFileSizeHigh << 32 | d.nFileSizeLow) : -1;
}

static std::atomic<unsigned> pic_job{0}; // another number: what runs is no longer wanted
struct Pictures : FileWin {
    struct One { wstring path, made; double size = 0, est = 0; UINT w = 0, h = 0; bool bad = false; };
    vector<One> v;
    int busy = 0; // 1 tries, 2 writes
    size_t at = 0;
    wstring said;
    static constexpr UINT sides[6] = {0, 3840, 2560, 1920, 1280, 800};
    static PicOpt opt() { return {cfg.s("pics.to", L"jpg") == L"png", (UINT)std::max(0.f, cfg.f("pics.side", 1920)), std::clamp(cfg.f("pics.q", 85), 30.f, 100.f) / 100}; }
    void closed() override;
    void files(vector<wstring> f) override {
        if (busy == 2) return;
        for (auto& p : files_inside(f, 500)) {
            wstring stem, ext;
            split_name(lower(name_of(p)), stem, ext);
            if (v.size() < 500 && std::any_of(std::begin(pic_ext), std::end(pic_ext), [&](auto e) { return ext == e; }) && std::none_of(v.begin(), v.end(), [&](auto& o) { return same(o.path, p); })) v.push_back({p, L"", size_of(p)});
        }
        guess();
    }
    void guess(bool soon = false);
    void go();
    void paint() override {
        double was = 0, will = 0;
        size_t good = 0, made = 0;
        bool all = true;
        for (auto& o : v) if (!o.bad) ++good, made += !o.made.empty(), was += o.size, will += o.est, all &= o.est > 0;
        face(0xEB9F, T(L"Smaller pictures", L"تصغير الصور"), T(L"New files beside the old ones. The old ones stay as they are.", L"ملفات جديدة جنب القديمة، والقديمة بتضل زي ما هي."));
        PicOpt o = opt();
        float x = r.x + 22, w = r.w - 44, y = r.y + 76;
        text(T(L"Kind", L"النوع"), {x, y, 90, 36}, 13, th.dim, LEFT, 600);
        segs(id("pto"), {x + 104, y, 180, 36}, {L"JPG", L"PNG"}, o.png, [this](int i) { cfg.keep("pics.to", i ? L"png" : L"jpg"), guess(true); });
        if (!o.png) {
            text(fmt(T(L"Quality %.0f", L"الجودة %.0f"), o.q * 100), {x + 306, y, 100, 36}, 13, th.dim, LEFT, 600);
            slider(id("pq"), {x + 412, y + 15, w - 430, 6}, (o.q - .3f) / .7f, [this](float f) { cfg.keep("pics.q", fmt(L"%.0f", 30 + f * 70)), guess(true); });
        } else text(T(L"Without loss, and mostly larger than a JPG", L"بدون خسارة، وغالباً أكبر من JPG"), {x + 306, y, w - 310, 36}, 12.5f, th.dim);
        y += 44;
        text(T(L"Longest side", L"أطول ضلع"), {x, y, 100, 36}, 13, th.dim, LEFT, 600);
        int cur = -1;
        vector<wstring> l;
        for (int i = 0; i < 6; ++i) { l.push_back(i ? std::to_wstring(sides[i]) : T(L"As it is", L"زي ما هو")); if (sides[i] == o.side) cur = i; }
        segs(id("ps"), {x + 104, y, w - 104, 36}, l, cur, [this](int i) { cfg.keep("pics.side", std::to_wstring(sides[i])), guess(true); });
        y += 48;
        Rc lst{x, y, w, r.b() - 70 - y};
        if (v.empty()) {
            stroke(lst.in(2), 18 * th.radius, th.line, 1.6f), glyph(0xEB9F, {lst.x, lst.cy() - 56, lst.w, 40}, 32, th.dim);
            text(T(L"Drop pictures or a folder here", L"ارمي صور أو مجلد هون"), {lst.x, lst.cy() - 6, lst.w, 26}, 15, th.text, CENTER, 600);
            text(T(L"The place and time a photo was taken are not copied into the new file", L"مكان ووقت التصوير ما بينتقلوا للملف الجديد"), {lst.x, lst.cy() + 20, lst.w, 22}, 12.5f, th.dim, CENTER);
        } else rows(lst, v.size(), 46, [&](size_t i, Rc c) {
            auto& p = v[i];
            c.h -= 4;
            uint64_t k = id("pr", i);
            fill(c, 12 * th.radius, mix(th.fill, th.fill2, hov(k)));
            hit(k, c, [this, i](const Ev&) { if (i < v.size()) run(L"explorer.exe", L"/select,\"" + (v[i].made.empty() ? v[i].path : v[i].made) + L"\""); }, CLICK, T(L"Show the file", L"ورجيني الملف"));
            glyph(p.bad ? 0xE783 : p.made.empty() ? 0xEB9F : 0xE73E, {c.x + 12, c.y, 22, c.h}, 15, p.bad ? rgb(0xf5a524) : p.made.empty() ? th.dim : th.accent);
            text(p.made.empty() ? name_of(p.path) : name_of(p.made), {c.x + 44, c.y, c.w - 44 - 370, c.h - 1}, 13.5f, th.text, LEFT, 600);
            if (p.w) text(ltr(fmt(L"%u × %u", p.w, p.h)), {c.r() - 366, c.y, 116, c.h}, 12.5f, th.dim, RIGHT);
            text(sz(p.size), {c.r() - 246, c.y, 78, c.h}, 13, th.dim, RIGHT);
            glyph(rtl ? 0xE76B : 0xE76C, {c.r() - 166, c.y, 18, c.h}, 10, th.dim);
            text(p.bad ? T(L"can not be read", L"ما بينقرأ") : p.est > 0 ? sz(p.est) : L"...", {c.r() - 146, c.y, 94, c.h}, 13, p.bad ? rgb(0xf5a524) : p.est > p.size ? rgb(0xf5a524) : th.text, LEFT, 650);
            if (busy != 2) iconbtn(k ^ 5, {c.r() - 38, c.cy() - 14, 28, 28}, 0xE711, [this, i] { if (i < v.size()) v.erase(v.begin() + i), guess(); }, T(L"Take it off the list", L"شيلها من القائمة"), 10);
        });
        float by = r.b() - 54;
        button(id("padd"), {x, by, 130, 38}, 0xE710, T(L"Add", L"إضافة"), [this] {
            static const COMDLG_FILTERSPEC f{L"*.jpg *.png *.heic ...", L"*.jpg;*.jpeg;*.jfif;*.png;*.bmp;*.gif;*.tif;*.tiff;*.webp;*.heic;*.heif;*.avif;*.jxr;*.dng"};
            files(files_ask(h, true, &f));
        });
        if (!v.empty() && busy != 2) button(id("pclr"), {x + 138, by, 110, 38}, 0, T(L"Empty list", L"فضّي"), [this] { v.clear(), said.clear(), guess(); });
        wstring s_ = busy == 2 ? fmt(T(L"%d of %d", L"%d من %d"), (int)at, (int)v.size()) : !said.empty() ? said : v.empty() ? L"" : all && will > 0 ? sz(was) + (rtl ? L" ← " : L" → ") + sz(will) + (will < was ? L"  " + ltr(fmt(L"(−%.0f%%)", (1 - will / was) * 100)) : L"") : T(L"Trying...", L"عم بجرّب...");
        text(s_, {x + 262, by, w - 262 - 208, 38}, 13, th.text, LEFT, 600);
        if (busy == 2) button(id("pstop"), {x + w - 200, by, 200, 38}, 0, T(L"Stop", L"وقّف"), [this] { ++pic_job, busy = 0; });
        else if (good > made) button(id("pgo"), {x + w - 200, by, 200, 38}, 0xE74E, fmt(T(L"Write %d new files", L"اكتب %d ملفات جديدة"), (int)(good - made)), [this] { go(); }, true);
    }
};
static Pictures* pics = nullptr;
void Pictures::closed() { dead = true, ++pic_job; if (pics == this) pics = nullptr; }
void Pictures::guess(bool soon) { // tries it in memory, one after the other; a slider that moves is waited for
    if (busy == 2) return;
    unsigned j = ++pic_job;
    said.clear(), busy = v.empty() ? 0 : 1;
    if (soon) for (auto& o : v) o.est = 0, o.made.clear();
    vector<std::pair<size_t, wstring>> todo;
    for (size_t i = 0; i < v.size(); ++i) if (v[i].est <= 0 && !v[i].bad) todo.push_back({i, v[i].path});
    if (todo.empty()) busy = 0;
    else bg([todo, j, soon, o = opt()] {
        if (soon) Sleep(250);
        for (auto& [i, p] : todo) {
            if (pic_job != j) return;
            UINT w = 0, h_ = 0;
            double n = pic_would_be(p, o, w, h_);
            ui([=] { if (pics && pic_job == j && i < pics->v.size()) { auto& q = pics->v[i]; q.est = std::max(0., n), q.bad = n < 0, q.w = w, q.h = h_, pics->touch(); } });
        }
        ui([j] { if (pics && pic_job == j) pics->busy = 0, pics->touch(); });
    });
}
void Pictures::go() {
    unsigned j = ++pic_job;
    busy = 2, at = 0, said.clear();
    vector<std::pair<size_t, wstring>> todo;
    for (size_t i = 0; i < v.size(); ++i) if (v[i].made.empty() && !v[i].bad) todo.push_back({i, v[i].path});
    bg([todo, j, o = opt()] {
        int ok = 0, no = 0;
        double was = 0, now = 0;
        for (auto& [i, p] : todo) {
            if (pic_job != j) break;
            wstring m = pic_make(p, o);
            double n = m.empty() ? 0 : size_of(m);
            m.empty() ? ++no : ++ok;
            if (!m.empty()) was += size_of(p), now += n;
            ui([=] { if (pics && i < pics->v.size() && pics->v[i].path == p) { auto& q = pics->v[i]; q.made = m, q.bad = m.empty(), q.est = n, pics->at = i + 1, pics->touch(); } });
        }
        ui([=] {
            if (!pics) return;
            pics->said = fmt(T(L"%d written", L"انكتب %d"), ok) + (no ? fmt(T(L", %d not", L"، و%d لأ"), no) : L"") + (ok ? L" · " + sz(was) + (ar ? L" ← " : L" → ") + sz(now) : L"");
            if (pic_job == j) pics->busy = 0;
            pics->touch();
        });
    });
}
void pictures_open() {
    if (!pics) pics = new Pictures, pics->open_as(860, 660, T(L"Smaller pictures", L"تصغير الصور"), true);
    pics->show(true), activate(pics->h);
}

// ================================================================ new names
enum { R_OK, R_SAME, R_BAD, R_TWICE, R_TAKEN, R_GONE };
struct Ren { wstring path, name, next; FILETIME when{}; int st = R_SAME; };
static wstring swapped(const wstring& s, const wstring& a, const wstring& b) { // every a becomes b, large or small letters
    if (a.empty()) return s;
    wstring o;
    size_t i = 0;
    while (i < s.size()) {
        int k = FindStringOrdinal(FIND_FROMSTART, s.c_str() + i, (int)(s.size() - i), a.c_str(), (int)a.size(), TRUE);
        if (k < 0) break;
        o.append(s, i, k), o += b, i += k + a.size();
    }
    return o + s.substr(std::min(i, s.size()));
}
static bool name_fits(const wstring& n) {
    if (n.empty() || n.size() > 240 || n.find_first_of(L"\\/:*?\"<>|") != wstring::npos || n.back() == L'.' || n.back() == L' ' || n[0] == L' ') return false;
    for (wchar_t c : n) if (c < 32) return false;
    wstring s = lower(n.substr(0, n.find(L'.')));
    for (auto* w : {L"con", L"prn", L"aux", L"nul"}) if (s == w) return false;
    return !(s.size() == 4 && (s.rfind(L"com", 0) == 0 || s.rfind(L"lpt", 0) == 0) && iswdigit(s[3]));
}
static wstring made_of(const wstring& pat, const wstring& stem, int n, int digits, FILETIME when) {
    SYSTEMTIME u{}, t{};
    FileTimeToSystemTime(&when, &u), SystemTimeToTzSpecificLocalTime(nullptr, &u, &t);
    wstring o;
    for (size_t i = 0; i < pat.size();) {
        size_t e = pat[i] == L'{' ? pat.find(L'}', i) : wstring::npos;
        if (e == wstring::npos) { o += pat[i++]; continue; }
        wstring k = lower(trim(pat.substr(i + 1, e - i - 1)));
        if (k == L"name" || k == L"الاسم" || k == L"اسم") o += stem;
        else if (k == L"n" || k == L"number" || k == L"الرقم" || k == L"رقم") o += fmt(L"%0*d", digits, n);
        else if (k == L"date" || k == L"التاريخ" || k == L"تاريخ") o += fmt(L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay);
        else if (k == L"time" || k == L"الوقت" || k == L"وقت") o += fmt(L"%02d.%02d", t.wHour, t.wMinute);
        else o += pat.substr(i, e - i + 1);
        i = e + 1;
    }
    return o;
}
static void ren_plan(vector<Ren>& v, const wstring& pat, const wstring& a, const wstring& b, int first) {
    int digits = (int)std::to_wstring(first + (int)v.size() - 1).size(), n = first;
    if (v.size() > 9) digits = std::max(2, digits);
    std::map<wstring, int> want; // how many want this place
    std::map<wstring, size_t> now;
    for (size_t i = 0; i < v.size(); ++i) now[lower(v[i].path)] = i;
    for (auto& r : v) {
        wstring stem, ext;
        split_name(r.name, stem, ext);
        r.next = trim(made_of(pat, swapped(stem, a, b), n++, digits, r.when)) + ext;
        r.st = !name_fits(r.next) ? R_BAD : r.next == r.name ? R_SAME : R_OK;
        ++want[lower(dir_of(r.path) + L"\\" + r.next)];
    }
    for (auto& r : v) if (r.st == R_OK && want[lower(dir_of(r.path) + L"\\" + r.next)] > 1) r.st = R_TWICE;
    for (bool again = true; again;) { // a place is free if nobody is there, or if who is there goes away
        again = false;
        for (auto& r : v) {
            if (r.st != R_OK) continue;
            wstring to = dir_of(r.path) + L"\\" + r.next;
            auto w = now.find(lower(to));
            if (w != now.end() ? v[w->second].st != R_OK && &v[w->second] != &r : there(to)) r.st = R_TAKEN, again = true;
        }
    }
}
static int ren_run(vector<Ren>& v, const wstring& diary) { // returns how many got their new name
    Diary d(diary);
    int done = 0, tmp = 0;
    if (!d.ok()) return 0;
    vector<size_t> todo;
    vector<wstring> cur;
    for (size_t i = 0; i < v.size(); ++i) { cur.push_back(v[i].path); if (v[i].st == R_OK) todo.push_back(i); }
    while (!todo.empty()) {
        bool moved = false;
        for (size_t k = 0; k < todo.size();) {
            size_t i = todo[k];
            wstring to = dir_of(v[i].path) + L"\\" + v[i].next;
            if (there(to) && !same(to, cur[i])) { ++k; continue; }
            if (d.move(cur[i], to)) v[i].path = cur[i] = to, v[i].name = v[i].next, v[i].st = R_SAME, ++done;
            else { // in use. If it stood aside, it goes back
                if (cur[i] != v[i].path && d.move(cur[i], v[i].path)) cur[i] = v[i].path;
                v[i].st = R_GONE, v[i].path = cur[i], v[i].name = name_of(cur[i]);
            }
            todo.erase(todo.begin() + k), moved = true;
        }
        if (moved || todo.empty()) continue;
        // everybody waits for somebody else, a and b change places: one steps aside
        size_t i = todo[0];
        if (cur[i] != v[i].path) { // it did already, and its place never got free: back to where it was
            if (d.move(cur[i], v[i].path)) cur[i] = v[i].path;
            v[i].st = R_GONE, v[i].path = cur[i], v[i].name = name_of(cur[i]), todo.erase(todo.begin());
            continue;
        }
        wstring aside = dir_of(cur[i]) + fmt(L"\\~barq-%u-%d.tmp", GetTickCount(), ++tmp);
        if (!there(aside) && d.move(cur[i], aside)) cur[i] = aside;
        else v[i].st = R_GONE, todo.erase(todo.begin());
    }
    if (!done) CloseHandle(d.f), d.f = INVALID_HANDLE_VALUE, DeleteFileW(diary.c_str());
    return done;
}

struct Rename : FileWin {
    vector<Ren> v;
    Edit pat, a, b, from;
    wstring said;
    bool busy = false;
    Rename() {
        pat.put(cfg.s("rename.pat", T(L"{name} {n}", L"{الاسم} {الرقم}"))), from.put(L"1"), focus = &pat;
        for (Edit* e : {&pat, &a, &b, &from}) e->changed = [this] { said.clear(), plan(); };
    }
    void closed() override;
    void plan() { ren_plan(v, pat.t, a.t, b.t, std::clamp(_wtoi(from.t.c_str()), 0, 1000000)); }
    void files(vector<wstring> f) override {
        if (busy) return;
        for (auto& p : files_inside(f, 2000)) {
            WIN32_FILE_ATTRIBUTE_DATA d{};
            if (v.size() < 2000 && GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d) && std::none_of(v.begin(), v.end(), [&](auto& o) { return same(o.path, p); })) v.push_back({p, name_of(p), L"", d.ftLastWriteTime});
        }
        said.clear(), sort(cfg.b("rename.new", false));
    }
    void sort(bool by_date) {
        std::stable_sort(v.begin(), v.end(), [&](auto& x, auto& y) { return by_date ? ft(x.when) < ft(y.when) : StrCmpLogicalW(x.name.c_str(), y.name.c_str()) < 0; });
        plan();
    }
    void put(const wchar_t* w) { // into the pattern, at the caret
        size_t c = std::min(pat.c, pat.t.size());
        pat.t.insert(c, w), pat.c = pat.a = c + wcslen(w), focus = &pat, pat.changed();
    }
    void run_() {
        busy = true, cfg.keep("rename.pat", pat.t);
        bg([v = v]() mutable {
            int want = (int)std::count_if(v.begin(), v.end(), [](auto& r) { return r.st == R_OK; }), n = ren_run(v, diary_file(L"rename"));
            ui([=] { extern void rename_done(vector<Ren>, int, int); rename_done(v, n, want); });
        });
    }
    void undo() {
        busy = true;
        bg([] { Back b = diary_back(diary_file(L"rename")); ui([b] { extern void rename_undone(Back); rename_undone(b); }); });
    }
    void paint() override {
        face(0xE8AC, T(L"New names", L"أسماء جديدة"), T(L"Nothing changes before you press the button, and the last time can be undone.", L"ما بيتغير إشي قبل ما تكبس الزر، وآخر مرة بترجع."));
        float x = r.x + 22, w = r.w - 44, y = r.y + 76;
        field(id("npat"), {x, y, w - 130, 40}, pat, T(L"Pattern", L"الشكل"), 0xE8AC);
        text(T(L"from", L"من"), {x + w - 122, y, 40, 40}, 13, th.dim, LEFT, 600), field(id("nfrom"), {x + w - 80, y, 80, 40}, from, L"1");
        y += 46;
        const std::pair<const wchar_t*, const wchar_t*> tk[] = {{T(L"{name}", L"{الاسم}"), T(L"the old name", L"الاسم القديم")}, {T(L"{n}", L"{الرقم}"), T(L"a number", L"رقم")}, {T(L"{date}", L"{التاريخ}"), T(L"the day it was last changed", L"يوم آخر تعديل")}, {T(L"{time}", L"{الوقت}"), T(L"and the time", L"والساعة")}};
        float cx = x;
        for (int i = 0; i < 4; ++i) {
            wstring t = wstring(L"+ ") + tk[i].second;
            float cw = tw(t, 12.5f, 500) + 24;
            Rc c{cx, y, cw, 30};
            uint64_t k = id("ntk", i);
            fill(c, 15 * th.radius, mix(th.fill, th.accent, hov(k) * .9f)), text(t, c, 12.5f, mix(th.text, th.on_accent, hov(k)), CENTER, 500);
            hit(k, c, [this, s_ = tk[i].first](const Ev&) { put(s_); }), cx += cw + 8;
        }
        y += 40;
        float hw = (w - 44) / 2;
        field(id("na"), {x, y, hw, 40}, a, T(L"Replace this in the old name...", L"بدّل هاي بالاسم القديم..."), 0xE721);
        glyph(rtl ? 0xE76B : 0xE76C, {x + hw, y, 44, 40}, 12, th.dim), field(id("nb"), {x + hw + 44, y, hw, 40}, b, T(L"by that (or nothing)", L"بهاي (أو بلا إشي)"));
        y += 50;
        Rc lst{x, y, w, r.b() - 70 - y};
        int ok = 0, bad = 0;
        for (auto& q : v) ok += q.st == R_OK, bad += q.st > R_SAME;
        if (v.empty()) {
            stroke(lst.in(2), 18 * th.radius, th.line, 1.6f), glyph(0xE8AC, {lst.x, lst.cy() - 56, lst.w, 40}, 32, th.dim);
            text(T(L"Drop files or a folder here", L"ارمي ملفات أو مجلد هون"), {lst.x, lst.cy() - 6, lst.w, 26}, 15, th.text, CENTER, 600);
        } else rows(lst, v.size(), 38, [&](size_t i, Rc c) {
            auto& q = v[i];
            c.h -= 4;
            uint64_t k = id("nr", i);
            fill(c, 10 * th.radius, mix(th.fill, th.fill2, hov(k))), hit(k, c, nullptr, CLICK, q.path);
            float cw = (c.w - 96) / 2;
            const wchar_t* why[] = {L"", L"", T(L"not a name Windows takes", L"اسم ويندوز ما بيقبله"), T(L"two would be the same", L"اثنين بنفس الاسم"), T(L"there is one already", L"في واحد بهالاسم"), T(L"in use, or gone", L"مستخدم أو مش موجود")};
            text(q.name, {c.x + 14, c.y, cw, c.h - 1}, 13, th.dim);
            glyph(rtl ? 0xE76B : 0xE76C, {c.x + 14 + cw, c.y, 30, c.h}, 10, th.dim);
            Col red = rgb(0xff7a6b);
            float nw = q.st > R_SAME ? std::min(cw - 170, tw(q.next, 13, 600) + 6) : cw;
            text(q.next, {c.x + 44 + cw, c.y, nw, c.h - 1}, 13, q.st > R_SAME ? red : q.st == R_SAME ? th.dim : th.text, LEFT, 600);
            if (q.st > R_SAME) text(why[q.st], {c.x + 44 + cw + nw + 8, c.y, cw - nw - 8, c.h - 1}, 12, red);
            if (!busy) iconbtn(k ^ 5, {c.r() - 34, c.cy() - 13, 26, 26}, 0xE711, [this, i] { if (i < v.size()) v.erase(v.begin() + i), plan(); }, T(L"Take it off the list", L"شيله من القائمة"), 10);
        });
        float by = r.b() - 54, bx = x;
        button(id("nadd"), {bx, by, 110, 38}, 0xE710, T(L"Add", L"إضافة"), [this] { files(files_ask(h, true)); }), bx += 118;
        if (!v.empty()) {
            button(id("nsort"), {bx, by, 130, 38}, 0xE8CB, cfg.b("rename.new", false) ? T(L"By date", L"حسب التاريخ") : T(L"By name", L"حسب الاسم"), [this] { bool d = !cfg.b("rename.new", false); cfg.keep("rename.new", d ? L"1" : L"0"), sort(d); }), bx += 138;
            button(id("nclr"), {bx, by, 90, 38}, 0, T(L"Empty", L"فضّي"), [this] { v.clear(), said.clear(); }), bx += 98;
        }
        if (!busy && PathFileExistsW(diary_file(L"rename").c_str())) button(id("nundo"), {bx, by, 110, 38}, 0xE7A7, T(L"Undo", L"رجّعهم"), [this] { undo(); }), bx += 118;
        text(busy ? T(L"One moment...", L"لحظة...") : !said.empty() ? said : bad ? fmt(T(L"%d do not fit", L"%d ما بيزبطوا"), bad) : L"", {bx + 6, by, x + w - 190 - bx - 12, 38}, 12.5f, bad && said.empty() ? rgb(0xff7a6b) : th.text, LEFT, 600);
        if (ok && !bad && !busy) button(id("ngo"), {x + w - 180, by, 180, 38}, 0xE73E, fmt(T(L"Rename %d", L"غيّر %d"), ok), [this] { run_(); }, true);
    }
};
static Rename* ren = nullptr;
void Rename::closed() { dead = true; if (ren == this) ren = nullptr; }
void rename_done(vector<Ren> v, int n, int want) {
    if (!ren) return;
    ren->v = std::move(v), ren->busy = false;
    ren->said = n == want ? fmt(T(L"%d have their new name", L"تغيّر اسم %d"), n) : fmt(T(L"%d of %d. The others are in use or gone.", L"%d من %d. الباقي مستخدم أو مش موجود."), n, want), ren->touch();
}
void rename_undone(Back b) {
    if (!ren) return;
    ren->busy = false, ren->v.clear(), ren->said = back_words(b), ren->touch();
}
void rename_open() {
    if (!ren) ren = new Rename, ren->open_as(920, 700, T(L"New names", L"أسماء جديدة"), true);
    ren->show(true), activate(ren->h);
}

// ================================================================ order in Downloads
enum { K_PIC, K_VIDEO, K_MUSIC, K_DOC, K_APP, K_ZIP, K_OTHER, K_ALL };
struct KindOf { const wchar_t *en, *arb, *ext; wchar_t icon; };
static const KindOf kinds[K_ALL] = {
    {L"Pictures", L"صور", L" jpg jpeg jfif png gif bmp tif tiff webp heic heif avif svg ico psd raw dng cr2 nef arw ", 0xEB9F},
    {L"Videos", L"فيديو", L" mp4 mkv avi mov wmv webm m4v flv mpg mpeg 3gp ts srt ", 0xE714},
    {L"Music", L"صوتيات", L" mp3 m4a wav flac ogg opus aac wma mid ", 0xE8D6},
    {L"Documents", L"مستندات", L" pdf doc docx odt rtf txt md xls xlsx ods csv ppt pptx odp epub mobi one xps tex ", 0xE8A5},
    {L"Programs", L"برامج", L" exe msi msix msixbundle appx appxbundle appinstaller bat cmd ps1 jar apk vsix ", 0xE7B8},
    {L"Archives", L"ملفات مضغوطة", L" zip rar 7z tar gz bz2 xz zst tgz iso img cab ", 0xF012},
    {L"Other", L"غيرها", L"", 0xE8B7},
};
static int kind_of(const wstring& name) {
    wstring stem, ext;
    split_name(lower(name), stem, ext);
    if (ext.size() > 1) for (int i = 0; i < K_OTHER; ++i) if (wcsstr(kinds[i].ext, (L" " + ext.substr(1) + L" ").c_str())) return i;
    return K_OTHER;
}
static bool half_done(const wstring& n) { // a browser is still writing it
    wstring l = lower(n);
    for (auto* e : {L".crdownload", L".part", L".partial", L".opdownload", L".download", L".aria2", L".!qb", L".!ut", L".tmp"}) if (l.ends_with(e)) return true;
    return false;
}
struct Tidying { wstring name; int kind; double size; };
static vector<Tidying> tidy_plan(const wstring& dir, int& left) { // left: how many are left alone
    vector<Tidying> v;
    left = 0;
    auto all = list_dir(dir);
    FILETIME n;
    GetSystemTimeAsFileTime(&n);
    for (auto& f : all) {
        bool wait = half_done(f.name) || std::any_of(all.begin(), all.end(), [&](auto& o) { return half_done(o.name) && lower(o.name).rfind(lower(f.name) + L".", 0) == 0; }); // Firefox keeps the place with an empty file
        wait |= ft(f.when) + 60ull * 10000000 > ft(n) && ft(f.when) <= ft(n) && f.size == 0;
        if (!wait) { // nobody else may have it open; opening for that alone does not fetch a file from the cloud
            HANDLE h = CreateFileW((dir + L"\\" + f.name).c_str(), DELETE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_OPEN_NO_RECALL, nullptr);
            if (h == INVALID_HANDLE_VALUE) wait = true; else CloseHandle(h);
        }
        if (wait) { ++left; continue; }
        v.push_back({f.name, kind_of(f.name), f.size});
    }
    return v;
}
static wstring tidy_folder(const wstring& dir, int k) { // the one that is there already, in whichever language
    for (auto* n : {kinds[k].en, kinds[k].arb}) if (DWORD a = GetFileAttributesW((dir + L"\\" + n).c_str()); a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) return n;
    return T(kinds[k].en, kinds[k].arb);
}
static int tidy_run(const wstring& dir, const vector<Tidying>& v, const wstring& diary) {
    Diary d(diary);
    int n = 0;
    for (auto& t : v) {
        wstring to = dir + L"\\" + tidy_folder(dir, t.kind), stem, ext;
        if (!there(to)) { if (!CreateDirectoryW(to.c_str(), nullptr)) continue; d.line(L"+" + to); }
        split_name(t.name, stem, ext);
        n += d.move(dir + L"\\" + t.name, free_name(to, stem, ext));
    }
    return n;
}
struct Tidy : FileWin {
    vector<Tidying> v;
    int left = 0, only = -1;
    bool on[K_ALL], busy = true;
    wstring dir, said;
    Tidy() { std::fill(on, on + K_ALL, true); }
    void closed() override;
    void look();
    void paint() override {
        face(0xE896, T(L"Tidy Downloads", L"ترتيب التنزيلات"), ltr(dir));
        float x = r.x + 22, w = r.w - 44, y = r.y + 78, cw = (w - 6 * 8) / 7;
        int cnt[K_ALL]{}, sum = 0;
        double bytes[K_ALL]{};
        for (auto& t : v) ++cnt[t.kind], bytes[t.kind] += t.size;
        for (int k = 0; k < K_ALL; ++k) {
            Rc c{x + k * (cw + 8), y, cw, 112};
            uint64_t i = id("tk", k);
            bool some = cnt[k] > 0;
            if (on[k]) sum += cnt[k];
            fill(c, 14 * th.radius, only == k ? th.fill2 : mix(th.fill, th.fill2, some ? hov(i) : 0));
            glyph(kinds[k].icon, {c.x, c.y + 8, c.w, 24}, 17, some && on[k] ? th.accent : th.dim);
            text(T(kinds[k].en, kinds[k].arb), {c.x + 4, c.y + 34, c.w - 8, 18}, 12.5f, th.text, CENTER, 600);
            text(some ? fmt(L"%d · ", cnt[k]) + sz(bytes[k]) : L"0", {c.x + 4, c.y + 52, c.w - 8, 18}, 11.5f, th.dim, CENTER);
            hit(i, c, [this, k](const Ev&) { only = only == k ? -1 : k, scroll = 0; }, CLICK, T(L"Show only these", L"ورجيني هدول بس"));
            if (some) toggle(id("tg", k), {c.cx() - 19, c.b() - 32, 38, 21}, on[k], [this, k](bool q) { on[k] = q; });
        }
        y += 122;
        vector<size_t> see;
        for (size_t i = 0; i < v.size(); ++i) if (only < 0 || v[i].kind == only) see.push_back(i);
        Rc lst{x, y, w, r.b() - 70 - y};
        if (v.empty()) text(busy ? T(L"Looking...", L"بشوف...") : T(L"Nothing lies around here", L"ما في إشي مبعثر هون"), lst, 15, th.dim, CENTER, 600);
        else rows(lst, see.size(), 38, [&](size_t n, Rc c) {
            auto& t = v[see[n]];
            c.h -= 4;
            fill(c, 10 * th.radius, th.fill);
            Col q = on[t.kind] ? th.text : fade(th.dim, .6f);
            glyph(kinds[t.kind].icon, {c.x + 10, c.y, 22, c.h}, 14, on[t.kind] ? th.accent : th.dim);
            text(t.name, {c.x + 42, c.y, c.w - 42 - 290, c.h - 1}, 13, q, LEFT, 500);
            text(sz(t.size), {c.r() - 284, c.y, 80, c.h - 1}, 12.5f, th.dim, RIGHT);
            glyph(rtl ? 0xE76B : 0xE76C, {c.r() - 198, c.y, 22, c.h}, 10, th.dim);
            text(on[t.kind] ? folder[t.kind] : wstring(T(L"stays", L"بيضل")), {c.r() - 172, c.y, 160, c.h - 1}, 13, q, LEFT, 600);
        });
        float by = r.b() - 54, bx = x;
        if (!busy && PathFileExistsW(diary_file(L"tidy").c_str())) button(id("tundo"), {bx, by, 130, 38}, 0xE7A7, T(L"Undo", L"رجّعهم"), [this] { back(); }), bx += 138;
        button(id("tlook"), {bx, by, 130, 38}, 0xE72C, T(L"Look again", L"شوف كمان"), [this] { said.clear(), look(); }), bx += 138;
        button(id("tdir"), {bx, by, 40, 38}, 0xE838, L"", [d = dir] { run(d); }), bx += 48;
        text(!said.empty() ? said : left ? fmt(T(L"%d are still loading or in use: they stay", L"%d لسا بينزلوا أو مستخدمين: بيضلوا"), left) : L"", {bx + 6, by, x + w - 190 - bx - 12, 38}, 12.5f, th.text, LEFT, 600);
        if (sum && !busy) button(id("tgo"), {x + w - 180, by, 180, 38}, 0xE73E, fmt(T(L"Move %d", L"رتّب %d"), sum), [this] { go(); }, true);
    }
    wstring folder[K_ALL];
    void go();
    void back();
};
static Tidy* tidy = nullptr;
void Tidy::closed() { dead = true; if (tidy == this) tidy = nullptr; }
void Tidy::look() {
    busy = true, dir = downloads_dir();
    for (int k = 0; k < K_ALL; ++k) folder[k] = tidy_folder(dir, k);
    bg([d = dir] {
        int left_ = 0;
        auto v_ = tidy_plan(d, left_);
        ui([=] { if (tidy) tidy->v = v_, tidy->left = left_, tidy->busy = false, tidy->touch(); });
    });
}
void Tidy::go() {
    busy = true;
    vector<Tidying> m;
    for (auto& t : v) if (on[t.kind]) m.push_back(t);
    bg([d = dir, m] {
        int n = tidy_run(d, m, diary_file(L"tidy"));
        ui([n, all = (int)m.size()] { if (n) deed(L"tidy"); if (tidy) tidy->said = n == all ? fmt(T(L"%d moved", L"انتقل %d"), n) : fmt(T(L"%d of %d moved, the others are in use", L"انتقل %d من %d، الباقي مستخدم"), n, all), tidy->look(); });
    });
}
void Tidy::back() {
    busy = true;
    bg([] { Back b = diary_back(diary_file(L"tidy")); ui([b] { if (tidy) tidy->said = back_words(b), tidy->look(); }); });
}
void tidy_open() {
    if (!tidy) tidy = new Tidy, tidy->open_as(920, 660, T(L"Tidy Downloads", L"ترتيب التنزيلات"), false), tidy->look();
    tidy->show(true), activate(tidy->h);
}

// ================================================================ checks, only with files made here
bool selftest_filetools() {
    wstring d = data_dir() + L"\\ft", diary = data_dir() + L"\\undo.txt";
    SHCreateDirectoryExW(nullptr, d.c_str(), nullptr);
    auto put = [&](const wchar_t* n, const char* s) { write_file(d + L"\\" + n, s); };
    auto get = [&](const wchar_t* n) { return read_file(d + L"\\" + n); };
    auto item = [&](const wchar_t* n) { return Ren{d + L"\\" + n, n}; };
    // names
    put(L"a.txt", "1"), put(L"b.txt", "2"), put(L"c.txt", "3"), put(L"2.txt", "x");
    vector<Ren> v{item(L"a.txt"), item(L"b.txt"), item(L"c.txt")};
    ren_plan(v, L"{n}", L"", L"", 1);
    bool ok = v[0].st == R_OK && v[1].st == R_TAKEN && v[2].next == L"3.txt"; // 2.txt is somebody else's
    ren_plan(v, L"x", L"", L"", 1);
    ok &= v[0].st == R_TWICE && v[2].st == R_TWICE;
    ren_plan(v, L"a:b", L"", L"", 1), ok &= v[0].st == R_BAD;
    ren_plan(v, L"{name}", L"", L"", 1), ok &= v[0].st == R_SAME;
    ok &= swapped(L"IMG_img_1", L"img_", L"") == L"1" && swapped(L"abc", L"", L"x") == L"abc" && !name_fits(L"con.txt") && !name_fits(L"a ") && name_fits(L"تقرير 1.pdf") && !name_fits(L"");
    ok &= made_of(L"{الاسم}-{n}-{what}", L"q", 7, 3, {}) == L"q-007-{what}";
    // a becomes b, b becomes c, c becomes a: a circle
    v[0].next = L"b.txt", v[1].next = L"c.txt", v[2].next = L"a.txt";
    for (auto& r : v) r.st = R_OK;
    ok &= ren_run(v, diary) == 3 && get(L"b.txt") == "1" && get(L"c.txt") == "2" && get(L"a.txt") == "3" && get(L"2.txt") == "x";
    ok &= diary_back(diary).done >= 3 && get(L"a.txt") == "1" && get(L"b.txt") == "2" && get(L"c.txt") == "3" && !there(diary);
    vector<Ren> big{item(L"a.txt")};
    ren_plan(big, L"A", L"", L"", 1), ok &= big[0].st == R_OK && ren_run(big, diary) == 1 && get(L"a.txt") == "1"; // only the size of a letter
    put(L"z.txt", "new"); // nothing is lost when the old place is taken again
    vector<Ren> q{item(L"b.txt")};
    ren_plan(q, L"moved", L"", L"", 1), ren_run(q, diary), put(L"b.txt", "other");
    Back k = diary_back(diary);
    ok &= k.left == 1 && k.done == 0 && get(L"b.txt") == "other" && get(L"moved.txt") == "2" && there(diary);
    // Downloads
    ok &= kind_of(L"x.JPG") == K_PIC && kind_of(L"x.tar.gz") == K_ZIP && kind_of(L"x") == K_OTHER && kind_of(L"x.pdf") == K_DOC && kind_of(L"setup.exe") == K_APP && kind_of(L"x.weird") == K_OTHER && half_done(L"f.zip.crdownload") && !half_done(L"part.zip");
    wstring t = d + L"\\dl";
    CreateDirectoryW(t.c_str(), nullptr);
    write_file(t + L"\\p.jpg", "a"), write_file(t + L"\\m.zip", "b"), write_file(t + L"\\n.zip.part", "c"), write_file(t + L"\\n.zip", "d"), write_file(t + L"\\busy.pdf", "e");
    HANDLE h = CreateFileW((t + L"\\busy.pdf").c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    int left = 0;
    auto p = tidy_plan(t, left);
    CloseHandle(h);
    ok &= p.size() == 2 && left == 3;
    wstring pics_ = t + L"\\" + tidy_folder(t, K_PIC), zips = t + L"\\" + tidy_folder(t, K_ZIP);
    CreateDirectoryW(pics_.c_str(), nullptr), write_file(pics_ + L"\\p.jpg", "older");
    ok &= tidy_run(t, p, diary) == 2 && read_file(pics_ + L"\\p.jpg") == "older" && read_file(pics_ + L"\\p (2).jpg") == "a" && read_file(zips + L"\\m.zip") == "b";
    ok &= diary_back(diary).done == 2 && read_file(t + L"\\p.jpg") == "a" && read_file(t + L"\\m.zip") == "b" && !there(zips) && there(pics_); // the folder that was made for it is gone again
    for (auto* n : {L"\\p.jpg", L"\\m.zip", L"\\n.zip.part", L"\\n.zip", L"\\busy.pdf"}) DeleteFileW((t + n).c_str());
    DeleteFileW((pics_ + L"\\p.jpg").c_str()), RemoveDirectoryW(pics_.c_str()), RemoveDirectoryW(t.c_str());
    for (auto* n : {L"\\a.txt", L"\\b.txt", L"\\c.txt", L"\\2.txt", L"\\z.txt", L"\\moved.txt"}) DeleteFileW((d + n).c_str());
    DeleteFileW(diary.c_str()), RemoveDirectoryW(d.c_str());
    return ok;
}
bool selftest_pictures() { // needs WIC, so after gfx_init()
    wstring d = data_dir() + L"\\ft";
    SHCreateDirectoryExW(nullptr, d.c_str(), nullptr);
    vector<uint32_t> px(300 * 200);
    for (int y = 0; y < 200; ++y) for (int x = 0; x < 300; ++x) px[y * 300 + x] = 0xff000000 | (x * 255 / 300) << 16 | (y * 255 / 200) << 8 | ((x * y) & 63);
    save_shot(d + L"\\p.png", {}, 300, 200, &px);
    string was = read_file(d + L"\\p.png");
    UINT w = 0, h = 0, fw = 0, fh = 0;
    double n = pic_would_be(d + L"\\p.png", {false, 100, .8f}, w, h);
    bool ok = n > 200 && n < 20000 && w == 300 && h == 200;
    wstring a = pic_make(d + L"\\p.png", {false, 100, .8f}), b = pic_make(d + L"\\p.png", {false, 0, .8f}), c = pic_make(d + L"\\p.png", {true, 50, 1});
    vector<uint32_t> o;
    ok &= !a.empty() && !b.empty() && !c.empty() && a != b && c != d + L"\\p.png" && read_file(d + L"\\p.png") == was;
    ok &= pic_load(a, 0, o, w, h, fw, fh) && w == 100 && h == 67 && pic_load(b, 0, o, w, h, fw, fh) && w == 300 && pic_load(c, 0, o, w, h, fw, fh) && w == 50 && h == 33;
    write_file(d + L"\\no.png", "rubbish"), ok &= pic_make(d + L"\\no.png", {}).empty() && !there(d + L"\\no.jpg") && pic_would_be(d + L"\\no.png", {}, w, h) < 0;
    for (auto& f : {a, b, c, d + L"\\p.png", d + L"\\no.png"}) DeleteFileW(f.c_str());
    RemoveDirectoryW(d.c_str());
    return ok;
}
#ifdef BARQ_PROF
void test_filetools(int n) { // for tests: what would be dropped or typed comes from type.txt
    auto v = split(wide(read_file(data_dir() + L"\\type.txt")), L'\n');
    for (auto& l : v) l = trim(l);
    if (n == 0 && pics) pics->files(v);
    if (n == 1 && ren) ren->files(v);
    if (n == 2 && ren && v.size() > 2) ren->pat.put(v[0]), ren->a.put(v[1] == L"-" ? L"" : v[1]), ren->b.put(v[2] == L"-" ? L"" : v[2]), ren->plan(), ren->touch();
    if (n == 3 && pics) pics->go();
    if (n == 4 && ren) ren->run_();
    if (n == 5 && ren) ren->undo();
    if (n == 6 && tidy) tidy->go();
    if (n == 7 && tidy) tidy->back();
}
#endif
