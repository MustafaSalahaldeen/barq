// Files to another PC with Barq on the same home network, straight from one to the other.
//
// Who could do harm, and what stands against it:
// - Anybody on the network: the port is open only while this is switched on and the window is open or receiving is on, the PC is not locked and Windows calls the
//   network private. It answers neighbours only. The small packets by which PCs find each other carry a name and a random number, no more; they are only a hint.
// - Somebody who pretends to be the other PC, or sits in between: pairing exchanges P-256 keys, the first side promises its key before it sees the other one
//   (so nobody can look for a key with fitting digits), and the people compare six digits on both screens. A wrong guess ends it: one in a million.
//   The common key of the two stays here, encrypted for this user of Windows.
// - Somebody who listens or changes bytes: every transfer has fresh keys (ECDH together with the key of the pair, HKDF), each piece is AES-256-GCM with a number that
//   never comes twice. The other side has to prove that it knows the pair before it hears even the names of the files.
// - A paired PC with bad intentions: a person must accept EVERY transfer. Names are made harmless, nothing is overwritten or opened, everything lands in Downloads\Barq
//   with the mark "from the internet", so that Windows and its virus scanner look at it. Too little space, too many files, too long: refused.
#include "lan.h"
#include "filewin.h"
#include <ws2tcpip.h>
#include <atomic>
#include <mutex>
#include <thread>

static constexpr UINT_PTR T_SHOW = 302;
static constexpr size_t PIECE = 256 << 10, FILES = 200;
static constexpr uint64_t ROOM = 200ull << 20; // stays free on the disk

// ================================================================ names from outside
static wstring safe_name(const wstring& s) {
    wstring o;
    for (wchar_t c : s) {
        if ((c >= 0x200b && c <= 0x200f) || (c >= 0x202a && c <= 0x202e) || (c >= 0x2060 && c <= 0x206f) || c == 0xfeff) continue; // they make "gpj.exe" look like "exe.jpg"
        o += c < 32 || c == 127 || wcschr(L"<>:\"/\\|?*", c) ? L'_' : c;
    }
    auto ends = [&] { while (!o.empty() && (o.back() == L'.' || o.back() == L' ')) o.pop_back(); while (!o.empty() && o.front() == L' ') o.erase(0, 1); };
    ends();
    if (o.size() > 150) { // the ending stays
        size_t d = o.rfind(L'.');
        wstring e = d != wstring::npos && o.size() - d <= 16 ? o.substr(d) : L"";
        o.resize(150 - e.size());
        if (IS_HIGH_SURROGATE(o.back())) o.pop_back();
        ends(), o += e;
    }
    wstring stem = lower(o.substr(0, o.find(L'.')));
    while (!stem.empty() && stem.back() == L' ') stem.pop_back();
    static const wchar_t* no[] = {L"con", L"prn", L"aux", L"nul", L"conin$", L"conout$", L"clock$"};
    bool bad = std::any_of(std::begin(no), std::end(no), [&](auto* n) { return stem == n; }) || lower(o) == L"desktop.ini" || lower(o) == L"autorun.inf";
    if (stem.size() == 4 && (stem.rfind(L"com", 0) == 0 || stem.rfind(L"lpt", 0) == 0) && wcschr(L"0123456789\u00b9\u00b2\u00b3", stem[3])) bad = true;
    return o.empty() ? L"file" : bad ? L"_" + o : o;
}
static bool runs_code(const wstring& n) {
    static const wchar_t* e[] = {L".exe", L".msi", L".bat", L".cmd", L".com", L".scr", L".ps1", L".vbs", L".js", L".jse", L".wsf", L".hta", L".lnk", L".url", L".reg", L".jar", L".pif", L".cpl", L".dll", L".msix", L".appx", L".iso", L".img", L".vhd", L".vhdx", L".chm", L".docm", L".xlsm", L".pptm"};
    wstring l = lower(n);
    return std::any_of(std::begin(e), std::end(e), [&](auto* x) { return l.ends_with(x); });
}

