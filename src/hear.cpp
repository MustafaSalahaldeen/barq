// The ears of the voice commands: a process of its own (Barq.exe --hear) that lives only while somebody speaks. It opens the
// microphone, listens for at most eight seconds against a fixed list of commands, says which one it was and is gone, with all
// the memory it took. The recogniser is the one Windows brings along (SAPI 5); it works without internet and without any setting.
// SAPI would like to keep a profile of the speaker in the registry and in files. Here it only sees a registry of its own, a file in the
// temporary folder that is thrown away again; it may not learn from what it hears; and once the microphone is open the process gives
// up its right to write into the files and the registry of the user, so nothing can get there by mistake either.
#include "core.h"
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <sapi.h>
#include <sddl.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <endpointvolume.h>

static const GUID WAVE_FORMAT = {0xC31ADBAE, 0x527F, 0x4ff5, {0xA2, 0x30, 0xF6, 0x2B, 0xB6, 0x1F, 0xF7, 0x0C}}; // SPDFID_WaveFormatEx
static const int HZ = 16000;
static const WAVEFORMATEX sound_as{WAVE_FORMAT_PCM, 1, HZ, HZ * 2, 2, 16, 0};

// ================================================================ which languages there are
vector<wstring> hear_languages() { // "en-US"; only those that work here, without internet
    vector<wstring> v;
    HKEY k;
    const wchar_t* at = L"SOFTWARE\\Microsoft\\Speech\\Recognizers\\Tokens";
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, at, 0, KEY_READ | KEY_WOW64_64KEY, &k)) return v;
    wchar_t n[256];
    for (DWORD i = 0, z = 256; !RegEnumKeyExW(k, i, n, &z, nullptr, nullptr, nullptr, nullptr); ++i, z = 256) {
        wstring l = reg_str(HKEY_LOCAL_MACHINE, (wstring(at) + L"\\" + n + L"\\Attributes").c_str(), L"Language");
        wchar_t name[LOCALE_NAME_MAX_LENGTH]{};
        if (LCID id_ = wcstoul(l.c_str(), nullptr, 16); id_ && LCIDToLocaleName(MAKELCID(LOWORD(id_), SORT_DEFAULT), name, LOCALE_NAME_MAX_LENGTH, 0) && std::find(v.begin(), v.end(), name) == v.end()) v.push_back(name);
    }
    RegCloseKey(k);
    return v;
}

