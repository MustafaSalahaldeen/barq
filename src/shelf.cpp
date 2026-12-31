// The shelf in the island: files dropped onto it stay at hand until they are dragged to where they belong.
// Only their places are kept. The files themselves are neither copied nor moved by Barq.
#include "core.h"
#include <ole2.h>
#include <shlobj.h>

vector<wstring> shelf;
HMONITOR shelf_over = nullptr; // files are being held over the island of this screen
static const size_t MOST = 60;

void shelf_load() {
    shelf.clear();
    for (auto& f : cfg.list("shelf.items", L"", L'|')) if (shelf.size() < MOST) shelf.push_back(f);
}
static void shelf_save() { cfg.setlist("shelf.items", shelf, L'|'), island_touch(), panels_touch(); }
int shelf_put(vector<wstring>& on, const vector<wstring>& more) { // returns how many are new
    int n = 0;
    for (auto& f : more) if (!f.empty() && on.size() < MOST && std::none_of(on.begin(), on.end(), [&](auto& o) { return lower(o) == lower(f); })) on.push_back(f), ++n;
    return n;
}
void shelf_remove(const vector<wstring>& v) {
    std::erase_if(shelf, [&](auto& f) { return std::find(v.begin(), v.end(), f) != v.end(); });
    shelf_save();
}
bool selftest_shelf() {
    vector<wstring> v{L"C:\\a.txt"};
    int n = shelf_put(v, {L"c:\\A.TXT", L"C:\\b", L"", L"C:\\b"});
    vector<wstring> many;
    for (int i = 0; i < 200; ++i) many.push_back(L"C:\\" + std::to_wstring(i));
    bool ok = n == 1 && v.size() == 2;
    return shelf_put(v, many), ok && v.size() == MOST;
}

