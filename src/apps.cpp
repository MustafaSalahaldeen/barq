// Open windows, pinned programs, installed programs and their icons.
#include "core.h"
#include <mutex>
#include <propkey.h>
#include <propvarutil.h>
#include <shobjidl.h>
#include <thread>

vector<Win> wins;
vector<App> all_apps, pins;
HWND fg = nullptr;

static bool is_path(const wstring& t) { return t.size() > 2 && t[1] == L':'; }
static wstring stem(const wstring& p) {
    size_t a = p.find_last_of(L'\\') + 1, b = p.find_last_of(L'.');
    return p.substr(a, b != wstring::npos && b > a ? b - a : wstring::npos);
}

// ---------------------------------------------------------------- windows
static wstring window_id(HWND h) { // the AppUserModelID, if the window has one
    ComPtr<IPropertyStore> p;
    PROPVARIANT v;
    PropVariantInit(&v);
    wstring o;
    if (SUCCEEDED(SHGetPropertyStoreForWindow(h, IID_PPV_ARGS(&p))) && SUCCEEDED(p->GetValue(PKEY_AppUserModel_ID, &v)) && v.vt == VT_LPWSTR) o = v.pwszVal;
    PropVariantClear(&v);
    return o;
}
static wstring window_exe(HWND h) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    wchar_t b[MAX_PATH * 2]{};
    DWORD n = _countof(b);
    if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) QueryFullProcessImageNameW(p, 0, b, &n), CloseHandle(p);
    return b;
}
static bool wanted(HWND h) {
    if (!IsWindowVisible(h)) return false;
    LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
    if (ex & WS_EX_TOOLWINDOW) return false;
    if (!(ex & WS_EX_APPWINDOW) && (GetWindow(h, GW_OWNER) || (ex & WS_EX_NOACTIVATE))) return false;
    DWORD hidden = 0;
    DwmGetWindowAttribute(h, DWMWA_CLOAKED, &hidden, sizeof hidden);
    if (hidden || !GetWindowTextLengthW(h)) return false;
    DWORD pid;
    GetWindowThreadProcessId(h, &pid);
    return pid != GetCurrentProcessId();
}
bool wins_refresh() {
    if (demo) return false;
    vector<HWND> now;
    EnumWindows([](HWND h, LPARAM l) -> BOOL { if (wanted(h)) ((vector<HWND>*)l)->push_back(h); return TRUE; }, (LPARAM)&now);
    vector<Win> next;
    bool changed = false;
    for (auto& w : wins) { // those we know keep their place
        if (std::find(now.begin(), now.end(), w.h) == now.end()) { changed = true; continue; }
        wchar_t t[256]{};
        GetWindowTextW(w.h, t, 256);
        Win n = w;
        n.title = t, n.min = IsIconic(w.h);
        if (!n.min) n.mon = MonitorFromWindow(w.h, MONITOR_DEFAULTTONEAREST);
        if (n.h == GetForegroundWindow()) n.flash = false;
        changed |= n.title != w.title || n.min != w.min || n.mon != w.mon || n.flash != w.flash;
        next.push_back(n);
    }
    for (HWND h : now) {
        if (std::any_of(next.begin(), next.end(), [&](auto& w) { return w.h == h; })) continue;
        wchar_t t[256]{};
        GetWindowTextW(h, t, 256);
        Win w{h, t, L"", window_exe(h), MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), (bool)IsIconic(h), false};
        wstring who = window_id(h), p = lower(w.path);
        // Store apps and installed web apps go by their id, everything else by its file.
        bool by_id = !who.empty() && (p.ends_with(L"applicationframehost.exe") || p.find(L"\\windowsapps\\") != wstring::npos || who.find(L"_crx_") != wstring::npos || p.empty());
        w.key = by_id ? lower(who) : p;
        if (by_id) w.path = who;
        if (w.key.empty()) continue;
        next.push_back(w), changed = true;
    }
    wins = std::move(next);
    HWND f = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(f, &pid);
    if (pid != GetCurrentProcessId()) {
        HWND top = GetAncestor(f, GA_ROOTOWNER), was = fg;
        fg = nullptr;
        for (auto& w : wins) if (w.h == f || w.h == top) fg = w.h;
        changed |= was != fg;
    }
    return changed;
}
void activate(HWND h) {
    if (IsIconic(h)) ShowWindowAsync(h, SW_RESTORE);
    // Windows only lets the program that got the last input change the window in front.
    INPUT none{};
    none.type = INPUT_MOUSE;
    SendInput(1, &none, sizeof none);
    SetForegroundWindow(h);
    if (GetForegroundWindow() != h) SwitchToThisWindow(h, TRUE);
}
wstring app_name(const Win& w) {
    static std::unordered_map<wstring, wstring> names;
    auto& n = names[w.key];
    if (w.key.ends_with(L"\\explorer.exe")) return T(L"File Explorer", L"الملفات");
    if (!n.empty()) return n;
    if (is_path(w.path)) {
        DWORD z, len = GetFileVersionInfoSizeW(w.path.c_str(), &z);
        vector<BYTE> b(len);
        struct { WORD l, c; }* tr;
        UINT k;
        wchar_t* s;
        if (len && GetFileVersionInfoW(w.path.c_str(), 0, len, b.data()) && VerQueryValueW(b.data(), L"\\VarFileInfo\\Translation", (void**)&tr, &k) && k >= 4 &&
            VerQueryValueW(b.data(), fmt(L"\\StringFileInfo\\%04x%04x\\FileDescription", tr->l, tr->c).c_str(), (void**)&s, &k) && k > 1) n = trim(s);
        if (n.empty()) n = stem(w.path);
    } else {
        ComPtr<IShellItem> it;
        PWSTR s = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName((L"shell:AppsFolder\\" + w.path).c_str(), nullptr, IID_PPV_ARGS(&it))) && SUCCEEDED(it->GetDisplayName(SIGDN_NORMALDISPLAY, &s))) n = s;
        CoTaskMemFree(s);
        if (n.empty()) n = w.title;
    }
    return n;
}

