// Look at a file before opening it: who signed it, where it came from, its checksum, and what the Defender of this PC
// says. Everything happens here, nothing is sent anywhere, and nothing is changed or deleted.
#include "filewin.h"
#include <wincrypt.h>
#include <wintrust.h>
#include <softpub.h>
#include <mscat.h>
#include <atomic>

namespace {
enum { SIG_WAIT, SIG_OK, SIG_NONE, SIG_KIND, SIG_BAD, SIG_OLD, SIG_STRANGER, SIG_REFUSED, SIG_ODD };
struct Sig { int st = SIG_WAIT; wstring who; bool list = false; LONG code = 0; }; // list: named in a catalogue of Windows, not in the file
struct Zone { int id = -1; wstring host; };                                       // -1: no mark
enum { SCAN_RUNS, SCAN_CLEAN, SCAN_FOUND, SCAN_FAILED, SCAN_GONE };
struct Scan { int st = SCAN_RUNS; wstring what; };
struct Verdict { int level; wstring head, sub; };                                  // 0 still looking, 1 nothing found, 2 careful, 3 do not
struct Job { wstring file; std::atomic<bool> stop{false}; std::atomic<HANDLE> child{nullptr}; };
}

// ---------------------------------------------------------------- the signature
static int sig_state(LONG r, DWORD last) {
    switch ((HRESULT)r) {
    case S_OK: return SIG_OK;
    case TRUST_E_NOSIGNATURE: return last == (DWORD)TRUST_E_SUBJECT_FORM_UNKNOWN || last == (DWORD)TRUST_E_PROVIDER_UNKNOWN ? SIG_KIND : last == (DWORD)TRUST_E_NOSIGNATURE || !last ? SIG_NONE : SIG_ODD;
    case TRUST_E_SUBJECT_FORM_UNKNOWN: case TRUST_E_PROVIDER_UNKNOWN: return SIG_KIND;
    case TRUST_E_BAD_DIGEST: return SIG_BAD;
    case CERT_E_EXPIRED: return SIG_OLD;
    case CERT_E_UNTRUSTEDROOT: case CERT_E_CHAINING: case CERT_E_UNTRUSTEDCA: return SIG_STRANGER;
    case TRUST_E_EXPLICIT_DISTRUST: case CERT_E_REVOKED: return SIG_REFUSED;
    }
    return SIG_ODD;
}
static LONG verify(WINTRUST_DATA& d, Sig& s) {
    d.cbStruct = sizeof d, d.dwUIChoice = WTD_UI_NONE, d.fdwRevocationChecks = WTD_REVOKE_NONE, d.dwStateAction = WTD_STATEACTION_VERIFY;
    d.dwProvFlags = WTD_REVOCATION_CHECK_NONE | WTD_CACHE_ONLY_URL_RETRIEVAL; // nobody on the internet is asked
    GUID a = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    LONG r = WinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &a, &d);
    s.st = sig_state(r, GetLastError()), s.code = r;
    if (auto* p = WTHelperProvDataFromStateData(d.hWVTStateData))
        if (auto* q = WTHelperGetProvSignerFromChain(p, 0, FALSE, 0))
            if (auto* c = WTHelperGetProvCertFromChain(q, 0)) {
                wchar_t n[256]{};
                CertGetNameStringW(c->pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, n, 256), s.who = trim(n);
            }
    d.dwStateAction = WTD_STATEACTION_CLOSE, WinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &a, &d);
    return r;
}
static Sig sig_of(const wstring& file, HANDLE h) {
    Sig s;
    WINTRUST_FILE_INFO f{sizeof f, file.c_str(), h};
    WINTRUST_DATA d{};
    d.dwUnionChoice = WTD_CHOICE_FILE, d.pFile = &f;
    verify(d, s);
    if (s.st != SIG_NONE && s.st != SIG_KIND) return s;
    // most files of Windows itself have none inside: they stand in a signed list
    const wchar_t* ways[] = {BCRYPT_SHA256_ALGORITHM, BCRYPT_SHA1_ALGORITHM};
    for (auto* way : ways) {
        HCATADMIN a = nullptr;
        if (!CryptCATAdminAcquireContext2(&a, nullptr, way, nullptr, 0)) continue;
        BYTE b[64];
        DWORD n = sizeof b;
        SetFilePointer(h, 0, nullptr, FILE_BEGIN);
        if (CryptCATAdminCalcHashFromFileHandle2(a, h, &n, b, 0))
            if (HCATINFO c = CryptCATAdminEnumCatalogFromHash(a, b, n, 0, nullptr)) {
                CATALOG_INFO i{sizeof i};
                wstring tag;
                for (DWORD k = 0; k < n; ++k) tag += fmt(L"%02X", b[k]);
                if (CryptCATCatalogInfoFromContext(c, &i, 0)) {
                    WINTRUST_CATALOG_INFO q{sizeof q};
                    q.pcwszCatalogFilePath = i.wszCatalogFile, q.pcwszMemberFilePath = file.c_str(), q.pcwszMemberTag = tag.c_str(), q.hMemberFile = h, q.pbCalculatedFileHash = b, q.cbCalculatedFileHash = n, q.hCatAdmin = a;
                    WINTRUST_DATA e{};
                    e.dwUnionChoice = WTD_CHOICE_CATALOG, e.pCatalog = &q;
                    Sig t;
                    t.list = true, verify(e, t), s = t;
                }
                CryptCATAdminReleaseCatalogContext(a, c, 0);
            }
        CryptCATAdminReleaseContext(a, 0);
        if (s.list) break;
    }
    return s;
}