// ---------------------------------------------------------------- in
static vector<wstring> files_in(IDataObject* d) {
    vector<wstring> o;
    FORMATETC f{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM m{};
    if (!d || FAILED(d->GetData(&f, &m))) return o;
    auto h = (HDROP)m.hGlobal;
    for (UINT i = 0, n = DragQueryFileW(h, 0xffffffff, nullptr, 0); i < n && o.size() < MOST; ++i) {
        wstring s(DragQueryFileW(h, i, nullptr, 0) + 1, 0);
        DragQueryFileW(h, i, s.data(), (UINT)s.size()), s.pop_back(), o.push_back(s);
    }
    ReleaseStgMedium(&m);
    return o;
}
struct Basket : IDropTarget {
    LONG n = 1;
    HMONITOR mon;
    bool fits = false;
    explicit Basket(HMONITOR m) : mon(m) {}
    STDMETHODIMP QueryInterface(REFIID i, void** o) override {
        if (i != IID_IUnknown && i != IID_IDropTarget) return *o = nullptr, E_NOINTERFACE;
        return *o = (IDropTarget*)this, AddRef(), S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return ++n; }
    STDMETHODIMP_(ULONG) Release() override { ULONG r = --n; if (!r) delete this; return r; }
    // Never "move": the program the files come from would then delete them.
    DWORD how(DWORD may) const { return !fits ? DROPEFFECT_NONE : may & DROPEFFECT_LINK ? DROPEFFECT_LINK : may & DROPEFFECT_COPY ? DROPEFFECT_COPY : DROPEFFECT_NONE; }
    void over(HMONITOR m) { shelf_over = m; for (auto* s : surfaces) s->touch(); }
    STDMETHODIMP DragEnter(IDataObject* d, DWORD, POINTL, DWORD* e) override {
        FORMATETC f{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        fits = cfg.b("shelf.on", true) && d && d->QueryGetData(&f) == S_OK;
        if (fits) over(mon);
        return *e = how(*e), S_OK;
    }
    STDMETHODIMP DragOver(DWORD, POINTL, DWORD* e) override { return *e = how(*e), S_OK; }
    STDMETHODIMP DragLeave() override { return over(nullptr), S_OK; }
    STDMETHODIMP Drop(IDataObject* d, DWORD, POINTL, DWORD* e) override {
        *e = how(*e), over(nullptr);
        if (*e != DROPEFFECT_NONE && shelf_put(shelf, files_in(d))) shelf_save();
        return S_OK;
    }
};
void shelf_open_for(Surface* s) {
    static bool ole = SUCCEEDED(OleInitialize(nullptr));
    if (!ole || demo) return;
    auto* b = new Basket(s->mon);
    RegisterDragDrop(s->h, b), b->Release();
}
void shelf_close_for(Surface* s) { if (s->h && !demo) RevokeDragDrop(s->h); }

// ---------------------------------------------------------------- out
struct Hand : IDropSource {
    LONG n = 1;
    STDMETHODIMP QueryInterface(REFIID i, void** o) override {
        if (i != IID_IUnknown && i != IID_IDropSource) return *o = nullptr, E_NOINTERFACE;
        return *o = (IDropSource*)this, AddRef(), S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return ++n; }
    STDMETHODIMP_(ULONG) Release() override { ULONG r = --n; if (!r) delete this; return r; }
    STDMETHODIMP QueryContinueDrag(BOOL esc, DWORD k) override { return esc ? DRAGDROP_S_CANCEL : k & MK_LBUTTON ? S_OK : DRAGDROP_S_DROP; }
    STDMETHODIMP GiveFeedback(DWORD) override { return DRAGDROP_S_USEDEFAULTCURSORS; }
};
static ComPtr<IDataObject> parcel(const vector<wstring>& v) {
    vector<PIDLIST_ABSOLUTE> ids;
    for (auto& f : v) if (auto p = ILCreateFromPathW(f.c_str())) ids.push_back(p);
    ComPtr<IDataObject> d;
    ComPtr<IShellItemArray> a;
    if (!ids.empty() && SUCCEEDED(SHCreateShellItemArrayFromIDLists((UINT)ids.size(), (PCIDLIST_ABSOLUTE*)ids.data(), &a))) a->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&d));
    for (auto p : ids) ILFree(p);
    return d;
}
void shelf_pull(HWND from, vector<wstring> v) { // the button has just gone down: a drag takes them along, a click opens
    POINT p;
    GetCursorPos(&p);
    ui([from, v, p] { // not inside the event of the window: this lasts as long as the button is held
        if (GetCapture() == from) ReleaseCapture();
        if (!DragDetect(from, p)) {
            if (v.size() == 1) ShellExecuteW(nullptr, nullptr, v[0].c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
        vector<wstring> there;
        for (auto& f : v) if (PathFileExistsW(f.c_str())) there.push_back(f);
        auto d = parcel(there);
        if (!d) return shelf_remove(v); // they are gone
        ComPtr<Hand> h;
        h.Attach(new Hand);
        DWORD e = DROPEFFECT_NONE;
        if (DoDragDrop(d.Get(), h.Get(), DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK, &e) == DRAGDROP_S_DROP && !shelf_over && cfg.b("shelf.clear", true)) {
            POINT q;
            GetCursorPos(&q);
            HWND at = WindowFromPoint(q);
            DWORD pid = 0;
            GetWindowThreadProcessId(at, &pid);
            // Explorer reports "nothing" after it has moved files itself; then they are no longer where they were
            if (pid != GetCurrentProcessId() && (e != DROPEFFECT_NONE || std::any_of(there.begin(), there.end(), [](auto& f) { return !PathFileExistsW(f.c_str()); }))) shelf_remove(there);
        }
    });
}
wstring shelf_name(const wstring& f) { auto i = f.find_last_of(L'\\'); return i == wstring::npos || i + 1 == f.size() ? f : f.substr(i + 1); }
void files_drag(HWND from, const vector<wstring>& v, std::function<void()> after) { // the same for files that are not on the shelf
    ui([from, v, after] {
        if (GetCapture() == from) ReleaseCapture();
        auto d = parcel(v);
        ComPtr<Hand> h;
        h.Attach(new Hand);
        DWORD e = DROPEFFECT_NONE;
        if (d) DoDragDrop(d.Get(), h.Get(), DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK, &e);
        if (after) after();
    });
}
