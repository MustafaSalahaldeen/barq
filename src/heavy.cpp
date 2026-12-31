// Tells when a program keeps eating the PC: much of the processor for minutes, very much memory, or more and more of it.
// One question to Windows every half a minute, the same that the task manager asks. Each program is told about once.
#include "filewin.h"

namespace { struct Load { DWORD pid; ULONGLONG born, time; double mem; wstring image; }; } // tasks.cpp
bool loads_now(vector<Load>& v);
wstring load_path(DWORD pid);
bool load_of_windows(const wstring& image, const wstring& path);

static int every_ms() {
#ifdef BARQ_PROF
    if (float t = cfg.f("heavy.every", 0); t > 0) return (int)t; // for tests
#endif
    return 30000;
}
namespace {
enum { FINE_, CPU_, BIG_, GROWS_ };
struct Limits { float cpu = .3f; int n = 10; double big = 0, step = 0; }; // n: so many looks in a row; step: growing by less is nothing
struct Said { int why = FINE_; wstring image; DWORD pid = 0; float cpu = 0; double mem = 0, from = 0; };
struct Meter {
    struct Row { vector<float> cpu; vector<double> mem; bool told = false; DWORD top = 0; };
    std::map<wstring, Row> rows;
    std::unordered_map<DWORD, std::pair<ULONGLONG, ULONGLONG>> was;
    static constexpr int LONG_ = 60; // half an hour
    vector<Said> take(const vector<Load>& v, double sec, int cores, const Limits& k) { // sec: since the last time, 0: unknown
        struct Sum { double cpu = 0, mem = 0, most = -1; DWORD top = 0; };
        std::map<wstring, Sum> now;
        std::unordered_map<DWORD, std::pair<ULONGLONG, ULONGLONG>> next;
        for (auto& p : v) {
            auto& s = now[lower(p.image)];
            double c = 0;
            if (auto i = was.find(p.pid); i != was.end() && i->second.first == p.born && sec > 0 && p.time >= i->second.second) c = (p.time - i->second.second) / 1e7 / sec / cores;
            s.cpu += c, s.mem += p.mem, next[p.pid] = {p.born, p.time};
            if (double w = c * 1e12 + p.mem; w > s.most) s.most = w, s.top = p.pid; // the one that is to blame, for its name
        }
        was = std::move(next);
        std::erase_if(rows, [&](auto& r) { return !r.second.told && !now.count(r.first); });
        vector<Said> o;
        for (auto& [name, s] : now) {
            auto& r = rows[name];
            if (r.told) continue;
            if (sec > 0) r.cpu.push_back((float)s.cpu); else r.cpu.clear(), r.mem.clear(); // the PC slept: what was before says nothing
            r.mem.push_back(s.mem), r.top = s.top;
            if ((int)r.cpu.size() > k.n) r.cpu.erase(r.cpu.begin());
            if ((int)r.mem.size() > LONG_) r.mem.erase(r.mem.begin());
            if (Said q = judge(r, k); q.why) q.image = name, q.pid = s.top, o.push_back(q);
        }
        return o;
    }
    static Said judge(const Row& r, const Limits& k) {
        Said s;
        s.mem = r.mem.empty() ? 0 : r.mem.back();
        if ((int)r.cpu.size() >= k.n) {
            float sum = 0, low = 1e9f;
            for (float c : r.cpu) sum += c, low = std::min(low, c);
            if (sum / r.cpu.size() >= k.cpu && low >= k.cpu / 2) return s.why = CPU_, s.cpu = sum / r.cpu.size(), s;
        }
        if (k.big > 0 && r.mem.size() >= 4 && std::all_of(r.mem.end() - 4, r.mem.end(), [&](double m) { return m >= k.big; })) return s.why = BIG_, s;
        if ((int)r.mem.size() == LONG_) { // half an hour in six parts, each of them clearly above the one before
            double a[6]{};
            for (int i = 0; i < LONG_; ++i) a[i / 10] += r.mem[i] / 10;
            bool up = a[5] - a[0] >= k.step && a[5] >= a[0] * 1.5;
            for (int i = 1; i < 6; ++i) up &= a[i] > a[i - 1] * 1.02;
            if (up) return s.why = GROWS_, s.from = r.mem.front(), s;
        }
        return s;
    }
};
}
static Meter meter;
static bool busy = false;
static ULONGLONG asked = 0;