// ================================================================ in that process
namespace {
struct Heard : ISpStreamFormat { // what is heard, as SAPI reads it: it waits for more until the end is said
    std::atomic<ULONG> refs{1};
    std::mutex m;
    std::condition_variable more;
    vector<short> v;
    size_t at = 0; // in bytes
    bool over = false;
    void add(const short* p, size_t n) { { std::lock_guard l(m); v.insert(v.end(), p, p + n); } more.notify_all(); }
    void end() { { std::lock_guard l(m); over = true; } more.notify_all(); }
    STDMETHODIMP QueryInterface(REFIID i, void** o) override {
        if (i == __uuidof(IUnknown) || i == __uuidof(ISequentialStream) || i == __uuidof(IStream) || i == __uuidof(ISpStreamFormat)) return *o = (ISpStreamFormat*)this, AddRef(), S_OK;
        return *o = nullptr, E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return ++refs; }
    STDMETHODIMP_(ULONG) Release() override { return --refs; } // it stands on the stack of hear()
    STDMETHODIMP Read(void* p, ULONG n, ULONG* got) override {
        std::unique_lock l(m);
        more.wait(l, [&] { return over || v.size() * 2 >= at + n; });
        ULONG k = (ULONG)std::min<size_t>(n, v.size() * 2 - at);
        memcpy(p, (char*)v.data() + at, k), at += k;
        if (got) *got = k;
        return k ? S_OK : S_FALSE;
    }
    STDMETHODIMP Seek(LARGE_INTEGER d, DWORD from, ULARGE_INTEGER* now) override {
        std::lock_guard l(m);
        LONGLONG q = d.QuadPart + (from == STREAM_SEEK_SET ? 0 : from == STREAM_SEEK_CUR ? (LONGLONG)at : (LONGLONG)v.size() * 2);
        if (q < 0 || q > (LONGLONG)v.size() * 2) return STG_E_INVALIDFUNCTION;
        at = (size_t)q;
        if (now) now->QuadPart = at;
        return S_OK;
    }
    STDMETHODIMP GetFormat(GUID* g, WAVEFORMATEX** f) override {
        *g = WAVE_FORMAT, *f = (WAVEFORMATEX*)CoTaskMemAlloc(sizeof sound_as);
        return *f ? (**f = sound_as, S_OK) : E_OUTOFMEMORY;
    }
    STDMETHODIMP Stat(STATSTG* s, DWORD) override { *s = {}, s->type = STGTY_STREAM, s->cbSize.QuadPart = v.size() * 2; return S_OK; }
    STDMETHODIMP Write(const void*, ULONG, ULONG*) override { return E_NOTIMPL; }
    STDMETHODIMP SetSize(ULARGE_INTEGER) override { return E_NOTIMPL; }
    STDMETHODIMP CopyTo(IStream*, ULARGE_INTEGER, ULARGE_INTEGER*, ULARGE_INTEGER*) override { return E_NOTIMPL; }
    STDMETHODIMP Commit(DWORD) override { return S_OK; }
    STDMETHODIMP Revert() override { return E_NOTIMPL; }
    STDMETHODIMP LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    STDMETHODIMP UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    STDMETHODIMP Clone(IStream**) override { return E_NOTIMPL; }
};
bool sink() { // from here on this process may not write into the files or the registry of the user at all: Windows refuses it (low integrity)
    HANDLE t = nullptr;
    BYTE sid[SECURITY_MAX_SID_SIZE];
    DWORD n = sizeof sid;
    TOKEN_MANDATORY_LABEL l{{sid, SE_GROUP_INTEGRITY}};
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_DEFAULT | TOKEN_QUERY, &t)) return false;
    bool ok = CreateWellKnownSid(WinLowLabelSid, nullptr, sid, &n) && SetTokenInformation(t, TokenIntegrityLevel, &l, sizeof l + n);
    return CloseHandle(t), ok;
}
struct Own { // a registry of its own for as long as this lives
    HKEY k = nullptr;
    bool low = false, down;
    wstring dir, file;
    static constexpr const wchar_t* LEX = L"SOFTWARE\\Microsoft\\Speech\\CurrentUserLexicon\\{C9E37C15-DF92-4727-85D6-72E5EEB6995A}\\Files";
    static wstring folder(const KNOWNFOLDERID& f) { PWSTR p = nullptr; SHGetKnownFolderPath(f, 0, nullptr, &p); wstring s = p ? p : L""; CoTaskMemFree(p); return s; }
    Own(bool below) : down(below) {
        dir = folder(FOLDERID_LocalAppData) + fmt(L"\\Temp\\barq-hear-%u", GetCurrentProcessId()), file = dir + L"\\k";
        SECURITY_ATTRIBUTES sa{sizeof sa};
        ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;OICI;FA;;;OW)(A;OICI;FA;;;SY)S:(ML;OICI;NW;;;LW)", SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr); // this folder may be written into, also after sink()
        CreateDirectoryW(dir.c_str(), &sa), LocalFree(sa.lpSecurityDescriptor);
        low = below && sink(); // before the registry is made: it belongs to this lower level then
        if (RegLoadAppKeyW(file.c_str(), &k, KEY_ALL_ACCESS, REG_PROCESS_APPKEY, 0)) { k = nullptr; return; }
        // Such a registry refuses keys with rights of their own, and SAPI makes all of its keys that way: they are here already when it looks.
        static const wchar_t* PROFILE = L"RecoProfiles\\Tokens\\{6A2F3C51-0B7E-4C5E-9D0A-3C1B7A52E340}";
        HKEY all = nullptr;
        wchar_t n_[256];
        const wstring sp = L"SOFTWARE\\Microsoft\\Speech\\";
        for (auto* n : {L"CurrentUserLexicon\\AppLexicons", L"CurrentUserLexicon\\{C9E37C15-DF92-4727-85D6-72E5EEB6995A}\\Files", L"PhoneConverters", L"Preferences", L"Recognizers", L"Voices", L"AudioInput", L"AudioOutput", L"AppLexicons", L"RecoProfiles"})
            if (HKEY q; !RegCreateKeyExW(k, (sp + n).c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &q, nullptr)) RegCloseKey(q);
        for (auto* n : {L"", L"\\Attributes", L"\\{DAC9F469-0C67-4643-9258-87EC128C5941}\\Files"})
            if (HKEY q; !RegCreateKeyExW(k, (sp + PROFILE + n).c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &q, nullptr)) RegCloseKey(q);
        for (DWORD i = 0, z = 256; !RegOpenKeyExW(HKEY_LOCAL_MACHINE, (sp + L"Recognizers\\Tokens").c_str(), 0, KEY_READ, &all) && !RegEnumKeyExW(all, i, n_, &z, nullptr, nullptr, nullptr, nullptr); ++i, z = 256, RegCloseKey(all)) // what a recogniser keeps about the speaker
            if (HKEY q; !RegCreateKeyExW(k, (sp + PROFILE + L"\\" + n_).c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &q, nullptr)) RegCloseKey(q);
        // The list of words of the user: SAPI would make a new one among their real ones, so it is told where. It only takes places that begin with a known folder.
        if (wstring loc = folder(FOLDERID_LocalAppData) + L"\\", lex = dir + L"\\user.dat"; lower(lex).rfind(lower(loc), 0) == 0) {
            static const DWORD top[] = {0xf893034c, 0x11d329c1, 0xc000269c, 0x7cf88e4f, 0x4ed5879a, 0x459487ab, 0xa8c454b6, 0xe471b8be, 0x00000000, 0xabd6a2fb, 0x4a7ba749, 0x5204af91, 0x05f0c8ae, 0x5f571dbf, 0x44370b14, 0x42226087, 0x2467ddc4, 0xdc8407ab, 0x447bd51f, 0x399a1689, 0x65abf5e7, 0xfe36e6c0, 0x4713bf4c, 0x064352b0, 0x57db6ba8, 0x07a0c896, 0x40951897, 0x781890a5, 0x5db67254}; // an empty list, as SAPI made it for a registry of its own. It carries a check of itself, and without a good one SAPI would make a new one among the real ones
            string none(940, 0);
            memcpy(none.data(), top, sizeof top), *(DWORD*)(none.data() + 120) = 940;
            write_file(lex, none);
            lex = L"%1c%\\" + lex.substr(loc.size());
            RegSetKeyValueW(k, LEX, L"Datafile", REG_SZ, lex.c_str(), (DWORD)(lex.size() + 1) * 2);
        }
        RegSetKeyValueW(k, L"SOFTWARE\\Barq", L"own", REG_SZ, dir.c_str(), (DWORD)(dir.size() + 1) * 2);
        wstring me = L"HKEY_CURRENT_USER\\" + sp + PROFILE;
        RegSetKeyValueW(k, (sp + PROFILE).c_str(), nullptr, REG_SZ, L"Barq", 10), RegSetKeyValueW(k, (sp + L"RecoProfiles").c_str(), L"DefaultTokenId", REG_SZ, me.c_str(), (DWORD)(me.size() + 1) * 2);
        if (RegOverridePredefKey(HKEY_CURRENT_USER, k)) RegCloseKey(k), k = nullptr;
    }
    bool holds() const { return k && low == down && reg_str(HKEY_CURRENT_USER, L"SOFTWARE\\Barq", L"own") == dir; } // whoever asks for the settings of the user now gets these
    ~Own() {
        RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
        if (k) RegCloseKey(k);
        wstring two = dir + L'\0';
        SHFILEOPSTRUCTW o{nullptr, FO_DELETE, two.c_str(), nullptr, FOF_NO_UI};
        SHFileOperationW(&o);
    }
};
namespace {
struct Ear {
    ComPtr<ISpRecognizer> rec;
    ComPtr<ISpRecoContext> con;
    ComPtr<ISpRecoGrammar> gram;
    HRESULT hr = S_OK;
    ULONGLONG took = GetTickCount64();
    bool ok(HRESULT h) { return SUCCEEDED(hr = h); }
    // Lines "S words" and "N words before|words after" with a number between them, 1 to 100.
    bool open(const vector<wstring>& lines) {
        ComPtr<ISpObjectTokenCategory> cat;
        ComPtr<IEnumSpObjectTokens> all;
        ComPtr<ISpObjectToken> t;
        if (!ok(CoCreateInstance(__uuidof(SpObjectTokenCategory), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&cat))) || !ok(cat->SetId(SPCAT_RECOGNIZERS, FALSE)) || !ok(cat->EnumTokens(L"Language=9", nullptr, &all)) || (hr = all->Next(1, &t, nullptr)) != S_OK) return false;
        if (!ok(CoCreateInstance(__uuidof(SpInprocRecognizer), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&rec))) || !ok(rec->SetRecognizer(t.Get()))) return false;
        ComPtr<ISpProperties> p;
        if (SUCCEEDED(rec.As(&p))) p->SetPropertyNum(SPPROP_ADAPTATION_ON, 0), p->SetPropertyNum(SPPROP_PERSISTED_BACKGROUND_ADAPTATION, 0), p->SetPropertyNum(SPPROP_PERSISTED_LANGUAGE_MODEL_ADAPTATION, 0);
        SPSTATEHANDLE cmd, num, a, b;
        if (!ok(rec->CreateRecoContext(&con)) || !ok(con->CreateGrammar(1, &gram)) || !ok(gram->ResetGrammar(MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US))) || !ok(gram->GetRule(L"number", 2, SPRAF_Dynamic, TRUE, &num)) || !ok(gram->GetRule(L"command", 1, SPRAF_TopLevel | SPRAF_Active | SPRAF_Dynamic, TRUE, &cmd))) return false;
        for (int i = 0; i <= 100; ++i) if (!ok(gram->AddWordTransition(num, nullptr, hear_number(i).c_str(), L" ", SPWT_LEXICAL, 1, nullptr))) return false;
        for (auto& l : lines) {
            if (l.size() < 3) continue;
            wstring w = l.substr(2);
            if (l[0] == L'S') { gram->AddWordTransition(cmd, nullptr, w.c_str(), L" ", SPWT_LEXICAL, 1, nullptr); continue; } // one that can not be said is left out
            size_t c = w.find(L'|');
            if (l[0] != L'N' || c == wstring::npos) continue;
            wstring z = trim(w.substr(c + 1));
            if (!ok(gram->CreateNewState(cmd, &a)) || !ok(gram->AddWordTransition(cmd, a, trim(w.substr(0, c)).c_str(), L" ", SPWT_LEXICAL, 1, nullptr))) return false;
            if (z.empty()) { if (!ok(gram->AddRuleTransition(a, nullptr, num, 1, nullptr))) return false; continue; }
            if (!ok(gram->CreateNewState(cmd, &b)) || !ok(gram->AddRuleTransition(a, b, num, 1, nullptr)) || !ok(gram->AddWordTransition(b, nullptr, z.c_str(), L" ", SPWT_LEXICAL, 1, nullptr))) return false;
        }
        took = GetTickCount64() - took;
        return ok(gram->Commit(0)) && ok(con->SetNotifyWin32Event()) && ok(con->SetInterest(SPFEI(SPEI_RECOGNITION) | SPFEI(SPEI_FALSE_RECOGNITION) | SPFEI(SPEI_END_SR_STREAM), SPFEI(SPEI_RECOGNITION) | SPFEI(SPEI_FALSE_RECOGNITION) | SPFEI(SPEI_END_SR_STREAM)));
    }
    bool hear(Heard& s, wstring& text, float& sure, DWORD ms) { // until one command is understood, or the sound is over
        text.clear(), sure = 0;
        if (!ok(rec->SetInput(&s, FALSE)) || !ok(gram->SetRuleState(nullptr, nullptr, SPRS_ACTIVE)) || !ok(rec->SetRecoState(SPRST_ACTIVE))) return false;
        ULONGLONG t0 = GetTickCount64();
        for (bool over = false; !over && text.empty() && GetTickCount64() - t0 < ms;) {
            con->WaitForNotifyEvent(100);
            SPEVENT e{};
            ULONG n = 0;
            while (con->GetEvents(1, &e, &n) == S_OK && n) {
                if (e.eEventId == SPEI_END_SR_STREAM) over = true;
                if (e.eEventId == SPEI_RECOGNITION) {
                    auto* r = (ISpRecoResult*)e.lParam;
                    PWSTR w = nullptr;
                    SPPHRASE* p = nullptr;
                    if (SUCCEEDED(r->GetText((ULONG)SP_GETWHOLEPHRASE, (ULONG)SP_GETWHOLEPHRASE, FALSE, &w, nullptr)) && w) text = lower(trim(w));
                    if (SUCCEEDED(r->GetPhrase(&p)) && p) sure = p->Rule.SREngineConfidence;
                    CoTaskMemFree(w), CoTaskMemFree(p);
                }
                if (e.elParamType == SPET_LPARAM_IS_OBJECT && e.lParam) ((IUnknown*)e.lParam)->Release();
                else if ((e.elParamType == SPET_LPARAM_IS_POINTER || e.elParamType == SPET_LPARAM_IS_STRING) && e.lParam) CoTaskMemFree((void*)e.lParam);
                e = {}, n = 0;
            }
        }
        s.end(), rec->SetRecoState(SPRST_INACTIVE_WITH_PURGE);
        return true;
    }
};
}
}
wstring hear_number(int n) { // 0 to 100, as it is said
    static const wchar_t* a[] = {L"zero", L"one", L"two", L"three", L"four", L"five", L"six", L"seven", L"eight", L"nine", L"ten", L"eleven", L"twelve", L"thirteen", L"fourteen", L"fifteen", L"sixteen", L"seventeen", L"eighteen", L"nineteen"};
    static const wchar_t* b[] = {L"", L"", L"twenty", L"thirty", L"forty", L"fifty", L"sixty", L"seventy", L"eighty", L"ninety"};
    return n < 20 ? wstring(a[std::max(0, n)]) : n >= 100 ? wstring(L"one hundred") : n % 10 ? wstring(b[n / 10]) + L" " + a[n % 10] : wstring(b[n / 10]);
}

