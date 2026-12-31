#include "lan.h"
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <netlistmgr.h>
#include <bcrypt.h>
#include <dpapi.h>

#define PB(s) (PUCHAR)(s).data(), (ULONG)(s).size()

string sha256(const string& s) {
    string o(32, 0);
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, PB(s), PB(o)) < 0) __fastfail(FAST_FAIL_FATAL_APP_EXIT);
    return o;
}
string hmac(const string& key, const string& s) {
    string o(32, 0);
    if (BCryptHash(BCRYPT_HMAC_SHA256_ALG_HANDLE, PB(key), PB(s), PB(o)) < 0) __fastfail(FAST_FAIL_FATAL_APP_EXIT);
    return o;
}
string hkdf(const string& secret, const string& salt, const string& info, size_t n) { // RFC 5869
    string prk = hmac(salt.empty() ? string(32, 0) : salt, secret), t, o;
    for (char i = 1; o.size() < n; ++i) t = hmac(prk, t + info + i), o += t;
    return o.resize(n), o;
}
string rnd(size_t n) {
    string o(n, 0);
    if (BCryptGenRandom(nullptr, PB(o), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) __fastfail(FAST_FAIL_FATAL_APP_EXIT);
    return o;
}
string hexs(const string& s) { string o; for (uint8_t c : s) o += "0123456789abcdef"[c >> 4], o += "0123456789abcdef"[c & 15]; return o; }
bool unhexs(const string& s, string& o) {
    o.clear();
    if (s.size() % 2) return false;
    auto one = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    for (size_t i = 0; i < s.size(); i += 2) { int a = one(s[i]), b = one(s[i + 1]); if (a < 0 || b < 0) return false; o += (char)(a << 4 | b); }
    return true;
}
string b64(const string& s) {
    static const char* k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    string o;
    for (size_t i = 0; i < s.size(); i += 3) {
        unsigned v = (uint8_t)s[i] << 16 | (i + 1 < s.size() ? (uint8_t)s[i + 1] << 8 : 0) | (i + 2 < s.size() ? (uint8_t)s[i + 2] : 0);
        o += k[v >> 18], o += k[v >> 12 & 63], o += i + 1 < s.size() ? k[v >> 6 & 63] : '=', o += i + 2 < s.size() ? k[v & 63] : '=';
    }
    return o;
}
bool same(const string& a, const string& b) {
    if (a.size() != b.size()) return false; // how long it is supposed to be is no secret
    volatile uint8_t d = 0;
    for (size_t i = 0; i < a.size(); ++i) d = d | (uint8_t)(a[i] ^ b[i]);
    return !d;
}
static bool gcm(bool in, const string& key, uint64_t n, const string& extra, const string& s, string& o) {
    if (key.size() != 32 || (!in && s.size() < 16)) return false;
    BCRYPT_KEY_HANDLE k = nullptr;
    if (BCryptGenerateSymmetricKey(BCRYPT_AES_GCM_ALG_HANDLE, &k, nullptr, 0, PB(key), 0) < 0) return false;
    UCHAR iv[12]{};
    for (int i = 0; i < 8; ++i) iv[11 - i] = (UCHAR)(n >> 8 * i);
    size_t len = in ? s.size() : s.size() - 16;
    o.assign(in ? len + 16 : len, 0);
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO m;
    BCRYPT_INIT_AUTH_MODE_INFO(m);
    m.pbNonce = iv, m.cbNonce = 12, m.pbAuthData = (PUCHAR)extra.data(), m.cbAuthData = (ULONG)extra.size(), m.cbTag = 16;
    m.pbTag = in ? (PUCHAR)o.data() + len : (PUCHAR)s.data() + len;
    ULONG done = 0;
    UCHAR none = 0;
    PUCHAR from = len ? (PUCHAR)s.data() : &none, to = len ? (PUCHAR)o.data() : &none;
    NTSTATUS r = in ? BCryptEncrypt(k, from, (ULONG)len, &m, nullptr, 0, to, (ULONG)len, &done, 0) : BCryptDecrypt(k, from, (ULONG)len, &m, nullptr, 0, to, (ULONG)len, &done, 0);
    BCryptDestroyKey(k);
    if (r < 0 || done != len) return o.clear(), false;
    return true;
}
string seal(const string& key, uint64_t n, const string& extra, const string& s) { string o; gcm(true, key, n, extra, s, o); return o; }
bool unseal(const string& key, uint64_t n, const string& extra, const string& s, string& o) { return gcm(false, key, n, extra, s, o); }

static string blob(ULONG magic, const string& s) { BCRYPT_ECCKEY_BLOB h{magic, 32}; return string((char*)&h, sizeof h) + s; }
Dh::Dh(const string& known) {
    BCRYPT_KEY_HANDLE h = nullptr;
    if (known.empty()) { if (BCryptGenerateKeyPair(BCRYPT_ECDH_P256_ALG_HANDLE, &h, 256, 0) < 0 || BCryptFinalizeKeyPair(h, 0) < 0) return; }
    else { string b = blob(BCRYPT_ECDH_PRIVATE_P256_MAGIC, known); if (BCryptImportKeyPair(BCRYPT_ECDH_P256_ALG_HANDLE, nullptr, BCRYPT_ECCPRIVATE_BLOB, &h, PB(b), 0) < 0) return; }
    char b[256];
    ULONG n = 0;
    if (BCryptExportKey(h, nullptr, BCRYPT_ECCPUBLIC_BLOB, (PUCHAR)b, sizeof b, &n, 0) >= 0 && n == sizeof(BCRYPT_ECCKEY_BLOB) + 64) pub.assign(b + sizeof(BCRYPT_ECCKEY_BLOB), 64);
    k = h;
}
Dh::~Dh() { if (k) BCryptDestroyKey(k); }
string Dh::with(const string& other) const {
    BCRYPT_KEY_HANDLE p = nullptr;
    BCRYPT_SECRET_HANDLE s = nullptr;
    string b = blob(BCRYPT_ECDH_PUBLIC_P256_MAGIC, other), o(32, 0);
    ULONG n = 0;
    bool ok = k && other.size() == 64 && BCryptImportKeyPair(BCRYPT_ECDH_P256_ALG_HANDLE, nullptr, BCRYPT_ECCPUBLIC_BLOB, &p, PB(b), 0) >= 0 // it looks whether the point is on the curve
        && BCryptSecretAgreement(k, p, &s, 0) >= 0 && BCryptDeriveKey(s, BCRYPT_KDF_RAW_SECRET, nullptr, PB(o), &n, 0) >= 0 && n == 32;
    if (s) BCryptDestroySecret(s);
    if (p) BCryptDestroyKey(p);
    std::reverse(o.begin(), o.end()); // Windows gives the number from its small end
    return ok ? o : "";
}
string locked_up(const string& s) {
    DATA_BLOB in{(DWORD)s.size(), (BYTE*)s.data()}, out{};
    if (!CryptProtectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return "";
    string o((char*)out.pbData, out.cbData);
    return LocalFree(out.pbData), o;
}
bool unlocked(const string& s, string& o) {
    DATA_BLOB in{(DWORD)s.size(), (BYTE*)s.data()}, out{};
    if (s.empty() || !CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
    o.assign((char*)out.pbData, out.cbData), SecureZeroMemory(out.pbData, out.cbData), LocalFree(out.pbData);
    return true;
}

// ---------------------------------------------------------------- which network
bool home_ip(uint32_t a) { return a >> 24 == 10 || a >> 20 == 0xac1 || a >> 16 == 0xc0a8; }
wstring ip_text(uint32_t a) { return fmt(L"%u.%u.%u.%u", a >> 24, a >> 16 & 255, a >> 8 & 255, a & 255); }
bool lan_start() { static bool ok = [] { WSADATA d; return !WSAStartup(MAKEWORD(2, 2), &d); }(); return ok; }
static int kind_of(const GUID& adapter, wstring& name) { // 0 public, 1 private, 2 of a company; -1: Windows does not say
    ComPtr<INetworkListManager> m;
    ComPtr<IEnumNetworkConnections> all;
    if (FAILED(CoCreateInstance(CLSID_NetworkListManager, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&m))) || FAILED(m->GetNetworkConnections(&all))) return -1;
    ComPtr<INetworkConnection> c;
    for (ULONG n = 0; all->Next(1, c.ReleaseAndGetAddressOf(), &n) == S_OK && n;) {
        GUID g{};
        ComPtr<INetwork> w;
        NLM_NETWORK_CATEGORY k;
        if (FAILED(c->GetAdapterId(&g)) || g != adapter || FAILED(c->GetNetwork(&w)) || FAILED(w->GetCategory(&k))) continue;
        BSTR s = nullptr;
        if (SUCCEEDED(w->GetName(&s)) && s) name = s, SysFreeString(s);
        return k;
    }
    return -1;
}
Lan lan_now() {
#ifdef BARQ_PROF
    return {0x7f000001, 0xffffffff, cfg.b("net.public", false), L"Test"}; // a test build never listens to anybody but this PC, so Windows never asks about its firewall
#else
    ULONG n = 32768;
    vector<BYTE> b(n);
    const ULONG fl = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG e = GetAdaptersAddresses(AF_INET, fl, nullptr, (IP_ADAPTER_ADDRESSES*)b.data(), &n);
    if (e == ERROR_BUFFER_OVERFLOW) b.resize(n), e = GetAdaptersAddresses(AF_INET, fl, nullptr, (IP_ADAPTER_ADDRESSES*)b.data(), &n);
    Lan best;
    ULONG metric = ~0u;
    if (e != NO_ERROR) return best;
    for (auto* a = (IP_ADAPTER_ADDRESSES*)b.data(); a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || !a->FirstGatewayAddress || (a->IfType != IF_TYPE_ETHERNET_CSMACD && a->IfType != IF_TYPE_IEEE80211)) continue; // no VPN, nothing that only exists inside this PC
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            if (u->Address.lpSockaddr->sa_family != AF_INET || !u->OnLinkPrefixLength || u->OnLinkPrefixLength > 30) continue;
            uint32_t ip = ntohl(((sockaddr_in*)u->Address.lpSockaddr)->sin_addr.s_addr);
            if (!home_ip(ip) || a->Ipv4Metric >= metric) continue;
            GUID g{};
            wstring name;
            if (FAILED(CLSIDFromString(wide(a->AdapterName).c_str(), &g))) continue;
            int k = kind_of(g, name);
            metric = a->Ipv4Metric, best = {ip, ~0u << (32 - u->OnLinkPrefixLength), k != NLM_NETWORK_CATEGORY_PRIVATE, name}; // unknown counts as public
        }
    }
    return best;
#endif
}
void lan_watch(bool on) {
    static HANDLE h = nullptr;
    if (on == (h != nullptr)) return;
    if (!on) { CancelMibChangeNotify2(h), h = nullptr; return; }
    NotifyIpInterfaceChange(AF_INET, [](PVOID, PMIB_IPINTERFACE_ROW, MIB_NOTIFICATION_TYPE) {
        ui([] { SetTimer(host, 300, 2500, [](HWND w, UINT, UINT_PTR i, DWORD) { KillTimer(w, i), near_net(); }); }); // several in a row
    }, nullptr, FALSE, &h);
}

