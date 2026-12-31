// "End task" from the dock and the bar, as the task manager does it: the program is gone at once, whether it answers or not.
#include "core.h"
#include <tlhelp32.h>

namespace { struct Node { DWORD pid, up; ULONGLONG born; wstring path; }; }

static bool helper(const wstring& path, const wstring& of) { // "steam\\bin\\steamwebhelper.exe" belongs to "steam\\steam.exe": alone it would be started again
    size_t c = of.find_last_of(L'\\'), d = path.find_last_of(L'\\'), e = of.rfind(L".exe");
    if (c == wstring::npos || d == wstring::npos || c < 4 || e == wstring::npos || e < c + 4 || path == of || path.find(L"\\steamapps\\") != wstring::npos) return false;
    return path.compare(0, c + 1, of, 0, c + 1) == 0 && path.compare(d + 1, e - c - 1, of, c + 1, e - c - 1) == 0;
}
// The process of the window, and those it started that are the same program: a browser consists of many.
// What it started besides that stays: a game does not end because the shop it was started from does.
static vector<DWORD> family(const vector<Node>& all, DWORD first) {
    vector<DWORD> o;
    auto at = [&](DWORD p) -> const Node* { for (auto& n : all) if (n.pid == p) return &n; return nullptr; };
    const Node* f = at(first);
    if (!f || f->path.empty()) return {first};
    for (const Node* up; (up = at(f->up)) && up != f && up->born <= f->born && helper(f->path, up->path);) o.push_back(f->pid), f = up;
    o.push_back(f->pid);
    const wstring main = f->path;
    for (size_t i = 0; i < o.size(); ++i) {
        const Node* up = at(o[i]);
        for (auto& n : all) // a number may have belonged to another one before: children are younger
            if (n.up == o[i] && (n.path == main || helper(n.path, main)) && n.born >= up->born && std::find(o.begin(), o.end(), n.pid) == o.end()) o.push_back(n.pid);
    }
    return o;
}
static Node look(DWORD pid, DWORD up) {
    Node n{pid, up, 0, L""};
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return n;
    wchar_t b[1024];
    DWORD c = 1024;
    if (QueryFullProcessImageNameW(h, 0, b, &c)) n.path = lower(b);
    FILETIME a{}, x, y, z;
    if (GetProcessTimes(h, &a, &x, &y, &z)) n.born = (ULONGLONG)a.dwHighDateTime << 32 | a.dwLowDateTime;
    CloseHandle(h);
    return n;
}
static vector<Node> everybody() {
    vector<Node> v;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return v;
    PROCESSENTRY32W e{sizeof e};
    if (Process32FirstW(s, &e)) do v.push_back(look(e.th32ProcessID, e.th32ParentProcessID)); while (Process32NextW(s, &e));
    CloseHandle(s);
    return v;
}
static DWORD owner(HWND h) { // a program from the Store lives in a frame that belongs to Windows
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    wchar_t c[64]{};
    GetClassNameW(h, c, 64);
    if (wcscmp(c, L"ApplicationFrameWindow")) return pid;
    for (HWND k = nullptr; (k = FindWindowExW(h, k, nullptr, nullptr)) != nullptr;) {
        DWORD p = 0;
        if (GetWindowThreadProcessId(k, &p); p && p != pid) return p;
    }
    return 0; // the frame holds other programs too: not that one
}
static bool never(const wstring& path) { // ends the desktop, or more
    wstring n = path.substr(path.find_last_of(L'\\') + 1);
    for (const wchar_t* k : {L"explorer.exe", L"applicationframehost.exe", L"csrss.exe", L"winlogon.exe", L"dwm.exe", L"wininit.exe", L"services.exe", L"lsass.exe", L"smss.exe", L"svchost.exe", L"sihost.exe"}) if (n == k) return true;
    return path == lower(exe_path());
}
bool stop_can(const wstring& path) { return cfg.b("dock.end", true) && !path.empty() && !never(lower(path)); }

void stop_windows(const vector<HWND>& v, const wstring& name) {
    auto all = everybody();
    vector<DWORD> ids;
    for (HWND h : v) {
        DWORD p = IsWindow(h) ? owner(h) : 0;
        if (!p || p == GetCurrentProcessId()) continue;
        for (DWORD q : family(all, p)) if (std::find(ids.begin(), ids.end(), q) == ids.end()) ids.push_back(q);
    }
    int ok = 0;
    wstring left;
    for (DWORD p : ids) {
        auto n = std::find_if(all.begin(), all.end(), [&](auto& x) { return x.pid == p; });
        if (n != all.end() && never(n->path)) continue;
        HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, p);
        if (h && TerminateProcess(h, 1)) ++ok;
        else if (GetLastError() != ERROR_INVALID_PARAMETER) left += L" /pid " + std::to_wstring(p); // that error: gone already
        if (h) CloseHandle(h);
    }
    Note n{L"", 0xE711, ok || left.empty() ? fmt(T(L"%s was ended", L"%s انتهى"), name.c_str()) : name, L"", {0, 0, 0, 0}, true};
    if (left.empty()) return note_say(n, 2200);
    n.sub = T(L"Windows wants an administrator for that", L"ويندوز بده صلاحية مسؤول لهاي");
    note_ask(n, 9000, {{T(L"End it as administrator", L"إنهاء كمسؤول"), [left] {
        wchar_t d[MAX_PATH]{};
        GetSystemDirectoryW(d, MAX_PATH);
        note_drop(), run(wstring(d) + L"\\taskkill.exe", L"/f" + left, L"runas");
    }, true}, {T(L"Leave it", L"خليه"), [] { note_drop(); }}}, nullptr);
}

bool selftest_stop() {
    vector<Node> v{{10, 1, 100, L"c:\\b\\web.exe"}, {11, 10, 101, L"c:\\b\\web.exe"}, {12, 11, 102, L"c:\\b\\web.exe"}, {13, 10, 103, L"c:\\g\\game.exe"},
                   {14, 10, 50, L"c:\\b\\web.exe"}, {15, 13, 104, L"c:\\b\\web.exe"}, {16, 2, 105, L"c:\\b\\web.exe"}, {17, 17, 1, L""}};
    bool ok = family(v, 10) == vector<DWORD>{10, 11, 12}; // not the game, not what is older, not another one of the same name
    ok &= family(v, 17) == vector<DWORD>{17} && family(v, 99) == vector<DWORD>{99};
    vector<Node> s{{20, 1, 1, L"c:\\p\\steam\\steam.exe"}, {21, 20, 2, L"c:\\p\\steam\\bin\\steamwebhelper.exe"}, {22, 21, 3, L"c:\\p\\steam\\bin\\steamwebhelper.exe"}, {23, 20, 4, L"c:\\p\\steam\\steamapps\\common\\steamy\\steamy.exe"}, {24, 1, 0, L"c:\\windows\\explorer.exe"}};
    auto all = family(s, 21);
    std::sort(all.begin(), all.end());
    ok &= all == vector<DWORD>{20, 21, 22} && family(s, 23) == vector<DWORD>{23};
    return ok && never(L"c:\\windows\\explorer.exe") && never(lower(exe_path())) && !never(L"c:\\b\\web.exe");
}
#ifdef BARQ_PROF
void test_stop(int h) { stop_windows({(HWND)(LONG_PTR)h}, L"test"); }
#endif
