// Taking a program off this PC. The list is the one Windows keeps, the work is done by the uninstaller of the program
// itself, and afterwards Barq shows what stayed behind and why it thinks so. It rather misses something than touch what
// belongs to somebody else: only whole names count, nothing is ticked, files go to the Recycle Bin, and every key of the
// registry is written to a file first and can come back.
#include "filewin.h"
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Management.Deployment.h>

namespace {
struct Prog {
    wstring id, name, maker, version, dir, icon, cmd; // id: the name of its key, or of its package
    int date = 0;                          // 20261231
    double size = -1;
    bool lm = false, msi = false, store = false;
    wstring at;                            // its key, below HKLM or HKCU
    int leave = 0;                         // 1 a part of Windows, a driver or a runtime, 2 Windows says it can not go
};
enum { DIR_, LINK_, KEY_, START_ };
enum { W_HERE, W_NAME, W_MAKER, W_LINK, W_KEY, W_SOFT, W_START, W_EMPTY };
struct Left {
    int kind, why, sure;                   // sure: 1 perhaps, 2 likely, 3 certain
    wstring path, value;                   // a key below its root; value: only this one of it
    bool lm = false;
    double bytes = 0;
    int files = 0;
    bool own = false, on = false;          // own: may hold what somebody made himself
};
struct Land {                              // where to look; a check brings its own
    vector<wstring> homes, menus;          // folders whose folders belong to programs
    size_t roaming = 99;                   // which of them holds settings
    vector<wstring> never;                 // nothing in here
    HKEY cu = HKEY_CURRENT_USER, lm = HKEY_LOCAL_MACHINE;
    vector<Startup> starts;
    HKEY root(bool l) const { return l ? lm : cu; }
};
}
static const wchar_t* UNIN = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
static const wchar_t* UNIN32 = L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall";