// ================================================================ the talk of two PCs. Without windows, so that it can be checked
namespace {
struct Item { wstring name, path; uint64_t size = 0; };
struct Me { string id; wstring name; };
struct Line { // pieces with their length in front
    SOCKET s = INVALID_SOCKET;
    std::mutex m;
    std::atomic<bool> stop{false};
    ~Line() { shut(); }
    void shut() { // the last word has to arrive: closing with something unread would throw it away on the other side
        if (!stop && s != INVALID_SOCKET) {
            char b[4096];
            shutdown(s, SD_SEND);
            for (ULONGLONG until = GetTickCount64() + 500, now; !stop && (now = GetTickCount64()) < until && wait(true, (int)(until - now)) && recv(s, b, sizeof b, 0) > 0;);
        }
        stop = true;
        std::lock_guard g(m);
        if (s != INVALID_SOCKET) closesocket(s);
        s = INVALID_SOCKET;
    }
    void cut() { stop = true; std::lock_guard g(m); if (s != INVALID_SOCKET) shutdown(s, SD_BOTH); } // from another thread: whoever waits wakes up
    bool wait(bool to_read, int ms) {
        fd_set f;
        FD_ZERO(&f);
        f.fd_array[f.fd_count++] = s;
        timeval t{ms / 1000, ms % 1000 * 1000};
        return select(0, to_read ? &f : nullptr, to_read ? nullptr : &f, nullptr, &t) > 0;
    }
    bool all(char* p, size_t n, bool in, ULONGLONG until) {
        while (n) {
            ULONGLONG now = GetTickCount64();
            if (stop || now >= until || !wait(in, (int)(until - now))) return false;
            int k = in ? recv(s, p, (int)std::min<size_t>(n, 1 << 20), 0) : ::send(s, p, (int)std::min<size_t>(n, 1 << 16), 0);
            if (k < 0 && WSAGetLastError() == WSAEWOULDBLOCK) continue;
            if (k <= 0) return false;
            p += k, n -= k;
        }
        return true;
    }
    bool put(const string& b, int ms = 30000) {
        uint32_t n = (uint32_t)b.size();
        string o((char*)&n, 4);
        o += b;
        return all(o.data(), o.size(), false, GetTickCount64() + ms);
    }
    bool get(string& b, size_t most, int ms) { // the whole piece within this time
        uint32_t n = 0;
        ULONGLONG until = GetTickCount64() + ms;
        if (!all((char*)&n, 4, true, until) || !n || n > most) return false;
        b.resize(n);
        return all(b.data(), n, true, until);
    }
};
struct Safe { // the same, encrypted; each direction has its own key and counts
    Line& l;
    string in, out;
    uint64_t n_in = 0, n_out = 0;
    bool put(char t, const string& b = "") { return l.put(seal(out, n_out++, "", t + b)); }
    bool get(char& t, string& b, size_t most, int ms) {
        string c;
        if (!l.get(c, most + 64, ms) || !unseal(in, n_in++, "", c, b) || b.empty()) return false;
        t = b[0], b.erase(0, 1);
        return true;
    }
};
enum { T_OK, T_LINE, T_NO, T_WHO, T_BUSY, T_FULL, T_DISK, T_FILE, T_BAD, T_STOP }; // how it ended
}
static string packed(std::initializer_list<string> v) { string o; for (auto& s : v) { uint32_t n = (uint32_t)s.size(); o.append((char*)&n, 4), o += s; } return o; } // no two lists look the same
static string name_out(const wstring& n) { return utf8(n.substr(0, 40)); }
static string digits_of(const string& t, const string& secret) {
    string r = hkdf(secret, t, "barq pair digits", 8);
    uint64_t v;
    memcpy(&v, r.data(), 8);
    char b[16];
    sprintf_s(b, "%06u", (unsigned)(v % 1000000));
    return b;
}
// first piece: what is wanted, id(16) and then for a pair: promise(32) name; for files: key(64) number(32)
static int pair_talk(Line& l, bool first, const string& hello, const Me& me, string& id_, wstring& name, string& key, const std::function<void(const string&)>& show, const std::function<int()>& said) {
    Dh d;
    string n = rnd(32), h, a, b, pa, na, pb, nb;
    if (first) {
        h = "P" + me.id + sha256("barq promise|" + d.pub + n) + name_out(me.name), pa = d.pub, na = n;
        if (!l.put(h) || !l.get(b, 400, 8000)) return T_LINE;
        if (b == "busy") return T_BUSY;
        if (b.size() < 113 || b[0] != 'p') return b == "closed" ? T_WHO : T_BAD;
        id_ = b.substr(1, 16), pb = b.substr(17, 64), nb = b.substr(81, 32), name = tidy_name(wide(b.substr(113)));
        a = d.pub + n;
        if (!l.put(a)) return T_LINE;
    } else {
        h = hello, pb = d.pub, nb = n;
        if (h.size() < 49 || h.size() > 300) return T_BAD;
        id_ = h.substr(1, 16), name = tidy_name(wide(h.substr(49)));
        b = "p" + me.id + d.pub + n + name_out(me.name);
        if (!l.put(b) || !l.get(a, 96, 8000)) return T_LINE;
        if (a.size() != 96) return T_BAD;
        pa = a.substr(0, 64), na = a.substr(64);
        if (!same(h.substr(17, 32), sha256("barq promise|" + pa + na))) return T_BAD; // another key than the one that was promised
    }
    if (id_ == me.id || id_.find_first_not_of("0123456789abcdef") != string::npos) return T_BAD;
    string z = d.with(first ? pb : pa);
    if (z.empty()) return T_BAD;
    string t = sha256(packed({"barq pair 1", h, b, a}));
    key = hkdf(z, t, "barq pair key", 32);
    Safe s{l, hkdf(z, t, first ? "b to a" : "a to b", 32), hkdf(z, t, first ? "a to b" : "b to a", 32)};
    show(digits_of(t, z));
    bool mine = false, other = false;
    for (ULONGLONG until = GetTickCount64() + 90000; !mine || !other;) { // both people have to say yes
        if (l.stop || GetTickCount64() > until) { s.put('N'); return l.stop ? T_STOP : T_NO; }
        int w = mine ? 1 : said();
        if (w == 2) { s.put('N'); return T_STOP; }
        if (w == 1 && !mine) { mine = true; if (!s.put('Y')) return T_LINE; }
        if (!other && l.wait(true, 100)) {
            char c;
            string x;
            if (!s.get(c, x, 16, 3000)) return T_LINE;
            if (c != 'Y') return T_NO;
            other = true;
        } else if (other && !mine) Sleep(60);
    }
    return T_OK;
}
static string offer_out(const vector<Item>& v) { string o; for (auto& f : v) o += std::to_string(f.size) + " " + utf8(f.name) + "\n"; return o; }
static bool offer_in(const string& s, vector<Item>& v, uint64_t& total) {
    total = 0, v.clear();
    for (size_t at = 0; at < s.size();) {
        size_t e = s.find('\n', at), b = s.find(' ', at);
        if (e == string::npos || b == string::npos || b > e || b == at || b - at > 15 || v.size() >= FILES) return false;
        string n = s.substr(at, b - at);
        if (n.find_first_not_of("0123456789") != string::npos) return false;
        Item f{safe_name(wide(s.substr(b + 1, std::min<size_t>(e - b - 1, 1200))))};
        f.size = _strtoui64(n.c_str(), nullptr, 10), total += f.size, v.push_back(f), at = e + 1;
    }
    return !v.empty() && total < 1ull << 50;
}
static void keys_of(const string& z, const string& pair_, const string& t, string& ab, string& ba) { ab = hkdf(z + pair_, t, "barq files a to b", 32), ba = hkdf(z + pair_, t, "barq files b to a", 32); }
static int give_talk(Line& l, const Me& me, const string& key, const vector<Item>& v, std::atomic<uint64_t>& done, std::atomic<int>& at, const std::function<void()>& accepted) {
    Dh d;
    string h = "T" + me.id + d.pub + rnd(32), b, x;
    if (!l.put(h) || !l.get(b, 400, 8000)) return l.stop ? T_STOP : T_LINE;
    if (b == "busy") return T_BUSY;
    if (b == "who") return T_WHO;
    if (b.size() != 97 || b[0] != 't') return T_BAD;
    string z = d.with(b.substr(1, 64)), ab, ba;
    if (z.empty()) return T_BAD;
    keys_of(z, key, sha256(packed({"barq files 1", h, b})), ab, ba);
    Safe s{l, ba, ab};
    char c;
    if (!s.get(c, x, 16, 8000) || c != 'H') return T_WHO; // it does not know the pair: not a word about the files
    if (!s.put('O', offer_out(v))) return T_LINE;
    if (!s.get(c, x, 16, 130000)) return l.stop ? T_STOP : T_LINE;
    if (c != 'Y') return c == 'F' ? T_DISK : T_NO;
    accepted();
    string buf;
    for (size_t i = 0; i < v.size(); ++i) {
        at = (int)i;
        HANDLE f = CreateFileW(v[i].path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        int bad = f == INVALID_HANDLE_VALUE ? T_FILE : T_OK;
        for (uint64_t left = v[i].size; !bad && left;) {
            DWORD got = 0;
            buf.resize((size_t)std::min<uint64_t>(PIECE, left));
            if (!ReadFile(f, buf.data(), (DWORD)buf.size(), &got, nullptr) || !got) bad = T_FILE; // it became shorter
            else if (buf.resize(got); !s.put('D', buf)) bad = T_LINE;
            else left -= got, done += got;
            if (l.stop) bad = T_STOP;
        }
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        if (bad) { if (bad == T_FILE) s.put('X'); return l.stop ? T_STOP : bad; }
    }
    if (!s.put('E') || !s.get(c, x, 16, 60000)) return l.stop ? T_STOP : T_LINE;
    return c == 'K' ? T_OK : T_DISK;
}
static void mark(const wstring& f) { // "from another computer": Windows asks before it runs such a file
    HANDLE h = CreateFileW((f + L":Zone.Identifier").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return; // a disk without such marks (FAT)
    const char z[] = "[ZoneTransfer]\r\nZoneId=3\r\n";
    DWORD n;
    WriteFile(h, z, sizeof z - 1, &n, nullptr), CloseHandle(h);
}
static bool settle(const wstring& part, const wstring& dir, const wstring& name, wstring& at) { // never over another file
    wstring stem, ext;
    split_name(name, stem, ext);
    for (int i = 1; i < 1000; ++i) {
        at = dir + L"\\" + stem + (i > 1 ? fmt(L" (%d)", i) : L"") + ext;
        if (MoveFileExW(part.c_str(), at.c_str(), 0)) return true;
        DWORD e = GetLastError();
        if (e != ERROR_ALREADY_EXISTS && e != ERROR_FILE_EXISTS && !(e == ERROR_ACCESS_DENIED && GetFileAttributesW(at.c_str()) != INVALID_FILE_ATTRIBUTES)) return false;
    }
    return false;
}
// ask: 1 yes, 2 no; asked as long as it says 0
static int take_talk(Line& l, const string& h, const string& key, const wstring& dir, std::atomic<uint64_t>& done, std::atomic<int>& at, vector<wstring>& got, const std::function<void(const vector<Item>&, uint64_t)>& show, const std::function<int()>& said) {
    if (h.size() != 113) return T_BAD;
    Dh d;
    string b = "t" + d.pub + rnd(32), z = d.with(h.substr(17, 64)), ab, ba, x;
    if (z.empty()) return T_BAD;
    keys_of(z, key, sha256(packed({"barq files 1", h, b})), ab, ba);
    Safe s{l, ab, ba};
    if (!l.put(b) || !s.put('H')) return T_LINE;
    char c;
    vector<Item> v;
    uint64_t total;
    if (!s.get(c, x, 256 << 10, 8000) || c != 'O') return T_BAD; // whoever does not know the pair ends here, before anybody is asked
    if (!offer_in(x, v, total)) return T_BAD;
    ULARGE_INTEGER fr{};
    SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    if (!GetDiskFreeSpaceExW(dir.c_str(), &fr, nullptr, nullptr) || fr.QuadPart < total + ROOM) { s.put('F'); return T_FULL; }
    show(v, total);
    int w = 0;
    for (ULONGLONG until = GetTickCount64() + 110000; !(w = said());) {
        if (l.stop) return T_STOP;
        if (GetTickCount64() > until) { w = 2; break; }
        if (l.wait(true, 100)) return T_NO; // nothing may come before the yes: the other side has gone
    }
    if (w != 1) { s.put('N'); return T_STOP; }
    if (!s.put('Y')) return T_LINE;
    auto drop = [&](int why) { for (auto& f : got) DeleteFileW(f.c_str()); got.clear(); return l.stop ? T_STOP : why; }; // half of it is of no use
    for (size_t i = 0; i < v.size(); ++i) {
        at = (int)i;
        wstring part = dir + L"\\.barq-" + wide(hexs(rnd(8))) + L".part", to;
        HANDLE f = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_HIDDEN, nullptr);
        if (f == INVALID_HANDLE_VALUE) return drop(T_DISK);
        int bad = T_OK;
        for (uint64_t left = v[i].size; !bad && left;) {
            DWORD n = 0;
            if (!s.get(c, x, PIECE, 30000)) bad = T_LINE;
            else if (c != 'D' || x.empty() || x.size() > left) bad = c == 'X' ? T_FILE : T_BAD;
            else if (!WriteFile(f, x.data(), (DWORD)x.size(), &n, nullptr) || n != x.size()) bad = T_DISK;
            else left -= n, done += n;
            if (l.stop) bad = T_STOP;
        }
        CloseHandle(f);
        if (!bad) { mark(part), SetFileAttributesW(part.c_str(), FILE_ATTRIBUTE_NORMAL); if (!settle(part, dir, v[i].name, to)) bad = T_DISK; else got.push_back(to); }
        if (bad) { DeleteFileW(part.c_str()); if (bad == T_DISK) s.put('Q'); return drop(bad); }
    }
    if (!s.get(c, x, 16, 30000) || c != 'E') return drop(T_LINE);
    s.put('K');
    return T_OK;
}

// ================================================================ finding each other: "BARQ1 q id port name", a: the answer
namespace { struct Peer { string id; wstring name; uint32_t ip = 0; int port = 0; ULONGLONG seen = 0; }; }
static string call_out(char what, const Me& me, int port) { return string("BARQ1 ") + what + " " + me.id + " " + std::to_string(port) + " " + hexs(name_out(me.name)); }
static bool call_in(const string& s, char& what, Peer& p) {
    if (s.size() > 260 || s.size() < 28 || s.compare(0, 6, "BARQ1 ") || (s[6] != 'q' && s[6] != 'a') || s[7] != ' ' || s[24] != ' ') return false;
    size_t e = s.find(' ', 25);
    string n;
    if (e == string::npos || e - 25 > 5 || e == 25 || !unhexs(s.substr(e + 1), n)) return false;
    p.id = s.substr(8, 16);
    if (p.id.find_first_not_of("0123456789abcdef") != string::npos || s.substr(25, e - 25).find_first_not_of("0123456789") != string::npos) return false;
    what = s[6], p.port = atoi(s.c_str() + 25), p.name = tidy_name(wide(n));
    return p.port >= 1024 && p.port < 65536;
}

// ================================================================ on this PC
namespace {
struct Pc { string id, key; wstring name; };
struct Job { // one pairing or one transfer; the texts are written before anybody else sees it
    enum { TALKS, ASKS, MOVES, OVER } st = TALKS; // UI thread
    bool pair_ = false, out = false, risky = false;
    std::shared_ptr<Line> l = std::make_shared<Line>();
    wstring who, digits, end;
    vector<Item> files;
    uint64_t total = 0;
    std::atomic<uint64_t> done{0};
    std::atomic<int> at{0}, said{0};
    bool good = false;
    ULONGLONG t0 = 0;
};
struct Ear { // listens for calls and for connections
    Lan lan;
    Me me;
    int port = 0;
    SOCKET t = INVALID_SOCKET, u = INVALID_SOCKET;
    HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, nullptr), done = CreateEventW(nullptr, TRUE, FALSE, nullptr), ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ~Ear() { shut(), CloseHandle(stop), CloseHandle(done), CloseHandle(ev); }
    void shut() { for (SOCKET* s : {&t, &u}) { if (*s != INVALID_SOCKET) closesocket(*s); *s = INVALID_SOCKET; } }
    bool open() {
        if (!lan_start() || !lan.ok()) return false;
        BOOL one = TRUE;
        sockaddr_in a{AF_INET, htons((u_short)port)};
        a.sin_addr.s_addr = htonl(lan.ip);
        t = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP), u = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        setsockopt(t, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (char*)&one, sizeof one), setsockopt(u, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (char*)&one, sizeof one), setsockopt(u, SOL_SOCKET, SO_BROADCAST, (char*)&one, sizeof one);
        return !bind(t, (sockaddr*)&a, sizeof a) && !bind(u, (sockaddr*)&a, sizeof a) && !listen(t, 4) && !WSAEventSelect(t, ev, FD_ACCEPT) && !WSAEventSelect(u, ev, FD_READ);
    }
    bool near_(uint32_t ip) const { return (ip & lan.mask) == (lan.ip & lan.mask) && (home_ip(ip) || ip == 0x7f000001); }
    void tell(char what, uint32_t ip, int p) {
        sockaddr_in a{AF_INET, htons((u_short)p)};
        a.sin_addr.s_addr = htonl(ip);
        string s = call_out(what, me, port);
        sendto(u, s.data(), (int)s.size(), 0, (sockaddr*)&a, sizeof a);
    }
    void run(std::shared_ptr<Ear> self);
};
}
static std::shared_ptr<Ear> ear;
static Lan lan;
static int state_ = 0, turn_ = 0; // 0 off, 1 runs, 2 begins, 3 no network, 4 public, 5 taken, 6 rests
static bool locked_ = false, loaded = false;
static Me me;
static vector<Pc> pcs;
static vector<Peer> peers;
static std::shared_ptr<Job> pairing, giving, taking;
static std::atomic<int> talks{0};
static std::atomic<bool> is_open{false}, is_recv{false};
static vector<Item> bag; // what is to be sent
namespace { struct SendWin; }
static SendWin* win = nullptr;
static void win_touch();
static wstring file_() { return data_dir() + L"\\pcs.txt"; }
static wstring into() { return downloads_dir() + L"\\Barq"; }
static int port_() { return std::clamp((int)cfg.f("send.port", 47811), 1024, 65535); }
static void pcs_save() {
    string o = me.id + "\n";
    for (auto& p : pcs) o += p.id + "\t" + hexs(locked_up(p.key)) + "\t" + utf8(p.name) + "\n";
    write_file(file_(), o);
}
static void pcs_load() {
    if (loaded) return;
    loaded = true;
    wchar_t n[64]{};
    DWORD k = 64;
    GetComputerNameW(n, &k), me.name = n;
#ifdef BARQ_PROF
    me.name = cfg.s("send.name", n);
#endif
    auto v = split(wide(read_file(file_())), L'\n');
    if (!v.empty()) me.id = utf8(trim(v[0]));
    for (size_t i = 1; i < v.size() && pcs.size() < 30; ++i) {
        auto f = split(trim(v[i]), L'\t');
        string raw, key;
        if (f.size() == 3 && f[0].size() == 16 && unhexs(utf8(f[1]), raw) && unlocked(raw, key) && key.size() == 32) pcs.push_back({utf8(f[0]), key, f[2]});
    }
    if (me.id.size() != 16 || me.id.find_first_not_of("0123456789abcdef") != string::npos) me.id = hexs(rnd(8)), pcs.clear(), pcs_save(); // says nothing about the PC or its user
}
static const wchar_t* ended(int w, const Job& j) {
    switch (w) {
    case T_NO: return j.pair_ ? T(L"The other PC said no", L"الجهاز الثاني قال لا") : j.out ? T(L"It was not accepted there", L"ما قبلوها هناك") : T(L"The other PC called it off", L"الجهاز الثاني لغاها");
    case T_WHO: return j.pair_ ? T(L"Open this window on the other PC as well", L"افتح هالنافذة على الجهاز الثاني كمان") : T(L"It does not know this PC any more. Pair them again", L"ما عاد يعرف هالجهاز. اربطهم من جديد");
    case T_BUSY: return T(L"The other PC is busy with another one", L"الجهاز الثاني مشغول بوحدة ثانية");
    case T_FULL: return T(L"There is not enough space here", L"ما في مساحة كافية هون");
    case T_DISK: return j.out ? T(L"There is not enough space there", L"ما في مساحة كافية هناك") : T(L"It could not be saved here", L"ما زبط ينحفظ هون");
    case T_FILE: return T(L"One of the files could not be read", L"في ملف ما انقرا");
    case T_STOP: return T(L"Called off", L"انلغت");
    case T_BAD: return T(L"The other side did not behave as Barq does", L"الطرف الثاني ما تصرّف زي برق");
    }
    return T(L"The connection broke off", L"الاتصال انقطع");
}
static wstring count_words(size_t n) { return n == 1 ? wstring(T(L"1 file", L"ملف واحد")) : n == 2 ? wstring(T(L"2 files", L"ملفين")) : fmt(ar && n < 11 ? L"%d ملفات" : T(L"%d files", L"%d ملف"), (int)n); }
static void mark_touch() { island_touch_all(), win_touch(); }
static void over(const std::shared_ptr<Job>& j, int w, vector<wstring> got = {}) { // UI thread
    j->st = Job::OVER, j->good = w == T_OK;
    if (!j->pair_ && !j->out && j->said == 0) note_drop();
    if (w != T_OK) j->end = ended(w, *j);
    else if (j->pair_) j->end = T(L"The two know each other now", L"الجهازين صاروا يعرفوا بعض");
    else j->end = count_words(j->files.size()) + (j->out ? T(L" arrived there", j->files.size() == 1 ? L" وصل هناك" : L" وصلوا هناك") : T(L" arrived", j->files.size() == 1 ? L" وصل" : L" وصلوا"));
    if (!j->pair_ && (w == T_OK || (w != T_STOP && (j->out || j->said == 1)))) {
        Note n{L"", (wchar_t)(w == T_OK ? 0xE73E : 0xE7BA), j->end, (j->out ? T(L"To ", L"إلى ") : T(L"From ", L"من ")) + ltr(j->who), w == T_OK ? Col{0, 0, 0, 0} : rgb(0xf5a524), true, [] { send_open(); }};
        if (w == T_OK && !j->out) n.act = [f = got.empty() ? into() : got[0]] { if (!only_said(L"show " + f)) run(L"explorer.exe", L"/select,\"" + f + L"\""); };
        note_say(n, 6000);
    }
    if (w == T_OK && j->out && !j->pair_) bag.clear();
    settings_touch(), mark_touch();
}
static void paired(const string& i, const wstring& n, const string& key) {
    std::erase_if(pcs, [&](auto& p) { return p.id == i; }), pcs.push_back({i, key, n}), pcs_save();
}
static void show_timer() { // something moves: the window and the island follow it
    SetTimer(host, T_SHOW, 250, [](HWND h, UINT, UINT_PTR t, DWORD) {
        bool any = false;
        for (auto& j : {giving, taking, pairing}) any |= j && j->st != Job::OVER;
        if (!any) KillTimer(h, t);
        mark_touch();
    });
}
static void guest(std::shared_ptr<Line> l, Me me_) { // a connection from outside, on its own thread
    string h;
    if (!l->get(h, 400, 5000) || h.size() < 49) return;
    string id_ = h.substr(1, 16);
    struct Ask { std::mutex m; std::condition_variable cv; bool ready = false; std::shared_ptr<Job> j; string key, no; wstring dir; };
    auto a = std::make_shared<Ask>();
    ui([a, l, id_, what = h[0]] { // may it?
        std::lock_guard g(a->m);
        auto& slot = what == 'P' ? pairing : taking;
        auto p = std::find_if(pcs.begin(), pcs.end(), [&](auto& x) { return x.id == id_; });
        if (what != 'P' && what != 'T') a->no = "?";
        else if (what == 'P' && !win) a->no = "closed"; // nobody can pair with a PC whose person does not look
        else if (what == 'T' && p == pcs.end()) a->no = "who";
        else if (slot && slot->st != Job::OVER) a->no = "busy";
        else {
            a->j = slot = std::make_shared<Job>(), slot->l = l, slot->pair_ = what == 'P';
            if (what == 'T') a->key = p->key, slot->who = p->name, a->dir = into();
        }
        a->ready = true, a->cv.notify_all();
    });
    {
        std::unique_lock g(a->m);
        if (!a->cv.wait_for(g, std::chrono::seconds(5), [&] { return a->ready; })) return;
    }
    if (!a->j) { l->put(a->no); return; }
    auto j = a->j;
    if (j->pair_) {
        string who, key;
        wstring name;
        int w = pair_talk(*l, false, h, me_, who, name, key, [&](const string& d) { ui([j, d, name] { j->digits = wide(d), j->who = name, j->st = Job::ASKS, show_timer(), win_touch(); }); }, [&] { return j->said.load(); });
        ui([=] { if (w == T_OK) paired(who, name, key); over(j, w); });
        return;
    }
    auto got = std::make_shared<vector<wstring>>();
    int w = take_talk(*l, h, a->key, a->dir, j->done, j->at, *got, [&](const vector<Item>& v, uint64_t total) {
        ui([j, v, total] {
            j->files = v, j->total = total, j->st = Job::ASKS, j->risky = std::any_of(v.begin(), v.end(), [](auto& f) { return runs_code(f.name); }), show_timer();
            Note n{L"", 0xE896, fmt(T(L"%s sends %s", L"%s بيبعتلك %s"), ltr(j->who).c_str(), count_words(v.size()).c_str()), (v.size() == 1 ? ltr(v[0].name) + L"  ·  " : L"") + sz((double)total)};
            note_ask(n, 100000, {{T(L"Accept", L"استلم"), [j] { note_drop(), j->said = 1, j->t0 = GetTickCount64(), j->st = Job::MOVES, mark_touch(); }, true}, {T(L"No", L"لا"), [j] { note_drop(), j->said = 2; }}}, [] { note_drop(), send_open(); });
            mark_touch();
        });
    }, [&] { return j->said.load(); });
    ui([=] { over(j, w, *got); });
}
void Ear::run(std::shared_ptr<Ear> self) {
    ULONGLONG called = 0, looked = GetTickCount64();
    float left = 20; // calls that are answered: no more than some a second
    for (HANDLE h[2] = {stop, ev}; WaitForMultipleObjects(2, h, FALSE, is_open ? 1000 : INFINITE) != WAIT_OBJECT_0;) {
        ResetEvent(ev);
        ULONGLONG now = GetTickCount64();
        if (is_open && now - called > 3000) {
            called = now, left = 20;
#ifdef BARQ_PROF
            for (auto& p : split(cfg.s("send.peers"), L',')) if (int q = _wtoi(p.c_str())) tell('q', lan.ip, q); // tests stay on 127.0.0.1
#else
            tell('q', lan.ip | ~lan.mask, port);
#endif
        }
        sockaddr_in a{};
        int n = sizeof a;
        char b[300];
        for (int k; (k = recvfrom(u, b, sizeof b, 0, (sockaddr*)&a, &n)) > 0 || (k < 0 && (WSAGetLastError() == WSAECONNRESET || WSAGetLastError() == WSAEMSGSIZE)); n = sizeof a) {
            char what;
            Peer p;
            if (k <= 0 || !near_(p.ip = ntohl(a.sin_addr.s_addr)) || !call_in(string(b, k), what, p) || p.id == me.id) continue;
            if (now - called > 1000 && !is_open) called = now, left = 20;
            if ((left -= 1) < 0) continue;
            p.seen = now;
            if (what == 'q') tell('a', p.ip, p.port);
            if (is_open) ui([p] {
                auto i = std::find_if(peers.begin(), peers.end(), [&](auto& x) { return x.id == p.id; });
                if (i != peers.end()) *i = p; else if (peers.size() < 24) peers.push_back(p);
                win_touch();
            });
        }
        for (SOCKET q; n = sizeof a, (q = accept(t, (sockaddr*)&a, &n)) != INVALID_SOCKET;) {
            if (now - looked > 15000) {
                looked = now;
                if (Lan l = lan_now(); !l.ok() || l.ip != lan.ip) { closesocket(q), ui([] { near_net(); }); return; }
            }
            if (!near_(ntohl(a.sin_addr.s_addr)) || talks >= 6) { closesocket(q); continue; }
            WSAEventSelect(q, nullptr, 0);
            auto l = std::make_shared<Line>();
            l->s = q, ++talks;
            std::thread([l, m = me] { guest(l, m), l->shut(), --talks; }).detach();
        }
    }
}
static void ear_stop() { if (ear) SetEvent(ear->stop), WaitForSingleObject(ear->done, 1000), ear = nullptr; ++turn_, peers.clear(); }
static void send_sync() {
    bool on = cfg.b("send.on", false) && !demo, want = on && !locked_ && (win || cfg.b("send.recv", false));
    is_open = win != nullptr, is_recv = cfg.b("send.recv", false);
    if (!want) { ear_stop(), state_ = on ? 6 : 0, win_touch(), settings_touch(); return; }
    pcs_load();
    if (ear || state_ == 2) { if (ear) SetEvent(ear->ev); return; }
    state_ = 2;
    bg([t = ++turn_, port = port_()] {
        auto e = std::make_shared<Ear>();
        e->lan = lan_now(), e->port = port;
        bool ok = false;
        for (int i = 0; i < 4 && e->lan.ok() && !ok; ++i) { if (i) e->shut(), Sleep(500); ok = e->open(); }
        ui([=] {
            if (t != turn_) return;
            lan = e->lan, state_ = ok ? 1 : !lan.ip ? 3 : lan.open_ ? 4 : 5;
            if (ok) {
                ear = e, e->me = me, SetEvent(e->ev);
                std::thread([e] {
                    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                    e->run(e), e->shut(), SetEvent(e->done);
                    if (SUCCEEDED(hr)) CoUninitialize();
                }).detach();
            }
            win_touch(), settings_touch();
        });
    });
}
static void again() { ear_stop(), state_ = 0, send_sync(); }
void send_net() { if (state_ && state_ != 6) again(); }
void send_changed(const string& k) {
    if (k == "send.recv") return send_sync();
    if (!k.empty() && k != "send.on" && k != "send.port") return;
    if (!cfg.b("send.on", false)) for (auto& j : {giving, taking, pairing}) if (j) j->l->cut(); // off is off
    again();
}
void send_tick(bool locked) {
    if (locked != locked_) locked_ = locked, send_sync();
    if (!win) return;
    ULONGLONG t = GetTickCount64();
    if (std::erase_if(peers, [&](auto& p) { return t - p.seen > 10000; })) win_touch();
}
void send_end() { // what is half here is deleted by its own thread
    ear_stop();
    for (auto& j : {giving, taking, pairing}) if (j) j->l->cut();
    for (int i = 0; i < 20 && talks; ++i) Sleep(50);
}
static void call(const Peer& p, bool pair_) { // to the other one
    auto& slot = pair_ ? pairing : giving;
    if (slot && slot->st != Job::OVER) return;
    auto k = std::find_if(pcs.begin(), pcs.end(), [&](auto& x) { return x.id == p.id; });
    if (!pair_ && (k == pcs.end() || bag.empty())) return;
    auto j = slot = std::make_shared<Job>();
    j->pair_ = pair_, j->out = true, j->who = p.name;
    if (!pair_) { j->files = bag; for (auto& f : bag) j->total += f.size; }
    show_timer(), mark_touch(), ++talks;
    std::thread([j, p, m = me, files = j->files, key = pair_ ? string() : k->key, from = lan.ip] {
        auto& l = *j->l;
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in a{AF_INET, htons((u_short)p.port)}, b{AF_INET};
        a.sin_addr.s_addr = htonl(p.ip), b.sin_addr.s_addr = htonl(from);
        u_long nb = 1;
        ioctlsocket(s, FIONBIO, &nb), bind(s, (sockaddr*)&b, sizeof b);
        { std::lock_guard g(l.m); l.s = s; }
        connect(s, (sockaddr*)&a, sizeof a);
        int w = T_LINE;
        string who, k2;
        wstring name;
        if (l.wait(false, 5000)) {
            if (j->pair_) {
                w = pair_talk(l, true, "", m, who, name, k2, [&](const string& d) { ui([j, d, name] { j->digits = wide(d), j->who = name, j->st = Job::ASKS, win_touch(); }); }, [&] { return j->said.load(); });
                if (w == T_OK && who != p.id) w = T_BAD;
            } else w = give_talk(l, m, key, files, j->done, j->at, [&] { ui([j] { j->st = Job::MOVES, j->t0 = GetTickCount64(), mark_touch(); }); });
        }
        l.shut();
        ui([=] { if (w == T_OK && j->pair_) paired(who, name, k2); over(j, w); });
        --talks;
    }).detach();
}
static void bag_add(const vector<wstring>& v) {
    int dirs = 0;
    for (auto& f : v) {
        WIN32_FILE_ATTRIBUTE_DATA d;
        if (!GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &d)) continue;
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { ++dirs; continue; }
        if (bag.size() < FILES && std::none_of(bag.begin(), bag.end(), [&](auto& x) { return x.path == f; })) bag.push_back({name_of(f), f, (uint64_t)d.nFileSizeHigh << 32 | d.nFileSizeLow});
    }
    if (dirs) note_say({L"", 0xE8B7, T(L"Folders are left out", L"المجلدات ما بتنبعت"), T(L"Make a zip of them first", L"اضغطهم zip أول"), {0, 0, 0, 0}, true}, 3500);
}
float send_mark(Surface* s, float right, float cy, float a) {
    auto j = taking && taking->st != Job::OVER && taking->st != Job::TALKS ? taking : giving && giving->st != Job::OVER ? giving : nullptr;
    if (!j) return 0;
    if (!s) return 32;
    Rc r{right - 30, cy - 11, 28, 22};
    uint64_t k = id("sendmark");
    float p = j->total ? (float)((double)j->done / j->total) : 0;
    s->fill(r, 11, fade(th.accent, (.25f + .2f * s->hov(k)) * a)), s->glyph(j->out ? 0xE898 : 0xE896, {r.x, r.y - 1, r.w, r.h}, 12, fade(th.accent, a));
    if (j->st == Job::MOVES) s->fill({r.x + 6, r.b() - 4, (r.w - 12) * p, 2}, 1, fade(th.accent, a));
    s->hit(k, r, [](const Ev&) { send_open(); }, CLICK, j->st == Job::MOVES ? ltr(j->who) + fmt(L"  %d%%", (int)(p * 100)) : j->out ? wstring(T(L"Waiting for a yes on the other PC", L"بستنى الموافقة على الجهاز الثاني")) : wstring(T(L"Files are waiting for your yes", L"في ملفات بتستنى موافقتك")));
    return 32;
}

