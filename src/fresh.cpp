// Programs that have a newer version, and bringing them up to date. The work is done by winget, which Microsoft ships with Windows 11:
// Barq starts it, reads its table and shows it. Nothing is looked for before this window is opened, and nothing is fetched without a click.
#include "filewin.h"
#include <atomic>

static constexpr UINT_PTR T_FRESH = 444;

namespace {
enum { WAIT, RUNS, DONE, AGAIN, FAILED }; // AGAIN: Windows wants a restart to finish it
struct Up { wstring name, id, now, to; bool on = false; int st = WAIT; wstring why; };
struct Look { std::atomic<bool> stop{false}; };
}
static wstring winget() { // the one of Windows, by its whole path
    PWSTR p = nullptr;
    wstring o;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p))) o = wstring(p) + L"\\Microsoft\\WindowsApps\\winget.exe";
    CoTaskMemFree(p);
    return !o.empty() && GetFileAttributesW(o.c_str()) != INVALID_FILE_ATTRIBUTES ? o : L""; // a link of its own kind, that can not be opened as a file
}
static bool id_ok(const wstring& s) { // goes into a command line
    if (s.empty() || s.size() > 200 || s[0] == L'-') return false;
    return std::all_of(s.begin(), s.end(), [](wchar_t c) { return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'.' || c == L'-' || c == L'_' || c == L'+'; });
}
static int cells(wchar_t c) { return (c >= 0x1100 && c <= 0x115f) || (c >= 0x2e80 && c <= 0xa4cf) || (c >= 0xac00 && c <= 0xd7a3) || (c >= 0xf900 && c <= 0xfaff) || (c >= 0xfe30 && c <= 0xfe6f) || (c >= 0xff00 && c <= 0xff60) || (c >= 0xffe0 && c <= 0xffe6) ? 2 : 1; }
static wstring part(const wstring& l, int from, int to) { // what stands between two columns
    wstring o;
    int x = 0;
    for (wchar_t c : l) { if (x >= from && x < to) o += c; x += cells(c); }
    return trim(o);
}
static vector<Up> table(const wstring& all) { // the columns begin where the words above the line of dashes do, whatever the language
    vector<Up> v;
    vector<int> at;
    wstring before;
    for (auto& raw : split(all, L'\n')) {
        wstring l = raw;
        while (!l.empty() && l.back() == L'\r') l.pop_back();
        if (size_t r = l.find_last_of(L'\r'); r != wstring::npos) l = l.substr(r + 1); // a little wheel turned here before
        if (l.size() > 20 && l.find_first_not_of(L'-') == wstring::npos) {
            at.clear();
            int x = 0;
            wchar_t was = L' ';
            for (wchar_t c : before) { if (c != L' ' && was == L' ') at.push_back(x); x += cells(c), was = c; }
            if (at.size() < 4 || at.size() > 5) at.clear();
            continue;
        }
        before = l;
        if (at.empty()) continue;
        if (trim(l).empty()) { at.clear(); continue; }
        Up u{part(l, 0, at[1]), part(l, at[1], at[2]), part(l, at[2], at[3]), part(l, at[3], at.size() > 4 ? at[4] : 1 << 20)};
        for (auto* s : {&u.name, &u.now, &u.to}) for (auto& c : *s) if (c < 32 || (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069)) c = L' ';
        if (!id_ok(u.id) || u.name.empty() || u.now.empty() || u.to.empty() || u.to.find(L' ') != wstring::npos || v.size() > 400) continue; // "45 upgrades available." and lines that were cut
        if (std::none_of(v.begin(), v.end(), [&](auto& x) { return x.id == u.id; })) v.push_back(u);
    }
    return v;
}
static DWORD ask(const wstring& args, wstring& out, Look& k, DWORD most) { // runs it out of sight and reads what it says
    wstring exe = winget();
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE r = nullptr, w = nullptr;
    if (exe.empty() || !CreatePipe(&r, &w, &sa, 0)) return ERROR_FILE_NOT_FOUND;
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
    SIZE_T n = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &n);
    vector<BYTE> room(n);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof si, si.StartupInfo.dwFlags = STARTF_USESTDHANDLES, si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = w;
    si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)room.data();
    InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &n), UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &w, sizeof w, nullptr, nullptr); // only this pipe is handed on
    PROCESS_INFORMATION pi{};
    wstring c = L"\"" + exe + L"\" " + args;
    BOOL ok = CreateProcessW(exe.c_str(), c.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &si.StartupInfo, &pi);
    DWORD code = ok ? 0 : GetLastError();
    DeleteProcThreadAttributeList(si.lpAttributeList), CloseHandle(w);
    if (!ok) return CloseHandle(r), code ? code : 1;
    CloseHandle(pi.hThread);
    string s;
    char b[4096];
    ULONGLONG from = GetTickCount64();
    bool late = false;
    for (DWORD got;;) {
        if (k.stop || (late = most && GetTickCount64() - from > most)) break;
        DWORD there = 0;
        bool open_ = PeekNamedPipe(r, nullptr, 0, nullptr, &there, nullptr) != 0;
        if (!open_ || !there) { if (WaitForSingleObject(pi.hProcess, 100) == WAIT_OBJECT_0 && (!PeekNamedPipe(r, nullptr, 0, nullptr, &there, nullptr) || !there)) break; continue; }
        if (!ReadFile(r, b, sizeof b, &got, nullptr) || !got) break;
        if (s.size() < 1u << 20) s.append(b, got);
    }
    if (k.stop || late) TerminateProcess(pi.hProcess, 1);
    WaitForSingleObject(pi.hProcess, 5000);
    code = 1, GetExitCodeProcess(pi.hProcess, &code), CloseHandle(pi.hProcess), CloseHandle(r);
    out = wide(s);
    return late ? WAIT_TIMEOUT : code;
}
static int meaning(DWORD c, wstring& why) { // the numbers of winget in plain words ("winget error 0x8a150101")
    switch (c) {
    case 0: return DONE;
    case 0x8A150109: why = T(L"Ready after the next restart", L"بتكمل بعد ما تعيد تشغيل الجهاز"); return AGAIN;
    case 0x8A150014: case 0x8A15010D: case 0x8A15002B: why = T(L"Nothing newer fits this PC", L"ما في إشي أجدد بيناسب جهازك"); break;
    case 0x8A150101: case 0x8A150103: case 0x8A150111: why = T(L"It is open: close it, then try again", L"البرنامج مفتوح: سكّره وجرّب كمان مرة"); break;
    case 0x8A150102: why = T(L"Another installation is running", L"في تثبيت ثاني شغّال هسا"); break;
    case 0x8A150105: why = T(L"The disk is full", L"القرص مليان"); break;
    case 0x8A150107: why = T(L"No internet", L"ما في نت"); break;
    case 0x8A15010A: why = T(L"It wants a restart of the PC first", L"بده إعادة تشغيل للجهاز أول"); break;
    case 0x8A15010C: case ERROR_CANCELLED: why = T(L"Cancelled", L"انلغى"); break;
    case 0x8A150011: why = T(L"The file is not the expected one, so it was not opened", L"الملف مش زي المتوقع، فما انفتح"); break;
    case 0x8A150041: case 0x8A150046: why = T(L"It has terms to read: open it in its own window", L"إله شروط لازم تقرأها: افتحه بنافذته"); break;
    default: why = fmt(T(L"It did not work (\u200E%08x\u200E)", L"ما زبطت (\u200E%08x\u200E)"), c);
    }
    return FAILED;
}
static wstring update_args(const wstring& id) { return L"upgrade --id " + id + L" --exact --source winget --silent --disable-interactivity"; } // terms nobody has read are never accepted here
static bool is_open(const wstring& name) { // one of its windows is open, as far as the names tell
    wstring n = lower(name);
    for (auto& w : wins) if (wstring a = lower(app_name(w)); a.size() > 3 && (n == a || n.rfind(a + L" ", 0) == 0)) return true;
    return false;
}

