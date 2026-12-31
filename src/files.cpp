// Files in Start's search. Windows keeps an index of names already, so it is only asked; Barq keeps no list of its own.
#include "core.h"
#include <atomic>
#include <oledb.h>

static const GUID sql_dialect = {0xc8b521fb, 0x5cf3, 0x11ce, {0xad, 0xe5, 0x00, 0xaa, 0x00, 0x44, 0x77, 0x3d}}; // DBGUID_DBSQL

static vector<wstring> words_of(const wstring& q) { // only letters and digits go into the question
    vector<wstring> v;
    wstring w;
    for (wchar_t c : q + L" ") {
        if (IsCharAlphaNumericW(c) || (c >= 0xd800 && c < 0xe000)) { w += c; continue; }
        if (!w.empty() && v.size() < 6) v.push_back(w);
        w.clear();
    }
    return v;
}
static wstring question(const wstring& q) {
    wstring o;
    size_t n = 0;
    for (auto& w : words_of(q)) o += (o.empty() ? L"\"" : L" AND \"") + w + L"*\"", n += w.size();
    if (n < 2) return L"";
    return L"SELECT TOP 60 System.ItemUrl, System.FileName FROM SystemIndex WHERE SCOPE='file:' AND CONTAINS(System.FileName, '" + o + L"') ORDER BY System.DateModified DESC";
}
bool file_fits(const wstring& name, const wstring& q) { // while the next answer is on its way
    wstring n = lower(name);
    auto v = words_of(lower(q));
    return !v.empty() && std::all_of(v.begin(), v.end(), [&](auto& w) { return n.find(w) != wstring::npos; });
}
static wstring path_of_url(const wstring& u) { // file:C:/Users/x or file://server/x; nothing in it is encoded
    if (u.rfind(L"file:", 0) != 0) return L"";
    wstring p = u.substr(5);
    if (p.size() > 3 && p[0] == L'/' && p[1] == L'/' && p[2] == L'/') p = p.substr(3);
    for (auto& c : p) if (c == L'/') c = L'\\';
    return p;
}
static bool index_runs() { // asking would otherwise start it
    SC_HANDLE m = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT), s = m ? OpenServiceW(m, L"WSearch", SERVICE_QUERY_STATUS) : nullptr;
    SERVICE_STATUS st{};
    bool on = s && QueryServiceStatus(s, &st) && st.dwCurrentState == SERVICE_RUNNING;
    if (s) CloseServiceHandle(s);
    if (m) CloseServiceHandle(m);
    return on;
}
static std::atomic<unsigned> newest;
static HRESULT ask(const wstring& sql, unsigned mine, const std::function<void(const wstring&, const wstring&)>& row) {
    ComPtr<IDBInitialize> db;
    ComPtr<IDBCreateSession> cs;
    ComPtr<IDBCreateCommand> cc;
    ComPtr<ICommandText> cmd;
    ComPtr<IRowset> rs;
    ComPtr<IAccessor> ac;
    CLSID k;
    HRESULT hr;
    if (FAILED(hr = CLSIDFromProgID(L"Search.CollatorDSO", &k)) || FAILED(hr = CoCreateInstance(k, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&db)))) return hr;
    if (FAILED(hr = db->Initialize())) return hr;
    if (SUCCEEDED(hr = db.As(&cs)) && SUCCEEDED(hr = cs->CreateSession(nullptr, __uuidof(IDBCreateCommand), (IUnknown**)cc.GetAddressOf())) &&
        SUCCEEDED(hr = cc->CreateCommand(nullptr, __uuidof(ICommandText), (IUnknown**)cmd.GetAddressOf())) && SUCCEEDED(hr = cmd->SetCommandText(sql_dialect, sql.c_str())) &&
        mine == newest && SUCCEEDED(hr = cmd->Execute(nullptr, __uuidof(IRowset), nullptr, nullptr, (IUnknown**)rs.GetAddressOf())) && rs && SUCCEEDED(hr = rs.As(&ac))) {
        struct Buf { DBSTATUS s1, s2; wchar_t url[1200], name[300]; };
        DBBINDING b[2]{};
        for (int i = 0; i < 2; ++i) b[i].iOrdinal = i + 1, b[i].dwPart = DBPART_VALUE | DBPART_STATUS, b[i].dwMemOwner = DBMEMOWNER_CLIENTOWNED, b[i].eParamIO = DBPARAMIO_NOTPARAM, b[i].wType = DBTYPE_WSTR;
        b[0].obStatus = offsetof(Buf, s1), b[0].obValue = offsetof(Buf, url), b[0].cbMaxLen = sizeof Buf::url;
        b[1].obStatus = offsetof(Buf, s2), b[1].obValue = offsetof(Buf, name), b[1].cbMaxLen = sizeof Buf::name;
        HACCESSOR ha = 0;
        if (SUCCEEDED(hr = ac->CreateAccessor(DBACCESSOR_ROWDATA, 2, b, sizeof(Buf), &ha, nullptr))) {
            auto buf = std::make_unique<Buf>();
            for (int n = 0; n < 60 && mine == newest; ++n) {
                DBCOUNTITEM got = 0;
                HROW one, *rows = &one;
                if (rs->GetNextRows(DB_NULL_HCHAPTER, 0, 1, &got, &rows) != S_OK || !got) break;
                memset(buf.get(), 0, sizeof(Buf));
                if (SUCCEEDED(rs->GetData(one, ha, buf.get())) && buf->s1 == DBSTATUS_S_OK && buf->s2 == DBSTATUS_S_OK) row(buf->url, buf->name);
                rs->ReleaseRows(1, &one, nullptr, nullptr, nullptr);
            }
            ac->ReleaseAccessor(ha, nullptr);
        }
    }
    rs.Reset(), ac.Reset(), cmd.Reset(), cc.Reset(), cs.Reset();
    db->Uninitialize();
    return hr;
}
static vector<FileHit> look(const wstring& q, unsigned mine) {
    struct Got { FileHit f; int sc; };
    vector<Got> v;
    auto w = words_of(lower(q));
    if (w.empty() || !index_runs()) return {};
    ULONGLONG t0 = GetTickCount64();
    (void)t0;
    HRESULT hr = ask(question(q), mine, [&](const wstring& url, const wstring& name) {
        wstring p = path_of_url(url), n = lower(name);
        size_t cut = p.find_last_of(L'\\'), dot = n.find_last_of(L'.');
        wstring ext = dot == wstring::npos ? L"" : n.substr(dot);
        if (cut == wstring::npos || ext == L".lnk" || ext == L".url") return; // the programs are above already
        DWORD a = GetFileAttributesW(p.c_str()); // the index is sometimes late
        if (a == INVALID_FILE_ATTRIBUTES || (a & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM))) return;
        wstring dir = p.substr(0, cut), low = trim(lower(q));
        size_t up = dir.find_last_of(L'\\');
        int sc = n == low || n.substr(0, dot) == low ? 3 : n.rfind(low, 0) == 0 ? 2 : n.rfind(w[0], 0) == 0 ? 1 : 0;
        v.push_back({{p, name, up == wstring::npos || up + 1 == dir.size() ? dir : dir.substr(up + 1)}, sc});
    });
    (void)hr;