// ================================================================ the window
static const wchar_t* why() {
    switch (state_) {
    case 1: return T(L"Looking on this network...", L"بدوّر على هالشبكة...");
    case 2: return T(L"One moment...", L"لحظة...");
    case 3: return T(L"This PC is not on a home network now", L"الجهاز مش على شبكة بيت هسا");
    case 4: return T(L"Windows calls this network public, so Barq stays closed here", L"الويندوز معتبر هالشبكة عامة، فبرق بضل مسكّر هون");
    case 5: return T(L"Another program uses its port", L"برنامج ثاني ماخذ المنفذ تبعه");
    case 6: return T(L"Open while its window is open", L"مفتوح بس لما تكون نافذته مفتوحة");
    }
    return T(L"Off. No port is open", L"مطفي. وما في منفذ مفتوح");
}
namespace {
struct SendWin : WinFrame {
    SendWin() : WinFrame(0xE724, T(L"Send to another PC", L"ابعت لجهاز ثاني")) {}
    void closed() override {
        dead = true;
        if (win != this) return;
        win = nullptr;
        if (pairing && pairing->st != Job::OVER) pairing->said = 2;
        send_sync();
    }
    LRESULT message(UINT m, WPARAM w, LPARAM l, bool& done) override {
        if (m != WM_DROPFILES) return WinFrame::message(m, w, l, done);
        vector<wstring> v;
        auto d = (HDROP)w;
        for (UINT i = 0, n = DragQueryFileW(d, 0xffffffff, nullptr, 0); i < n; ++i) {
            wstring f(DragQueryFileW(d, i, nullptr, 0) + 1, 0);
            DragQueryFileW(d, i, f.data(), (UINT)f.size()), f.pop_back(), v.push_back(f);
        }
        DragFinish(d), done = true, bag_add(v), touch();
        return 0;
    }
    void big(Rc r, wchar_t ic, Col c, const wstring& a, const wstring& b) {
        fill(r, 18 * th.radius, th.fill), glyph(ic, {r.x, r.y + 26, r.w, 60}, 42, c);
        text(a, {r.x + 24, r.y + 94, r.w - 48, 30}, 18, th.text, CENTER, 700), text(b, {r.x + 40, r.y + 124, r.w - 80, 44}, 13.5f, th.dim, CENTER, 400, TF_WRAP | TF_TOP);
    }
    bool card(Rc r) { // what needs an answer or moves stands in front of everything
        for (auto& j : {pairing, taking, giving}) {
            if (!j || (j->st == Job::TALKS && !j->out)) continue;
            Rc bb{r.cx() - 160, r.y + 232, 150, 42}, bc{r.cx() + 10, r.y + 232, 150, 42};
            if (j->st == Job::OVER) {
                big(r, j->good ? 0xE73E : 0xE7BA, j->good ? rgb(0x34c77b) : rgb(0xf5a524), j->end, ltr(j->who));
                button(id("sok"), {r.cx() - 75, r.y + 190, 150, 42}, 0, T(L"Fine", L"تمام"), [j] { for (auto* s : {&pairing, &taking, &giving}) if (*s == j) *s = nullptr; win_touch(); }, true);
                if (j->good && !j->out && !j->pair_) button(id("sdir"), {r.cx() - 95, r.y + 242, 190, 38}, 0xE838, T(L"Open the folder", L"افتح المجلد"), [] { if (!only_said(L"open " + into())) run(into()); });
            } else if (j->pair_ && j->st == Job::ASKS) {
                fill(r, 18 * th.radius, th.fill);
                text(fmt(T(L"The same digits on %s?", L"نفس الأرقام على %s؟"), ltr(j->who).c_str()), {r.x + 24, r.y + 22, r.w - 48, 30}, 18, th.text, CENTER, 700);
                text(ltr(j->digits.substr(0, 3) + L"\u00A0\u00A0" + j->digits.substr(3)), {r.x, r.y + 60, r.w, 90}, 68, th.accent, CENTER, 700);
                text(j->said == 1 ? T(L"Now a yes on the other PC", L"هسا الموافقة على الجهاز الثاني") : T(L"Look at both screens. If they are different, somebody is in between: say no.", L"شوف الشاشتين. إذا مختلفين فيه حدا بالنص: قول لا."), {r.x + 40, r.y + 160, r.w - 80, 44}, 13.5f, th.dim, CENTER, 400, TF_WRAP | TF_TOP);
                if (j->said == 0) button(id("syes"), bb, 0xE73E, T(L"The same", L"نفسهم"), [j] { j->said = 1, win_touch(); }, true);
                button(id("sno"), j->said == 0 ? bc : Rc{r.cx() - 75, bc.y, 150, 42}, 0xE711, j->said == 0 ? T(L"No", L"لا") : T(L"Cancel", L"إلغاء"), [j] { j->said == 1 ? j->l->cut() : void(j->said = 2); win_touch(); });
            } else if (!j->out && j->st == Job::ASKS) {
                big(r, 0xE896, th.accent, fmt(T(L"%s sends %s", L"%s بيبعتلك %s"), ltr(j->who).c_str(), count_words(j->files.size()).c_str()), sz((double)j->total) + (j->risky ? T(L". There are programs among them: accept only what you expect.", L". وبينهم برامج: استلم بس إذا بتعرف شو هي.") : L""));
                button(id("syes"), bb, 0xE73E, T(L"Accept", L"استلم"), [j] { note_drop(), j->said = 1, j->t0 = GetTickCount64(), j->st = Job::MOVES, mark_touch(); }, true);
                button(id("sno"), bc, 0xE711, T(L"No", L"لا"), [j] { note_drop(), j->said = 2; });
                float y = r.y + 290;
                for (size_t i = 0; i < j->files.size() && y + 24 < r.b() - 8; ++i, y += 24) {
                    if (y + 48 > r.b() - 8 && i + 1 < j->files.size()) { text(fmt(T(L"and %d more", L"و %d غيرهم"), (int)(j->files.size() - i)), {r.x + 30, y, r.w - 60, 22}, 12.5f, th.dim); break; }
                    text(ltr(j->files[i].name), {r.x + 30, y, r.w - 170, 22}, 12.5f, runs_code(j->files[i].name) ? rgb(0xf5a524) : th.text), text(sz((double)j->files[i].size), {r.r() - 130, y, 100, 22}, 12.5f, th.dim, RIGHT);
                }
            } else {
                bool wait = j->st != Job::MOVES;
                double p = j->total ? (double)j->done / j->total : 0, dt = (GetTickCount64() - j->t0) / 1000., v = !wait && dt > 1 ? j->done / dt : 0;
                size_t at = std::min<size_t>(j->at, j->files.empty() ? 0 : j->files.size() - 1);
                big(r, j->out ? 0xE898 : 0xE896, th.accent, wait ? j->pair_ ? T(L"Calling the other PC...", L"بنادي الجهاز الثاني...") : T(L"Waiting for a yes there...", L"بستنى الموافقة هناك...") : fmt(L"%d%%", (int)(p * 100)), wait || j->files.empty() ? ltr(j->who) : ltr(j->files[at].name) + L"\n" + sz((double)j->done) + T(L" of ", L" من ") + sz((double)j->total) + (v > 0 ? L"  ·  " + sz(v) + T(L"/s", L"/ث") : L""));
                if (!wait) { Rc b{r.x + 60, r.y + 184, r.w - 120, 8}; fill(b, 4, th.fill2), fill({b.x, b.y, std::max(8.f, b.w * to(id("sendp"), (float)p, 10)), 8}, 4, th.accent); }
                button(id("sstop"), {r.cx() - 75, bb.y, 150, 42}, 0xE711, T(L"Cancel", L"إلغاء"), [j] { j->l->cut(); });
            }
            return true;
        }
        return false;
    }
    void paint() override {
        Rc r = frame_();
        const float foot = 74;
        Rc m{r.x, r.y + 4, r.w, r.h - foot - 8};
        if (!cfg.b("send.on", false)) {
            big(m, 0xE724, th.accent, T(L"Files straight to another PC", L"ملفات من جهاز لجهاز مباشرة"), T(L"Both need Barq and the same home network. Encrypted, without internet, account or cloud.", L"الجهازين لازم يكون عليهم برق ونفس شبكة البيت. مشفّر، وبدون نت ولا حساب ولا سحابة."));
            button(id("son"), {m.cx() - 100, m.y + 190, 200, 42}, 0xE7E8, T(L"Switch it on", L"شغّله"), [] { cfg.set("send.on", true); }, true);
            text(T(L"The firewall of Windows will ask once. Allow private networks only.", L"جدار حماية الويندوز رح يسأل مرة. اسمح للشبكات الخاصة بس."), {m.x + 40, m.y + 246, m.w - 80, 24}, 12.5f, th.dim, CENTER);
        } else if (!card(m)) {
            const float cw = (m.w - 20) / 2;
            Rc L_{m.x, m.y, cw, m.h}, F{m.x + cw + 20, m.y, cw, m.h};
            text(T(L"1. The files", L"1. الملفات"), {L_.x + 2, L_.y, cw, 24}, 14, th.accent, LEFT, 700), text(T(L"2. To which PC", L"2. لأي جهاز"), {F.x + 2, F.y, cw, 24}, 14, th.accent, LEFT, 700);
            Rc l{L_.x, L_.y + 30, cw, L_.h - 30 - 50};
            fill(l, 16 * th.radius, th.fill);
            if (bag.empty()) glyph(0xE898, {l.x, l.cy() - 52, l.w, 44}, 32, fade(th.dim, .7f)), text(T(L"Drop files here", L"ارمي الملفات هون"), {l.x, l.cy() + 2, l.w, 26}, 14.5f, th.dim, CENTER, 600);
            size_t from = hits.size();
            clip(l);
            for (size_t i = 0; i < bag.size(); ++i) {
                Rc c{l.x + 6, l.y + 6 + i * 40 - scroll, l.w - 12, 38};
                if (c.b() < l.y || c.y > l.b()) continue;
                glyph(0xE8A5, {c.x + 8, c.y, 22, c.h}, 14, th.accent), text(ltr(bag[i].name), {c.x + 38, c.y, c.w - 160, c.h - 1}, 13, th.text, LEFT, 600), text(sz((double)bag[i].size), {c.r() - 122, c.y, 84, c.h - 1}, 12, th.dim, RIGHT);
                iconbtn(id("sbag", i), {c.r() - 32, c.y + 5, 28, 28}, 0xE711, [i] { if (i < bag.size()) bag.erase(bag.begin() + i); }, L"", 10);
            }
            most = std::max(0.f, bag.size() * 40 + 12 - l.h), scroll = std::min(scroll, most);
            unclip(), trim_hits(from, l), bar_(l, scroll);
            button(id("sadd"), {L_.x, L_.b() - 42, 150, 40}, 0xE710, T(L"Choose files", L"اختار ملفات"), [this] { bag_add(files_ask(h, true)); });
            if (!bag.empty()) { double t = 0; for (auto& f : bag) t += (double)f.size; text(count_words(bag.size()) + L"  ·  " + sz(t), {L_.x + 160, L_.b() - 42, cw - 164, 40}, 12.5f, th.dim, RIGHT); }
            float y = F.y + 30;
            vector<Peer> v = peers;
            for (auto& p : pcs) if (std::none_of(v.begin(), v.end(), [&](auto& x) { return x.id == p.id; })) v.push_back({p.id, p.name}); // known, not here now
            for (auto& p : v) {
                if (y + 60 > F.b()) break;
                bool here = p.ip, know = std::any_of(pcs.begin(), pcs.end(), [&](auto& x) { return x.id == p.id; });
                Rc c{F.x, y, F.w, 58};
                uint64_t k = id("speer", std::hash<string>()(p.id));
                fill(c, 15 * th.radius, here ? mix(th.fill, th.fill2, hov(k)) : th.fill), glyph(0xE7F8, {c.x + 12, c.y, 28, c.h}, 19, here ? th.accent : fade(th.dim, .6f));
                text(ltr(p.name), {c.x + 50, c.y + 9, c.w - 160, 22}, 14.5f, here ? th.text : th.dim, LEFT, 650);
                text(!here ? T(L"not here now", L"مش موجود هسا") : !know ? T(L"new, has to be paired once", L"جديد، لازم تربطه مرة") : bag.empty() ? T(L"paired", L"مربوط") : T(L"click to send", L"اكبس لتبعت"), {c.x + 50, c.y + 31, c.w - 160, 18}, 12, th.dim);
                if (here && know && !bag.empty()) hit(k, c, [p](const Ev&) { call(p, false); });
                if (here && !know) button(id("spair", k), {c.r() - 98, c.cy() - 17, 88, 34}, 0, T(L"Pair", L"اربط"), [p] { call(p, true); }, true);
                if (know) iconbtn(id("sforget", k), {c.r() - 40, c.cy() - 15, 30, 30}, 0xE711, [i = p.id] { std::erase_if(pcs, [&](auto& x) { return x.id == i; }), pcs_save(), win_touch(); }, T(L"Forget this PC", L"انسى هالجهاز"), 10);
                if (here && know && !bag.empty()) glyph(0xE724, {c.r() - 76, c.y, 30, c.h}, 16, th.accent);
                y += 64;
            }
            if (y + 50 < F.b()) {
                text(why(), {F.x + 4, y + 4, F.w - 8, 40}, 13.5f, state_ > 2 && state_ < 6 ? rgb(0xf5a524) : th.dim, LEFT, 600, TF_WRAP | TF_TOP), y += 44;
                if (state_ == 1 && y + 60 < F.b()) text(T(L"On the other PC: open Barq, then this same window.", L"على الجهاز الثاني: افتح برق، وبعدها نفس هالنافذة."), {F.x + 4, y, F.w - 8, 44}, 12.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP);
                if (state_ == 4) button(id("snet"), {F.x, y, 200, 38}, 0xE774, T(L"Network settings", L"إعدادات الشبكة"), [] { run(L"ms-settings:network"); });
            }
        }
        if (!cfg.b("send.on", false)) return;
        toggle(id("srecv"), {r.x + 2, r.b() - 56, 44, 24}, cfg.b("send.recv", false), [](bool v) { cfg.set("send.recv", v); });
        text(T(L"Reachable also while this window is closed", L"متاح حتى والنافذة مسكّرة"), {r.x + 58, r.b() - 58, r.w - 60, 26}, 13.5f, th.text, LEFT, 600);
        text(T(L"You are asked every time. Files land in Downloads\\Barq and are never opened by themselves.", L"رح تنسأل كل مرة. الملفات بتوصل على التنزيلات بمجلد Barq، وما بتنفتح لحالها أبداً."), {r.x + 4, r.b() - 26, r.w - 8, 24}, 12.5f, th.dim);
    }
};
}
static void win_touch() { if (win) win->touch(); }
void send_open(const vector<wstring>& files) {
    pcs_load(), bag_add(files);
    if (!win) win = new SendWin, win->start(780, 600, T(L"Send to another PC", L"ابعت لجهاز ثاني")), DragAcceptFiles(win->h, TRUE), send_sync();
    if (state_ > 2 && state_ < 6) again();
    win->show(true), activate(win->h), win->touch();
}
void send_rows(Surface& u, Rows& s) {
    s.head(T(L"Files to another PC", L"ملفات لجهاز ثاني"));
    s.sw(T(L"Send and receive on the home network", L"إرسال واستلام على شبكة البيت"), T(L"Encrypted, straight to another PC with Barq. Off means no port is open", L"مشفّر، ومباشرة لجهاز ثاني عليه برق. مطفي يعني ما في منفذ مفتوح"), "send.on", false);
    if (!cfg.b("send.on", false)) return;
    s.sw(T(L"Reachable also while its window is closed", L"متاح حتى ونافذته مسكّرة"), T(L"Paired PCs can offer files. You are asked every time", L"الأجهزة المربوطة بتقدر تعرض ملفات. ورح تنسأل كل مرة"), "send.recv", false);
    u.button(id("sendopen"), {s.x, s.y + 2, 240, 38}, 0xE724, T(L"Open the window", L"افتح النافذة"), [] { send_open(); }, true), s.y += 50;
}