static void tell(const Said& s, const wstring& path) {
    wstring n = app_name(Win{nullptr, L"", app_key(path), path, nullptr, false, false}), a, b;
    int min_ = std::max(1, (int)cfg.f("heavy.min", 5));
    if (s.why == CPU_) a = fmt(T(L"%s keeps the processor busy", L"\u202B%s مشغّل المعالج\u202C"), n.c_str()), b = fmt(T(L"%.0f%% of it for %d minutes", L"\u202B%.0f%% منه من %d دقايق\u202C"), s.cpu * 100, min_);
    else if (s.why == BIG_) a = fmt(T(L"%s takes much memory", L"\u202B%s ماخذ رام كثير\u202C"), n.c_str()), b = fmt(T(L"%s of %s", L"\u202B%s من %s\u202C"), ltr(size_text(s.mem)).c_str(), ltr(size_text(stats.ram_total)).c_str());
    else a = fmt(T(L"%s takes more and more memory", L"\u202B%s عم ياخذ رام أكثر وأكثر\u202C"), n.c_str()), b = fmt(T(L"From %s to %s in half an hour", L"\u202Bمن %s لـ %s بنص ساعة\u202C"), ltr(size_text(s.from)).c_str(), ltr(size_text(s.mem)).c_str());
    Note q{L"", 0xE9D9, a, b};
    q.pic = path;
    note_ask(q, 20000, {{T(L"Open Task Manager", L"افتح مدير المهام"), [] { note_drop(), tasks_open(); }, true}, {T(L"Not this one again", L"مش هاد كمان مرة"), [i = s.image] {
        auto v = cfg.list("heavy.not", L"", L'|');
        v.push_back(i), note_drop(), cfg.setlist("heavy.not", v, L'|');
    }}}, [] { note_drop(), tasks_open(); });
}
void heavy_tick(bool locked) {
    if (!cfg.b("heavy.on", false) || demo) { if (!meter.rows.empty()) meter = {}; return; }
    ULONGLONG t = GetTickCount64();
    if (busy || t - asked < (ULONGLONG)every_ms() - 100) return;
    double sec = asked ? (t - asked) / 1000. : 0;
    if (sec > every_ms() / 1000. * 4) sec = 0;
    asked = t, busy = true;
    bg([sec, locked] {
        PROF("heavy");
        auto v = std::make_shared<vector<Load>>();
        bool ok = loads_now(*v);
        ui([v, ok, sec, locked] {
            busy = false;
            if (!ok) return;
            SYSTEM_INFO si;
            GetSystemInfo(&si);
            Limits k;
            k.cpu = cfg.f("heavy.cpu", 30) / 100, k.n = std::max(2, (int)std::lround(cfg.f("heavy.min", 5) * 60000 / every_ms())), k.big = cfg.f("heavy.mem", 40) / 100 * stats.ram_total, k.step = 1e9;
#ifdef BARQ_PROF
            if (cfg.f("heavy.every", 0) > 0) k.n = 3;
            if (wstring only = cfg.s("heavy.only"); !only.empty()) std::erase_if(*v, [&](auto& l) { return lower(l.image) != only; });
#endif
            auto s = meter.take(*v, sec, (int)si.dwNumberOfProcessors, k);
            if (s.empty() || locked || play.on || calm_on || hushed() || note_busy() || full_screen(MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY))) return; // if it goes on, there is another moment
            auto no = cfg.list("heavy.not", L"", L'|');
            for (auto& q : s) {
                wstring p = load_path(q.pid), l = lower(p);
                if (load_of_windows(q.image, p) || l == lower(exe_path()) || is_game(l) || l == play.path || std::find(no.begin(), no.end(), q.image) != no.end()) { meter.rows[q.image].told = true; continue; }
                meter.rows[q.image].told = true, tell(q, p);
                break; // one at a time
            }
        });
    });
}
void heavy_rows(Surface&, Rows& s) {
    s.sw(T(L"Tell me when a program eats the PC", L"خبرني لما برنامج ياكل الجهاز"), T(L"Much of the processor for minutes, or very much memory. Once for each program, never the game.", L"معالج كثير لدقايق، أو رام كثير. مرة لكل برنامج، وما بيحكي عن اللعبة."), "heavy.on", false);
    if (!cfg.b("heavy.on", false)) return;
    s.num(T(L"From so much of the processor", L"من قديش من المعالج"), T(L"100% is all of its cores together", L"100% يعني كل الأنوية مع بعض"), "heavy.cpu", 10, 90, 30, L"%.0f%%", 5);
    s.num(T(L"For so long", L"لمدة"), T(L"Minutes", L"دقايق"), "heavy.min", 1, 30, 5, L"%.0f", 1);
    s.num(T(L"From so much of the memory", L"من قديش من الرام"), T(L"Or when it has grown for half an hour", L"أو لما يضل يكبر نص ساعة"), "heavy.mem", 10, 90, 40, L"%.0f%%", 5);
    auto v = cfg.list("heavy.not", L"", L'|');
    for (size_t i = 0; i < v.size(); ++i) s.drop_row(id("hvn", i), T(L"Not told about: ", L"ما بنحكي عن: ") + v[i], L"", 0xE7ED, [v, i]() mutable { v.erase(v.begin() + i), cfg.setlist("heavy.not", v, L'|'); });
}