bool selftest_lan() {
    auto un = [](const char* s) { string o; unhexs(s, o); return o; };
    bool ok = sha256("abc") == un("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") && hmac("Jefe", "what do ya want for nothing?") == un("5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"); // RFC 4231
    ok &= hkdf(string(22, 0x0b), un("000102030405060708090a0b0c"), un("f0f1f2f3f4f5f6f7f8f9"), 42) == un("3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865"); // RFC 5869
    // AES-256-GCM, test case 14 of its authors
    ok &= seal(string(32, 0), 0, "", string(16, 0)) == un("cea7403d4d606b6e074ec5d3baf39d18d0d1c8a799996bf0265b98b5d48ab919");
    string k = rnd(32), s = "hello", o, c = seal(k, 7, "x", s);
    ok &= unseal(k, 7, "x", c, o) && o == s && !unseal(k, 8, "x", c, o) && !unseal(k, 7, "y", c, o) && o.empty() && !unseal(rnd(32), 7, "x", c, o) && !unseal(k, 7, "x", "short", o) && unseal(k, 1, "", seal(k, 1, "", ""), o) && o.empty();
    for (size_t i = 0; i < c.size(); ++i) { string d = c; d[i] ^= 1; ok &= !unseal(k, 7, "x", d, o); }
    // P-256 with the numbers of RFC 5903
    string xa = un("dad0b65394221cf9b051e1feca5787d098dfe637fc90b9ef945d0c37725811805271a0461cdb8252d61f1c456fa3e59ab1f45b33accf5f58389e0577b8990bb3"), a = un("c88f01f510d9ac3f70a292daa2316de544e9aab8afe84049c62a9c57862d1433");
    string xb = un("d12dfb5289c8d4f81208b70270398c342296970a0bccb74c736fc7554494bf6356fbf3ca366cc23e8157854c13c58d6aac23f046ada30f8353e74f33039872ab");
    Dh da(xa + a), d1, d2;
    ok &= da.pub == xa && da.with(xb) == un("d6840f6b42f6edafd13116e0e12565202fef8e9ece7dce03812464d04b9442de");
    ok &= d1.pub.size() == 64 && d1.pub != d2.pub && d1.with(d2.pub).size() == 32 && d1.with(d2.pub) == d2.with(d1.pub);
    string off = xb;
    off[40] ^= 1; // beside the curve
    ok &= d1.with(off).empty() && d1.with(string(64, 0)).empty() && d1.with("x").empty();
    ok &= unlocked(locked_up("secret"), o) && o == "secret" && !unlocked("rubbish", o) && b64("ab") == "YWI=" && b64("abc") == "YWJj" && hexs("\x01\xff") == "01ff" && !unhexs("0", o) && !unhexs("0G", o) && !unhexs("AA", o);
    ok &= same("abc", "abc") && !same("abc", "abd") && !same("abc", "ab") && home_ip(0xc0a80105) && home_ip(0x0a000001) && home_ip(0xac100001) && home_ip(0xac1fffff) && !home_ip(0xac200001) && !home_ip(0x08080808) && !home_ip(0x7f000001) && !home_ip(0xa9fe0101) && !home_ip(0xc0a90101);
    return ok && ip_text(0xc0a80105) == L"192.168.1.5";
}
wstring tidy_name(const wstring& s) {
    wstring o;
    for (wchar_t c : s) if (c >= 32 && c != 127 && !(c >= 0x200b && c <= 0x200f) && !(c >= 0x202a && c <= 0x202e) && !(c >= 0x2066 && c <= 0x2069) && c != L'\t' && o.size() < 24) o += c;
    return o = trim(o), o.empty() ? L"?" : o;
}