// ================================================================ the window
static vector<Up> ups;                     // stay here while the window is closed, so the work goes on
static std::shared_ptr<Look> looks, works;
static bool known = false, enough = false;   // enough: after the one that runs no other
static wstring trouble;
static ULONGLONG when = 0;

namespace {
struct Fresh : FileWin {
    Edit q;
    Fresh() { q.changed = [this] { scroll = 0; }; }
    void closed() override;
    void paint() override {
        face(0xE895, T(L"Updates of programs", L"تحديث البرامج"), T(L"Found and fetched by winget of Microsoft", L"بيلاقيها وبينزّلها winget من مايكروسوفت"));
        Rc a{r.x + 22, r.y + 78, r.w - 44, r.h - 78 - 18};
        if (looks) {
            ring(a.cx(), a.cy() - 40, 30, 5, .28f, th.accent, th.fill2), glyph(0xE895, {a.cx() - 20, a.cy() - 60, 40, 40}, 18, th.accent);
            text(T(L"Looking what has a newer version...", L"بدوّر شو إله إصدار أجدد..."), {a.x, a.cy() + 10, a.w, 26}, 15, th.text, CENTER, 600);
            text(T(L"Takes about 20 seconds", L"بياخذ حوالي 20 ثانية"), {a.x, a.cy() + 36, a.w, 22}, 13, th.dim, CENTER);
            return;
        }
        auto hidden = cfg.list("fresh.not", L"", L'|');
        vector<size_t> v;
        wstring want = norm(trim(q.t));
        int n = 0, done = 0, left_ = 0;
        for (size_t i = 0; i < ups.size(); ++i) {
            n += ups[i].on && ups[i].st == WAIT, done += ups[i].st == DONE || ups[i].st == AGAIN, left_ += ups[i].on && (ups[i].st == WAIT || ups[i].st == RUNS);
            if (std::find(hidden.begin(), hidden.end(), ups[i].id) == hidden.end() && (want.empty() || norm(ups[i].name + L" " + ups[i].id).find(want) != wstring::npos)) v.push_back(i);
        }
        if (!trouble.empty() || ups.empty()) {
            glyph(trouble.empty() ? 0xE73E : 0xE7BA, {a.x, a.cy() - 60, a.w, 40}, 32, trouble.empty() ? th.accent : th.dim);
            text(!trouble.empty() ? trouble : known ? T(L"Everything is up to date", L"كل برامجك محدّثة") : L"", {a.x + 40, a.cy() - 10, a.w - 80, 44}, 15, th.text, CENTER, 600, TF_WRAP);
            button(id("fagain"), {a.cx() - 80, a.cy() + 46, 160, 38}, 0xE72C, T(L"Look again", L"دوّر كمان مرة"), [] { extern void fresh_look(); fresh_look(); }, true);
            return;
        }
        field(id("fq"), {a.x, a.y, 280, 36}, q, T(L"Search", L"ابحث"), 0xE721);
        text(works ? fmt(T(L"Working, %d to go", L"شغّال، ضايل %d"), left_) : fmt(T(L"%d have a newer version", L"إلهم إصدار أجدد: %d"), (int)std::count_if(v.begin(), v.end(), [](size_t i) { return ups[i].st != DONE && ups[i].st != AGAIN; })), {a.x + 294, a.y, a.w - 294 - 200, 36}, 14, th.dim, LEFT, 600);
        if (!works) {
            button(id("fall"), {a.r() - 190, a.y, 146, 36}, 0, n ? T(L"Choose nothing", L"شيل الاختيار") : T(L"Choose all", L"اختار الكل"), [v, n] { for (size_t i : v) if (ups[i].st == WAIT) ups[i].on = !n; });
            iconbtn(id("fagain"), {a.r() - 36, a.y + 1, 34, 34}, 0xE72C, [] { extern void fresh_look(); fresh_look(); }, T(L"Look again", L"دوّر كمان مرة"), 13);
        }
        a.y += 48, a.h -= 48;
        rows({a.x, a.y, a.w, a.h - 66}, v.size(), 54, [&](size_t k, Rc c) {
            Up& p = ups[v[k]];
            c.h -= 4;
            uint64_t h_ = idw("fr", p.id);
            fill(c, 12 * th.radius, mix(th.fill, th.fill2, hov(h_)));
            Rc x_{c.x + 14, c.cy() - 10, 20, 20};
            if (p.st == RUNS) ring(x_.cx(), x_.cy(), 9, 3, .3f, th.accent, th.fill2);
            else if (p.st == DONE || p.st == AGAIN) glyph(0xE73E, x_, 15, th.accent);
            else {
                fill(x_, 6, p.on ? th.accent : th.fill2);
                if (p.on) glyph(0xE73E, x_, 11, th.on_accent);
            }
            float right = p.st == FAILED ? 200.f : 44.f, vw = 230;
            bool open_ = p.st == WAIT && is_open(p.name);
            hit(h_, c, [i = v[k]](const Ev&) { if (i < ups.size() && !works && (ups[i].st == WAIT || ups[i].st == FAILED)) ups[i].on = !ups[i].on || ups[i].st == FAILED, ups[i].st = WAIT, ups[i].why.clear(); }, CLICK, ltr(p.id));
            text(p.name, {c.x + 48, c.y + 5, c.w - 48 - right - vw - 10, 23}, 14, th.text, LEFT, 600);
            text(!p.why.empty() ? p.why : p.st == RUNS ? wstring(T(L"Being updated...", L"عم يتحدّث...")) : p.st == DONE ? wstring(T(L"Up to date now", L"تحدّث")) : open_ ? wstring(T(L"Open now: it may be closed for the update", L"مفتوح هسا: ممكن يتسكّر وقت التحديث")) : ltr(p.id), {c.x + 48, c.y + 26, c.w - 48 - right - (p.st == FAILED ? 0 : vw) - 10, 20}, 12, p.st == FAILED || open_ ? rgb(0xf5a524) : th.dim);
            if (p.st != FAILED) text(L"\u200E" + p.now + L"  →  " + p.to + L"\u200E", {c.r() - right - vw, c.y, vw, c.h - 1}, 13, p.st == WAIT ? th.text : th.dim, RIGHT, 500);
            if (p.st == FAILED) button(h_ ^ 7, {c.r() - 194, c.cy() - 16, 148, 32}, 0, T(L"In its own window", L"بنافذته"), [d = p.id] { // there winget can ask, and say more
                wchar_t s[MAX_PATH]{};
                GetSystemDirectoryW(s, MAX_PATH);
                if (id_ok(d)) run(wstring(s) + L"\\cmd.exe", L"/k \"\"" + winget() + L"\" upgrade --id " + d + L" --exact --source winget\"");
            });
            if (!works && p.st != DONE && p.st != AGAIN) iconbtn(h_ ^ 9, {c.r() - 38, c.cy() - 15, 30, 30}, 0xED1A, [d = p.id] { auto l = cfg.list("fresh.not", L"", L'|'); l.push_back(d), cfg.setlist("fresh.not", l, L'|'); for (auto& u : ups) if (u.id == d) u.on = false; }, T(L"Do not show this one again", L"لا تعرضلي هاد كمان مرة"), 12);
        });
        Rc f{a.x, a.b() - 54, a.w, 54};
        text(works ? T(L"You can close this window, it goes on. Windows may ask for permission.", L"بتقدر تسكّر هالنافذة، الشغل بيكمل. وويندوز ممكن يسألك عن إذن.") : T(L"The newer version comes from the maker of the program. Save your work first: some programs are closed for it.", L"الإصدار الجديد بيجي من صاحب البرنامج نفسه. احفظ شغلك أول: في برامج بتتسكّر وقت التحديث."), {f.x, f.y + 6, f.w - 250, 44}, 12.5f, th.dim, LEFT, 400, TF_WRAP);
        if (works) button(id("fstop"), {f.r() - 230, f.y + 8, 230, 40}, 0, enough ? T(L"Stops after this one", L"بيوقف بعد هاد") : T(L"Stop after this one", L"وقّف بعد هاد"), [] { enough = true; });
        else if (n) button(id("fgo"), {f.r() - 230, f.y + 8, 230, 40}, 0xE896, fmt(T(L"Update the chosen (%d)", L"حدّث المختار (%d)"), n), [] { extern void fresh_go(); fresh_go(); }, true);
        else if (!hidden.empty()) button(id("fshow"), {f.r() - 230, f.y + 8, 230, 40}, 0, fmt(T(L"Show the hidden ones (%d)", L"ورجيني المخفيين (%d)"), (int)hidden.size()), [] { cfg.set("fresh.not", wstring()); });
    }
};
}
static Fresh* win = nullptr;
void Fresh::closed() { dead = true; if (win == this) win = nullptr; if (looks) looks->stop = true, looks.reset(); }
static void touch_() { if (win) win->touch(); }
void fresh_look() {
    if (looks || works) return;
    trouble.clear(), ups.clear(), known = false;
    if (winget().empty()) { trouble = T(L"winget is not on this PC. It comes with \"App Installer\" from the Microsoft Store.", L"winget مش موجود على هالجهاز. بيجي مع «App Installer» من متجر مايكروسوفت."); return touch_(); }
    auto k = looks = std::make_shared<Look>();
    touch_();
    bg([k] {
        wstring out;
        DWORD c = ask(L"upgrade --source winget --disable-interactivity", out, *k, 120000);
        auto v = table(out);
        ui([k, c, v] {
            if (looks != k) return;
            looks.reset(), ups = v, known = true, when = GetTickCount64();
            wstring why;
            if (v.empty() && c && c != 0x8A150014 && c != 0x8A15002B) known = false, meaning(c, why), trouble = why;
            touch_();
        });
    });
}
static void next_one() {
    size_t i = 0;
    while (i < ups.size() && !(ups[i].on && ups[i].st == WAIT)) ++i;
    if (enough || i == ups.size()) {
        works.reset();
        int ok = 0, bad = 0;
        for (auto& u : ups) ok += u.st == DONE || u.st == AGAIN, bad += u.st == FAILED;
        if (!win) note_say({L"", 0xE895, fmt(T(L"Updated: %d", L"تحدّث: %d"), ok), bad ? fmt(T(L"%d did not work. Open \"Updates of programs\" to see why.", L"ما زبط: %d. افتح «تحديث البرامج» وشوف ليش."), bad) : L"", {0, 0, 0, 0}, true, fresh_open}, 6000);
        return touch_();
    }
    ups[i].st = RUNS, touch_();
    bg([k = works, d = ups[i].id] {
        wstring out, why;
        DWORD c = ask(update_args(d), out, *k, 0);
        ui([=] {
            if (works != k) return;
            for (auto& u : ups) if (u.id == d) u.why.clear(), u.st = meaning(c, u.why), u.on = false;
            next_one();
        });
    });
}
void fresh_go() { if (!works && !looks) works = std::make_shared<Look>(), enough = false, next_one(); }
void fresh_open() {
    if (!win) win = new Fresh, win->open_as(880, 720, T(L"Updates of programs", L"تحديث البرامج"), false);
    win->show(true), activate(win->h);
    if (!works && (ups.empty() || GetTickCount64() - when > 30 * 60000)) fresh_look();
}
void fresh_end() { if (looks) looks->stop = true; } // an update that runs is not broken off in the middle