// ================================================================ names and places
static wstring squash(const wstring& s) { wstring o; for (wchar_t c : lower(s)) if (IsCharAlphaNumericW(c)) o += c; return o; }
static bool one_of(const wstring& s, const wchar_t* list) { // " a b c "
    return !s.empty() && s.find(L' ') == wstring::npos && wcsstr(list, (L" " + s + L" ").c_str());
}
static bool common(const wstring& q) { // a squashed name that says nothing, or that many share
    if (q.size() < 4 || std::all_of(q.begin(), q.end(), [](wchar_t c) { return c < 128 && iswdigit(c); })) return true;
    return one_of(q, L" setup install installer installed uninstall game games gamesave program programs programfiles programdata update updates updater launcher client server player data appdata common commonfiles shared tools tool utility utilities app apps application applications "
                     L"temp cache caches software driver drivers system system32 windows windowsapps microsoft microsoftcorporation google adobe intel nvidia nvidiacorporation amd apple oracle java mozilla realtek qualcomm logitech asus msi dell hewlettpackard lenovo samsung "
                     L"classes policies clients wow6432node registeredapplications odbc packages packagecache runtime runtimes redist redistributable framework dotnet python nodejs users user public default documents desktop downloads pictures music videos saved savedgames saves "
                     L"onedrive local locallow roaming startup startmenu accessories administrativetools maintenance library libraries plugins plugin addins media video audio photo photos office studio editor browser player2 project projects backup backups config settings logs files folder "
                     L"test demo beta free home internetexplorer network support services service security defender windowsdefender windowsnt modifiablewindowsapps barq ");
}
static wstring plain(const wstring& name) { // "Foo Player 3.2.1 (x64)" -> "Foo Player"; "Portal 2" stays: that is another one than "Portal"
    wstring s, o;
    int in = 0;
    for (wchar_t c : name) { if (c == L'(' || c == L'[') ++in; else if ((c == L')' || c == L']') && in) --in; else if (!in) s += c; }
    for (auto& w : split(s, L' ')) {
        wstring t = lower(trim(w));
        bool number = t.find(L'.') != wstring::npos && std::all_of(t.begin() + (t[0] == L'v'), t.end(), [](wchar_t c) { return iswdigit(c) || c == L'.'; });
        if (t.empty() || number || one_of(t, L" x64 x86 64-bit 32-bit 64bit 32bit amd64 arm64 win64 win32 version - ")) continue;
        o += (o.empty() ? L"" : L" ") + w;
    }
    return o;
}
static wstring maker_of(const wstring& s) { // "North Hill Software, Inc." calls its folder "North Hill"
    wstring o, all;
    for (auto& w : split(s, L' ')) { wstring t = squash(w); if (!one_of(t, L" inc llc ltd limited gmbh corp corporation co company sa ab bv srl the pty kg oy as sas sro plc ag spa ")) all += t, o += one_of(t, L" software studio studios technologies technology systems group labs team ") ? L"" : t; }
    return o.size() < 4 ? all : o;
}
static bool guid(const wstring& s) { return s.size() == 38 && s[0] == L'{' && s[37] == L'}'; }
static bool under(const wstring& p, const wstring& dir) { return !dir.empty() && p.size() > dir.size() && p[dir.size()] == L'\\' && !_wcsnicmp(p.c_str(), dir.c_str(), dir.size()); }
static bool same_or_under(const wstring& p, const wstring& dir) { return !dir.empty() && (!_wcsicmp(p.c_str(), dir.c_str()) || under(p, dir)); }
static wstring tidy(wstring p) { // one way to write a path, or nothing
    p = trim(p);
    std::erase(p, L'"');
    for (auto& c : p) if (c == L'/') c = L'\\';
    wchar_t b[2048];
    if (p.find(L'%') != wstring::npos) if (DWORD n = ExpandEnvironmentStringsW(p.c_str(), b, 2048); n && n <= 2048) p = b;
    if (p.size() < 4 || !iswalpha(p[0]) || p[1] != L':' || p[2] != L'\\') return L"";
    DWORD n = GetFullPathNameW(p.c_str(), 2048, b, nullptr); // away with ".." and dots at the end
    if (!n || n >= 2048) return L"";
    p = b;
    while (p.size() > 3 && p.back() == L'\\') p.pop_back();
    return p.size() > 3 ? p : L"";
}
static wstring last_of(const wstring& p) { return p.substr(p.find_last_of(L'\\') + 1); }
static bool there(const wstring& p) { return !p.empty() && GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
static wstring cut(const wstring& cmd, wstring* args = nullptr) { // the program in a command line, with or without quotes
    wstring c = trim(cmd), a;
    wchar_t b[2048];
    if (DWORD n = ExpandEnvironmentStringsW(c.c_str(), b, 2048); n && n <= 2048) c = b;
    size_t e = wstring::npos;
    if (!c.empty() && c[0] == L'"') { e = c.find(L'"', 1); if (e == wstring::npos) return L""; a = trim(c.substr(e + 1)), c = c.substr(1, e - 1); }
    else {
        wstring l = lower(c);
        size_t first = wstring::npos;
        for (size_t i = 0; (i = l.find(L".exe", i)) != wstring::npos; i += 4) {
            if (i + 4 < l.size() && l[i + 4] != L' ') continue;
            if (first == wstring::npos) first = i + 4;
            if (PathFileExistsW(c.substr(0, i + 4).c_str())) { e = i + 4; break; }
        }
        if (e == wstring::npos) e = first != wstring::npos ? first : c.find(L' ');
        if (e != wstring::npos) a = trim(c.substr(e)), c.resize(e);
    }
    if (args) *args = a;
    return trim(c);
}

// ================================================================ what is installed
static wstring get(HKEY k, const wchar_t* n) { return reg_str(k, nullptr, n); }
static bool part_of_windows(const Prog& p) { // what other programs or the PC itself stand on
    wstring n = lower(p.name), m = lower(p.maker);
    for (auto* w : {L"redistributable", L"runtime", L"driver", L".net ", L"webview2", L"directx", L"chipset", L"visual c++", L"windows sdk", L"software development kit", L"update for", L"security update", L"hotfix", L"targeting pack", L"apphost pack", L"microsoft edge", L"update health",
                    L"windows ", L"physx", L"vulkan", L"openal", L"firmware", L"bluetooth", L"تعريف"}) if (n.find(w) != wstring::npos) return true;
    for (auto* w : {L"intel", L"nvidia", L"advanced micro devices", L"realtek", L"qualcomm", L"synaptics"}) if (m.find(w) != wstring::npos) return true;
    return false;
}
static bool is_barq(const Prog& p) { return !_wcsicmp(p.id.c_str(), L"Barq") || lower(p.cmd).find(L"\\barq.exe") != wstring::npos || (!p.dir.empty() && under(exe_path(), p.dir)); }
static bool read_one(HKEY k, Prog& p) { // false: Windows does not show this one either
    p.name = trim(get(k, L"DisplayName")), p.cmd = trim(get(k, L"UninstallString"));
    if (p.name.empty() || p.cmd.empty() || reg_dw(k, nullptr, L"SystemComponent", 0) || !get(k, L"ParentKeyName").empty()) return false;
    wstring type = lower(get(k, L"ReleaseType"));
    if (type.find(L"update") != wstring::npos || type == L"hotfix") return false;
    p.maker = trim(get(k, L"Publisher")), p.version = trim(get(k, L"DisplayVersion")), p.msi = reg_dw(k, nullptr, L"WindowsInstaller", 0) == 1 && guid(p.id);
    p.dir = tidy(get(k, L"InstallLocation")), p.icon = get(k, L"DisplayIcon");
    if (size_t c = p.icon.find_last_of(L','); c != wstring::npos && c > 3) p.icon.resize(c);
    p.icon = tidy(p.icon);
    wstring exe = p.msi ? L"" : tidy(cut(p.cmd));
    if (p.dir.empty() && !exe.empty()) p.dir = dir_of(exe); // where its uninstaller lies
    if (p.icon.empty()) p.icon = exe;
    if (DWORD kb = reg_dw(k, nullptr, L"EstimatedSize", 0)) p.size = kb * 1024.;
    wstring d = get(k, L"InstallDate");
    if (d.size() == 8 && std::all_of(d.begin(), d.end(), iswdigit)) p.date = _wtoi(d.c_str());
    if (!p.date) {
        FILETIME f{}, l;
        SYSTEMTIME t{};
        if (!RegQueryInfoKeyW(k, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &f)) FileTimeToLocalFileTime(&f, &l), FileTimeToSystemTime(&l, &t), p.date = day_stamp(t);
    }
    p.leave = part_of_windows(p) ? 1 : reg_dw(k, nullptr, L"NoRemove", 0) ? 2 : 0;
    return true;
}
static vector<Prog> programs(const Land& land) {
    vector<Prog> v;
    const struct { bool lm; const wchar_t* at; } from[] = {{true, UNIN}, {true, UNIN32}, {false, UNIN}, {false, UNIN32}};
    for (auto& f : from) {
        HKEY k, s;
        if (RegOpenKeyExW(land.root(f.lm), f.at, 0, KEY_READ | KEY_WOW64_64KEY, &k)) continue;
        wchar_t n[256];
        for (DWORD i = 0, len = 256; !RegEnumKeyExW(k, i, n, &len, nullptr, nullptr, nullptr, nullptr); ++i, len = 256) {
            if (RegOpenKeyExW(k, n, 0, KEY_READ | KEY_WOW64_64KEY, &s)) continue;
            Prog p;
            p.id = n, p.lm = f.lm, p.at = wstring(f.at) + L"\\" + n;
            if (read_one(s, p) && !is_barq(p) && std::none_of(v.begin(), v.end(), [&](auto& q) { return q.id == p.id && q.name == p.name && q.cmd == p.cmd; })) v.push_back(p); // some views show the same key twice
            RegCloseKey(s);
        }
        RegCloseKey(k);
    }
    return v;
}
static void store_apps(vector<Prog>& v) { // those of the Store, of this user
    using namespace winrt::Windows::Management::Deployment;
    try {
        for (auto a : PackageManager().FindPackagesForUser(L"")) {
            try {
                if (a.IsFramework() || a.IsResourcePackage() || a.IsBundle()) continue;
                Prog p;
                p.store = true, p.id = a.Id().FullName(), p.name = a.DisplayName(), p.maker = a.PublisherDisplayName(), p.at = a.Id().FamilyName();
                if (p.name.empty() || p.name.rfind(L"ms-resource", 0) == 0) continue;
                auto n = a.Id().Version();
                p.version = fmt(L"%d.%d.%d", n.Major, n.Minor, n.Build);
                FILETIME f = winrt::clock::to_file_time(a.InstalledDate()), l;
                SYSTEMTIME t{};
                FileTimeToLocalFileTime(&f, &l), FileTimeToSystemTime(&l, &t), p.date = day_stamp(t);
                p.leave = a.SignatureKind() == winrt::Windows::ApplicationModel::PackageSignatureKind::System || part_of_windows(p) || lower(p.at).rfind(L"microsoft.windows", 0) == 0 || lower(p.at).rfind(L"microsoftwindows.", 0) == 0 || p.at.rfind(L"Microsoft.WindowsStore", 0) == 0 ? 1 : 0;
                v.push_back(p);
            } catch (...) {}
        }
    } catch (...) {}
}

// ================================================================ what stayed behind
static wstring known(REFKNOWNFOLDERID f) { PWSTR p = nullptr; SHGetKnownFolderPath(f, KF_FLAG_DONT_VERIFY, nullptr, &p); wstring s = p ? p : L""; CoTaskMemFree(p); return s; }
#ifndef BARQ_PROF
static Land land_now() {
    Land l;
    for (auto* f : {&FOLDERID_ProgramFilesX64, &FOLDERID_ProgramFilesX86, &FOLDERID_ProgramData, &FOLDERID_LocalAppData, &FOLDERID_UserProgramFiles, &FOLDERID_RoamingAppData}) l.homes.push_back(tidy(known(*f)));
    l.roaming = 5;
    for (auto* f : {&FOLDERID_Programs, &FOLDERID_CommonPrograms}) l.menus.push_back(tidy(known(*f)));
    for (auto* f : {&FOLDERID_Windows, &FOLDERID_ProgramFilesCommonX64, &FOLDERID_ProgramFilesCommonX86, &FOLDERID_Documents, &FOLDERID_Desktop, &FOLDERID_PublicDesktop, &FOLDERID_PublicDocuments, &FOLDERID_Pictures, &FOLDERID_Music, &FOLDERID_Videos, &FOLDERID_Downloads, &FOLDERID_SavedGames, &FOLDERID_OneDrive, &FOLDERID_Public}) l.never.push_back(tidy(known(*f)));
    for (auto* e : {L"OneDrive", L"OneDriveConsumer", L"OneDriveCommercial", L"TEMP"}) { wchar_t b[MAX_PATH]{}; if (GetEnvironmentVariableW(e, b, MAX_PATH)) l.never.push_back(tidy(b)); }
    l.never.push_back(tidy(data_dir())), l.never.push_back(dir_of(exe_path())), l.never.push_back(known(FOLDERID_RoamingAppData) + L"\\Barq"), l.never.push_back(known(FOLDERID_LocalAppData) + L"\\Programs\\Barq");
    std::erase(l.never, L""), l.starts = startup_list();
    return l;
}
#endif
static vector<wstring> places_of(const Prog& o, const Land& l) { // of another program
    vector<wstring> v;
    if (o.store) return v;
    for (wstring d : {o.dir, dir_of(o.icon), o.msi ? L"" : dir_of(tidy(cut(o.cmd)))}) {
        if (d.size() < 4 || std::any_of(l.homes.begin(), l.homes.end(), [&](auto& h) { return same_or_under(h, d); }) || (!l.never.empty() && same_or_under(d, l.never[0]))) continue; // "C:\Program Files" as its place says nothing
        v.push_back(d);
    }
    return v;
}
static bool shared_name(const wstring& q, const vector<Prog>& others) { // it may just as well belong to somebody who is still here
    for (auto& o : others) {
        wstring n = squash(plain(o.name)), d = squash(last_of(o.dir)), i = guid(o.id) || o.store ? L"" : squash(o.id);
        for (auto& x : {n, d, i}) if (x.size() >= 4 && (x.find(q) != wstring::npos || (q.rfind(x, 0) == 0 && !common(x)))) return true;
        if (maker_of(o.maker) == q) return true;
    }
    return false;
}
static bool may(const wstring& p, const Land& l, const vector<Prog>& others) { // whether this folder may be offered at all
    if (p.empty() || tidy(p) != p) return false;
    auto c = split(p, L'\\');
    if (c.size() < 3 || common(squash(c.back()))) return false; // "C:\Foo" is too near to the root
    for (size_t i = 1; i < c.size(); ++i) {
        wstring q = lower(c[i]);
        if (q.rfind(L"microsoft", 0) == 0 || q[0] == L'$' || one_of(squash(q), L" windows commonfiles packages windowsapps packagecache onedrive systemvolumeinformation recovery perflogs windowspowershell ")) return false;
    }
    for (auto& n : l.never) if (same_or_under(p, n) || under(n, p)) return false;
    for (auto* v : {&l.homes, &l.menus}) for (auto& h : *v) if (same_or_under(h, p)) return false;
    for (size_t e = p.find(L'\\', 3);; e = p.find(L'\\', e + 1)) { // no link anywhere on the way
        DWORD a = GetFileAttributesW(p.substr(0, e).c_str());
        if (a == INVALID_FILE_ATTRIBUTES || a & FILE_ATTRIBUTE_REPARSE_POINT) return false;
        if (e == wstring::npos) break;
    }
    for (auto& o : others) for (auto& d : places_of(o, l)) if (same_or_under(d, p) || same_or_under(p, d)) return false;
    return true;
}
struct Weighed { double bytes = 0; int files = 0, dirs = 0; bool own = false; };
static void weigh(const wstring& dir, Weighed& w, int depth = 0) {
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) { w.own = true; return; } // who knows
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        wstring n = lower(f.cFileName);
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            ++w.dirs;
            if (one_of(squash(n), L" save saves saved savegame savegames savedgames savedata gamesaves worlds world profile profiles project projects document documents mydocuments backup backups screenshots notes recordings exports playlists characters userdata mods library ")) w.own = true;
            if (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) { w.own = true; continue; }
            if (depth < 40 && w.files < 300000) weigh(dir + L"\\" + f.cFileName, w, depth + 1); else w.own = true;
        } else {
            ++w.files, w.bytes += f.nFileSizeHigh * 4294967296. + f.nFileSizeLow;
            for (auto* e : {L".sav", L".save", L".doc", L".docx", L".xls", L".xlsx", L".ppt", L".pptx", L".pdf", L".odt", L".psd", L".blend", L".wallet", L".kdbx", L".pst"}) if (n.ends_with(e)) w.own = true;
        }
    } while (FindNextFileW(h, &f));
    FindClose(h);
}
static void folders(const wstring& dir, const std::function<void(const wstring&)>& f) { // the real ones right in it
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &d, FindExSearchLimitToDirectories, nullptr, 0);
    if (h == INVALID_HANDLE_VALUE) return;
    do if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY && !(d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && d.cFileName[0] != L'.') f(d.cFileName); while (FindNextFileW(h, &d));
    FindClose(h);
}
static wstring points_to(const wstring& link) {
    ComPtr<IShellLinkW> l;
    ComPtr<IPersistFile> f;
    wchar_t b[MAX_PATH * 2]{};
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l))) || FAILED(l.As(&f)) || FAILED(f->Load(link.c_str(), STGM_READ | STGM_SHARE_DENY_NONE))) return L"";
    return SUCCEEDED(l->GetPath(b, _countof(b), nullptr, SLGP_RAWPATH)) ? tidy(b) : L"";
}
static bool key_there(HKEY root, const wstring& path) { HKEY k; if (RegOpenKeyExW(root, path.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &k)) return false; RegCloseKey(k); return true; }
static void subkeys(HKEY root, const wstring& path, const std::function<void(const wstring&)>& f) {
    HKEY k;
    if (RegOpenKeyExW(root, path.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &k)) return;
    wchar_t n[256];
    vector<wstring> v;
    for (DWORD i = 0, len = 256; !RegEnumKeyExW(k, i, n, &len, nullptr, nullptr, nullptr, nullptr); ++i, len = 256) v.push_back(n);
    RegCloseKey(k);
    for (auto& s : v) f(s);
}
static bool still_here(const Prog& p, const Land& l) { // its key stands there, and so does its uninstaller
    if (!key_there(l.root(p.lm), p.at)) return false;
    wstring exe = cut(p.cmd);
    return p.msi || exe.find(L':') == wstring::npos || there(exe); // a program without a path is one of Windows: who knows, so yes
}
static vector<Left> leftovers(const Prog& p, const vector<Prog>& others, const Land& l, int* shy = nullptr) { // others: who is still installed; shy: so many places were left out for their sake
    vector<Left> v;
    int left_out = 0;
    if (p.store || p.leave || is_barq(p)) return v;
    vector<wstring> names;
    const wstring full = squash(plain(p.name)), maker = maker_of(p.maker);
    auto add = [&](const wstring& q) {
        if (common(q) || std::find(names.begin(), names.end(), q) != names.end()) return;
        if (shared_name(q, others)) { ++left_out; return; }
        names.push_back(q);
    };
    auto kin = [&](const wstring& q) { return q.size() >= 4 && (full.rfind(q, 0) == 0 || q.rfind(full, 0) == 0) && full.size() >= 4; };
    wstring key = p.id;
    if (lower(key).ends_with(L"_is1")) key.resize(key.size() - 4);
    add(full);
    if (!guid(key) && kin(squash(plain(key)))) add(squash(plain(key)));
    if (kin(squash(last_of(p.dir)))) add(squash(last_of(p.dir)));
    auto ours = [&](const wstring& n) { return std::find(names.begin(), names.end(), squash(n)) != names.end(); };
    auto dir = [&](const wstring& path, int why, int sure, bool own) {
        for (auto& x : v) if (!_wcsicmp(x.path.c_str(), path.c_str())) return;
        if (!may(path, l, others)) { ++left_out; return; }
        Weighed w;
        weigh(path, w);
        if (squash(last_of(path)).size() < 6 && why != W_HERE) sure = std::min(sure, 1); // a short name may be anybody's
        Left x{DIR_, w.files ? why : W_EMPTY, sure, path};
        x.bytes = w.bytes, x.files = w.files, x.own = w.own || (own && w.files);
        x.on = !w.files && !w.own && sure == 3; // the only thing that is ever ticked beforehand
        v.push_back(x);
    };
    if (there(p.dir) && ours(last_of(p.dir))) dir(p.dir, W_HERE, 3, false);
    bool maker_ok = !common(maker) && std::none_of(others.begin(), others.end(), [&](auto& o) { return maker_of(o.maker) == maker; });
    for (size_t h = 0; h < l.homes.size(); ++h) {
        if (l.homes[h].empty()) continue;
        folders(l.homes[h], [&](const wstring& n) {
            wstring at = l.homes[h] + L"\\" + n;
            if (ours(n)) return dir(at, W_NAME, h < 2 ? 3 : 2, h == l.roaming);
            if (maker.size() < 4 || squash(n) != maker) return;
            bool any = false;
            folders(at, [&](const wstring& m) { any = true; if (ours(m)) dir(at + L"\\" + m, W_MAKER, 2, h == l.roaming); });
            if (!any && maker_ok) { Weighed w; weigh(at, w); if (!w.files && !w.dirs) dir(at, W_EMPTY, 2, false); }
        });
    }
    // Its place, if nobody else lives in it or around it: what points there and finds nothing was its own.
    bool sole = split(p.dir, L'\\').size() > 2;
    for (auto* f : {&l.homes, &l.menus, &l.never}) for (auto& h : *f) sole &= !same_or_under(h, p.dir);
    for (auto& h : l.never) sole &= !same_or_under(p.dir, h);
    for (auto& o : others) for (auto& d : places_of(o, l)) sole &= !same_or_under(d, p.dir) && !same_or_under(p.dir, d);
    // links in the Start menu that lead to nothing now
    std::function<void(const wstring&, int)> menu = [&](const wstring& at, int depth) {
        WIN32_FIND_DATAW f;
        HANDLE h = FindFirstFileW((at + L"\\*").c_str(), &f);
        if (h == INVALID_HANDLE_VALUE) return;
        int inside = 0;
        do {
            if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
            wstring q = at + L"\\" + f.cFileName;
            ++inside;
            if (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
            if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (depth < 3) menu(q, depth + 1); continue; }
            if (!lower(q).ends_with(L".lnk") || !sole) continue;
            wstring to = points_to(q);
            if (under(to, p.dir) && !there(to)) { Left x{LINK_, W_LINK, 3, q}; x.bytes = f.nFileSizeLow, x.files = 1, v.push_back(x); }
        } while (FindNextFileW(h, &f));
        FindClose(h);
        if (!inside && depth && ours(last_of(at))) dir(at, W_EMPTY, 3, false);
    };
    for (auto& m : l.menus) if (!m.empty()) menu(m, 0);
    // the registry
    if (key_there(l.root(p.lm), p.at)) { Left x{KEY_, W_KEY, 3, p.at}; x.lm = p.lm, v.push_back(x); }
    for (int i = 0; i < 3; ++i) {
        wstring at = i == 2 ? L"Software\\WOW6432Node" : L"Software";
        subkeys(l.root(i > 0), at, [&](const wstring& n) {
            if (lower(n).rfind(L"microsoft", 0) == 0) return;
            auto soft = [&](const wstring& q) { Left x{KEY_, W_SOFT, squash(last_of(q)).size() < 6 ? 1 : 2, q}; x.lm = i > 0, v.push_back(x); };
            if (ours(n)) soft(at + L"\\" + n);
            else if (maker.size() >= 4 && !common(maker) && squash(n) == maker) subkeys(l.root(i > 0), at + L"\\" + n, [&](const wstring& m) { if (ours(m)) soft(at + L"\\" + n + L"\\" + m); });
        });
    }
    // what still wants to start it
    for (auto& s : l.starts) {
        wstring exe = s.folder ? points_to(s.cmd) : tidy(cut(s.cmd));
        if (!sole || !under(exe, p.dir) || there(exe)) continue;
        Left x{s.folder ? LINK_ : START_, W_START, 3, s.folder ? s.cmd : wstring(s.wow ? L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Run" : L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"), s.folder ? L"" : s.name};
        x.lm = s.root == HKEY_LOCAL_MACHINE, x.files = s.folder, v.push_back(x);
    }
    if (shy) *shy = left_out;
    return v;
}