bool selftest_heavy() {
    Limits k;
    k.cpu = .3f, k.n = 10, k.big = 8e9, k.step = 1e9;
    const int C = 8;
    auto look = [&](Meter& m, int n, std::function<double(int)> cpu, std::function<double(int)> mem, vector<Said>& all, double sec = 30) {
        static ULONGLONG used = 0;
        for (int i = 0; i < n; ++i) {
            used += (ULONGLONG)(cpu(i) * C * 30 * 1e7);
            auto s = m.take({{7, 1, used, mem(i), L"Eater.exe"}, {8, 1, 5, 1e8, L"calm.exe"}, {9, (ULONGLONG)i, (ULONGLONG)i * 1000000000ull, 1e6, L"often.exe"}}, i || sec == 0 ? sec : 30, C, k);
            for (auto& q : s) if (q.image == L"eater.exe") all.push_back(q), m.rows[q.image].told = true; else all.push_back({99});
        }
    };
    auto flat = [](double v) { return [v](int) { return v; }; };
    vector<Said> a, b, c, d, e, f, g;
    Meter m1, m2, m3, m4, m5, m6;
    look(m1, 40, flat(.5), flat(1e9), a);                                      // half of the processor: told once, after five minutes
    look(m2, 40, [](int i) { return i % 6 ? .6 : .02; }, flat(1e9), b);        // it rests now and then
    look(m3, 40, flat(.01), flat(9e9), c);                                     // very much memory
    look(m4, 200, flat(.01), [](int i) { return 1e9 + i * 3e7; }, d);          // it grows and grows
    look(m5, 200, flat(.01), [](int i) { return 3e9 + (i % 20) * 1e8; }, e);   // it takes and gives back
    look(m6, 200, flat(.01), [](int i) { return i < 5 ? 5e8 : 4e9; }, f);      // it has loaded something, once
    bool ok = a.size() == 1 && a[0].why == CPU_ && a[0].pid == 7 && std::abs(a[0].cpu - .5f) < .02f && b.empty() && c.size() == 1 && c[0].why == BIG_ && d.size() == 1 && d[0].why == GROWS_ && e.empty() && f.empty();
    Meter m7;
    look(m7, 30, flat(.9), flat(1e9), g, 0); // always just woken up: nothing is known
    vector<Load> v;
    ok &= g.empty() && loads_now(v) && v.size() > 10 && std::any_of(v.begin(), v.end(), [](auto& l) { return l.pid == GetCurrentProcessId() && l.mem > 1e5 && l.born; });
    return ok && lower(load_path(GetCurrentProcessId())) == lower(exe_path());
}
#ifdef BARQ_PROF
void test_heavy() { // what one look costs
    LARGE_INTEGER a, b, c, f;
    QueryPerformanceFrequency(&f);
    Meter m;
    wstring o;
    for (int i = 0; i < 5; ++i) {
        vector<Load> v;
        QueryPerformanceCounter(&a), loads_now(v), QueryPerformanceCounter(&b), m.take(v, 30, 12, {}), QueryPerformanceCounter(&c);
        o += fmt(L"%d processes: asking %.2f ms, sums %.2f ms\n", (int)v.size(), (b.QuadPart - a.QuadPart) * 1e3 / f.QuadPart, (c.QuadPart - b.QuadPart) * 1e3 / f.QuadPart);
    }
    write_file(data_dir() + L"\\heavy.txt", utf8(o));
}
#endif