// ---------------------------------------------------------------- where it came from
static wstring host_in(const wstring& url) { // "https://me@files.site.com:443/x?y" -> files.site.com
    size_t a = url.find(L"://");
    if (a == wstring::npos) return L"";
    wstring h = url.substr(a + 3);
    h = h.substr(0, h.find_first_of(L"/?#\\"));
    if (size_t m = h.rfind(L'@'); m != wstring::npos) h = h.substr(m + 1);
    if (size_t c = h.rfind(L':'); c != wstring::npos && h.back() != L']') h.resize(c);
    return lower(h);
}
static Zone zone_from(const string& t) {
    Zone z;
    wstring from, by;
    for (auto& l : split(wide(t), L'\n')) {
        wstring s = trim(l), k = lower(s.substr(0, s.find(L'=')));
        if (s.find(L'=') == wstring::npos) continue;
        wstring v = trim(s.substr(k.size() + 1));
        if (k == L"zoneid" && v.size() == 1 && v[0] >= L'0' && v[0] <= L'4') z.id = v[0] - L'0';
        if (k == L"hosturl") from = host_in(v);
        if (k == L"referrerurl") by = host_in(v);
    }
    z.host = from.empty() ? by : from;
    return z;
}
static string stream_of(const wstring& file) { // Windows keeps the mark beside the file, inside the same name
    HANDLE h = CreateFileW((file + L":Zone.Identifier").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "";
    string b(8192, 0);
    DWORD n = 0;
    if (!ReadFile(h, b.data(), (DWORD)b.size(), &n, nullptr)) n = 0;
    CloseHandle(h);
    return b.resize(n), b;
}

// ---------------------------------------------------------------- the checksum
static string sum_of(HANDLE h, std::atomic<bool>& stop, const std::function<void(float)>& on) {
    HCRYPTPROV p = 0;
    HCRYPTHASH q = 0;
    string o;
    LARGE_INTEGER size{};
    GetFileSizeEx(h, &size), SetFilePointer(h, 0, nullptr, FILE_BEGIN);
    if (!CryptAcquireContextW(&p, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) return o;
    if (CryptCreateHash(p, CALG_SHA_256, 0, 0, &q)) {
        vector<BYTE> b(1 << 20);
        LONGLONG done = 0;
        ULONGLONG said = GetTickCount64();
        DWORD n = 0;
        BOOL ok = TRUE;
        while (!stop && (ok = ReadFile(h, b.data(), (DWORD)b.size(), &n, nullptr)) && n && (ok = CryptHashData(q, b.data(), n, 0))) {
            done += n;
            if (GetTickCount64() - said > 150) said = GetTickCount64(), on(size.QuadPart ? (float)((double)done / size.QuadPart) : 1);
        }
        BYTE r[32];
        n = sizeof r;
        if (ok && !stop && done == size.QuadPart && CryptGetHashParam(q, HP_HASHVAL, r, &n, 0)) for (BYTE x : r) { static const char* d = "0123456789abcdef"; o += d[x >> 4], o += d[x & 15]; }
        CryptDestroyHash(q);
    }
    CryptReleaseContext(p, 0);
    return o;
}

// ---------------------------------------------------------------- the Defender
static Scan scan_read(DWORD code, const string& out) { // what MpCmdRun says. It ends with 2 for "found" and for "did not work"
    Scan s;
    string l = out;
    for (auto& c : l) c = (char)tolower((unsigned char)c);
    bool failed = l.find("hr = 0x") != string::npos || l.find("cmdtool: failed") != string::npos || l.rfind("[failed]", 0) == 0 || l.find("\n[failed]") != string::npos; // the word alone may stand in the name of the file
    if (size_t a = l.find("\nthreat "); a != string::npos) { // "Threat                  : Trojan:Win32/Name"
        size_t c = l.find(':', a), e = l.find('\n', c);
        if (c != string::npos && c - a < 60) s.what = trim(wide(out.substr(c + 1, e == string::npos ? e : e - c - 1)));
    }
    bool none = l.find("no threats") != string::npos;
    if (code == 0 && !failed && s.what.empty()) s.st = SCAN_CLEAN; // with nothing repaired, 0 is only said when there was nothing
    else if (!s.what.empty() || (code == 2 && !failed && !none && l.find("threat") != string::npos)) s.st = SCAN_FOUND;
    else s.st = SCAN_FAILED;
    return s;
}
static wstring defender() {
    wstring d = reg_str(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows Defender", L"InstallLocation");
    wchar_t pf[MAX_PATH]{};
    SHGetFolderPathW(nullptr, CSIDL_PROGRAM_FILES, nullptr, 0, pf);
    for (wstring p : {d, wstring(pf) + L"\\Windows Defender\\"}) {
        if (p.empty()) continue;
        if (p.back() != L'\\') p += L'\\';
        if (PathFileExistsW((p + L"MpCmdRun.exe").c_str())) return p + L"MpCmdRun.exe";
    }
    return L"";
}
static Scan scan_with_defender(Job& j) {
    wstring exe = defender();
    if (exe.empty()) return {SCAN_GONE};
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE r = nullptr, w = nullptr;
    if (!CreatePipe(&r, &w, &sa, 0)) return {SCAN_FAILED};
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
    // only this pipe is handed on, nothing else that is open here
    SIZE_T n = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &n);
    vector<BYTE> room(n);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof si, si.StartupInfo.dwFlags = STARTF_USESTDHANDLES, si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = w;
    si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)room.data();
    InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &n), UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &w, sizeof w, nullptr, nullptr);
    PROCESS_INFORMATION pi{};
    wstring c = L"\"" + exe + L"\" -Scan -ScanType 3 -File \"" + j.file + L"\" -DisableRemediation"; // the last word: it only looks
    BOOL ok = CreateProcessW(exe.c_str(), c.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &si.StartupInfo, &pi);
    DeleteProcThreadAttributeList(si.lpAttributeList), CloseHandle(w);
    if (!ok) return CloseHandle(r), Scan{SCAN_FAILED};
    CloseHandle(pi.hThread);
    string out;
    char b[1024];
    for (DWORD got; !j.stop && out.size() < 200000;) {
        DWORD there = 0;
        if (!PeekNamedPipe(r, nullptr, 0, nullptr, &there, nullptr)) break; // it is done
        if (!there) { if (WaitForSingleObject(pi.hProcess, 100) == WAIT_OBJECT_0 && (!PeekNamedPipe(r, nullptr, 0, nullptr, &there, nullptr) || !there)) break; continue; }
        if (!ReadFile(r, b, sizeof b, &got, nullptr) || !got) break;
        out.append(b, got);
    }
    if (j.stop) TerminateProcess(pi.hProcess, 1);
    WaitForSingleObject(pi.hProcess, 5000);
    DWORD code = 99;
    GetExitCodeProcess(pi.hProcess, &code), CloseHandle(pi.hProcess), CloseHandle(r);
    return scan_read(code, out);
}