bool selftest_fresh() {
    wstring t = L"\r   - \r   \\ \r                \rName              Id                Version   Available Source\r\n"
                L"-------------------------------------------------------------------\r\n"
                L"Some Program 7.1  Some.Program      7.1       8.0       winget\r\n"
                L"برنامج            Arab.App+x_1      < 1.0     2.0       winget\r\n"
                L"漢字名前          Kanji.App         1.0       1.1       winget\r\n"
                L"Cut off           Very.Long.Na…     1.0       1.1       winget\r\n"
                L"Bad               a&calc            1.0       1.1       winget\r\n"
                L"Bad               --help            1.0       1.1       winget\r\n"
                L"3 upgrades available.\r\n\r\nThe following packages need to be named:\r\n"
                L"Nom          ID             Version Disponible\r\n"
                L"------------------------------------------------\r\n"
                L"Discord      Discord.Disc   1.0.9   1.0.10\r\n"
                L"Some Program Some.Program   7.1     8.0\r\n";
    auto v = table(t);
    bool ok = v.size() == 4 && v[0].name == L"Some Program 7.1" && v[0].id == L"Some.Program" && v[0].now == L"7.1" && v[0].to == L"8.0" && v[1].id == L"Arab.App+x_1" && v[1].now == L"< 1.0";
    ok &= v.size() == 4 && v[2].name == L"漢字名前" && v[2].id == L"Kanji.App" && v[3].id == L"Discord.Disc" && v[3].to == L"1.0.10";
    for (const wchar_t* x : {L"", L"No installed package found matching input criteria.\r\n", L"--------------------------------\n\n", L"a b c\n-------------------------\nx y z\n"}) ok &= table(x).empty();
    ok &= !id_ok(L"a b") && !id_ok(L"a\"b") && !id_ok(L"") && !id_ok(L"-x") && id_ok(L"Notepad++.Notepad++");
    wstring w;
    return ok && meaning(0, w) == DONE && w.empty() && meaning(0x8A150109, w) == AGAIN && meaning(0x8A150101, w) == FAILED && !w.empty() && update_args(L"X.Y").find(L"accept") == wstring::npos;
}
#ifdef BARQ_PROF
void test_fresh(int l) { // 0: what there is, 1: a made-up list, 2: open and look for real
    if (l == 2) return fresh_open();
    if (l == 3) { ups = {{L"Nobody has this", L"Barq.Nothing.Like.This", L"1", L"2", true}}, known = true, when = GetTickCount64(), fresh_go(); return; } // the whole way, for a program that does not exist
    if (l == 1) {
        if (!win) win = new Fresh, win->open_as(880, 720, L"Barq updates", false);
        ups = {{L"Player", L"Some.Player", L"1.0.9", L"1.2.0", true}, {L"Editor for pictures", L"Some.Editor", L"10.1.2", L"12.0.1"}, {L"Packer", L"Some.Packer", L"6.24", L"7.30", false, DONE}, {L"Notes", L"Some.Notes", L"3.1", L"3.4", false, FAILED, T(L"It is open: close it, then try again", L"البرنامج مفتوح: سكّره وجرّب كمان مرة")}, {L"Shell", L"Some.Shell", L"7.4", L"7.6", false, AGAIN, T(L"Ready after the next restart", L"بتكمل بعد ما تعيد تشغيل الجهاز")}};
        return known = true, when = GetTickCount64(), win->show(false);
    }
    write_file(data_dir() + L"\\fresh.txt", utf8(fmt(L"looks %d works %d known %d ups %d trouble %s", looks != nullptr, works != nullptr, known, (int)ups.size(), trouble.c_str()) + (ups.empty() ? L"" : fmt(L" first %d %s", ups[0].st, ups[0].why.c_str()))));
}
#endif