static void out(const string& s) { DWORD n; WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), (s + "\n").data(), (DWORD)s.size() + 1, &n, nullptr); }
static vector<short> wav_of(const string& b) { // 16 kHz, 16 bit, one channel
    size_t d = b.find("data");
    if (b.rfind("RIFF", 0) || d == string::npos || d + 8 > b.size()) return {};
    vector<short> v((b.size() - d - 8) / 2);
    memcpy(v.data(), b.data() + d + 8, v.size() * 2);
    return v;
}
// What it says: "E why" it can not listen (1 no microphone, 2 not allowed, 3 no recogniser), "L" the microphone is open, "Q" it is
// closed again, "V 0.31" how loud, "R 0.84 volume thirty" a command.
int hear_main(int ms) {
    SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS);
    std::thread([ms] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
        string all;
        char b[4096];
        DWORD n;
        while (all.find("\n\n") == string::npos && all.size() < (1 << 18) && ReadFile(in, b, sizeof b, &n, nullptr) && n) all.append(b, n);
        auto lines = split(wide(all.substr(0, all.find("\n\n"))), L'\n');
        static Heard s;
        static std::atomic<bool> stop{false};
        static HANDLE opened = CreateEventW(nullptr, TRUE, FALSE, nullptr); // the microphone is, or it can not be
        std::thread([in] { char c; DWORD k; while (ReadFile(in, &c, 1, &k, nullptr) && k) {} stop = true; }).detach(); // the other side lets go: that was all
        std::thread ears([ms] {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            const size_t most = (size_t)std::clamp(ms, 500, 8000) * (HZ / 1000);
            auto level = [](const short* p, size_t k) { int top = 0; for (size_t i = 0; i < k; ++i) top = std::max(top, std::abs((int)p[i])); return top / 32768.f; };
            size_t had = 0;
            ULONGLONG said = 0;
            auto take = [&](const short* p, size_t k) {
                k = std::min(k, most - had), s.add(p, k), had += k;
                if (ULONGLONG t = GetTickCount64(); t - said > 90) said = t, out(utf8(fmt(L"V %.2f", level(p, k))));
            };
#ifdef BARQ_PROF // tests never open the microphone: a file is heard instead, as fast as somebody speaks
            (void)&IAudioClient::Start;
            auto w = wav_of(read_file(data_dir() + L"\\say.wav"));
            const size_t said_ = w.size();
            w.resize(std::max(w.size(), most));
            unsigned z = 7;
            for (auto& x : w) z = z * 1103515245 + 12345, x = (short)std::clamp(x + (int)(z >> 16 & 127) - 64, -32768, 32767); // no room is perfectly quiet
            out("S " + std::to_string(said_ * 1000 / HZ));
            SetEvent(opened);
            out("L");
            const ULONGLONG b0 = GetTickCount64();
            for (size_t i = 0; i < w.size() && had < most && !stop && GetTickCount64() - b0 < (ULONGLONG)ms; i += HZ / 50) Sleep(20), take(w.data() + i, std::min<size_t>(HZ / 50, w.size() - i));
#else
            ComPtr<IMMDeviceEnumerator> e;
            ComPtr<IMMDevice> d;
            ComPtr<IAudioClient> c;
            ComPtr<IAudioCaptureClient> cap;
            HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e));
            if (SUCCEEDED(hr)) hr = e->GetDefaultAudioEndpoint(eCapture, eConsole, &d);
            if (SUCCEEDED(hr)) hr = d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)c.GetAddressOf());
            if (SUCCEEDED(hr)) hr = c->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 5000000, 0, &sound_as, nullptr);
            if (SUCCEEDED(hr)) hr = c->GetService(IID_PPV_ARGS(&cap));
            if (SUCCEEDED(hr)) hr = c->Start();
            SetEvent(opened);
            if (FAILED(hr)) return out(hr == E_ACCESSDENIED ? "E 2" : "E 1"), s.end();
            out("L");
            ULONGLONG t0 = GetTickCount64();
            while (!stop && had < most && !s.over && GetTickCount64() - t0 < (ULONGLONG)ms) {
                Sleep(20);
                UINT32 k = 0;
                while (SUCCEEDED(cap->GetNextPacketSize(&k)) && k) {
                    BYTE* p = nullptr;
                    DWORD f = 0;
                    if (FAILED(cap->GetBuffer(&p, &k, &f, nullptr, nullptr))) break;
                    static vector<short> none;
                    if (f & AUDCLNT_BUFFERFLAGS_SILENT) none.assign(k, 0), take(none.data(), k); else take((short*)p, k);
                    cap->ReleaseBuffer(k);
                }
            }
            c->Stop(), cap.Reset(), c.Reset();