#ifdef BARQ_PROF // for tests: numbers only, never names
    static std::atomic<int> n;
    write_file(data_dir() + L"\\files.txt", utf8(fmt(L"no. %d: hr %08x, %d found, %d ms%s\n", ++n, (unsigned)hr, (int)v.size(), (int)(GetTickCount64() - t0), mine == newest ? L"" : L", too late")));
#endif
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.sc > b.sc; }); // the newest first among equals
    if (v.size() > 5) v.resize(5);
    vector<FileHit> o;
    for (auto& g : v) o.push_back(g.f);
#ifdef BARQ_PROF
    if (wstring t = data_dir() + L"\\probe.cmd"; PathFileExistsW(t.c_str())) // and pictures without the names of anybody's files
        for (size_t i = 0; i < o.size(); ++i) o[i] = {t, i == 1 ? L"تقرير test (2).pdf" : fmt(L"Test file (%d).txt", (int)i + 1), i == 1 ? L"مجلد" : L"Folder"};
#endif
    return o;
}

// One question at a time, and only after a short pause in the typing. An answer nobody waits for any more is thrown away.
static wstring want;
static std::function<void(vector<FileHit>)> tell;
static int asked = 0;
static ULONGLONG since = 0;
static void go();
static void soon(UINT ms) { SetTimer(host, 101, ms, [](HWND, UINT, UINT_PTR, DWORD) { go(); }); }
static void go() {
    KillTimer(host, 101);
    if (!tell) return;
    if (asked > 2 || (asked && GetTickCount64() - since < 1500)) return soon(300); // while Windows builds its index an answer can take long: that one is not waited for
    ++asked, since = GetTickCount64();
    bg([q = want, n = newest.load()] {
        auto v = look(q, n);
        ui([v, n] {
            --asked;
            if (n != newest) { if (!asked) go(); return; }
            if (auto f = std::move(tell)) tell = nullptr, f(v);
        });
    });
}
void files_find(const wstring& q, std::function<void(vector<FileHit>)> done) {
    files_stop();
    if (demo || !host || !cfg.b("start.files", true) || question(q).empty()) return;
    want = q, tell = std::move(done);
    soon(160);
}
void files_stop() {
    ++newest, tell = nullptr;
    if (host) KillTimer(host, 101);
}

bool selftest_files() {
    bool ok = path_of_url(L"file:C:/a b/c.txt") == L"C:\\a b\\c.txt" && path_of_url(L"file:///D:/x") == L"D:\\x" && path_of_url(L"file://nas/x") == L"\\\\nas\\x" && path_of_url(L"mapi:x").empty();
    ok &= question(L"a").empty() && question(L"' OR 1=1 --\"").find(L"\"OR*\" AND \"1*\" AND \"1*\"'") != wstring::npos && question(L"تقرير 2").find(L"\"تقرير*\" AND \"2*\"") != wstring::npos;
    ok &= file_fits(L"Report final.PDF", L"rep fin") && !file_fits(L"Report.pdf", L"rep x") && !file_fits(L"Report", L"  ");
    return ok;
}