// ---------------------------------------------------------------- in plain words
static wstring plain_name(const wstring& n, bool& tricky) { // signs that turn the writing around can hide what a file is
    wstring o;
    for (wchar_t c : n) if ((c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069) || c == 0x200E || c == 0x200F) { if (c == 0x202E || c == 0x202D || c >= 0x2066) tricky = true; } else o += c;
    return o;
}
static bool runs(const wstring& name) { // a double click starts something
    static const wchar_t* e[] = {L".exe", L".msi", L".msix", L".msixbundle", L".appx", L".appxbundle", L".scr", L".com", L".pif", L".bat", L".cmd", L".ps1", L".vbs", L".vbe", L".js", L".jse", L".wsf", L".wsh", L".hta", L".cpl", L".dll", L".jar", L".reg", L".lnk", L".url", L".msc", L".msp"};
    wstring l = lower(name);
    return std::any_of(std::begin(e), std::end(e), [&](auto* x) { return l.ends_with(x); });
}
static bool two_faces(const wstring& name) { // "invoice.pdf.exe"
    if (!runs(name)) return false;
    wstring l = lower(name);
    l = trim(l.substr(0, l.find_last_of(L'.')));
    for (const wchar_t* x : {L".pdf", L".doc", L".docx", L".xls", L".xlsx", L".jpg", L".jpeg", L".png", L".gif", L".txt", L".mp3", L".mp4", L".zip", L".rar"}) if (l.ends_with(x)) return true;
    return false;
}
static Verdict judge(const Sig& s, const Scan& c, bool program, bool hidden) {
    if (c.st == SCAN_FOUND) return {3, T(L"The Defender found something in it", L"الـ Defender لقى إشي فيه"), (c.what.empty() ? L"" : ltr(c.what) + L". ") + T(L"Do not open it. Barq has not touched the file.", L"لا تفتحه. وبرق ما لمس الملف.")};
    if (s.st == SIG_BAD) return {3, T(L"It was changed after it was signed", L"تغيّر بعد ما انوقّع"), T(L"It is no longer what its maker gave out. Better do not open it.", L"مش نفس الملف اللي طلّعه صاحبه. الأحسن ما تفتحه.")};
    if (s.st == SIG_REFUSED) return {3, T(L"Windows does not accept its signature", L"الويندوز رافض توقيعه"), T(L"The certificate was withdrawn or blocked. Better do not open it.", L"الشهادة مسحوبة أو ممنوعة. الأحسن ما تفتحه.")};
    if (hidden) return {3, T(L"Its name hides what it is", L"اسمه بيخبّي شو هو"), T(L"It looks like a document or a picture, but it is a program. That is an old trick.", L"مبيّن كأنه مستند أو صورة، بس هو برنامج. وهاي حيلة قديمة.")};
    if (c.st == SCAN_RUNS || s.st == SIG_WAIT) return {0, T(L"Looking...", L"عم بشوف..."), T(L"The Defender is reading the file", L"الـ Defender عم يقرأ الملف")};
    if (c.st != SCAN_CLEAN) return {2, T(L"It could not be scanned", L"ما انفحص"), T(L"So nobody has looked for viruses in it. What is below is all that is known.", L"يعني ما حدا دوّر فيه على فيروسات. واللي تحت هو كل اللي بنعرفه.")};
    if (program && s.st != SIG_OK) return {2, T(L"Nothing found, but nobody vouches for it", L"ما لقينا إشي، بس ما في حدا كافله"), s.st == SIG_STRANGER || s.st == SIG_OLD || s.st == SIG_ODD ? T(L"The signature can not be relied on. Open it only if you trust the place it comes from.", L"توقيعه ما بينعتمد عليه. افتحه بس إذا بتوثق بالمكان اللي جبته منه.")
        : T(L"It is not signed, so it does not say who made it. Open it only if you trust the place it comes from.", L"مش موقّع، يعني ما بيحكي مين عامله. افتحه بس إذا بتوثق بالمكان اللي جبته منه.")};
    if (s.st == SIG_OK) return {1, T(L"Nothing found", L"ما لقينا إشي"), T(L"And it says who made it. That is a good sign, not a promise that it is harmless.", L"ومبيّن مين عامله. هاي علامة منيحة، بس مش ضمان إنه ما بيضر.")};
    return {1, T(L"Nothing found", L"ما لقينا إشي"), T(L"The Defender knows nothing bad about it. New things can slip through, so this is not a promise.", L"الـ Defender ما بيعرف عنه إشي سيئ. بس الجديد ممكن يفلت، فهاد مش ضمان.")};
}
static wstring sig_words(const Sig& s) {
    wstring by = s.who.empty() ? wstring() : ltr(s.who);
    switch (s.st) {
    case SIG_WAIT: return L"...";
    case SIG_OK: return T(L"Valid, by ", L"سليم، من ") + by;
    case SIG_NONE: return T(L"None. The file does not say who made it", L"ما في. الملف ما بيحكي مين عامله");
    case SIG_KIND: return T(L"This kind of file is not signed as a rule", L"هالنوع من الملفات عادةً ما بينوقّع");
    case SIG_BAD: return T(L"Broken: the file was changed since. It names ", L"مكسور: الملف تغيّر من بعده. ومكتوب عليه ") + by;
    case SIG_OLD: return T(L"Its time is over, by ", L"خلص وقته، من ") + by;
    case SIG_STRANGER: return T(L"By somebody Windows does not know: ", L"من حدا الويندوز ما بيعرفه: ") + by;
    case SIG_REFUSED: return T(L"Not accepted by Windows, by ", L"مرفوض من الويندوز، من ") + by;
    }
    return fmt(T(L"Windows could not check it (%08X)", L"الويندوز ما قدر يفحصه (%08X)"), s.code);
}
static wstring zone_words(const Zone& z) {
    wstring at = z.host.empty() ? L"" : L" · " + ltr(z.host);
    switch (z.id) {
    case 0: return T(L"This PC", L"من هالجهاز");
    case 1: return T(L"The network at home or at work", L"من الشبكة بالبيت أو الشغل") + at;
    case 2: return T(L"A site that is marked as trusted", L"من موقع معلّم إنه موثوق") + at;
    case 3: return T(L"Downloaded from the internet", L"نازل من النت") + at;
    case 4: return T(L"A site that is marked as dangerous", L"من موقع معلّم إنه خطير") + at;
    }
    return T(L"No mark. It was made here, or the mark was lost on the way", L"ما في علامة. يا انعمل هون يا راحت العلامة بالطريق");
}
static wstring scan_words(const Scan& s) {
    switch (s.st) {
    case SCAN_RUNS: return T(L"Reads the file...", L"عم يقرأ الملف...");
    case SCAN_CLEAN: return T(L"Knows nothing bad about it", L"ما بيعرف عنه إشي سيئ");
    case SCAN_FOUND: return s.what.empty() ? T(L"Found something", L"لقى إشي") : ltr(s.what);
    case SCAN_GONE: return T(L"Is not on this PC", L"مش موجود على هالجهاز");
    }
    return T(L"Did not scan it. Perhaps another antivirus is in charge", L"ما فحصه. ممكن في برنامج حماية ثاني مستلم");
}

