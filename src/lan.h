// The home network for the phone remote and for files to another PC: which address, and the cryptography of Windows.
#pragma once
#include "core.h"

string sha256(const string& s);
string hmac(const string& key, const string& s);
string hkdf(const string& secret, const string& salt, const string& info, size_t n);
string rnd(size_t n);                      // from Windows; ends the program rather than return something that can be guessed
string hexs(const string& s);
bool unhexs(const string& s, string& o);   // only small letters
string b64(const string& s);
bool same(const string& a, const string& b); // takes as long for a wrong one as for the right one
string seal(const string& key, uint64_t n, const string& extra, const string& s); // AES-256-GCM; n: never twice with the same key
bool unseal(const string& key, uint64_t n, const string& extra, const string& s, string& o);
struct Dh {                                // one half of a common secret, P-256
    void* k = nullptr;
    string pub;                            // 64 bytes, x and y
    explicit Dh(const string& known = "");  // known: x, y and the secret number, for the check
    Dh(const Dh&) = delete;
    ~Dh();
    string with(const string& other) const; // 32 bytes, or nothing: that is no point of the curve
};
string locked_up(const string& s);         // only this user of Windows on this PC can read it again
bool unlocked(const string& s, string& o);

struct Lan { uint32_t ip = 0, mask = 0; bool open_ = false; wstring name; bool ok() const { return ip && !open_; } }; // in the order of this PC; open_: a network that Windows calls public
bool home_ip(uint32_t ip);                 // 10.x, 172.16-31.x, 192.168.x
Lan lan_now();                             // slow, not on the UI thread
wstring tidy_name(const wstring& s);         // a name from outside, to be shown here
wstring ip_text(uint32_t ip);
bool lan_start();                          // WSAStartup, once
void lan_watch(bool on);                   // Windows tells when the network changes: near_net()