// ================================================================ the check
static bool two_ends(Line& a, Line& b) { // a connection inside this PC
    if (!lan_start()) return false;
    SOCKET l = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in at{AF_INET};
    at.sin_addr.s_addr = htonl(0x7f000001);
    int n = sizeof at;
    bool ok = !bind(l, (sockaddr*)&at, sizeof at) && !listen(l, 1) && !getsockname(l, (sockaddr*)&at, &n);
    a.s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    ok = ok && !connect(a.s, (sockaddr*)&at, sizeof at) && (b.s = accept(l, nullptr, nullptr)) != INVALID_SOCKET;
    closesocket(l);
    return ok;
}
bool selftest_send() {
    // names
    struct { const wchar_t *in, *out; } names[] = {{L"a.txt", L"a.txt"}, {L"..\\..\\x.exe", L".._.._x.exe"}, {L"C:\\Windows\\x", L"C__Windows_x"}, {L"/etc/passwd", L"_etc_passwd"}, {L"a.txt:evil.exe", L"a.txt_evil.exe"}, {L"CON", L"_CON"}, {L"con.txt", L"_con.txt"}, {L"Lpt1 .x", L"_Lpt1 .x"}, {L"com\u00b2", L"_com\u00b2"}, {L"common.txt", L"common.txt"}, {L"x. . .", L"x"}, {L"..", L"file"}, {L"", L"file"}, {L"   ", L"file"}, {L"photo\u202Egpj.exe", L"photogpj.exe"}, {L"a\nb", L"a_b"}, {L"desktop.ini", L"_desktop.ini"}, {L"صورة العيد.jpg", L"صورة العيد.jpg"}, {L"nul", L"_nul"}, {L"CONIN$", L"_CONIN$"}, {L"a::$DATA", L"a__$DATA"}};
    bool ok = true;
    for (auto& [i, o] : names) ok &= safe_name(i) == o;
    wstring lng = safe_name(wstring(400, L'x') + L".jpg");
    ok &= lng.size() == 150 && lng.ends_with(L".jpg") && runs_code(L"A.EXE") && runs_code(L"x.pdf.lnk") && !runs_code(L"x.pdf");
    // lists and calls
    vector<Item> v;
    uint64_t total;
    ok &= offer_in("5 a.txt\n0 ..\\b\n", v, total) && total == 5 && v.size() == 2 && v[1].name == L".._b";
    for (const char* b : {"", "5 a.txt", "x a\n", "-5 a\n", "5a\n", " a\n", "9999999999999999 a\n", "\n"}) ok &= !offer_in(b, v, total);
    string many;
    for (int i = 0; i < 201; ++i) many += "1 a\n";
    ok &= !offer_in(many, v, total);
    char what;
    Peer p;
    Me A{"00000000000000aa", L"Desk"}, B{"00000000000000bb", L"Laptop مرحبا"};
    ok &= call_in(call_out('q', B, 47811), what, p) && what == 'q' && p.id == B.id && p.name == B.name && p.port == 47811;
    for (string s : {string("BARQ1 q 00000000000000bb 80 41"), string("BARQ1 q 00000000000000bb 47811 4"), string("BARQ1 x 00000000000000bb 47811 41"), string("BARQ1 q 00000000000000BB 47811 41"), string("BARQ2 q 00000000000000bb 47811 41"), string(27, 'a'), string(400, 'a')}) ok &= !call_in(s, what, p);
    unsigned seed = 9;
    auto dice = [&](unsigned n) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % n; };
    for (int i = 0; i < 4000; ++i) { string s = call_out('a', B, 47811); for (unsigned k = 1 + dice(4); k--;) s[dice((unsigned)s.size())] = (char)dice(256); s.resize(dice(3) ? s.size() : dice((unsigned)s.size())), call_in(s, what, p); s = "12 a.txt\n7 b.txt\n"; for (int k = 0; k < 3; ++k) s[dice((unsigned)s.size())] = (char)dice(256); if (offer_in(s, v, total)) for (auto& f : v) ok &= !f.name.empty() && f.name.find_first_of(L"\\/:") == wstring::npos; }
    if (!ok) return false;
    // two PCs get to know each other
    auto meet = [&](int ya, int yb, string& ka, string& kb, string& da, string& db, int& ra, int& rb) {
        Line a, b;
        if (!two_ends(a, b)) return false;
        string ia, ib, h;
        wstring na, nb;
        std::thread t([&] { rb = b.get(h, 400, 3000) ? pair_talk(b, false, h, B, ib, nb, kb, [&](const string& d) { db = d; }, [&] { return yb; }) : T_LINE; b.shut(); });
        ra = pair_talk(a, true, "", A, ia, na, ka, [&](const string& d) { da = d; }, [&] { return ya; });
        a.shut(), t.join();
        return ra != T_OK || (ia == B.id && ib == A.id && na == B.name && nb == A.name);
    };
    string ka, kb, da, db;
    int ra, rb;
    ok &= meet(1, 1, ka, kb, da, db, ra, rb) && ra == T_OK && rb == T_OK && ka == kb && ka.size() == 32 && da == db && da.size() == 6;
    string x1, x2;
    ok &= meet(1, 2, x1, x2, da, db, ra, rb) && ra == T_NO && rb == T_STOP && x1 != ka;
    ok &= meet(2, 1, x1, x2, da, db, ra, rb) && ra == T_STOP && rb == T_NO;
    { // somebody in between with keys of his own: the digits differ
        string d1, d2, k1, k2, i;
        wstring n;
        Line a, ma, mb, b;
        ok &= two_ends(a, ma) && two_ends(mb, b);
        int no = 2;
        std::thread t1([&] { pair_talk(a, true, "", A, i, n, k1, [&](const string& d) { d1 = d; }, [&] { return no; }), a.shut(); });
        std::thread t2([&] { string h, i2, k; wstring n2; if (ma.get(h, 400, 3000)) pair_talk(ma, false, h, B, i2, n2, k, [](auto&) {}, [&] { return no; }); ma.shut(); });
        std::thread t3([&] { string h, i2; wstring n2; if (b.get(h, 400, 3000)) pair_talk(b, false, h, B, i2, n2, k2, [&](const string& d) { d2 = d; }, [&] { return no; }); b.shut(); });
        string i3, k3;
        wstring n3;
        pair_talk(mb, true, "", A, i3, n3, k3, [](auto&) {}, [&] { return no; }), mb.shut(), t1.join(), t2.join(), t3.join();
        ok &= d1.size() == 6 && d2.size() == 6 && d1 != d2 && k1 != k2;
    }
    { // a promise that is not kept
        Line a, b;
        ok &= two_ends(a, b);
        std::thread t([&] { string h, i, k; wstring n; rb = b.get(h, 400, 3000) ? pair_talk(b, false, h, B, i, n, k, [](auto&) {}, [] { return 1; }) : T_LINE; b.shut(); });
        Dh d;
        string r;
        a.put("P" + A.id + rnd(32) + "x"), a.get(r, 400, 3000), a.put(d.pub + rnd(32)), t.join();
        ok &= rb == T_BAD;
    }
    // files
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    wstring dir = wstring(tmp) + L"barq-send-" + wide(hexs(rnd(6))), in = dir + L"\\in", out = dir + L"\\out";
    SHCreateDirectoryExW(nullptr, in.c_str(), nullptr);
    string big = rnd(700001);
    write_file(in + L"\\big.bin", big), write_file(in + L"\\empty.txt", ""), write_file(in + L"\\صورة.txt", "abc");
    vector<Item> send_{{L"big.bin", in + L"\\big.bin", big.size()}, {L"..\\evil.exe", in + L"\\empty.txt", 0}, {L"صورة.txt", in + L"\\صورة.txt", 3}, {L"big.bin", in + L"\\big.bin", big.size()}};
    auto move = [&](const string& kx, const string& ky, vector<Item> f, int yes, vector<wstring>& got, std::function<void(Line&, Line&)> mean = nullptr) {
        Line a, b;
        if (!two_ends(a, b)) return false;
        std::atomic<uint64_t> d1{0}, d2{0};
        std::atomic<int> a1{0}, a2{0};
        bool shown = false;
        std::thread t([&] { string h; rb = b.get(h, 400, 3000) ? take_talk(b, h, ky, out, d2, a2, got, [&](auto&, uint64_t) { shown = true; if (mean) mean(a, b); }, [&] { return yes; }) : T_LINE; b.shut(); });
        ra = give_talk(a, A, kx, f, d1, a1, [] {});
        a.shut(), t.join();
        return shown;
    };
    vector<wstring> got;
    ok &= move(ka, kb, send_, 1, got) && ra == T_OK && rb == T_OK && got.size() == 4;
    if (ok) {
        ok &= read_file(got[0]) == big && read_file(got[3]) == big && got[0] == out + L"\\big.bin" && got[3] == out + L"\\big (2).bin" && got[1] == out + L"\\.._evil.exe" && read_file(got[2]) == "abc";
        ok &= read_file(got[0] + L":Zone.Identifier").find("ZoneId=3") != string::npos && read_file(got[1] + L":Zone.Identifier").find("ZoneId=3") != string::npos;
    }
    auto count = [&] { int n = 0; WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((out + L"\\*").c_str(), &f); if (h != INVALID_HANDLE_VALUE) { do n += !(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY); while (FindNextFileW(h, &f)); FindClose(h); } return n; };
    vector<wstring> none;
    ok &= move(ka, kb, send_, 2, none) && ra == T_NO && none.empty() && count() == 4;                  // no is no
    ok &= !move(ka, rnd(32), send_, 1, none) && ra == T_WHO && rb != T_OK && none.empty() && count() == 4; // another key: nobody is even asked
    auto shorter = send_;
    shorter[2].size = 10;
    ok &= move(ka, kb, shorter, 1, none) && ra == T_FILE && rb == T_FILE && none.empty() && count() == 4; // nothing half stays
    vector<Item> huge{{L"huge", in + L"\\big.bin", 900000000000000ull}};
    ok &= !move(ka, kb, huge, 1, none) && ra == T_DISK && rb == T_FULL && count() == 4;
    ok &= move(ka, kb, send_, 1, none, [](Line& a, Line&) { a.cut(); }) && ra == T_STOP && rb != T_OK && none.empty() && count() == 4;
    { // a changed byte on the way
        Line a, m1, m2, b;
        ok &= two_ends(a, m1) && two_ends(m2, b);
        std::atomic<uint64_t> d1{0}, d2{0};
        std::atomic<int> a1{0}, a2{0};
        std::thread t1([&] { ra = give_talk(a, A, ka, send_, d1, a1, [] {}), a.shut(); });
        std::thread t2([&] { string h; rb = b.get(h, 400, 3000) ? take_talk(b, h, kb, out, d2, a2, none, [](auto&, uint64_t) {}, [] { return 1; }) : T_LINE; b.shut(); });
        std::thread t3([&] { string s; while (m2.get(s, 1 << 20, 5000) && m1.put(s)); m1.cut(); });
        string s;
        for (int i = 0; m1.get(s, 1 << 20, 5000); ++i) { if (i == 3) s[s.size() / 2] ^= 1; if (!m2.put(s)) break; }
        m2.cut(), m1.cut(), t1.join(), t2.join(), t3.join();
        ok &= rb == T_LINE && ra != T_OK && none.empty() && count() == 4;
    }
    for (auto& d : {out, in}) {
        WIN32_FIND_DATAW f;
        HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &f);
        if (h != INVALID_HANDLE_VALUE) { do if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((d + L"\\" + f.cFileName).c_str()); while (FindNextFileW(h, &f)); FindClose(h); }
        RemoveDirectoryW(d.c_str());
    }
    RemoveDirectoryW(dir.c_str());
    return ok;
}
#ifdef BARQ_PROF
void test_send(int n) { // 0 the state as a file, 1 pair with the first, 2 the same digits, 3 no, 4 accept, 5 refuse, 6 send, 7 cancel, 8 take the files of send.test
    if (n == 1 && !peers.empty()) call(peers[0], true);
    if ((n == 2 || n == 3) && pairing) pairing->said = n - 1;
    if (n == 4 && taking) note_drop(), taking->said = 1, taking->t0 = GetTickCount64(), taking->st = Job::MOVES;
    if (n == 5 && taking) note_drop(), taking->said = 2;
    if (n == 6 && !peers.empty()) call(peers[0], false);
    if (n == 7) for (auto& j : {giving, taking}) if (j) j->l->cut();
    if (n == 8) send_open(split(cfg.s("send.test"), L'|'));
    if (n == 9) pairing = giving = taking = nullptr;
    string o = "state " + std::to_string(state_) + "\npeers " + std::to_string(peers.size()) + "\npcs " + std::to_string(pcs.size()) + "\nbag " + std::to_string(bag.size()) + "\n";
    const char* names[] = {"pairing", "giving", "taking"};
    int i = 0;
    for (auto& j : {pairing, giving, taking}) { if (j) o += string(names[i]) + " st " + std::to_string(j->st) + " good " + std::to_string(j->good) + " digits " + utf8(j->digits) + " done " + std::to_string(j->done) + "/" + std::to_string(j->total) + " " + utf8(j->end) + "\n"; ++i; }
    write_file(data_dir() + L"\\sent.txt", o), win_touch();
}
#endif