// ---------------------------------------------------------------- the window
namespace {
struct CheckWin : FileWin {
    std::shared_ptr<Job> job;
    wstring name, note, sum;
    double size = 0;
    Sig sig;
    Zone zone;
    Scan scan;
    bool program = false, hidden = false, copied = false;
    float part = 0;
    void closed() override;
    void files(vector<wstring> v) override;
    void line_(float& y, wchar_t ic, const wchar_t* head, const wstring& t, float h_ = 52) {
        Rc c{r.x + 24, y, r.w - 48, h_};
        fill(c, 13 * th.radius, th.fill), glyph(ic, {c.x + 14, c.y, 24, c.h}, 16, th.accent);
        text(head, {c.x + 52, c.y + 7, c.w - 66, 18}, 12, th.dim, LEFT, 600), text(t, {c.x + 52, c.y + 25, c.w - 66, 20}, 13.5f, th.text, LEFT, 550);
        y += h_ + 8;
    }
    void paint() override {
        face(0xEA18, T(L"Check a file", L"افحص ملف"), T(L"Before you open it. Everything stays on this PC.", L"قبل ما تفتحه. وكله بيضل على جهازك."));
        float y = r.y + 78;
        if (!job) {
            Rc c{r.x + 24, y, r.w - 48, r.b() - 24 - y};
            fill(c, 18 * th.radius, th.fill), stroke(c.in(6), 14 * th.radius, fade(th.accent, .5f), 1.6f);
            glyph(0xE896, {c.x, c.cy() - 90, c.w, 50}, 34, th.accent);
            text(T(L"Drop a file here", L"ارمي الملف هون"), {c.x, c.cy() - 30, c.w, 30}, 19, th.text, CENTER, 700);
            text(!note.empty() ? note : T(L"Who made it, where it comes from, and what the Defender knows about it", L"مين عامله، ومن وين جاي، وشو بيعرف عنه الـ Defender"), {c.x + 20, c.cy() + 2, c.w - 40, 24}, 13, th.dim, CENTER);
            button(id("pick"), {c.cx() - 95, c.cy() + 40, 190, 40}, 0xE8E5, T(L"Choose a file", L"اختار ملف"), [this] { choose(); }, true);
            return;
        }
        Rc f{r.x + 24, y, r.w - 48, 48};
        if (auto* p = icon(job->file)) img(p, {f.x + 4, f.y + 6, 36, 36});
        else glyph(0xE8A5, {f.x + 4, f.y + 6, 36, 36}, 26, th.dim);
        text(ltr(name), {f.x + 52, f.y + 3, f.w - 220, 24}, 16, th.text, LEFT, 650);
        text(sz(size) + L"  ·  " + (program ? T(L"a program: opening it lets it do things", L"برنامج: لما تفتحه بيصير يشتغل") : T(L"not a program by itself", L"مش برنامج بحد ذاته")), {f.x + 52, f.y + 26, f.w - 220, 20}, 12.5f, th.dim);
        button(id("other"), {f.r() - 150, f.y + 6, 150, 36}, 0xE8E5, T(L"Another file", L"ملف ثاني"), [this] { choose(); });
        y += 60;
        Verdict v = judge(sig, scan, program, hidden);
        Col k = v.level == 3 ? rgb(0xe5484d) : v.level == 2 ? rgb(0xf5a524) : v.level == 1 ? th.accent : th.dim;
        Rc b{r.x + 24, y, r.w - 48, 92};
        fill(b, 18 * th.radius, fade(k, .16f)), stroke(b, 18 * th.radius, fade(k, .55f), 1.4f);
        fill({b.x + 18, b.cy() - 23, 46, 46}, 23, fade(k, .24f)), glyph(v.level == 3 ? 0xE711 : v.level == 2 ? 0xE7BA : 0xE721, {b.x + 18, b.cy() - 23, 46, 46}, 20, k);
        text(v.head, {b.x + 80, b.y + 11, b.w - 96, 26}, 18, th.text, LEFT, 700), text(v.sub, {b.x + 80, b.y + 39, b.w - 96, 44}, 13, mix(th.dim, th.text, .5f), LEFT, 400, TF_WRAP | TF_TOP);
        y += 104;
        line_(y, 0xE8D7, T(L"Signature", L"التوقيع"), sig_words(sig) + (sig.list ? T(L" (in a list of Windows)", L" (بقائمة من الويندوز)") : L""));
        line_(y, 0xE774, T(L"Comes from", L"من وين"), zone_words(zone));
        line_(y, 0xE83D, L"Windows Defender", scan_words(scan));
        Rc c{r.x + 24, y, r.w - 48, 70};
        fill(c, 13 * th.radius, th.fill), glyph(0xE928, {c.x + 14, c.y, 24, c.h}, 16, th.accent);
        text(T(L"Checksum (SHA-256): the same as on the maker's page means the same file", L"البصمة (SHA-256): إذا نفس اللي بصفحة الشركة، فهو نفس الملف"), {c.x + 52, c.y + 7, c.w - 180, 18}, 12, th.dim, LEFT, 600);
        if (sum.size() == 64) {
            bool was = rtl;
            Rc q{c.x + 52, c.y + 27, c.w - 180, 18};
            if (rtl) q.x = W() - q.r(), rtl = false; // digits from left to right
            text(sum.substr(0, 32), q, 13, th.text, LEFT, 550), text(sum.substr(32), {q.x, q.y + 18, q.w, q.h}, 13, th.text, LEFT, 550), rtl = was;
            button(id("copy"), {c.r() - 118, c.cy() - 18, 106, 36}, copied ? 0xE73E : 0xE8C8, copied ? T(L"Copied", L"انتسخ") : T(L"Copy", L"نسخ"), [this] { clip_use(sum, false), copied = true; });
        } else if (sum.empty()) fill({c.x + 52, c.y + 40, c.w - 180, 6}, 3, th.fill2), fill({c.x + 52, c.y + 40, (c.w - 180) * std::max(.02f, part), 6}, 3, th.accent);
        else text(T(L"The file can not be read", L"الملف ما بينقرأ"), {c.x + 52, c.y + 28, c.w - 180, 20}, 13.5f, th.text);
    }
    void choose() { auto v = files_ask(h, true); if (!v.empty()) files({v[0]}); }
};
}
static CheckWin* win = nullptr;
static void give_up(std::shared_ptr<Job>& j) { if (j) j->stop = true, j.reset(); }
void CheckWin::closed() { dead = true, give_up(job); if (win == this) win = nullptr; icons_trim(); }
void CheckWin::files(vector<wstring> v) {
    give_up(job), sig = {}, zone = {}, scan = {}, sum.clear(), part = 0, copied = false, hidden = false, note.clear();
    if (v.empty()) return;
    const wstring& f = v[0];
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &a) || a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { note = T(L"That is not a file. One file at a time, please.", L"هاد مش ملف. ملف واحد كل مرة لو سمحت."); return; }
    size = a.nFileSizeHigh * 4294967296. + a.nFileSizeLow, name = plain_name(name_of(f), hidden);
    program = runs(name), hidden = (hidden && program) || two_faces(name);
    job = std::make_shared<Job>(), job->file = f;
    auto j = job;
    auto say = [j](std::function<void()> g) { ui([j, g] { if (win && win->job == j) g(), win->touch(); }); };
    bg([j, say] {
        Zone z = zone_from(stream_of(j->file));
        say([z] { win->zone = z; });
        HANDLE h = CreateFileW(j->file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr); // it does not change under our hands
        if (h == INVALID_HANDLE_VALUE) h = CreateFileW(j->file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (h == INVALID_HANDLE_VALUE) return say([] { win->sig.st = SIG_ODD, win->sum = L"-"; });
        Sig s = sig_of(j->file, h);
        say([s] { win->sig = s; });
        wstring t = wide(sum_of(h, j->stop, [&](float p) { say([p] { win->part = p; }); }));
        CloseHandle(h);
        say([t] { win->sum = t.empty() ? L"-" : t; });
    });
    bg([j, say] { Scan s = scan_with_defender(*j); say([s] { win->scan = s; }); });
}
void check_open(const wstring& file) {
    if (!win) win = new CheckWin, win->open_as(700, 576, T(L"Check a file", L"افحص ملف"), true);
    win->show(true), activate(win->h);
    if (!file.empty()) win->files({file}), win->touch();
}
int signed_by(const wstring& file, wstring& who) { // for others: 0 it can not be read, 1 valid, 2 not signed, 3 broken or refused, 4 not to be relied on
    HANDLE h = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return 0;
    Sig s = sig_of(file, h);
    CloseHandle(h), who = s.who;
    return s.st == SIG_OK ? 1 : s.st == SIG_NONE || s.st == SIG_KIND ? 2 : s.st == SIG_BAD || s.st == SIG_REFUSED ? 3 : 4;
}
void check_rows(Surface& u, Rows& s) {
    s.head(T(L"Check a file before you open it", L"افحص الملف قبل ما تفتحه"));
    Rc r = s.row(T(L"Who made it, where it comes from, viruses", L"مين عامله، ومن وين، وفيه فيروس"), T(L"With the Defender of this PC. Nothing is sent anywhere, nothing is deleted.", L"بالـ Defender اللي على جهازك. ما بينبعت إشي وما بينحذف إشي."), 58, 150, 0xEA18);
    u.button(id("chkopen"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Open", L"افتح"), [] { check_open(L""); }, true);
    s.sw(T(L"Also on the shelf", L"وكمان على الرف"), T(L"A small shield beside each file there", L"درع صغير جنب كل ملف هناك"), "check.shelf", true);
}

bool selftest_check() {
    Zone z = zone_from("[ZoneTransfer]\r\nZoneId=3\r\nReferrerUrl=https://www.site.com/page?x=1\r\nHostUrl=https://me:pw@Files.Example.com:8443/a/b.exe?key=1\r\n");
    bool ok = z.id == 3 && z.host == L"files.example.com" && zone_from("[ZoneTransfer]\nZoneId=3\nHostUrl=about:internet\nReferrerUrl=http://a.b/").host == L"a.b" && zone_from("").id == -1 && zone_from("ZoneId=33\nZoneId").id == -1 && host_in(L"http://[::1]/x") == L"[::1]";
    // the words of MpCmdRun
    ok &= scan_read(0, "Scan starting...\r\nScan finished.\r\nScanning C:\\a.txt found no threats.\r\n").st == SCAN_CLEAN;
    Scan s = scan_read(2, "Scan starting...\r\nScan finished.\r\nScanning C:\\a found 1 threats.\r\n\r\n<===== LIST OF DETECTED THREATS =====>\r\n----- Threat information -----\r\nThreat                  : Trojan:Win32/Example.A\r\nResources               : 1 total\r\n");
    ok &= s.st == SCAN_FOUND && s.what == L"Trojan:Win32/Example.A";
    ok &= scan_read(2, "CmdTool: Failed with hr = 0x800106ba. Check C:\\x\\MpCmdRun.log for more information\r\n").st == SCAN_FAILED && scan_read(2, "").st == SCAN_FAILED && scan_read(0, "CmdTool: Failed with hr = 0x80508023").st == SCAN_FAILED && scan_read(99, "").st == SCAN_FAILED;
    ok &= scan_read(0, "Scanning C:\\failed\\a.txt found no threats.").st == SCAN_CLEAN;
    // names
    bool t = false;
    ok &= plain_name(L"photo\u202Egpj.exe", t) == L"photogpj.exe" && t && two_faces(L"bill.PDF.exe") && two_faces(L"a.jpg   .scr") && !two_faces(L"a.pdf") && !two_faces(L"setup-1.2.exe") && runs(L"X.MSI") && !runs(L"x.txt");
    // never "safe": whatever is wrong wins, and without a scan nothing is said to be found or not
    Scan clean{SCAN_CLEAN}, bad{SCAN_FOUND, L"x"}, none{SCAN_FAILED}, on{SCAN_RUNS};
    ok &= judge({SIG_OK}, bad, true, false).level == 3 && judge({SIG_BAD}, clean, true, false).level == 3 && judge({SIG_OK}, clean, true, true).level == 3 && judge({SIG_OK}, on, true, false).level == 0 && judge({SIG_OK}, none, true, false).level == 2 && judge({SIG_NONE}, clean, true, false).level == 2 && judge({SIG_OK}, clean, true, false).level == 1 && judge({SIG_KIND}, clean, false, false).level == 1 && judge({SIG_OK}, {SCAN_GONE}, false, false).level == 2;
    ok &= sig_state(TRUST_E_NOSIGNATURE, (DWORD)TRUST_E_SUBJECT_FORM_UNKNOWN) == SIG_KIND && sig_state(TRUST_E_NOSIGNATURE, (DWORD)TRUST_E_NOSIGNATURE) == SIG_NONE && sig_state(TRUST_E_BAD_DIGEST, 0) == SIG_BAD && sig_state(123, 0) == SIG_ODD;
    // real files: a text of our own, and a file of Windows that stands in a signed list
    wstring f = data_dir() + L"\\check.txt";
    write_file(f, "abc"), write_file(f + L":Zone.Identifier", "");
    std::atomic<bool> stop{false};
    HANDLE h = CreateFileW(f.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    ok &= sum_of(h, stop, [](float) {}) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" && sig_of(f, h).st == SIG_KIND;
    stop = true, ok &= sum_of(h, stop, [](float) {}).empty();
    CloseHandle(h), DeleteFileW(f.c_str());
    wchar_t w[MAX_PATH];
    GetSystemDirectoryW(w, MAX_PATH);
    f = wstring(w) + L"\\kernel32.dll";
    h = CreateFileW(f.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) { Sig q = sig_of(f, h); ok &= q.st == SIG_OK && lower(q.who).find(L"microsoft") != wstring::npos; CloseHandle(h); }
    return ok;
}