// ================================================================ keys to a file and back
static wstring in_quotes(const wstring& s) { wstring o = L"\""; for (wchar_t c : s) { if (c == L'\\' || c == L'"') o += L'\\'; o += c; } return o + L"\""; }
static wstring value_text(DWORD t, const vector<BYTE>& b) {
    if (t == REG_SZ && b.size() >= 2 && b.size() % 2 == 0) {
        const wchar_t* w = (const wchar_t*)b.data();
        size_t n = b.size() / 2;
        if (!w[n - 1] && std::none_of(w, w + n - 1, [](wchar_t c) { return c < 32; })) return in_quotes(wstring(w, n - 1));
    }
    if (t == REG_DWORD && b.size() == 4) return fmt(L"dword:%08x", *(const DWORD*)b.data());
    wstring o = t == REG_BINARY ? L"hex:" : fmt(L"hex(%x):", t);
    for (size_t i = 0; i < b.size(); ++i) o += fmt(i ? L",%02x" : L"%02x", b[i]);
    return o;
}
static bool key_text(HKEY root, const wstring& name, const wstring& path, const wchar_t* only, wstring& o, int depth = 0) { // false: not everything could be read, so nothing may be deleted
    HKEY k;
    if (depth > 60 || o.size() > (4 << 20) || RegOpenKeyExW(root, path.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &k)) return false;
    DWORD subs = 0, vals = 0, sub_len = 0, val_len = 0, data = 0;
    bool ok = !RegQueryInfoKeyW(k, nullptr, nullptr, nullptr, &subs, &sub_len, nullptr, &vals, &val_len, &data, nullptr, nullptr);
    o += L"[" + name + L"\\" + path + L"]\r\n";
    vector<wchar_t> n(std::max(val_len, sub_len) + 2);
    vector<BYTE> b(data + 4);
    int seen = 0;
    for (DWORD i = 0; ok && i < vals; ++i) {
        DWORD a = (DWORD)n.size(), z = (DWORD)b.size(), t = 0;
        if (RegEnumValueW(k, i, n.data(), &a, nullptr, &t, b.data(), &z)) { ok = false; break; }
        wstring v(n.data(), a);
        if (only && _wcsicmp(only, v.c_str())) continue;
        if (v.find_first_of(L"\r\n") != wstring::npos) { ok = false; break; }
        ++seen, o += (v.empty() ? L"@" : in_quotes(v)) + L"=" + value_text(t, vector<BYTE>(b.begin(), b.begin() + z)) + L"\r\n";
    }
    o += L"\r\n";
    if (only) ok &= seen == 1;
    else for (DWORD i = 0; ok && i < subs; ++i) {
        DWORD a = (DWORD)n.size();
        ok = !RegEnumKeyExW(k, i, n.data(), &a, nullptr, nullptr, nullptr, nullptr) && key_text(root, name, path + L"\\" + wstring(n.data(), a), nullptr, o, depth + 1);
    }
    RegCloseKey(k);
    return ok;
}
static const wchar_t* root_name(bool lm) { return lm ? L"HKEY_LOCAL_MACHINE" : L"HKEY_CURRENT_USER"; }
static string reg_file(const wstring& body) { wstring s = L"\uFEFFWindows Registry Editor Version 5.00\r\n\r\n" + body; return string((const char*)s.data(), s.size() * 2); }
static bool unquote(const wstring& s, size_t& i, wstring& o) { // from the first quote to behind the second
    if (i >= s.size() || s[i] != L'"') return false;
    for (++i; i < s.size() && s[i] != L'"'; ++i) { if (s[i] == L'\\' && ++i >= s.size()) return false; o += s[i]; }
    return i++ < s.size();
}
struct Put { wstring key, name; DWORD type; vector<BYTE> data; bool none; };
static bool reg_parse(const string& file, bool lm, vector<Put>& v) { // only what is written above, everything or nothing
    if (file.size() < 4 || file.size() % 2 || (BYTE)file[0] != 0xFF || (BYTE)file[1] != 0xFE) return false;
    wstring s((const wchar_t*)file.data() + 1, file.size() / 2 - 1), key, base = wstring(root_name(lm)) + L"\\";
    auto l = split(s, L'\n');
    if (l.empty() || trim(l[0]) != L"Windows Registry Editor Version 5.00") return false;
    for (size_t i = 1; i < l.size(); ++i) {
        wstring t = l[i];
        while (!t.empty() && t.back() == L'\r') t.pop_back();
        if (t.empty()) continue;
        if (t[0] == L'[') {
            if (t.back() != L']' || t[1] == L'-' || t.rfind(L"[" + base, 0)) return false;
            key = t.substr(1 + base.size(), t.size() - 2 - base.size());
            if (key.empty()) return false;
            v.push_back({key, L"", 0, {}, true});
            continue;
        }
        if (key.empty()) return false;
        Put p{key, L"", REG_SZ, {}, false};
        size_t a = 1;
        if (t[0] != L'@') { a = 0; if (!unquote(t, a, p.name)) return false; }
        if (a >= t.size() || t[a++] != L'=') return false;
        wstring d = t.substr(a);
        if (!d.empty() && d[0] == L'"') {
            wstring o;
            a = 0;
            if (!unquote(d, a, o) || a != d.size()) return false;
            p.data.assign((BYTE*)o.c_str(), (BYTE*)(o.c_str() + o.size() + 1));
        } else if (d.rfind(L"dword:", 0) == 0) { DWORD n = wcstoul(d.c_str() + 6, nullptr, 16); p.type = REG_DWORD, p.data.assign((BYTE*)&n, (BYTE*)&n + 4); }
        else if (d.rfind(L"hex", 0) == 0) {
            size_t c = d.find(L':');
            if (c == wstring::npos) return false;
            p.type = c > 4 ? wcstoul(d.c_str() + 4, nullptr, 16) : REG_BINARY;
            for (auto& h : split(d.substr(c + 1), L',')) p.data.push_back((BYTE)wcstoul(h.c_str(), nullptr, 16));
        } else return false;
        v.push_back(p);
    }
    return !v.empty();
}
static bool reg_put(HKEY root, bool lm, const string& file) {
    vector<Put> v;
    if (!reg_parse(file, lm, v)) return false;
    bool ok = true;
    for (auto& p : v) {
        HKEY k;
        if (RegCreateKeyExW(root, p.key.c_str(), 0, nullptr, 0, KEY_WRITE | KEY_WOW64_64KEY, nullptr, &k, nullptr)) { ok = false; continue; }
        if (!p.none) ok &= !RegSetValueExW(k, p.name.empty() ? nullptr : p.name.c_str(), 0, p.type, p.data.data(), (DWORD)p.data.size());
        RegCloseKey(k);
    }
    return ok;
}