// ---------------------------------------------------------------- pinned programs
void pins_load() {
    pins.clear();
    if (cfg.v.count("dock.pins")) {
        for (auto& p : split(cfg.s("dock.pins"), L'|')) {
            auto f = split(p, L'>');
            if (f.size() >= 2) pins.push_back({f[0], f[1], f.size() > 2 ? f[2] : L"", lower(f[1]), lower(f[0])});
        }
        return;
    }
    // The first start: what was pinned to the taskbar comes along.
    wchar_t dir[MAX_PATH];
    SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, dir);
    wstring at = wstring(dir) + L"\\Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar\\";
    wchar_t win[MAX_PATH];
    GetWindowsDirectoryW(win, MAX_PATH);
    auto add = [&](const wstring& n, const wstring& t, const wstring& a) {
        if (!pinned(lower(t))) pins.push_back({n, t, a, lower(t), lower(n)});
    };
    add(T(L"File Explorer", L"الملفات"), wstring(win) + L"\\explorer.exe", L"");
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW((at + L"*.lnk").c_str(), &f);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            ComPtr<IShellLinkW> l;
            ComPtr<IPersistFile> pf;
            wchar_t t[MAX_PATH]{}, a[1024]{};
            if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l))) || FAILED(l.As(&pf)) || FAILED(pf->Load((at + f.cFileName).c_str(), STGM_READ))) continue;
            l->GetPath(t, MAX_PATH, nullptr, 0), l->GetArguments(a, 1024);
            if (PathFileExistsW(t) && pins.size() < 14) add(stem(f.cFileName), t, a);
        } while (FindNextFileW(h, &f));
        FindClose(h);
    }
}
void pins_save() {
    vector<wstring> v;
    for (auto& p : pins) {
        wstring n = p.name;
        for (auto& c : n) if (c == L'>' || c == L'|') c = L' ';
        v.push_back(n + L">" + p.target + (p.args.empty() ? L"" : L">" + p.args));
    }
    cfg.setlist("dock.pins", v, L'|');
    if (v.empty()) cfg.set("dock.pins", wstring(L"|"));
}
bool pinned(const wstring& key) {
    return std::any_of(pins.begin(), pins.end(), [&](auto& p) { return p.key == key; });
}
void pin(const App& a, bool on) {
    std::erase_if(pins, [&](auto& p) { return p.key == a.key; });
    if (on) pins.push_back(a);
    pins_save();
}
void launch(const App& a, bool admin) {
    const wchar_t* v = admin ? L"runas" : nullptr;
    if (is_path(a.target)) run(a.target, a.args, v);
    else if (a.target.find(L':') != wstring::npos && a.target.rfind(L"shell:", 0) != 0) run(a.target); // ms-settings:, https:
    else run(L"shell:AppsFolder\\" + a.target, L"", v);
}

