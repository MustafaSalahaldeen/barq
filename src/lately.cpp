// The files a program had open last, for its menu in the dock. Windows keeps that list (the one a right click on its own taskbar
// shows); Barq asks for it at the moment of the click and keeps nothing.
#include "core.h"
#include <shobjidl.h>
#include <thread>

static bool is_path(const wstring& t) { return t.size() > 3 && t[1] == L':' && t[2] == L'\\'; }
static bool good(const wstring& p) { // on a disk of this PC, and no program
    if (!is_path(p) || p.size() > 1000) return false;
    wchar_t root[] = {p[0], L':', L'\\', 0};
    if (UINT d = GetDriveTypeW(root); d != DRIVE_FIXED && d != DRIVE_REMOVABLE) return false; // one on the network may take a minute to say no
    wstring l = lower(p);
    for (const wchar_t* e : {L".exe", L".lnk", L".url", L".msi", L".bat", L".cmd", L".ps1", L".vbs", L".scr"}) if (l.ends_with(e)) return false;
    return PathFileExistsW(p.c_str()) != 0;
}
static void list_of(const wstring& id, size_t most, vector<wstring>& o) {
    ComPtr<IApplicationDocumentLists> l;
    ComPtr<IObjectArray> a;
    UINT n = 0;
    if (FAILED(CoCreateInstance(CLSID_ApplicationDocumentLists, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l))) || FAILED(l->SetAppID(id.c_str())) || FAILED(l->GetList(ADLT_RECENT, 0, IID_PPV_ARGS(&a))) || !a || FAILED(a->GetCount(&n))) return;
    for (UINT i = 0; i < std::min(n, 40u) && o.size() < most; ++i) {
        ComPtr<IUnknown> x;
        ComPtr<IShellItem> it;
        ComPtr<IShellLinkW> link;
        wstring p;
        if (FAILED(a->GetAt(i, IID_PPV_ARGS(&x)))) continue;
        if (PWSTR s = nullptr; SUCCEEDED(x.As(&it))) { if (SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &s))) p = s; CoTaskMemFree(s); }
        else if (wchar_t b[1024]{}, g[8]{}; SUCCEEDED(x.As(&link)) && SUCCEEDED(link->GetPath(b, 1024, nullptr, SLGP_RAWPATH)) && SUCCEEDED(link->GetArguments(g, 8)) && !*g) p = b;
        if (good(p) && std::none_of(o.begin(), o.end(), [&](auto& q) { return lower(q) == lower(p); })) o.push_back(p);
    }
}
void lately_ready() { // the mouse is over the dock: Windows is asked once which names its programs have, so that they are there at the click
    static bool asked = false;
    if (!asked && all_apps.empty() && cfg.b("dock.late", true)) asked = true, apps_scan();
}
vector<wstring> lately(const App& a, const vector<HWND>& open, size_t most) {
    if (demo || !cfg.b("dock.late", true) || dockdir_is(a) || !a.target.compare(0, 5, L"barq:")) return {};
    for (HWND h : open) if (lock_hides(h)) return {};
    if (lock_key(a.key)) return {};
    vector<wstring> ids;
    auto add = [&](const wstring& s) { if (!s.empty() && std::find(ids.begin(), ids.end(), s) == ids.end()) ids.push_back(s); };
    for (size_t i = 0; i < open.size() && i < 3; ++i) add(window_name_id(open[i]));
    if (!is_path(a.target)) add(a.target);
    for (auto& x : all_apps) if (x.key == a.key && !is_path(x.target)) add(x.target);
    if (ids.empty()) return {};
    struct Work { vector<wstring> o; HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr); ~Work() { CloseHandle(done); } };
    auto w = std::make_shared<Work>();
    std::thread([w, ids, most] { // a disk may be asleep: then the menu comes without them. Not bg(): this list wants an apartment of its own
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        vector<wstring> o;
        for (auto& i : ids) if (o.size() < most) list_of(i, most, o);
        if (SUCCEEDED(hr)) CoUninitialize();
        w->o = std::move(o), SetEvent(w->done);
    }).detach();
    return WaitForSingleObject(w->done, 350) == WAIT_OBJECT_0 ? w->o : vector<wstring>{};
}
void lately_open(const App& a, const wstring& f) { // with this program where it is an ordinary one, otherwise as a double click would
    bool exe = is_path(a.key) && a.key.ends_with(L".exe") && PathFileExistsW(a.key.c_str()) && !a.key.ends_with(L"\\explorer.exe");
    if (exe) run(a.key, L"\"" + f + L"\""); else run(f);
}
bool selftest_lately() {
    wchar_t w[MAX_PATH]{};
    GetWindowsDirectoryW(w, MAX_PATH);
    wstring d = w, t = data_dir() + L"\\late.txt";
    write_file(t, "x");
    bool ok = good(d) && good(t) && !good(d + L"\\explorer.exe") && !good(d + L"\\none.txt") && !good(L"\\\\server\\x\\a.txt") && !good(L"https://x.y/a") && !good(L"") && !good(L"C:");
    DeleteFileW(t.c_str());
    return ok && !good(t);
}
#ifdef BARQ_PROF
void test_lately(int) { // numbers only
    string o;
    ULONGLONG a = GetTickCount64();
    for (auto& x : pins) { ULONGLONG b = GetTickCount64(); auto v = lately(x, {}, 6); o += "pin " + std::to_string(v.size()) + (all_apps.empty() ? " first " : " later ") + std::to_string(GetTickCount64() - b) + " ms\n"; }
    lately_ready();
    for (auto& x : all_apps) if (!is_path(x.target)) { ULONGLONG b = GetTickCount64(); if (auto v = lately(x, {}, 6); !v.empty()) o += utf8(x.name) + ": " + std::to_string(v.size()) + " in " + std::to_string(GetTickCount64() - b) + " ms\n"; }
    write_file(data_dir() + L"\\lately.txt", o + "all " + std::to_string(GetTickCount64() - a) + " ms, " + std::to_string(all_apps.size()) + " programs\n");
}
#endif