// ================================================================ taking it away, and the list of what was taken
namespace { struct Gone { wstring when, program, path, value, file; int kind = 0; bool lm = false, back = false; }; } // file: the copy of a key
static wstring keep_dir() { return data_dir() + L"\\removed"; }
static wstring log_file() { return data_dir() + L"\\removed.txt"; }
static vector<Gone> log_parse(const wstring& all) {
    vector<Gone> v;
    for (auto& l : split(all, L'\n')) {
        vector<wstring> f(1);
        for (wchar_t c : trim(l)) if (c == L'\t') f.emplace_back(); else f.back() += c;
        if (f.size() != 8 || f[1].size() != 1 || f[1][0] < L'0' || f[1][0] > L'3' || f[3].empty() || f[5].find_first_of(L"\\/:") != wstring::npos) continue;
        v.push_back({f[0], f[2], f[3], f[4] == L"-" ? L"" : f[4], f[5] == L"-" ? L"" : f[5], f[1][0] - L'0', f[6] == L"1", f[7] == L"1"});
    }
    if (v.size() > 400) v.erase(v.begin(), v.end() - 400);
    return v;
}
static wstring log_text(const vector<Gone>& v) {
    wstring o;
    auto c = [](wstring s) { for (auto& x : s) if (x < 32) x = L' '; return s.empty() ? wstring(L"-") : s; };
    for (auto& g : v) o += g.when + fmt(L"\t%d\t", g.kind) + c(g.program) + L"\t" + c(g.path) + L"\t" + c(g.value) + L"\t" + c(g.file) + L"\t" + (g.lm ? L"1" : L"0") + L"\t" + (g.back ? L"1" : L"0") + L"\n";
    return o;
}
static vector<Gone> log_read() { return log_parse(wide(read_file(log_file()))); }
static bool as_admin_reg(const wstring& args) { // Windows asks; "No" changes nothing
    wchar_t s[MAX_PATH];
    GetSystemDirectoryW(s, MAX_PATH);
    wstring exe = wstring(s) + L"\\reg.exe";
    SHELLEXECUTEINFOW e{sizeof e};
    e.fMask = SEE_MASK_NOCLOSEPROCESS, e.lpVerb = L"runas", e.lpFile = exe.c_str(), e.lpParameters = args.c_str(), e.nShow = SW_HIDE;
    if (only_said(L"reg " + args) || !ShellExecuteExW(&e) || !e.hProcess) return false;
    WaitForSingleObject(e.hProcess, 60000);
    DWORD code = 1;
    GetExitCodeProcess(e.hProcess, &code), CloseHandle(e.hProcess);
    return code == 0;
}
static bool to_bin(const wstring& p) {
#ifdef BARQ_PROF
    static int n = 0;
    CreateDirectoryW((data_dir() + L"\\bin").c_str(), nullptr); // tests have a bin of their own, and only take from their own folder
    return under(p, data_dir()) && MoveFileW(p.c_str(), (data_dir() + L"\\bin\\" + last_of(p) + fmt(L"-%d", ++n)).c_str());
#else
    wstring two = p + L'\0';
    SHFILEOPSTRUCTW o{nullptr, FO_DELETE, two.c_str(), nullptr, FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING}; // where there is no bin, Windows asks
    return !SHFileOperationW(&o) && !o.fAnyOperationsAborted && !there(p);
#endif
}
bool bin_it(const wstring& p) { return to_bin(p); }
static bool take_away(const Left& x, const Prog& p, const vector<Prog>& others, const Land& l, Gone& g) { // looks once more before it does anything
    SYSTEMTIME t;
    GetLocalTime(&t);
    g = {fmt(L"%04d-%02d-%02d  %02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute), p.name, x.path, x.value, L"", x.kind, x.lm};
    if (x.kind == DIR_) return may(x.path, l, others) && to_bin(x.path);
    if (x.kind == LINK_) return lower(x.path).ends_with(L".lnk") && there(x.path) && !(GetFileAttributesW(x.path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) && to_bin(x.path);
    if (split(x.path, L'\\').size() < 2 || (x.kind == START_ && x.value.empty()) || x.path.find(L'"') != wstring::npos || x.value.find(L'"') != wstring::npos) return false;
    HKEY root = l.root(x.lm);
    wstring body;
    if (!key_text(root, root_name(x.lm), x.path, x.kind == START_ ? x.value.c_str() : nullptr, body)) return false;
    string file = reg_file(body);
    vector<Put> again;
    if (!reg_parse(file, x.lm, again)) return false; // a copy that can not be read back is none
    CreateDirectoryW(keep_dir().c_str(), nullptr);
    for (int i = 0; i < 1000 && g.file.empty(); ++i) { wstring n = fmt(L"%04d%02d%02d-%02d%02d%02d-%d.reg", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, i); if (!there(keep_dir() + L"\\" + n)) g.file = n; }
    if (g.file.empty() || !write_file(keep_dir() + L"\\" + g.file, file) || read_file(keep_dir() + L"\\" + g.file) != file) return false;
    bool ok;
    if (x.lm && root == HKEY_LOCAL_MACHINE) ok = as_admin_reg(L"delete \"HKLM\\" + x.path + L"\"" + (x.kind == START_ ? L" /v \"" + x.value + L"\"" : L"") + L" /f");
    else ok = !(x.kind == START_ ? RegDeleteKeyValueW(root, x.path.c_str(), x.value.c_str()) : RegDeleteTreeW(root, x.path.c_str()));
    if (!ok) DeleteFileW((keep_dir() + L"\\" + g.file).c_str());
    return ok;
}
static bool bring_back(const Gone& g, const Land& l) { // a key, from its copy
    wstring f = keep_dir() + L"\\" + g.file;
    string s = read_file(f);
    vector<Put> v;
    if (g.file.empty() || !reg_parse(s, g.lm, v)) return false;
    return g.lm && l.lm == HKEY_LOCAL_MACHINE ? as_admin_reg(L"import \"" + f + L"\"") : reg_put(l.root(g.lm), g.lm, s);
}
static wstring start_words(const Prog& p, wstring* args) { // what is started to take it off
    if (p.store) return L"";
    if (p.msi) {
        wchar_t s[MAX_PATH];
        GetSystemDirectoryW(s, MAX_PATH);
        if (args) *args = L"/X" + p.id;
        return wstring(s) + L"\\msiexec.exe";
    }
    return cut(p.cmd, args);
}

// ================================================================ made-up programs, so that no test sees the real ones
#ifdef BARQ_PROF
static HKEY hive = nullptr;                // a registry in a file of the test's own folder
static void put_s(HKEY k, const wstring& at, const wchar_t* n, const wstring& v) { RegSetKeyValueW(k, at.c_str(), n, REG_SZ, v.c_str(), (DWORD)(v.size() + 1) * 2); }
#endif
static Land made_up(HKEY h, const wstring& b) { // below the folder b and the key h
    Land l;
    l.homes = {b + L"\\Program Files", b + L"\\Program Files (x86)", b + L"\\ProgramData", b + L"\\Users\\me\\AppData\\Local", b + L"\\Users\\me\\AppData\\Local\\Programs", b + L"\\Users\\me\\AppData\\Roaming"};
    l.roaming = 5, l.menus = {b + L"\\Users\\me\\AppData\\Roaming\\Start"}, l.never = {b + L"\\Windows", b + L"\\Users\\me\\Documents", b + L"\\Program Files\\Common Files"};
    l.cu = l.lm = nullptr;
    RegCreateKeyExW(h, L"CU", 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &l.cu, nullptr), RegCreateKeyExW(h, L"LM", 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &l.lm, nullptr);
    return l;
}
#ifdef BARQ_PROF
static Land land_now() {
    wstring b = tidy(data_dir()) + L"\\pc";
    static Land l;
    if (hive) return l;
    if (RegLoadAppKeyW((data_dir() + L"\\pc.hiv").c_str(), &hive, KEY_ALL_ACCESS, 0, 0)) return l;
    l = made_up(hive, b);
    struct { bool lm, wow; const wchar_t *id, *name, *maker, *ver, *dir, *date; DWORD kb; } p[] = {
        {true, false, L"Paper Kite", L"Paper Kite 4.2.0 (x64)", L"North Hill Software", L"4.2.0", L"Program Files\\North Hill\\Paper Kite", L"20260311", 412000}, {true, true, L"{11111111-2222-3333-4444-555555555555}", L"Lantern Notes", L"Quiet Desk Ltd", L"2.1", L"Program Files (x86)\\Lantern Notes", L"20251102", 88000},
        {false, false, L"SkyRaft", L"Sky Raft", L"Raft Games", L"1.9.3", L"Users\\me\\AppData\\Local\\Programs\\SkyRaft", L"20261220", 9300000}, {true, false, L"Harbor Mail", L"Harbor Mail", L"Quiet Desk Ltd", L"11.0", L"Program Files\\Harbor Mail", L"20260704", 236000},
        {true, false, L"Runt", L"Example C++ Runtime 2022", L"Example", L"14.3", L"Program Files\\Example Runtime", L"20240101", 24000}, {false, false, L"Tiny Clock", L"Tiny Clock", L"", L"0.8", L"Users\\me\\AppData\\Local\\Tiny Clock", L"20260915", 900}, {true, true, L"Blue Piano", L"Blue Piano 3.0", L"Studio Fig", L"3.0", L"Program Files (x86)\\Blue Piano", L"", 0}};
    for (auto& x : p) {
        wstring at = wstring(x.wow ? UNIN32 : UNIN) + L"\\" + x.id, dir = b + L"\\" + x.dir;
        HKEY r = l.root(x.lm);
        DWORD one = 1;
        SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr), write_file(dir + L"\\uninst.exe", string(3000, 'x')), write_file(dir + L"\\main.dat", string(900000, 'x'));
        put_s(r, at, L"DisplayName", x.name), put_s(r, at, L"Publisher", x.maker), put_s(r, at, L"DisplayVersion", x.ver), put_s(r, at, L"InstallLocation", dir), put_s(r, at, L"UninstallString", x.id[0] == L'{' ? wstring(L"MsiExec.exe /I") + x.id : L"\"" + dir + L"\\uninst.exe\" /remove"), put_s(r, at, L"DisplayIcon", L"C:\\Windows\\System32\\notepad.exe"), put_s(r, at, L"InstallDate", x.date);
        if (x.kb) RegSetKeyValueW(r, at.c_str(), L"EstimatedSize", REG_DWORD, &x.kb, 4);
        if (x.id[0] == L'{') RegSetKeyValueW(r, at.c_str(), L"WindowsInstaller", REG_DWORD, &one, 4);
    }
    wstring roam = l.homes[5], loc = l.homes[3];
    for (auto& d : {roam + L"\\Paper Kite\\saves", loc + L"\\North Hill\\Paper Kite\\Cache", l.homes[2] + L"\\Paper Kite", l.menus[0] + L"\\Paper Kite"}) SHCreateDirectoryExW(nullptr, d.c_str(), nullptr);
    write_file(roam + L"\\Paper Kite\\saves\\one.sav", string(52000, 'x')), write_file(loc + L"\\North Hill\\Paper Kite\\Cache\\c.bin", string(4100000, 'x'));
    put_s(l.cu, L"Software\\North Hill\\Paper Kite", L"Theme", L"blue"), put_s(l.cu, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", L"Paper Kite", L"\"" + b + L"\\Program Files\\North Hill\\Paper Kite\\kite.exe\" /tray");
    l.starts = {{L"Paper Kite", L"\"" + b + L"\\Program Files\\North Hill\\Paper Kite\\kite.exe\" /tray", HKEY_CURRENT_USER, false, false, true}};
    return l;
}
#endif

#ifdef BARQ_PROF
static HKEY root_now(bool lm) { return land_now().root(lm); }
#else
static HKEY root_now(bool lm) { return Land().root(lm); }
#endif

// ================================================================ the window
namespace {
enum { LIST, ASK, RUNS, LOOKS, FOUND, WENT };
struct LeaveWin : FileWin {
    int st = LIST, tab = 0, by = 0;        // by: name, size, date
    Edit q;
    vector<Prog> all;
    vector<Left> left;
    vector<Gone> gone;
    Prog at;
    bool ready = false, parts = false, sure = false, busy = false, stays = false;
    int shy = 0, took = 0, failed = 0;
    float kept = 0;
    LeaveWin() { focus = &q, q.changed = [this] { scroll = 0; }; }
    void closed() override;
    bool key(WPARAM k) override {
        if (k != VK_ESCAPE) return false;
        if (st == ASK || st == FOUND || st == WENT) back(); else if (!q.t.empty() && st == LIST) q.put(L""); else hide(true);
        return true;
    }
    void back() { st = LIST, scroll = kept, sure = stays = false, focus = &q; }
    void load();
    void go();
    void look(bool asked);
    void remove();
    static wstring date(int d) { return d < 19900101 ? wstring(L"-") : ltr(fmt(L"%d/%d/%d", d % 100, d / 100 % 100, d / 10000)); }
    void face_of(const Prog& p, Rc c) { if (auto* i = icon(p.store ? who_icon(p.at) : p.icon)) img(i, c); else glyph(0xE74C, c, c.h * .7f, th.dim); }
    void tick(uint64_t k, Rc c, bool on, std::function<void()> f) {
        fill(c, 7, on ? th.accent : mix(th.fill2, fade(th.text, .3f), hov(k)));
        if (on) glyph(0xE73E, c, 12, th.on_accent);
        hit(k, c, [f](const Ev&) { f(); });
    }
    wstring shorter(wstring p, float room) { // the end of a path says the most
        while (p.size() > 24 && tw(p, 13, 600) > room) p = p.substr(0, 10) + L"…" + p.substr(p[10] == L'…' ? 12 : 11);
        return p;
    }
    void note_(float y, wchar_t ic, const wstring& t, Col c) { glyph(ic, {r.x + 24, y, 24, 40}, 15, c), text(t, {r.x + 54, y, r.w - 78, 40}, 13, th.text, LEFT, 500, TF_WRAP); }
    void p_list() {
        field(id("lq"), {r.x + 22, r.y + 78, 330, 38}, q, T(L"Name or maker", L"الاسم أو الشركة"), 0xE721);
        segs(id("lby"), {r.r() - 22 - 300, r.y + 79, 300, 36}, {T(L"Name", L"الاسم"), T(L"Size", L"الحجم"), T(L"Newest", L"الأجدد")}, by, [this](int i) { by = i, scroll = 0; });
        iconbtn(id("lre"), {r.r() - 366, r.y + 80, 34, 34}, 0xE72C, [this] { load(); }, T(L"Look again", L"شوف من جديد"), 13);
        vector<const Prog*> v;
        int hidden = 0;
        wstring f = squash(q.t);
        for (auto& p : all) {
            if (p.leave == 1 && !parts) { ++hidden; continue; }
            if (f.empty() || squash(p.name).find(f) != wstring::npos || squash(p.maker).find(f) != wstring::npos) v.push_back(&p);
        }
        std::stable_sort(v.begin(), v.end(), [&](auto* a, auto* b) {
            if (by == 1 && a->size != b->size) return a->size > b->size;
            if (by == 2 && a->date != b->date) return a->date > b->date;
            return CompareStringEx(LOCALE_NAME_USER_DEFAULT, LINGUISTIC_IGNORECASE, a->name.c_str(), -1, b->name.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN;
        });
        rows({r.x + 22, r.y + 128, r.w - 44, r.h - 128 - 54}, v.size(), 58, [&](size_t i, Rc c) {
            auto& p = *v[i];
            c.h -= 6;
            uint64_t k = idw("lrow", p.at);
            fill(c, 14 * th.radius, th.fill), face_of(p, {c.x + 13, c.cy() - 14, 28, 28});
            text(p.name, {c.x + 54, c.y + 6, c.w - 54 - 350, 22}, 14, th.text, LEFT, 600);
            wstring sub = p.maker;
            if (!p.version.empty()) sub += (sub.empty() ? L"" : L"  ·  ") + ltr(p.version);
            if (p.store) sub += T(L"  ·  from the Store", L"  ·  من المتجر");
            text(sub, {c.x + 54, c.y + 28, c.w - 54 - 350, 18}, 12, th.dim);
            text(p.size > 0 ? sz(p.size) : L"-", {c.r() - 340, c.y, 90, c.h}, 13, th.text, RIGHT, 500), text(date(p.date), {c.r() - 244, c.y, 100, c.h}, 12.5f, th.dim, RIGHT);
            Rc b{c.r() - 126, c.cy() - 17, 114, 34};
            if (p.leave) glyph(0xEA18, {b.x, b.y, 26, b.h}, 14, th.dim), text(T(L"Leave it", L"خليه"), {b.x + 28, b.y, b.w - 28, b.h}, 12.5f, th.dim), hit(k, b, nullptr, CLICK, p.leave == 1 ? T(L"A driver, a runtime or a part of Windows: others need it", L"تعريف أو مكتبة أو جزء من ويندوز: غيره بحاجته") : T(L"Windows does not let it go", L"ويندوز ما بيسمح ينشال"));
            else button(k, b, 0, T(L"Uninstall", L"إزالة"), [this, w = p] { kept = scroll, at = w, st = ASK, focus = nullptr; });
        });
        if (v.empty()) text(!ready ? T(L"One moment...", L"لحظة...") : T(L"Nothing found", L"ما لقيت إشي"), {r.x, r.y + 200, r.w, 30}, 14, th.dim, CENTER);
        text(fmt(T(L"Programs: %d", L"البرامج: %d"), (int)v.size()) + (hidden ? L"  ·  " + fmt(T(L"hidden: %d (drivers, runtimes, parts of Windows)", L"مخبّيين: %d (تعريفات ومكتبات وأجزاء من ويندوز)"), hidden) : L""), {r.x + 24, r.b() - 44, r.w - 200, 30}, 12.5f, th.dim);
        if (hidden || parts) button(id("lparts"), {r.r() - 22 - 130, r.b() - 46, 130, 32}, 0, parts ? T(L"Hide them", L"خبّيهم") : T(L"Show them", L"ورجيني إياهم"), [this] { parts = !parts, scroll = 0; });
    }
    void head_of() {
        Rc c{r.x + 22, r.y + 78, r.w - 44, 72};
        fill(c, 18 * th.radius, th.fill), face_of(at, {c.x + 18, c.y + 16, 40, 40});
        text(at.name, {c.x + 74, c.y + 13, c.w - 260, 26}, 18, th.text, LEFT, 700);
        text(at.maker + (at.version.empty() ? L"" : (at.maker.empty() ? L"" : L"  ·  ") + ltr(at.version)), {c.x + 74, c.y + 39, c.w - 260, 20}, 12.5f, th.dim);
        if (at.size > 0) text(sz(at.size), {c.r() - 150, c.y, 130, c.h}, 14, th.text, RIGHT, 600);
    }
    void p_ask() {
        head_of();
        float y = r.y + 172;
        text(T(L"Take this program off the PC?", L"بدك تشيل هالبرنامج عن الجهاز؟"), {r.x + 26, y, r.w - 52, 30}, 19, th.text, LEFT, 700), y += 42;
        if (at.store) note_(y, 0xE719, T(L"It comes from the Store: Windows itself removes it, for this user, together with its settings.", L"من المتجر: ويندوز نفسه بيشيله، لهالمستخدم، ومعه إعداداته."), th.accent), y += 48;
        else {
            note_(y, 0xE74C, T(L"Barq starts the uninstaller of the program itself. Save your work in it first.", L"برق بيشغّل أداة الإزالة تبعت البرنامج نفسه. احفظ شغلك فيه أول."), th.accent), y += 48;
            note_(y, 0xEA18, T(L"If it needs an administrator, Windows will ask you.", L"إذا بده صلاحية مسؤول، ويندوز رح يسألك."), th.accent), y += 48;
            note_(y, 0xE721, T(L"Afterwards Barq shows what stayed behind. You decide about each thing.", L"وبعدها برق بيورجيك شو ضل وراه، وإنت بتقرر عن كل إشي."), th.accent), y += 54;
            wstring a, e = start_words(at, &a);
            text(T(L"What is started:", L"اللي رح يشتغل:"), {r.x + 26, y, r.w - 52, 20}, 12, th.dim, LEFT, 600), text(ltr(e + (a.empty() ? L"" : L"  " + a)), {r.x + 26, y + 20, r.w - 52, 40}, 12.5f, th.text, LEFT, 400, TF_WRAP | TF_TOP);
        }
        button(id("lno"), {r.r() - 24 - 390, r.b() - 60, 150, 40}, 0, T(L"Leave it", L"خليه"), [this] { back(); });
        button(id("lyes"), {r.r() - 24 - 230, r.b() - 60, 230, 40}, 0xE74D, at.store ? T(L"Remove it", L"شيله") : T(L"Start its uninstaller", L"شغّل أداة الإزالة"), [this] { go(); }, true);
    }
    void p_runs() {
        head_of();
        bool w = st == LOOKS;
        ring(r.cx(), r.cy() - 30, 26, 5, .3f, th.accent, th.fill2);
        text(w ? T(L"Looking for what stayed behind...", L"بدوّر عاللي ضل...") : at.store ? T(L"Windows removes it...", L"ويندوز عم يشيله...") : T(L"Its uninstaller is open", L"أداة الإزالة مفتوحة"), {r.x, r.cy() + 12, r.w, 28}, 17, th.text, CENTER, 650);
        if (w || at.store) return;
        text(stays ? T(L"It still seems to be installed. Barq looks for nothing before it is gone.", L"لسا مبيّن إنه مثبّت. وبرق ما بيدوّر على إشي قبل ما يروح.") : T(L"Finish it there. Barq notices when the program is gone.", L"خلّصها من هناك. برق بينتبه لما يروح البرنامج."), {r.x + 60, r.cy() + 42, r.w - 120, 24}, 13, stays ? rgb(0xf5a524) : th.dim, CENTER);
        button(id("lback"), {r.cx() - 210, r.b() - 60, 150, 40}, 0, T(L"Back to the list", L"رجوع للقائمة"), [this] { load(), back(); });
        button(id("ldone"), {r.cx() - 50, r.b() - 60, 260, 40}, 0xE721, T(L"It is done, look now", L"خلصت، دوّر هسا"), [this] { look(true); }, true);
    }
    wstring words(const Left& x) const {
        switch (x.why) {
        case W_HERE: return T(L"The program was installed here", L"البرنامج كان مثبّت هون");
        case W_NAME: return T(L"Has exactly its name", L"نفس اسمه بالضبط");
        case W_MAKER: return T(L"Has its name, in the folder of its maker", L"نفس اسمه، جوّا مجلد الشركة");
        case W_LINK: return T(L"A link to a program that is gone", L"اختصار لبرنامج راح");
        case W_KEY: return T(L"Its entry in the list of programs", L"سطره بقائمة البرامج");
        case W_SOFT: return T(L"Settings under its name", L"إعدادات باسمه");
        case W_START: return T(L"Starts with Windows, but the file is gone", L"بيفتح مع الويندوز، بس الملف راح");
        }
        return T(L"An empty folder under its name", L"مجلد فاضي باسمه");
    }
    void p_found() {
        head_of();
        float y = r.y + 160;
        if (left.empty()) {
            glyph(0xE73E, {r.x, r.cy() - 60, r.w, 40}, 32, th.accent), text(T(L"Nothing stayed behind that Barq can be sure enough about", L"ما ضل وراه إشي برق متأكد منه كفاية"), {r.x, r.cy() - 8, r.w, 28}, 16, th.text, CENTER, 650);
            if (shy) text(fmt(T(L"%d places were left out: another program may use them", L"في %d أماكن تركناها: يمكن برنامج ثاني بيستعملها"), shy), {r.x, r.cy() + 22, r.w, 24}, 13, th.dim, CENTER);
            button(id("lok"), {r.cx() - 75, r.b() - 60, 150, 40}, 0, T(L"Good", L"تمام"), [this] { load(), back(); }, true);
            return;
        }
        text(T(L"This stayed behind, as far as Barq can tell", L"هاد اللي ضل وراه، قد ما برق بيعرف"), {r.x + 26, y, r.w - 52, 24}, 15.5f, th.text, LEFT, 700);
        text(T(L"Tick only what you do not need. Files go to the Recycle Bin, keys are copied to a file first.", L"علّم بس عاللي ما بدك إياه. الملفات بتروح عالسلة، والمفاتيح بتنسخ لملف أول."), {r.x + 26, y + 24, r.w - 52, 20}, 12.5f, th.dim), y += 54;
        rows({r.x + 22, y, r.w - 44, r.b() - 74 - y}, left.size(), 68, [&](size_t i, Rc c) {
            auto& x = left[i];
            c.h -= 6;
            uint64_t k = id("lf", i);
            fill(c, 14 * th.radius, mix(th.fill, th.accent, x.on ? .14f : 0.f));
            tick(k, {c.x + 14, c.cy() - 12, 24, 24}, x.on, [this, i] { left[i].on = !left[i].on, sure = false; });
            glyph(x.kind == DIR_ ? 0xE8B7 : x.kind == LINK_ ? 0xE71B : x.kind == START_ ? 0xE7E8 : 0xE74C, {c.x + 48, c.y, 24, c.h}, 15, th.accent);
            wstring p = x.kind == KEY_ || x.kind == START_ ? wstring(x.lm ? L"HKLM\\" : L"HKCU\\") + x.path + (x.value.empty() ? L"" : L"  →  " + x.value) : x.path;
            hit(k ^ 9, {c.x + 48, c.y, c.w - 48, c.h}, nullptr, CLICK, p);
            float room = c.w - 82 - 176;
            p = shorter(p, room);
            text(ltr(p), {c.x + 82, c.y + 9, room, 22}, 13, th.text, LEFT, 600);
            wstring sub = words(x) + (x.kind == DIR_ && x.files ? L"  ·  " + sz(x.bytes) + L"  ·  " + (x.files == 1 ? wstring(T(L"one file", L"ملف واحد")) : fmt(T(L"%d files", L"%d ملف"), x.files)) : L"");
            float w_ = tw(sub, 12) + 10;
            text(sub, {c.x + 82, c.y + 33, room, 18}, 12, th.dim);
            if (x.own) { wstring o = T(L"may hold your own things", L"ممكن فيه أشياء إلك"); float ow = tw(o, 11.5f, 650) + 18; Rc b{c.x + 82 + std::min(w_, room - ow), c.y + 32, ow, 20}; fill(b, 10, rgb(0xf5a524, .22f)), text(o, b, 11.5f, rgb(0xffb83d), CENTER, 650); }
            text(x.sure == 3 ? T(L"certain", L"أكيد") : x.sure == 2 ? T(L"likely", L"غالباً") : T(L"perhaps", L"يمكن"), {c.r() - 168, c.y, 110, c.h}, 12.5f, x.sure == 3 ? th.accent : th.dim, RIGHT, 650);
            if (x.kind == DIR_ || x.kind == LINK_) iconbtn(k ^ 5, {c.r() - 46, c.cy() - 16, 32, 32}, 0xE838, [p = x.path] { if (!only_said(L"show " + p)) run(L"explorer.exe", L"/select,\"" + p + L"\""); }, T(L"Look into it yourself", L"شوفه بنفسك"), 13);
        });
        int n = 0;
        bool own = false;
        for (auto& x : left) if (x.on) ++n, own |= x.own;
        if (shy) text(fmt(T(L"%d more places were left out: another program may use them", L"وفي %d أماكن تركناها: يمكن برنامج ثاني بيستعملها"), shy), {r.x + 26, r.b() - 56, r.w - 500, 32}, 12, th.dim, LEFT, 400, TF_WRAP);
        button(id("lnone"), {r.r() - 24 - 440, r.b() - 60, 160, 40}, 0, T(L"Leave everything", L"خلّي كل إشي"), [this] { load(), back(); });
        button(id("ltake"), {r.r() - 24 - 270, r.b() - 60, 270, 40}, n ? 0xE74D : 0, busy ? T(L"One moment...", L"لحظة...") : !n ? T(L"Nothing is ticked", L"ما علّمت على إشي") : sure ? own ? T(L"Yes, also my own things", L"أكيد، وحتى أشيائي") : fmt(T(L"Yes, take away %d", L"أكيد، شيل %d"), n) : fmt(T(L"Take away what is ticked (%d)", L"شيل اللي معلّم (%d)"), n), [this, n] { if (!n || busy) return; if (!sure) { sure = true; return; } remove(); }, n > 0);
    }
    void p_went() {
        head_of();
        glyph(failed ? 0xE7BA : 0xE73E, {r.x, r.cy() - 70, r.w, 40}, 32, failed ? rgb(0xf5a524) : th.accent);
        text(took ? fmt(T(L"%d taken away", L"انشال %d"), took) : wstring(T(L"Nothing was taken away", L"ما انشال إشي")), {r.x, r.cy() - 16, r.w, 28}, 18, th.text, CENTER, 700);
        text(failed ? fmt(T(L"%d stayed: something still uses them, or Windows did not allow it", L"ضل %d: في إشي لسا بيستعملهم، أو ويندوز ما سمح"), failed) : wstring(T(L"The list \"Taken away\" shows it all, and how to get it back.", L"قائمة \"اللي انشال\" بتورجيك كل إشي، وكيف ترجّعه.")), {r.x, r.cy() + 14, r.w, 24}, 13, th.dim, CENTER);
        button(id("lok"), {r.cx() - 75, r.b() - 60, 150, 40}, 0, T(L"Good", L"تمام"), [this] { load(), back(); }, true);
    }
    void p_gone() {
        rows({r.x + 22, r.y + 80, r.w - 44, r.h - 80 - 54}, gone.size(), 62, [&](size_t i, Rc c) {
            size_t n = gone.size() - 1 - i; // the latest first
            auto& g = gone[n];
            c.h -= 6;
            bool reg = g.kind == KEY_ || g.kind == START_;
            uint64_t k = id("lg", n);
            fill(c, 14 * th.radius, th.fill), glyph(reg ? 0xE74C : g.kind == LINK_ ? 0xE71B : 0xE8B7, {c.x + 14, c.y, 24, c.h}, 15, th.accent);
            wstring p = (reg ? g.lm ? L"HKLM\\" : L"HKCU\\" : L"") + g.path + (g.value.empty() ? L"" : L"  →  " + g.value);
            hit(k ^ 9, {c.x + 50, c.y, c.w - 50 - 190, c.h}, nullptr, CLICK, p);
            text(ltr(shorter(p, c.w - 50 - 194)), {c.x + 50, c.y + 7, c.w - 50 - 190, 22}, 13, th.text, LEFT, 600);
            text(g.program + L"  ·  " + ltr(g.when), {c.x + 50, c.y + 30, c.w - 50 - 190, 18}, 12, th.dim);
            Rc b{c.r() - 172, c.cy() - 17, 160, 34};
            if (g.back) text(T(L"brought back", L"رجع"), b, 12.5f, th.accent, CENTER, 600);
            else if (reg) button(k, b, 0xE7A7, T(L"Bring back", L"رجّعه"), [this, n] {
                if (busy || n >= gone.size()) return;
                busy = true;
                bg([g = gone[n], n] { bool ok = bring_back(g, land_now()); ui([ok, g, n] { extern void leave_back(bool, const wstring&, size_t); leave_back(ok, g.path, n); }); });
            });
            else button(k, b, 0xE74D, T(L"Recycle Bin", L"سلة المحذوفات"), [] { if (!only_said(L"open bin")) run(L"explorer.exe", L"shell:RecycleBinFolder"); });
        });
        if (gone.empty()) text(T(L"Nothing was taken away so far", L"لسا ما انشال إشي"), {r.x, r.cy() - 20, r.w, 30}, 14, th.dim, CENTER);
        text(T(L"Files come back from the Recycle Bin: right click, Restore. Keys come back from their copy.", L"الملفات بترجع من السلة: كبسة يمين، استعادة. والمفاتيح بترجع من نسختها."), {r.x + 24, r.b() - 44, r.w - 48, 30}, 12.5f, th.dim);
    }
    void paint() override {
        face(0xE74D, T(L"Uninstall programs", L"إزالة البرامج"), T(L"With their own uninstaller, and a look at what stays behind", L"بأداة البرنامج نفسه، ونظرة عاللي بيضل وراه"));
        if (st == LIST) segs(id("ltab"), {r.r() - 62 - 300, r.y + 17, 300, 36}, {T(L"Programs", L"البرامج"), T(L"Taken away", L"اللي انشال")}, tab, [this](int i) { tab = i, scroll = 0; if (i) gone = log_read(); });
        if (st == LIST) tab ? p_gone() : p_list();
        else if (st == ASK) p_ask();
        else if (st == RUNS || st == LOOKS) p_runs();
        else if (st == FOUND) p_found();
        else p_went();
    }
};
}
static LeaveWin* win = nullptr;
static constexpr UINT_PTR T_LEAVE = 381;
void LeaveWin::closed() { dead = true, KillTimer(host, T_LEAVE); if (win == this) win = nullptr; icons_trim(); }
void leave_back(bool ok, const wstring& path, size_t n) {
    if (ok) { auto v = log_read(); if (n < v.size() && v[n].path == path) v[n].back = true, write_file(log_file(), utf8(log_text(v))); }
    else note_say({L"", 0xE7BA, T(L"It could not be brought back", L"ما زبط يرجع"), T(L"Its copy is still in the folder of Barq", L"نسخته لسا بمجلد برق"), {0, 0, 0, 0}, true}, 5000);
    if (win) win->busy = false, win->gone = log_read(), win->touch();
}
void LeaveWin::load() {
    bg([] {
        auto v = programs(land_now());
#ifndef BARQ_PROF
        store_apps(v);
#endif
        ui([v] { if (win) win->all = v, win->ready = true, win->touch(); });
    });
}
void LeaveWin::go() { // only ever from the button under the question
    st = RUNS, stays = false;
    if (at.store) {
        return bg([p = at] {
            wstring bad;
            if (!only_said(L"remove " + p.id)) try {
                auto o = winrt::Windows::Management::Deployment::PackageManager().RemovePackageAsync(p.id).get();
                if (FAILED(o.ExtendedErrorCode())) bad = fmt(L"%08X", (unsigned)(HRESULT)o.ExtendedErrorCode());
            } catch (const winrt::hresult_error& e) { bad = fmt(L"%08X", (unsigned)(HRESULT)e.code()); }
            ui([p, bad] {
                note_say({L"", (wchar_t)(bad.empty() ? 0xE73E : 0xE7BA), p.name, bad.empty() ? wstring(T(L"is no longer on this PC", L"ما عاد عالجهاز")) : fmt(T(L"Windows could not remove it (%s)", L"ويندوز ما قدر يشيله (%s)"), bad.c_str()), {0, 0, 0, 0}, true}, 5000);
                if (win && win->st == RUNS) win->load(), win->back(), win->touch();
            });
        });
    }
    wstring a, e = start_words(at, &a);
#ifdef BARQ_PROF
    only_said(L"uninstall " + last_of(e) + L" " + a);
    if (Land l = land_now(); under(at.dir, data_dir())) RegDeleteTreeW(l.root(at.lm), at.at.c_str()), DeleteFileW((at.dir + L"\\uninst.exe").c_str()); // a made-up uninstaller that forgets half of it
#else
    bg([e, a, d = dir_of(e)] {
        SHELLEXECUTEINFOW x{sizeof x};
        x.fMask = SEE_MASK_NOASYNC, x.lpFile = e.c_str(), x.lpParameters = a.c_str(), x.lpDirectory = d.c_str(), x.nShow = SW_SHOWNORMAL;
        if (!ShellExecuteExW(&x)) ui([c = GetLastError()] {
            if (win && win->st == RUNS) win->st = ASK, win->touch();
            if (c != ERROR_CANCELLED) note_say({L"", 0xE7BA, T(L"Its uninstaller did not start", L"أداة الإزالة ما اشتغلت"), T(L"Try it in the settings of Windows", L"جرّبها من إعدادات ويندوز"), {0, 0, 0, 0}, true}, 5000);
        });
    });
#endif
    SetTimer(host, T_LEAVE, 2000, [](HWND h, UINT, UINT_PTR t, DWORD) { if (win && win->st == RUNS && !win->at.store) { if (!key_there(root_now(win->at.lm), win->at.at)) win->look(false); } else KillTimer(h, t); });
}
void LeaveWin::look(bool asked) {
    if (still_here(at, land_now())) { stays = asked; return; }
    st = LOOKS, touch();
    bg([p = at] {
        Sleep(1500); // it still tidies up behind itself
        Land l = land_now();
        auto others = programs(l);
#ifndef BARQ_PROF
        store_apps(others);
#endif
        std::erase_if(others, [&](auto& o) { return o.at == p.at && o.lm == p.lm; });
        int shy = 0;
        auto v = leftovers(p, others, l, &shy);
        ui([v, shy] { if (win && win->st == LOOKS) win->left = v, win->shy = shy, win->st = FOUND, win->scroll = 0, win->sure = false, win->touch(); });
    });
}
void LeaveWin::remove() {
    busy = true, sure = false;
    vector<Left> v;
    for (auto& x : left) if (x.on) v.push_back(x);
    bg([v, p = at] {
        Land l = land_now();
        auto others = programs(l);
        std::erase_if(others, [&](auto& o) { return o.at == p.at && o.lm == p.lm; });
        int ok = 0, bad = 0;
        for (auto& x : v) {
            Gone g;
            if (!take_away(x, p, others, l, g)) { ++bad; continue; }
            auto log = log_read();
            log.push_back(g), write_file(log_file(), utf8(log_text(log))), ++ok; // after each one, not only at the end
        }
        ui([ok, bad] { if (win) win->busy = false, win->took = ok, win->failed = bad, win->st = WENT, win->touch(); });
    });
}
void leave_open() {
    if (!win) win = new LeaveWin, win->open_as(940, 720, T(L"Uninstall programs", L"إزالة البرامج"), false), win->load();
    win->show(true), activate(win->h);
}
void leave_rows(Surface& u, Rows& s) {
    s.head(T(L"Programs", L"البرامج"));
    Rc r = s.row(T(L"Uninstall programs", L"إزالة البرامج"), T(L"With their own uninstaller. Afterwards it shows what stayed behind, and you decide.", L"بأداة البرنامج نفسه. وبعدها بيورجيك شو ضل وراه، وإنت بتقرر."), 58, 150, 0xE74D);
    u.button(id("leaveopen"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Open", L"افتح"), leave_open, true);
}

// ================================================================ made-up trees and a registry of their own, nothing of this PC
bool selftest_leave() {
    bool ok = true;
    auto say = [&](bool good, const char* what) {
        if (!good) ok = false;
#ifdef BARQ_PROF
        if (!good) printf("FAILED leave: %s\n", what);
#else
        (void)what;
#endif
    };
    say(squash(L"Foo-Player 3!") == L"fooplayer3" && plain(L"Foo Player 3.2.1 (x64)") == L"Foo Player" && plain(L"Portal 2") == L"Portal 2" && plain(L"v2.0 Foo 64-bit [en]") == L"Foo" && maker_of(L"Quiet Desk, Ltd.") == L"quietdesk", "names");
    say(common(L"vlc") && common(L"2048") && common(L"games") && common(L"microsoft") && common(L"") && !common(L"paperkite"), "common names");
    say(tidy(L"\"C:\\a\\b\\\"") == L"C:\\a\\b" && tidy(L"C:\\").empty() && tidy(L"C:/x/../y") == L"C:\\y" && tidy(L"\\\\pc\\x").empty() && tidy(L"rel\\x").empty(), "paths");
    wstring a;
    say(cut(L"\"C:\\a b\\u.exe\" /x \"y\"", &a) == L"C:\\a b\\u.exe" && a == L"/x \"y\"" && cut(L"C:\\a b\\u.exe /S", &a) == L"C:\\a b\\u.exe" && a == L"/S" && cut(L"\"C:\\x").empty() && cut(L"MsiExec.exe /I{1}", &a) == L"MsiExec.exe" && a == L"/I{1}", "commands");

    wstring b = tidy(data_dir()) + L"\\pc", hv = data_dir() + L"\\pc.hiv";
    HKEY h = nullptr;
    if (RegLoadAppKeyW(hv.c_str(), &h, KEY_ALL_ACCESS, 0, 0)) return false;
    Land l = made_up(h, b);
    auto s = [](HKEY k, const wstring& at, const wchar_t* n, const wstring& v) { RegSetKeyValueW(k, at.c_str(), n, REG_SZ, v.c_str(), (DWORD)(v.size() + 1) * 2); };
    auto dir = [&](const wstring& d) { SHCreateDirectoryExW(nullptr, (b + L"\\" + d).c_str(), nullptr); };
    auto file = [&](const wstring& d, const wchar_t* n = L"f.bin", size_t z = 100) { dir(d), write_file(b + L"\\" + d + L"\\" + n, string(z, 'x')); };
    auto prog = [&](bool lm, const wchar_t* under_, const wchar_t* id_, const wchar_t* name, const wchar_t* maker, const wstring& where) {
        wstring at = wstring(under_) + L"\\" + id_;
        HKEY r = l.root(lm);
        s(r, at, L"DisplayName", name), s(r, at, L"Publisher", maker), s(r, at, L"InstallLocation", where.empty() ? L"" : b + L"\\" + where), s(r, at, L"UninstallString", L"\"" + b + L"\\" + where + L"\\un.exe\" /S"), s(r, at, L"InstallDate", L"20260102");
    };
    prog(true, UNIN, L"Paper Kite_is1", L"Paper Kite 4.2 (x64)", L"North Hill Inc.", L"Program Files\\North Hill\\Paper Kite");
    prog(true, UNIN32, L"Kestrel", L"Kestrel", L"North Hill Inc.", L"Program Files (x86)\\Kestrel");
    prog(false, UNIN, L"KestrelPro", L"Kestrel Pro", L"Somebody", L"Users\\me\\AppData\\Local\\KestrelPro");
    prog(true, UNIN, L"Run2022", L"Example C++ Runtime", L"Example", L"Program Files\\Example");
    prog(true, UNIN, L"Barq", L"Barq", L"", L"Barq");
    prog(true, UNIN, L"Hidden1", L"Hidden", L"", L"Hidden");
    DWORD one = 1, kb = 2048;
    RegSetKeyValueW(l.lm, (wstring(UNIN) + L"\\Hidden1").c_str(), L"SystemComponent", REG_DWORD, &one, 4), RegSetKeyValueW(l.lm, (wstring(UNIN) + L"\\Paper Kite_is1").c_str(), L"EstimatedSize", REG_DWORD, &kb, 4);
    auto all = programs(l);
    auto of = [&](const wchar_t* n) { for (auto& p : all) if (p.id == n) return p; return Prog{}; };
    Prog kite = of(L"Paper Kite_is1");
    say(all.size() == 4 && kite.size == 2048 * 1024. && kite.date == 20260102 && kite.lm && of(L"Run2022").leave == 1 && of(L"KestrelPro").at == wstring(UNIN) + L"\\KestrelPro" && !of(L"KestrelPro").lm, "the list");

    // what it leaves behind, and what only looks like it
    file(L"Program Files\\North Hill\\Paper Kite\\bin"), file(L"Program Files\\Paper Kite Extras"), file(L"Program Files\\Paper"), file(L"Program Files\\Common Files\\Paper Kite");
    file(L"ProgramData\\paper-kite"), file(L"Users\\me\\AppData\\Local\\North Hill\\Paper Kite\\Cache"), file(L"Users\\me\\AppData\\Local\\North Hill\\Kestrel"), file(L"Users\\me\\AppData\\Roaming\\PaperKite\\Saves", L"one.sav"), file(L"Users\\me\\Documents\\Paper Kite"), file(L"Users\\me\\AppData\\Local\\Microsoft\\Paper Kite");
    dir(L"Users\\me\\AppData\\Roaming\\Start\\Paper Kite"), dir(L"Users\\me\\AppData\\Local\\Programs\\Paper Kite"), file(L"Outside\\keep");
    file(L"Users\\me\\AppData\\Local\\KestrelPro"), file(L"ProgramData\\Kestrel"), file(L"Program Files (x86)\\Kestrel");
    s(l.cu, L"Software\\North Hill\\Paper Kite", L"Theme", L"blue \"x\" \\ y"), s(l.cu, L"Software\\North Hill\\Paper Kite\\Deep", nullptr, L"default"), s(l.cu, L"Software\\North Hill\\Kestrel", L"a", L"b"), s(l.lm, L"Software\\Paper Kite Extras", L"a", L"b"), s(l.cu, L"Software\\Microsoft\\Paper Kite", L"a", L"b"), s(l.cu, L"Software\\Classes\\Paper Kite", L"a", L"b");
    ULONGLONG eight = 0x1122334455667788;
    const wchar_t many[] = L"one\0two\0";
    RegSetKeyValueW(l.cu, L"Software\\North Hill\\Paper Kite\\Deep", L"q", REG_QWORD, &eight, 8), RegSetKeyValueW(l.cu, L"Software\\North Hill\\Paper Kite\\Deep", L"m", REG_MULTI_SZ, many, sizeof many), RegSetKeyValueW(l.cu, L"Software\\North Hill\\Paper Kite\\Deep", L"d", REG_DWORD, &kb, 4), RegSetKeyValueW(l.cu, L"Software\\North Hill\\Paper Kite\\Deep", L"none", REG_BINARY, nullptr, 0), s(l.cu, L"Software\\North Hill\\Paper Kite\\Deep", L"lines", L"a\r\nb");
    const wchar_t* RUNK = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    s(l.cu, RUNK, L"Kite", L"\"" + kite.dir + L"\\kite.exe\" /tray"), s(l.cu, RUNK, L"Other", L"\"" + b + L"\\Outside\\o.exe\"");
    l.starts = {{L"Kite", L"\"" + kite.dir + L"\\kite.exe\" /tray", HKEY_CURRENT_USER, false, false, true}, {L"Other", L"\"" + b + L"\\Outside\\o.exe\"", HKEY_CURRENT_USER, false, false, true}};
    auto link = [&](const wstring& f, const wstring& to) {
        ComPtr<IShellLinkW> q;
        ComPtr<IPersistFile> p;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&q))) && SUCCEEDED(q.As(&p))) q->SetPath(to.c_str()), p->Save((l.menus[0] + L"\\" + f).c_str(), TRUE);
    };
    link(L"Kite.lnk", kite.dir + L"\\kite.exe"), link(L"Other.lnk", b + L"\\Outside\\o.exe"), link(L"Still.lnk", kite.dir + L"\\bin\\f.bin");
    wstring junction = L"cmd.exe /d /c mklink /J \"" + b + L"\\Program Files\\PaperKite\" \"" + b + L"\\Outside\" >nul";
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, junction.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) WaitForSingleObject(pi.hProcess, 5000), CloseHandle(pi.hProcess), CloseHandle(pi.hThread);
    say(there(b + L"\\Program Files\\PaperKite\\keep"), "a link for the next check");

    vector<Prog> others;
    for (auto& p : all) if (p.id != kite.id) others.push_back(p);
    int shy = 0;
    auto v = leftovers(kite, others, l, &shy);
    auto has = [&](const wstring& p) { for (auto& x : v) if (x.path == p || x.path == b + L"\\" + p) return x.sure; return 0; };
    say(has(L"Program Files\\North Hill\\Paper Kite") == 3 && has(L"ProgramData\\paper-kite") == 2 && has(L"Users\\me\\AppData\\Local\\North Hill\\Paper Kite") == 2 && has(L"Users\\me\\AppData\\Roaming\\PaperKite") == 2 && has(L"Users\\me\\AppData\\Roaming\\Start\\Paper Kite") == 3, "folders that are its own");
    say(has(l.menus[0] + L"\\Kite.lnk") == 3 && has(L"Software\\North Hill\\Paper Kite") == 2 && has(kite.at) == 3 && has(RUNK) == 3, "links, keys, the start");
    say(v.size() == 10, "and nothing else");
#ifdef BARQ_PROF
    if (v.size() != 10) for (auto& x : v) printf("      %d %ls %ls\n", x.sure, x.path.c_str(), x.value.c_str());
#endif
    int ticked = 0;
    for (auto& x : v) { ticked += x.on; if (x.on) say(x.kind == DIR_ && !x.files && x.sure == 3, "only an empty certain one is ticked"); if (x.path.ends_with(L"Roaming\\PaperKite")) say(x.own && x.files == 1, "saves are marked"); }
    say(ticked == 1, "nearly nothing is ticked");
    // somebody else is still here
    say(leftovers(of(L"Kestrel"), {kite, of(L"KestrelPro")}, l, &shy).size() == 1 && shy > 0, "a name others have too"); // only its own line in the list
    say(leftovers(of(L"Run2022"), {}, l).empty(), "a runtime is left alone");
    Prog odd = kite;
    odd.name = L"Games", odd.id = L"Games", odd.dir = b + L"\\Program Files", odd.at = L"Software\\none";
    say(leftovers(odd, {}, l).empty(), "a name that says nothing, a place that is everybody's");
    odd = kite, odd.at = L"Software\\none", odd.dir = b + L"\\Program Files\\North Hill"; // a program that calls the folder of its maker its own
    for (auto& x : leftovers(odd, others, l)) say(x.path != odd.dir, "the folder of the maker");
    Prog nested = others[0];
    nested.dir = kite.dir + L"\\bin", nested.name = L"Guest";
    say(!may(kite.dir, l, {nested}) && may(kite.dir, l, {}), "somebody lives inside");
    for (auto p : {b + L"\\Program Files", b, b + L"\\Users\\me", b + L"\\Users\\me\\Documents\\Paper Kite", b + L"\\Program Files\\Common Files\\Paper Kite", b + L"\\Program Files\\PaperKite", b + L"\\Program Files\\PaperKite\\keep", b + L"\\Users\\me\\AppData\\Local\\Microsoft\\Paper Kite", wstring(L"C:\\"), wstring(L"C:\\Windows"), wstring(L"C:\\Users"), wstring(L"D:\\Paper Kite")}) say(!may(p, l, {}), "forbidden places");

    // its uninstaller
    wstring args;
    say(start_words(kite, &args).ends_with(L"\\un.exe") && args == L"/S", "its own uninstaller");
    Prog msi = kite;
    msi.msi = true, msi.id = L"{11111111-2222-3333-4444-555555555555}";
    say(start_words(msi, &args).ends_with(L"\\msiexec.exe") && args == L"/X" + msi.id, "the installer of Windows");
    say(!still_here(kite, l), "the key stands there, but the uninstaller is gone");
    write_file(kite.dir + L"\\un.exe", "x");
    say(still_here(kite, l) && still_here(msi, l), "still installed");
    msi = kite, msi.cmd = L"rundll32.exe x.dll,Remove", say(still_here(msi, l), "a command without a path");
    DeleteFileW((kite.dir + L"\\un.exe").c_str());

    // a key goes and comes back exactly
    wstring body, again;
    Left soft;
    for (auto& x : v) if (x.why == W_SOFT) soft = x;
    Gone g;
    say(key_text(l.cu, root_name(false), soft.path, nullptr, body) && body.find(L"\"Theme\"=\"blue \\\"x\\\" \\\\ y\"\r\n") != wstring::npos && body.find(L"@=\"default\"") != wstring::npos && body.find(L"dword:00000800") != wstring::npos && body.find(L"\"q\"=hex(b):88,77,66,55,44,33,22,11") != wstring::npos, "a key as text");
    say(take_away(soft, kite, others, l, g) && !key_there(l.cu, soft.path) && key_there(l.cu, L"Software\\North Hill\\Kestrel") && !g.file.empty(), "a key is taken away");
    say(bring_back(g, l) && key_text(l.cu, root_name(false), soft.path, nullptr, again) && again == body, "and comes back as it was");
    Left run_{};
    for (auto& x : v) if (x.kind == START_) run_ = x;
    Gone g2;
    say(take_away(run_, kite, others, l, g2) && get(l.cu, L"x").empty() && reg_str(l.cu, RUNK, L"Kite").empty() && !reg_str(l.cu, RUNK, L"Other").empty(), "one value of many");
    say(bring_back(g2, l) && !reg_str(l.cu, RUNK, L"Kite").empty(), "and back");
    vector<Put> none;
    say(!reg_parse("", false, none) && !reg_parse(reg_file(L"[-HKEY_CURRENT_USER\\Software\\X]\r\n"), false, none) && !reg_parse(reg_file(L"[HKEY_LOCAL_MACHINE\\Software\\X]\r\n"), false, none) && !reg_parse(reg_file(L"\"a\"=\"b\"\r\n"), false, none) && !reg_parse(reg_file(L"[HKEY_CURRENT_USER\\X]\r\n\"a=b\r\n"), false, none), "strange copies");
    // the log
    auto log = log_parse(log_text({g, g2}) + L"rubbish\n2026\t9\ta\tb\tc\td\t0\t0\n2026\t2\ta\tb\t-\t..\\x.reg\t0\t0\n");
    say(log.size() == 2 && log[0].path == g.path && log[0].file == g.file && log[1].value == L"Kite" && !log[1].back, "the log");
#ifdef BARQ_PROF // only a test build has a bin of its own
    for (auto& x : v) if (x.kind == DIR_ || x.kind == LINK_) { Gone q; say(take_away(x, kite, others, l, q) && !there(x.path), "files go to the bin"); }
    say(there(b + L"\\Outside\\keep\\f.bin") && there(b + L"\\Program Files\\Paper Kite Extras\\f.bin") && there(b + L"\\Users\\me\\Documents\\Paper Kite\\f.bin") && there(b + L"\\Program Files (x86)\\Kestrel\\f.bin") && there(b + L"\\Users\\me\\AppData\\Local\\North Hill\\Kestrel\\f.bin"), "everything else stays");
#endif
    // the made-up PC goes again
    RegCloseKey(l.cu), RegCloseKey(l.lm), RegCloseKey(h);
    RemoveDirectoryW((b + L"\\Program Files\\PaperKite").c_str()); // only the link
    for (wstring d : {b, keep_dir(), data_dir() + L"\\bin"}) {
        int n = 0;
        for (int i = 0; i < 40 && there(d); ++i) { junk_sweep(d, 0, true, n); if (!RemoveDirectoryW(d.c_str())) Sleep(10); }
    }
    WIN32_FIND_DATAW f;
    if (HANDLE q = FindFirstFileW((data_dir() + L"\\pc.hiv*").c_str(), &f); q != INVALID_HANDLE_VALUE) { do SetFileAttributesW((data_dir() + L"\\" + f.cFileName).c_str(), FILE_ATTRIBUTE_NORMAL), DeleteFileW((data_dir() + L"\\" + f.cFileName).c_str()); while (FindNextFileW(q, &f)); FindClose(q); }
    return ok;
}
#ifdef BARQ_PROF
void test_leave(int n) {
    if (n == 1) bg([] { // how many there are on this PC, no names; it only reads
        Land l;
        auto v = programs(l);
        int leave = 0, dated = 0, sized = 0, place = 0, cmds = 0;
        for (auto& p : v) leave += p.leave > 0, dated += p.date > 0, sized += p.size > 0, place += !p.dir.empty(), cmds += p.msi || there(cut(p.cmd));
        size_t n = v.size();
        LARGE_INTEGER a, b, f;
        QueryPerformanceFrequency(&f), QueryPerformanceCounter(&a), store_apps(v), QueryPerformanceCounter(&b);
        int sys = 0;
        for (size_t i = n; i < v.size(); ++i) sys += v[i].leave > 0;
        write_file(data_dir() + L"\\leave.txt", utf8(fmt(L"%d programs: %d to be left, %d with a date, %d with a size, %d with a place, %d whose uninstaller is there; %d of the Store in %.0f ms, %d of them to be left\n", (int)n, leave, dated, sized, place, cmds, (int)(v.size() - n), (b.QuadPart - a.QuadPart) * 1000. / f.QuadPart, sys)));
    });
    if (n == 2) { // our way to write a key against that of Windows, for a key that says nothing about anybody
        wstring o;
        key_text(HKEY_LOCAL_MACHINE, root_name(true), L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Time Zones\\Jordan Standard Time", nullptr, o), write_file(data_dir() + L"\\ours.reg", reg_file(o));
    }
    if (n >= 10 && win) { // the steps of the window
        if (n == 10) for (auto& p : win->all) if (p.id == L"Paper Kite") win->at = p, win->st = ASK;
        if (n == 11) win->go();
        if (n == 12) { for (auto& x : win->left) x.on = true; }
        if (n == 13) win->remove();
        if (n == 14) win->back(), win->tab = 1, win->gone = log_read();
        if (n == 15) win->st = RUNS;
        if (n == 16) win->scroll = win->most;
        win->touch();
    }
}
#endif