// ---------------------------------------------------------------- installed programs
void apps_scan() {
    static bool busy = false;
    if (busy || demo) return;
    busy = true;
    bg([] {
        vector<App> v;
        ComPtr<IShellItem> dir;
        ComPtr<IEnumShellItems> en;
        if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&dir))) && SUCCEEDED(dir->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&en)))) {
            ComPtr<IShellItem> it;
            while (en->Next(1, it.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
                PWSTR n = nullptr, p = nullptr, t = nullptr;
                ComPtr<IShellItem2> i2;
                it->GetDisplayName(SIGDN_NORMALDISPLAY, &n), it->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &p);
                if (SUCCEEDED(it.As(&i2))) i2->GetString(PKEY_Link_TargetParsingPath, &t);
                if (n && p) {
                    App a;
                    a.name = n;
                    wstring tp = t ? t : L"";
                    bool exe = lower(tp).ends_with(L".exe") && is_path(tp);
                    a.target = p;                     // opens everything, arguments included
                    a.key = lower(exe ? tp : p), a.low = lower(a.name);
                    if (exe) a.args = tp;             // the file itself, to pin it by
                    bool skip = a.low.find(L"uninstall") != wstring::npos || (t && (lower(tp).ends_with(L".url") || lower(tp).ends_with(L".chm") || lower(tp).ends_with(L".txt")));
                    if (!skip) v.push_back(a);
                }
                CoTaskMemFree(n), CoTaskMemFree(p), CoTaskMemFree(t);
            }
        }
        std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE, a.name.c_str(), -1, b.name.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN; });
        ui([v] { busy = false, all_apps = v, panels_touch(); });
    });
}

// ---------------------------------------------------------------- icons
struct IconSlot { ComPtr<ID2D1Bitmap> b; bool asked = false; ULONGLONG used = 0; };
static std::unordered_map<wstring, IconSlot> icon_cache;
static std::mutex icon_lock;
static vector<wstring> icon_queue;
static bool icon_thread = false;

static bool icon_pixels(const wstring& target, int n, vector<uint32_t>& px) {
    ComPtr<IShellItemImageFactory> f;
    wstring name = is_path(target) || target.rfind(L"::", 0) == 0 ? target : L"shell:AppsFolder\\" + target;
    HBITMAP b = nullptr;
    if (FAILED(SHCreateItemFromParsingName(name.c_str(), nullptr, IID_PPV_ARGS(&f))) || FAILED(f->GetImage({n, n}, SIIGBF_ICONONLY, &b)) || !b) return false;
    BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), n, -n, 1, 32, BI_RGB}};
    px.assign((size_t)n * n, 0);
    HDC dc = GetDC(nullptr);
    BITMAP bm;
    GetObjectW(b, sizeof bm, &bm);
    bool ok = bm.bmWidth == n && bm.bmHeight == n && GetDIBits(dc, b, 0, n, px.data(), &bi, DIB_RGB_COLORS) == n;
    ReleaseDC(nullptr, dc), DeleteObject(b);
    bool straight = false;
    for (uint32_t p : px) {
        uint32_t a = p >> 24;
        if (((p >> 16) & 255) > a || ((p >> 8) & 255) > a || (p & 255) > a) { straight = true; break; }
    }
    if (straight)
        for (auto& p : px) {
            uint32_t a = p >> 24;
            p = a << 24 | ((p >> 16) & 255) * a / 255 << 16 | ((p >> 8) & 255) * a / 255 << 8 | (p & 255) * a / 255;
        }
    return ok;
}
ID2D1Bitmap* icon(const wstring& target) {
    auto& s = icon_cache[target];
    s.used = GetTickCount64();
    if (s.b || s.asked) return s.b.Get();
    s.asked = true;
    if (demo) {
        vector<uint32_t> px;
        if (icon_pixels(target, 96, px)) s.b = make_bitmap(px.data(), 96, 96);
        return s.b.Get();
    }
    std::lock_guard l(icon_lock);
    icon_queue.push_back(target);
    if (icon_thread) return nullptr;
    icon_thread = true;
    std::thread([] {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        for (;;) {
            wstring t;
            {
                std::lock_guard l(icon_lock);
                if (icon_queue.empty()) { icon_thread = false; break; }
                t = icon_queue.front(), icon_queue.erase(icon_queue.begin());
            }
            vector<uint32_t> px;
            if (icon_pixels(t, 64, px)) ui([t, px] { icon_cache[t].b = make_bitmap(px.data(), 64, 64), touch_all(); });
        }
        CoUninitialize();
    }).detach();
    return nullptr;
}
void icons_trim() { // icons only Start needed are let go when it closes
    ULONGLONG now = GetTickCount64();
    std::erase_if(icon_cache, [&](auto& e) {
        for (auto& p : pins) if (p.target == e.first) return false;
        for (auto& w : wins) if (w.path == e.first) return false;
        return now - e.second.used > 1000 && (e.second.b || !e.second.asked);
    });
}
void apps_init() { pins_load(), wins_refresh(); }