#endif
            out("Q");
            static const vector<short> rest(HZ / 2); // silence at the end: the last word is over
            s.add(rest.data(), rest.size()), s.end();
        });
        {
            WaitForSingleObject(opened, 5000); // Windows lets it be opened only by an ordinary program: first this, then down
            Own own(true);
            Ear e;
            wstring text;
            float sure = 0;
            if (!own.holds() || !e.open(lines)) stop = true, out("E 3 " + utf8(fmt(L"%08x", (unsigned)e.hr))); // without a registry of its own nothing is tried
#ifdef BARQ_PROF
            else if (out("G " + std::to_string(e.took)), false) {}
#endif
            else if (e.hear(s, text, sure, 13000) && !text.empty()) stop = true, out(utf8(fmt(L"R %.3f ", sure) + text));
            ears.join();
            e.gram.Reset(), e.con.Reset(), e.rec.Reset();
        }
    }).join();
    TerminateProcess(GetCurrentProcess(), 0); // nothing of SAPI needs to be taken apart
    return 0;
}

#ifdef BARQ_PROF
// Made-up speech for tests: a voice of Windows speaks into memory, nobody hears it.
static vector<short> made_up(const wstring& words, int who, int rate) {
    ComPtr<ISpObjectTokenCategory> cat;
    ComPtr<IEnumSpObjectTokens> all;
    ComPtr<ISpObjectToken> t;
    ComPtr<ISpVoice> v;
    ComPtr<ISpStream> st;
    ComPtr<IStream> mem;
    HGLOBAL g = nullptr;
    CoCreateInstance(__uuidof(SpObjectTokenCategory), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&cat));
    if (!cat || FAILED(cat->SetId(SPCAT_VOICES, FALSE)) || FAILED(cat->EnumTokens(L"Language=409", nullptr, &all))) return {};
    for (int i = 0; i <= who; ++i) if (ComPtr<ISpObjectToken> q; all->Next(1, &q, nullptr) == S_OK) t = q;
    if (!t || FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &mem)) || FAILED(CoCreateInstance(__uuidof(SpStream), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&st))) || FAILED(st->SetBaseStream(mem.Get(), WAVE_FORMAT, &sound_as))) return {};
    if (FAILED(CoCreateInstance(__uuidof(SpVoice), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&v))) || FAILED(v->SetOutput(st.Get(), FALSE)) || FAILED(v->SetVoice(t.Get()))) return {}; // the output first: never the loudspeaker
    v->SetRate(rate);
    if (FAILED(v->Speak(words.c_str(), SPF_IS_NOT_XML, nullptr))) return {};
    STATSTG z{};
    mem->Stat(&z, STATFLAG_NONAME), GetHGlobalFromStream(mem.Get(), &g);
    vector<short> o((size_t)z.cbSize.QuadPart / 2);
    if (void* p = GlobalLock(g)) memcpy(o.data(), p, o.size() * 2), GlobalUnlock(g);
    return o;
}
static string as_wav(const vector<short>& v) {
    struct { char a[4]; DWORD n; char b[8]; DWORD m; WORD f, c; DWORD hz, bps; WORD al, bits; char d[4]; DWORD k; } h{{'R', 'I', 'F', 'F'}, (DWORD)v.size() * 2 + 36, {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '}, 16, 1, 1, HZ, HZ * 2, 2, 16, {'d', 'a', 't', 'a'}, (DWORD)v.size() * 2};
    return string((char*)&h, sizeof h) + string((char*)v.data(), v.size() * 2);
}
int hear_test(const wstring& what, const wstring& file, int who, int rate) { // words: they are written into the file as speech. "-": the file is heard
    std::thread([&] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        Own own(what == L"-");
        if (!own.holds()) return;
        if (what == L"=") { // does an open sound device go on working after sink()? Asked with one that plays silence, not with the microphone
            ComPtr<IMMDeviceEnumerator> e;
            ComPtr<IMMDevice> d;
            ComPtr<IAudioClient> c;
            ComPtr<IAudioRenderClient> r;
            CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e)), e->GetDefaultAudioEndpoint(eRender, eConsole, &d), d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)c.GetAddressOf());
            HRESULT h = c->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 5000000, 0, &sound_as, nullptr);
            c->GetService(IID_PPV_ARGS(&r));
            UINT32 pad = 0, all = 0;
            auto put = [&] { BYTE* p; c->GetCurrentPadding(&pad); UINT32 k = HZ / 2 - pad; HRESULT x = r->GetBuffer(k, &p); if (SUCCEEDED(x)) x = r->ReleaseBuffer(k, AUDCLNT_BUFFERFLAGS_SILENT), all += k; return x; };
            HRESULT a = put(), st = c->Start();
            bool lower = sink();
            for (int i = 0; i < 10; ++i) Sleep(100), a = put();
            return out(utf8(fmt(L"open %08x start %08x low %d after %08x samples %u stop %08x", (unsigned)h, (unsigned)st, lower, (unsigned)a, all, (unsigned)c->Stop())));
        }
        string o;
        if (what != L"-") write_file(file, as_wav(made_up(what, who, rate))); // never in the process that hears: with a voice loaded the registry of its own is lost
        else {
            auto v = wav_of(read_file(file));
            Heard s;
            vector<short> rest(HZ / 2);
            unsigned r = 7;
            for (auto& x : rest) r = r * 1103515245 + 12345, x = (short)((int)(r >> 16 & 63) - 32); // a little noise
            for (auto& x : v) r = r * 1103515245 + 12345, x = (short)std::clamp(x / 2 + (int)(r >> 16 & 255) - 128, -32768, 32767);
            s.add(rest.data(), rest.size()), s.add(v.data(), v.size()), s.add(rest.data(), rest.size()), s.end();
            wstring text;
            float sure = 0;
            o = own.low ? "low " : "NOT LOW ";
            Ear e;
            ULONGLONG t0 = GetTickCount64();
            if (!e.open(split(wide(read_file(data_dir() + L"\\grammar.txt")), L'\n'))) o += utf8(fmt(L"failed %08x", (unsigned)e.hr));
            else e.hear(s, text, sure, 10000), o += utf8(fmt(L"%.3f %s (%d ms)", sure, text.c_str(), (int)(GetTickCount64() - t0)));
        }
        o += own.holds() ? "\n" : " NOT OWN\n";
        out(o);
        HANDLE h = CreateFileW((data_dir() + L"\\heard.txt").c_str(), FILE_APPEND_DATA, 0, nullptr, OPEN_ALWAYS, 0, nullptr);
        DWORD n;
        if (h != INVALID_HANDLE_VALUE) WriteFile(h, o.data(), (DWORD)o.size(), &n, nullptr), CloseHandle(h);
    }).join();
    TerminateProcess(GetCurrentProcess(), 0);
    return 0;
}
#endif
