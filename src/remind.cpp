// Reminders in plain words, in English and Arabic: "remind me in an hour to call", "ذكرني بكرا الساعة 5 اجتماع".
// They are kept in reminders.txt on this PC. The island shows them at their time, after a game or once somebody is there.
#include "core.h"

using Sec = long long; // seconds of the clock on the wall since 1601: summer time does not move a reminder
static const Sec DAY = 86400;
static Sec sec_of(SYSTEMTIME t) {
    FILETIME f{};
    t.wMilliseconds = 0;
    SystemTimeToFileTime(&t, &f);
    return (Sec)(((ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime) / 10000000);
}
static SYSTEMTIME st_of(Sec s) {
    ULONGLONG n = (ULONGLONG)s * 10000000;
    FILETIME f{(DWORD)n, (DWORD)(n >> 32)};
    SYSTEMTIME t{};
    FileTimeToSystemTime(&f, &t);
    return t;
}
static Sec now_() { return sec_of(today()); }
static int weekday(Sec s) { return (int)((s / DAY + 1) % 7); } // 0: Sunday; the first day of 1601 was a Monday

// ================================================================ reading what was typed
struct Tok { wstring raw, n; bool used = false; };
static wstring plain(const wstring& s) { // letters people write in different ways count as the same
    wstring o;
    for (wchar_t c : lower(s)) {
        if (c >= 0x64B && c <= 0x652 || c == 0x640 || c == 0x621 || c == 0x200E || c == 0x200F) continue; // vowels, stretching, a lone hamza
        if (c == L'أ' || c == L'إ' || c == L'آ' || c == 0x671) c = L'ا';
        if (c == L'ة') c = L'ه';
        if (c == L'ى' || c == L'ئ') c = L'ي';
        if (c == L'ؤ') c = L'و';
        if (c >= 0x660 && c <= 0x669) c = (wchar_t)(L'0' + c - 0x660);
        o += c;
    }
    while (!o.empty() && wcschr(L".,،!?؟:;؛", o.back())) o.pop_back();
    return o;
}
static vector<Tok> toks(const wstring& s) {
    vector<Tok> v;
    for (auto& w : split(s, L' ')) if (auto n = plain(trim(w)); !n.empty()) v.push_back({trim(w), n});
    return v;
}
static bool in(const wstring& n, std::initializer_list<const wchar_t*> l) { for (auto* x : l) if (n == x) return true; return false; }
static bool among(const wstring& n, const wchar_t* words) { return !n.empty() && (wstring(L" ") + words + L" ").find(L" " + n + L" ") != wstring::npos; } // of a list with spaces between them

static double number(const wstring& n) { // -1: it is none
    if (n.empty()) return -1;
    if (iswdigit(n[0])) { wchar_t* e; double v = wcstod(n.c_str(), &e); return *e ? -1 : v; }
    static const std::pair<double, const wchar_t*> w[] = {
        {1, L"one واحد واحده وحده"}, {2, L"two اثنين اتنين ثنتين تنتين ثنين"}, {3, L"three ثلاث ثلاثه تلات تلاته تلت"}, {4, L"four اربع اربعه"},
        {5, L"five خمس خمسه"}, {6, L"six ست سته"}, {7, L"seven سبع سبعه"}, {8, L"eight ثمان ثمانيه ثماني تمن تمنيه تمانيه تمان"},
        {9, L"nine تسع تسعه"}, {10, L"ten عشر عشره"}, {11, L"eleven احدعش حدعش احداشر"}, {12, L"twelve اثنعش اطنعش طنعش تنعش"}, {15, L"fifteen خمسطعش خمستاشر"},
        {20, L"twenty عشرين"}, {30, L"thirty ثلاثين تلاتين"}, {40, L"forty اربعين"}, {50, L"fifty خمسين"}};
    for (auto& [v, l] : w) if (among(n, l)) return v;
    return -1;
}
static double part(const wstring& n) { return in(n, {L"half", L"نص", L"نصف"}) ? .5 : in(n, {L"quarter", L"ربع"}) ? .25 : in(n, {L"third", L"ثلث", L"تلت"}) ? 1. / 3 : 0; }
namespace { struct Unit { double sec = 0; int days = 0, months = 0; bool many = false; }; }
static bool unit(const wstring& n, Unit& u, bool after_number) {
    if (in(n, {L"second", L"sec", L"ثانيه"})) return u = {1}, true;
    if (in(n, {L"seconds", L"secs", L"ثواني"})) return u = {1, 0, 0, true}, true;
    if (in(n, {L"minute", L"min", L"دقيقه"})) return u = {60}, true;
    if (in(n, {L"minutes", L"mins", L"دقايق"})) return u = {60, 0, 0, true}, true;
    if (n == L"دقيقتين") return u = {120}, true;
    if (in(n, {L"hour", L"hr", L"ساعه"})) return u = {3600}, true;
    if (in(n, {L"hours", L"hrs", L"ساعات"})) return u = {3600, 0, 0, true}, true;
    if (n == L"ساعتين") return u = {7200}, true;
    if (in(n, {L"day", L"days", L"يوم", L"ايام"})) return u = {0, 1}, true;
    if (n == L"يومين") return u = {0, 2}, true;
    if (in(n, {L"week", L"weeks", L"اسبوع", L"اسابيع"})) return u = {0, 7}, true;
    if (n == L"اسبوعين") return u = {0, 14}, true;
    if (in(n, {L"month", L"months", L"شهر", L"اشهر", L"شهور"})) return u = {0, 0, 1}, true;
    if (n == L"شهرين") return u = {0, 0, 2}, true;
    if (!after_number) return false;
    if (in(n, {L"s", L"ث"})) return u = {1}, true;
    if (in(n, {L"m", L"د"})) return u = {60}, true;
    if (in(n, {L"h", L"س"})) return u = {3600}, true;
    if (n == L"d") return u = {0, 1}, true;
    if (n == L"w") return u = {0, 7}, true;
    return false;
}
struct Span { double sec = 0; int days = 0, months = 0; bool any = false; };
// "2 hours and 15 minutes", "1h30m", "half an hour", "ساعة ونص", "ساعتين وعشر دقايق"
static bool span_read(const vector<Tok>& t, size_t& i, Span& o) {
    size_t j = i;
    double last = 0;
    Span s;
    auto word = [&](size_t k) { return k < t.size() && !t[k].used ? t[k].n : wstring(); };
    auto add = [&](double n, const Unit& u) { s.sec += n * u.sec, s.days += (int)(n * u.days), s.months += (int)(n * u.months), s.any = true, last = u.sec == 7200 ? 3600 : u.sec == 120 ? 60 : u.sec; };
    for (;;) {
        size_t k = j;
        wstring n = word(k);
        Unit u;
        bool and_ = false;
        if (n.empty()) break;
        if (s.any) {
            if (n == L"and" || n == L"و") n = word(++k), and_ = true;
            else if (n[0] == L'و' && (part(n.substr(1)) || number(n.substr(1)) >= 0 || unit(n.substr(1), u, false))) n = n.substr(1), and_ = true;
            else if (n == L"الا" && last && part(word(k + 1))) { s.sec -= last * part(word(k + 1)), j = k + 2; continue; }
        }
        if ((n == L"a" || n == L"an") && (part(word(k + 1)) || unit(word(k + 1), u, false))) n = word(++k);
        double f = part(n);
        if (f) { // half an hour, or an hour and a half
            size_t q = k + 1;
            while (in(word(q), {L"a", L"an", L"of"})) ++q;
            if (unit(word(q), u, false) && u.many && n == L"تلت") { add(3, u), j = q + 1; continue; } // three hours, not a third of one
            if (unit(word(q), u, false) && u.sec) { add(f, u), j = q + 1; continue; }
            if (and_ && last) { s.sec += f * last, j = k + 1; continue; }
        }
        if (unit(n, u, false) && (!s.any || and_)) { add(1, u), j = k + 1; continue; }
        double v = number(n);
        if (v >= 0) {
            size_t q = k + 1;
            wstring x = word(q);
            if (v < 10 && x.size() > 1 && x[0] == L'و' && number(x.substr(1)) >= 20) v += number(x.substr(1)), x = word(++q); // خمسة وعشرين
            else if (v >= 20 && !iswdigit(n[0]) && number(x) > 0 && number(x) < 10) v += number(x), x = word(++q);         // twenty five
            if (unit(x, u, true)) { add(v, u), j = q + 1; continue; }
            break;
        }
        if (iswdigit(n[0])) { // 10m, 1h30m
            const wchar_t* p = n.c_str();
            Span was = s;
            bool ok = true;
            while (*p && ok) {
                wchar_t* e;
                double w = wcstod(p, &e);
                const wchar_t* b = e;
                while (*b && !iswdigit(*b)) ++b;
                ok = e != p && b != e && unit(wstring((const wchar_t*)e, b), u, true);
                if (ok) add(w, u), p = b;
            }
            if (ok) { j = k + 1; continue; }
            s = was;
        }
        break;
    }
    if (!s.any || (s.sec < 1 && !s.days && !s.months)) return false;
    return i = j, o = s, true;
}
static int prayer(const wstring& n) {
    static const wchar_t* l[] = {L"fajr الفجر", L"", L"dhuhr zuhr duhr zohr الظهر", L"asr العصر", L"maghrib magrib المغرب", L"isha العشا"};
    for (int i = 0; i < 6; ++i) if (among(n, l[i])) return i;
    return -1;
}
enum { H_NONE, H_AM, H_PM, H_NIGHT };
struct Part { int hint = 0, at = 0; }; // at: minutes after midnight when no hour is given
static bool part_of(const wstring& n, const int m[6], Part& o) {
    if (int p = prayer(n); p >= 0) return o = {p ? H_PM : H_AM, m[p]}, true;
    if (in(n, {L"morning", L"الصبح", L"الصباح", L"صباحا", L"عالصبح"})) return o = {H_AM, 540}, true;
    if (in(n, {L"noon", L"ظهرا"})) return o = {H_PM, 720}, true;
    if (in(n, {L"afternoon"})) return o = {H_PM, 900}, true;
    if (in(n, {L"evening", L"المسا", L"مسا"})) return o = {H_PM, 1140}, true;
    if (in(n, {L"night", L"بالليل", L"الليل", L"ليلا"})) return o = {H_NIGHT, 1260}, true;
    if (in(n, {L"midnight"})) return o = {H_NIGHT, 1440}, true;
    return false;
}
static int weekday_of(const wstring& n, bool led) { // led: a word before it says that a day is meant
    static const wchar_t* l[] = {L"sunday الاحد", L"monday الاثنين الاتنين التنين", L"tuesday الثلاثا التلاتا التلات", L"wednesday الاربعا", L"thursday الخميس", L"friday الجمعه", L"saturday السبت"};
    static const wchar_t* short_[] = {L"sun", L"mon", L"tue", L"wed", L"thu", L"fri", L"sat"};
    for (int i = 0; i < 7; ++i) if (among(n, l[i]) || (led && (n == short_[i] || among(L"ال" + n, l[i])))) return i;
    return -1;
}
static int month_of(const wstring& n) {
    static const wchar_t* l[] = {L"january jan يناير", L"february feb شباط فبراير", L"march mar اذار مارس", L"april apr نيسان ابريل", L"may ايار مايو",
        L"june jun حزيران يونيو", L"july jul تموز يوليو", L"august aug اب اغسطس", L"september sep sept ايلول سبتمبر", L"october oct اكتوبر", L"november nov نوفمبر", L"december dec ديسمبر"};
    for (int i = 0; i < 12; ++i) if (among(n, l[i])) return i + 1;
    return 0;
}
struct Clock { int h = -1, m = 0, hint = 0; bool sure = false, colon = false; }; // sure: written with 24 hours
static bool clock_read(wstring n, Clock& o) {
    Clock c;
    for (auto& [e, k] : {std::pair{L"a.m", H_AM}, {L"p.m", H_PM}, {L"am", H_AM}, {L"pm", H_PM}, {L"ص", H_AM}, {L"م", H_PM}})
        if (size_t z = wcslen(e); n.size() > z && n.compare(n.size() - z, z, e) == 0 && iswdigit(n[0])) { n.resize(n.size() - z), c.hint = k; break; }
    if (size_t a = n.find(L':'); a != wstring::npos) {
        double h = number(n.substr(0, a)), m = number(n.substr(a + 1));
        if (h < 0 || m < 0 || m > 59 || n.size() - a != 3) return false;
        c.h = (int)h, c.m = (int)m, c.colon = true, c.sure = n[0] == L'0' || h > 12;
    } else {
        double h = number(n);
        if (h < 0 || h != std::floor(h)) return false;
        c.h = (int)h, c.sure = h > 12;
    }
    if (c.h > 24 || (c.hint && (c.h > 12 || !c.h))) return false;
    if (!c.h || c.h == 24) c.sure = true, c.h %= 24;
    return o = c, true;
}
struct When {
    bool asked = false, ok = false, past = false; // asked: it began with "remind me"
    Sec at = 0;
    wchar_t rep = 0; // d: every day, w: every week
    wstring t;
};
// base: the day that is meant when none is named, 0: the next time the clock shows it. m: today's prayer times.
static When read(const wstring& s, Sec now, Sec base, const int m[6]) {
    When o;
    auto t = toks(s);
    size_t first = 0;
    if (!t.empty() && in(t[0].n, {L"remind", L"reminder", L"ذكرني", L"ذكريني", L"ذكرنا", L"فكرني", L"فكريني", L"نبهني", L"نبهيني", L"تذكير"})) {
        o.asked = true, first = 1, t[0].used = true;
        if (t.size() > 1 && t[1].n == L"me") t[1].used = true, first = 2;
    }
    Sec day0 = now - now % DAY, day = 0;
    enum { D_NONE, D_TODAY, D_DAY, D_WEEK, D_YEAR } how = D_NONE;
    Span rel;
    Clock c;
    Part pt;
    bool has_part = false;
    Sec praying = -1; // seconds of the day of a prayer, with what was added
    size_t after_day = first; // right here a bare number or "العصر" is a time
    auto n = [&](size_t i) { return i < t.size() && !t[i].used ? t[i].n : wstring(); };
    auto use = [&](size_t a, size_t b) { for (; a < b; ++a) t[a].used = true; };
    auto set_day = [&](Sec d, auto h, size_t a, size_t b) { day = d, how = h, use(a, b), after_day = b; };
    for (size_t i = first; i < t.size(); ++i) {
        if (t[i].used) continue;
        const wstring w = t[i].n;
        // every day, every friday
        if (!o.rep && in(w, {L"daily", L"يوميا"})) { o.rep = L'd', use(i, i + 1), after_day = i + 1; continue; }
        if (!o.rep && in(w, {L"every", L"each", L"كل"})) {
            size_t j = i + 1;
            if (in(n(j), {L"day", L"يوم"})) {
                int k = weekday_of(n(j + 1), n(j) == L"يوم");
                if (k < 0) { o.rep = L'd', use(i, j + 1), after_day = j + 1; continue; }
                ++j;
            }
            if (int k = weekday_of(n(j), true); k >= 0) { o.rep = L'w', set_day(day0 + (k - weekday(now) + 7) % 7 * DAY, D_WEEK, i, j + 1); continue; }
            if (in(n(j), {L"week", L"اسبوع"})) { o.rep = L'w', use(i, j + 1), after_day = j + 1; continue; }
            if (in(n(j), {L"morning", L"night", L"evening"})) { o.rep = L'd', use(i, j), after_day = j; continue; }
        }
        if (how == D_NONE) {
            size_t j = i;
            if (n(j) == L"the") ++j;
            if (n(j) == L"day" && n(j + 1) == L"after" && n(j + 2) == L"tomorrow") { set_day(day0 + 2 * DAY, D_DAY, i, j + 3); continue; }
            auto tomorrow = [](const wstring& x) { return in(x, {L"tomorrow", L"tmrw", L"tmr", L"tomorow", L"tommorow", L"tommorrow", L"بكرا", L"بكره", L"غدا"}); };
            if (w == L"بعد" && tomorrow(n(i + 1))) { set_day(day0 + 2 * DAY, D_DAY, i, i + 2); continue; }
            if (tomorrow(w)) { set_day(day0 + DAY, D_DAY, i, i + 1); continue; }
            if (in(w, {L"today", L"اليوم"})) { set_day(day0, D_TODAY, i, i + 1); continue; }
            if (in(w, {L"tonight", L"الليله"})) { set_day(day0, D_TODAY, i, i + 1), has_part = true, pt = {H_NIGHT, 1200}; continue; }
            if (w == L"this" && in(n(i + 1), {L"morning", L"afternoon", L"evening"})) { set_day(day0, D_TODAY, i, i + 1); continue; }
            j = i;
            bool led = in(w, {L"on", L"next", L"this", L"coming", L"يوم"}), next = false;
            if (led) ++j;
            if (led && n(j) == L"next") ++j;
            if (int k = weekday_of(n(j), led); k >= 0) {
                ++j;
                if (in(n(j), {L"الجاي", L"الجايه", L"القادم", L"القادمه"})) ++j, next = true;
                next |= w == L"next";
                int d = (k - weekday(now) + 7) % 7;
                set_day(day0 + (d || !next ? d : 7) * DAY, D_WEEK, i, j);
                continue;
            }
            // 5/6, 5/6/2027, 5 june, june 5
            j = i + (w == L"on" || w == L"يوم" ? 1 : 0);
            SYSTEMTIME d{}, y = st_of(now);
            wstring x = n(j);
            size_t e = j + 1;
            auto dated = [&](int dd, int mm) { return date_read(fmt(L"%d/%d/%d", dd, mm, y.wYear), d); };
            bool got = false, year = true;
            if (std::count_if(x.begin(), x.end(), [](wchar_t q) { return q == L'/' || q == L'-'; }) == 2) got = date_read(x, d);
            else if (int a = 0, b = 0, z = 0; swscanf_s(x.c_str(), L"%d/%d%n", &a, &b, &z) == 2 && z == (int)x.size()) got = dated(a, b), year = false;
            else if (int mm = month_of(n(j + 1)); mm && number(x) >= 1 && number(x) <= 31) got = dated((int)number(x), mm), year = false, e = j + 2;
            else if (int mm2 = month_of(x); mm2 && j != i + 1 && iswdigit(n(j + 1).empty() ? L' ' : n(j + 1)[0]) && _wtoi(n(j + 1).c_str()) <= 31) got = dated(_wtoi(n(j + 1).c_str()), mm2), year = false, e = j + 2;
            if (got) {
                d.wHour = d.wMinute = d.wSecond = 0;
                Sec q = sec_of(d);
                if (!year && q < day0) d.wYear++, q = sec_of(d);
                set_day(q, year ? D_DAY : D_YEAR, i, e);
                continue;
            }
        }
        // after maghrib, قبل العشاء بعشر دقايق, 10 minutes before maghrib
        if (praying < 0 && c.h < 0 && !rel.any) {
            size_t j = i;
            Span s_;
            bool ahead = span_read(t, j, s_);
            if (!ahead) j = i;
            int side = in(n(j), {L"after", L"بعد"}) ? 1 : in(n(j), {L"before", L"قبل"}) ? -1 : !ahead && in(n(j), {L"at", L"ع", L"مع", L"عند", L"وقت"}) ? 0 : 9;
            if (side != 9) {
                size_t k = j + 1;
                if (in(n(k), {L"the", L"صلاه"})) ++k;
                if (int p = prayer(n(k)); p >= 0) {
                    ++k;
                    if (in(n(k), {L"prayer"})) ++k;
                    double by = side > 0 ? 1200 : side < 0 ? 900 : 0; // time to pray, and to get ready
                    if (ahead) by = s_.sec;
                    else if (wstring x = n(k); side && x.size() > 1 && x[0] == L'ب') { // ... بنص ساعة
                        t[k].n = x.substr(1);
                        size_t q = k;
                        if (span_read(t, q, s_)) by = s_.sec, k = q;
                        else t[k].n = x;
                    }
                    praying = m[p] * 60 + (Sec)(side * by);
                    use(i, k);
                    continue;
                }
            }
        }
        // in an hour, بعد ساعة
        if (!rel.any && in(w, {L"in", L"after", L"within", L"بعد", L"كمان", L"خلال"})) {
            size_t j = i + 1;
            if (span_read(t, j, rel)) { use(i, j), after_day = j; continue; }
        }
        // at 5, 5:30 pm, الساعة 5 ونص المسا
        if (c.h < 0 && praying < 0) {
            size_t j = i;
            bool said = false;
            if (in(n(j), {L"ع", L"علي", L"at", L"@"}) && in(n(j + 1), {L"الساعه", L"ساعه"})) j += 2, said = true;
            else if (in(n(j), {L"at", L"@", L"الساعه", L"عالساعه", L"بالساعه", L"للساعه"})) ++j, said = true;
            Clock x;
            Part p;
            int past = 0; // half past 5, 10 to 6
            if (double f = part(n(j)) ? part(n(j)) * 60 : number(n(j)); f > 0 && f < 60 && in(n(j + 1), {L"past", L"to"}) && clock_read(n(j + 2), x) && !x.colon && !x.sure) {
                if (n(j + 1) == L"past") x.m = (int)f;
                else x.m = 60 - (int)f, x.h = x.h == 1 ? 12 : x.h - 1;
                past = 2, j += 2, said = true;
            }
            if (past || clock_read(n(j), x)) {
                size_t k = j + 1;
                if (!x.colon && !past) {
                    wstring q = n(k);
                    double f = q.size() > 1 && q[0] == L'و' ? part(q.substr(1)) : 0, v = q.size() > 1 && q[0] == L'و' ? number(q.substr(1)) : -1;
                    if (f) x.m = (int)std::lround(f * 60), ++k;
                    else if (v == 5 || v == 10 || v == 20) x.m = (int)v, ++k;
                    else if (q == L"الا") {
                        f = part(n(k + 1)) * 60, v = f ? f : number(n(k + 1));
                        if (v == 5 || v == 10 || v == 15 || v == 20 || f) x.h = (x.h + 23) % 24, x.m = 60 - (int)std::lround(v), k += 2, x.h = x.h ? x.h : 12;
                    }
                }
                if (in(n(k), {L"o'clock", L"oclock"})) ++k, said = true;
                bool marked = x.hint != 0;
                size_t q = k + (n(k) == L"in" && n(k + 1) == L"the" ? 2 : in(n(k), {L"at", L"بعد"}) ? 1 : 0);
                if (!marked && in(n(k), {L"am", L"a.m", L"ص"})) x.hint = H_AM, marked = true, ++k;
                else if (!marked && in(n(k), {L"pm", L"p.m", L"م"})) x.hint = H_PM, marked = true, ++k;
                else if (!marked && part_of(n(q), m, p)) x.hint = p.hint, marked = true, k = q + 1;
                if (said || x.colon || marked || (i == after_day && i > first && x.h <= 12)) { c = x, use(i, k); continue; }
            }
            size_t q = in(n(i), {L"in", L"at"}) ? i + 1 + (n(i + 1) == L"the") : i;
            if (!has_part && (q > i || i == after_day || in(w, {L"noon", L"midnight"})) && part_of(n(q), m, p)) { pt = p, has_part = true, use(i, q + 1), after_day = q + 1; continue; }
        }
    }
    // the words that are left are what it is about
    vector<wstring> left;
    for (auto& x : t) if (!x.used) left.push_back(x.raw);
    while (!left.empty() && in(plain(left[0]), {L"to", L"that", L"about", L"اني", L"انه", L"انو", L"ان", L"عن", L"-"})) left.erase(left.begin());
    while (!left.empty() && in(plain(left.back()), {L"on", L"at", L"and"})) left.pop_back();
    for (auto& x : left) o.t += (o.t.empty() ? L"" : L" ") + x;
    while (!o.t.empty() && wcschr(L",،:", o.t.back())) o.t.pop_back();
    if (!o.t.empty() && o.t[0] < 128) o.t[0] = (wchar_t)towupper(o.t[0]);

    if (rel.any && how == D_NONE && (rel.sec || (c.h < 0 && !has_part && praying < 0))) {
        SYSTEMTIME x = st_of(now);
        int mm = x.wYear * 12 + x.wMonth - 1 + rel.months;
        x.wYear = (WORD)(mm / 12), x.wMonth = (WORD)(mm % 12 + 1);
        for (SYSTEMTIME y; x.wDay > 28 && !date_read(fmt(L"%d/%d/%d", x.wDay, x.wMonth, x.wYear), y);) --x.wDay; // there is no 31st of June
        o.at = sec_of(x) + (Sec)rel.sec + rel.days * DAY, o.ok = true;
        return o;
    }
    if (rel.any && how == D_NONE) {
        SYSTEMTIME x = st_of(day0);
        int mm = x.wYear * 12 + x.wMonth - 1 + rel.months;
        x.wYear = (WORD)(mm / 12), x.wMonth = (WORD)(mm % 12 + 1), x.wDay = std::min(x.wDay, (WORD)28);
        day = (rel.months ? sec_of(x) : day0) + rel.days * DAY, how = D_DAY;
    }
    if (how == D_NONE && base) day = base, how = D_DAY;
    if (how == D_NONE && c.h < 0 && !has_part && praying < 0 && !o.rep) return o; // no time was named
    bool free_ = how == D_NONE || how == D_TODAY;
    int now_min = (int)(now % DAY / 60), h = c.h;
    if (how == D_NONE) day = day0;
    Sec add = 0;
    if (praying >= 0) add = praying;
    else if (c.h >= 0) {
        int hint = c.hint ? c.hint : has_part ? pt.hint : 0;
        if (c.sure) {}
        else if (hint == H_AM) h %= 12;
        else if (hint == H_PM) h = h % 12 + 12;
        else if (hint == H_NIGHT) h = h == 12 ? 24 : h <= 4 ? h + 24 : h + 12;
        else if (free_ && !o.rep) { // the next time the clock shows it, but nobody means three in the morning
            int pick = -1;
            for (int k : {h % 12, h % 12 + 12}) if (pick < 0 && k * 60 + c.m > now_min && (k > 5 || now_min < 300)) pick = k;
            h = pick >= 0 ? pick : how == D_TODAY ? h % 12 + 12 : h < 7 ? h + 12 : h;
        } else h = h < 7 ? h + 12 : h;
        add = h * 3600ll + c.m * 60;
    } else if (has_part) add = pt.at * 60ll;
    else if (how == D_TODAY || (day == day0 && now_min >= 540 && how != D_WEEK)) add = now - day0 + 3600; // just "today"
    else add = 540 * 60;
    o.at = day + add, o.ok = true;
    if (o.at <= now) {
        if (how == D_NONE) while (o.at <= now) o.at += DAY;
        else if (how == D_WEEK) o.at += 7 * DAY;
        else if (o.rep) while (o.at <= now) o.at += o.rep == L'd' ? DAY : 7 * DAY;
        else if (how == D_YEAR) { SYSTEMTIME y = st_of(o.at); y.wYear++, o.at = sec_of(y); }
        else o.past = true, o.ok = false;
    }
    return o;
}
// for the commands in Start
vector<wstring> words_of(const wstring& s) { vector<wstring> o; for (auto& t : toks(s)) o.push_back(t.n); return o; }
double word_number(const wstring& w) { return number(w); }
long long clock_now() { return now_(); }
bool words_when(const wstring& s, long long now, const int m[6], long long& at) {
    When w = read(L"remind me " + s, now, 0, m);
    return w.ok && w.t.empty() && !w.rep && (at = w.at, true);
}
static When read_now(const wstring& s, Sec base = 0) {
    int m[6];
    sun_times(m);
    return read(s, now_(), base, m);
}

// ================================================================ the list
struct Rem { int id = 0; Sec at = 0, due = 0; int said = 0; bool done = false; wchar_t rep = 0; wstring t; }; // due: later than at if it was put off
static vector<Rem> rems;
static void win_touch();
static bool loaded = false;
static wstring stamp(Sec s) { SYSTEMTIME t = st_of(s); return fmt(L"%04d-%02d-%02d %02d:%02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond); }
static Sec stamp_read(const wstring& s) {
    int v[6]{};
    if (swscanf_s(s.c_str(), L"%d-%d-%d %d:%d:%d", v, v + 1, v + 2, v + 3, v + 4, v + 5) != 6) return 0;
    return sec_of({(WORD)v[0], (WORD)v[1], 0, (WORD)v[2], (WORD)v[3], (WORD)v[4], (WORD)v[5]});
}
static wstring write_rems(const vector<Rem>& v) { // time|due|said|done|repeat|text
    wstring o;
    for (auto& r : v) {
        wstring t = r.t;
        for (auto& c : t) if (c < 32) c = L' ';
        o += stamp(r.at) + L"|" + stamp(r.due) + fmt(L"|%d|%d|%c|", r.said, r.done, r.rep ? r.rep : L'-') + t + L"\n";
    }
    return o;
}
static vector<Rem> read_rems(const wstring& all) {
    vector<Rem> v;
    for (auto& l : split(all, L'\n')) {
        size_t p[5], at = 0;
        bool ok = true;
        for (auto& x : p) x = l.find(L'|', at), ok &= x != wstring::npos, at = x + 1;
        if (!ok) continue;
        Rem r;
        r.at = stamp_read(l.substr(0, p[0])), r.due = stamp_read(l.substr(p[0] + 1, p[1] - p[0] - 1)), r.said = _wtoi(l.c_str() + p[1] + 1), r.done = l[p[2] + 1] == L'1';
        r.rep = l[p[3] + 1] == L'd' || l[p[3] + 1] == L'w' ? l[p[3] + 1] : 0, r.t = trim(l.substr(p[4] + 1));
        if (r.at && r.due) r.id = (int)v.size() + 1, v.push_back(r);
    }
    return v;
}
static wstring file_() { return data_dir() + L"\\reminders.txt"; }
static void load() {
    if (loaded || demo) return;
    loaded = true, rems = read_rems(wide(read_file(file_())));
}
static void save() {
    Sec old = now_() - DAY;
    std::erase_if(rems, [&](auto& r) { return r.done && r.due < old; }); // done ones stay for a day, to be taken back
    std::stable_sort(rems.begin(), rems.end(), [](auto& a, auto& b) { return a.due < b.due; });
    if (!demo) write_file(file_(), utf8(write_rems(rems)));
    panels_touch(), win_touch();
}
static Rem* find(int id) { load(); for (auto& r : rems) if (r.id == id) return &r; return nullptr; }
static void add(const When& w, int id) {
    load();
    Rem r;
    for (auto& x : rems) r.id = std::max(r.id, x.id);
    r.id++, r.at = r.due = w.at, r.rep = w.rep, r.t = w.t.empty() ? T(L"Reminder", L"تذكير") : w.t;
    if (Rem* old = find(id)) r.id = id, *old = r;
    else rems.push_back(r);
    save();
}
static void finish(int id) {
    Rem* r = find(id);
    if (!r) return;
    if (r->rep) { // the next one
        Sec now = now_();
        do r->at += r->rep == L'd' ? DAY : 7 * DAY; while (r->at <= now);
        r->due = r->at, r->said = 0;
    } else r->done = true;
    save();
}
static void put_off(int id, int min) {
    if (Rem* r = find(id)) r->due = now_() + min * 60, r->said = 0, r->done = false, save();
}
static void drop(int id) { load(), std::erase_if(rems, [&](auto& r) { return r.id == id; }), save(); }
static wstring day_text(Sec s) {
    Sec d = s / DAY - now_() / DAY;
    if (d == 0) return T(L"today", L"اليوم");
    if (d == 1) return T(L"tomorrow", L"بكرة");
    if (d == -1) return T(L"yesterday", L"مبارح");
    SYSTEMTIME t = st_of(s);
    wchar_t b[64]{};
    GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &t, std::abs(d) < 300 ? ar ? L"dddd، d MMMM" : L"ddd d MMMM" : L"d MMMM yyyy", b, 64, nullptr);
    return b;
}
static wstring half_day(int m) { // a clock with 12 hours that does not say which half leaves people guessing
    if (clock_text(60) != clock_text(780)) return L"";
    if (!ar) return m < 720 ? L" am" : L" pm";
    return m < 240 ? L" بالليل" : m < 720 ? L" الصبح" : m < 900 ? L" الظهر" : m < 1050 ? L" العصر" : m < 1200 ? L" المسا" : L" بالليل";
}
static wstring when_text(Sec s, wchar_t rep = 0) {
    int m = (int)(s % DAY / 60);
    wstring o = day_text(s) + L" · " + clock_text(m) + half_day(m);
    if (rep) o += rep == L'd' ? T(L" · every day", L" · كل يوم") : T(L" · every week", L" · كل أسبوع");
    if (!ar && !o.empty()) o[0] = (wchar_t)towupper(o[0]);
    return o;
}
int remind_day(int y, int m, int d) { // how many there are on that day
    load();
    Sec a = sec_of({(WORD)y, (WORD)m, 0, (WORD)d});
    int n = 0;
    for (auto& r : rems) {
        Sec b = r.due - r.due % DAY;
        n += !r.done && (b == a || (r.rep && a > b && (r.rep == L'd' || weekday(a) == weekday(b))));
    }
    return n;
}

vector<std::pair<int, wstring>> remind_list(int y, int m, int d) { // the same with their minutes and texts, in order
    load();
    Sec a = sec_of({(WORD)y, (WORD)m, 0, (WORD)d});
    vector<std::pair<int, wstring>> v;
    for (auto& r : rems) if (Sec b = r.due - r.due % DAY; !r.done && (b == a || (r.rep && a > b && (r.rep == L'd' || weekday(a) == weekday(b))))) v.push_back({(int)(r.due % DAY / 60), r.t});
    std::stable_sort(v.begin(), v.end(), [](auto& p, auto& q) { return p.first < q.first; });
    return v;
}

// ================================================================ Start
bool remind_typed(const wstring& q, wstring& name, wstring& sub) {
    if (!cfg.b("remind.on", true)) return false;
    When w = read_now(q);
    if (!w.asked) return false;
    name = w.t.empty() ? T(L"Reminder", L"تذكير") : w.t;
    sub = w.ok ? when_text(w.at, w.rep) : w.past ? T(L"That time is over", L"هالوقت راح") : T(L"When? In an hour, tomorrow at 5...", L"متى؟ بعد ساعة، بكرا الساعة 5...");
    return true;
}
void remind_start(const wstring& q) {
    When w = read_now(q);
    if (!w.ok) return remind_open(q);
    add(w, 0);
    note_say({L"", 0xEA8F, rems.empty() || w.t.empty() ? T(L"I will remind you", L"رح أذكرك") : w.t, when_text(w.at, w.rep), {0, 0, 0, 0}, true}, 4000);
}

// ================================================================ the window
struct Reminds : Window {
    Edit q;
    int editing = 0, month = 0;
    Sec day = 0; // the day that was chosen in the calendar
    float scroll = 0, most = 0;
    bool wrong = false;
    Reminds() {
        focusable = true, rtl = ar, focus = &q;
        q.enter = [this] { go(); };
        q.changed = [this] { wrong = false; };
    }
    void closed() override;
    void go() {
        if (trim(q.t).empty()) return;
        When w = read_now(q.t, day);
        if (!w.ok) { wrong = true; return; }
        add(w, editing), q.put(L""), editing = 0;
    }
    bool key(WPARAM k) override {
        if (k != VK_ESCAPE) return false;
        if (editing) editing = 0, q.put(L"");
        else hide(true);
        return true;
    }
    void wheel(int d) override { scroll = std::clamp(scroll - d * 72.f, 0.f, most); }
    void edit(const Rem& r) {
        SYSTEMTIME t = st_of(r.at);
        wstring at = fmt(L"%d/%d/%d %02d:%02d ", t.wDay, t.wMonth, t.wYear, t.wHour, t.wMinute);
        q.put((r.rep == L'd' ? T(L"every day ", L"كل يوم ") : r.rep ? T(L"every week ", L"كل أسبوع ") : L"") + at + r.t), editing = r.id, focus = &q, wrong = false;
    }
    void calendar(Rc c) {
        SYSTEMTIME now = today(), m = now;
        int mm = m.wMonth - 1 + month + m.wYear * 12;
        m.wYear = (WORD)(mm / 12), m.wMonth = (WORD)(mm % 12 + 1), m.wDay = 1, m.wHour = m.wMinute = m.wSecond = 0;
        Sec a = sec_of(m);
        wchar_t b[64]{};
        GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &m, L"MMMM yyyy", b, 64, nullptr);
        text(b, {c.x + 6, c.y, 180, 28}, 15, th.text, LEFT, 650);
        iconbtn(id("rn"), {c.r() - 30, c.y, 28, 28}, rtl ? 0xE76B : 0xE76C, [this] { ++month; }, L"", 11);
        iconbtn(id("rp"), {c.r() - 60, c.y, 28, 28}, rtl ? 0xE76C : 0xE76B, [this] { --month; }, L"", 11);
        int from = cfg.b("general.sunday", true) ? 0 : 1;
        const wchar_t *de[] = {L"Su", L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa"}, *da[] = {L"أحد", L"اثنين", L"ثلاثاء", L"أربعاء", L"خميس", L"جمعة", L"سبت"};
        float cw = c.w / 7, y = c.y + 36;
        for (int i = 0; i < 7; ++i) text(T(de[(i + from) % 7], da[(i + from) % 7]), {c.x + i * cw - 4, y, cw + 8, 20}, 10.5f, th.dim, CENTER);
        y += 24;
        int skip = (weekday(a) - from + 7) % 7;
        for (int d = 1; d <= 31; ++d) {
            Sec at = a + (d - 1) * DAY;
            if (st_of(at).wMonth != m.wMonth) break;
            int k = d - 1 + skip, n = remind_day(m.wYear, m.wMonth, d);
            Rc z{c.x + (k % 7) * cw, y + (k / 7) * 36.f, cw, 36};
            bool is_now = !month && d == now.wDay, on = day == at;
            uint64_t i = id("rday", (uint64_t)at);
            Rc o{z.cx() - 15, z.y + 1, 30, 30};
            if (is_now) fill(o, 15 * th.radius, th.accent);
            else if (float f = std::max(on ? 1.f : 0.f, hov(i) * .6f); f > .02f) fill(o, 15 * th.radius, fade(th.fill2, f));
            if (on) stroke(o, 15 * th.radius, th.accent, 1.6f);
            text(std::to_wstring(d), {o.x, o.y - (n ? 2.f : 0.f), o.w, o.h}, 13, is_now ? th.on_accent : at < now_() - DAY ? th.dim : th.text, CENTER, is_now || on ? 700 : 500);
            for (int p = 0, w = std::min(n, 3); p < w; ++p) fill({o.cx() - w * 3 + p * 6 + 1, o.b() - 7, 4, 4}, 2, is_now ? th.on_accent : th.accent);
            hit(i, z, [this, at](const Ev&) { day = day == at ? 0 : at, scroll = 0; }, CLICK, n > 1 ? fmt(T(L"%d reminders", n == 2 ? L"تذكيرين" : L"%d تذكيرات"), n) : L"");
        }
    }
    void row(const Rem& r, float x, float& y, float w, bool late) {
        Rc c{x, y, w, 54};
        uint64_t k = id("rem", r.id), kc = id("remc", r.id), ke = id("reme", r.id), kx = id("remx", r.id);
        float o = std::max({hov(k), hov(kc), hov(ke), hov(kx)});
        fill(c, 14 * th.radius, editing == r.id ? th.fill2 : mix(th.fill, th.fill2, o * .6f));
        hit(k, c, [this, r](const Ev&) { edit(r); }, CLICK, T(L"Click to change it", L"اكبس لتعدّله"));
        Rc b{c.x + 14, c.cy() - 11, 22, 22};
        stroke(b, 11, r.done ? th.accent : hov(kc) > .5f ? th.accent : th.dim, 1.6f);
        if (r.done) fill(b, 11, th.accent), glyph(0xE73E, b, 11, th.on_accent);
        hit(kc, b.in(-8), [i = r.id](const Ev&) {
            if (Rem* p = find(i)) { if (p->done) p->done = false, p->said = 3, save(); else finish(i); }
        }, CLICK, r.done ? T(L"Not done yet", L"لسا ما خلصت") : T(L"Done", L"تم"));
        float tw_ = c.w - 56 - 14 - (o > .1f ? 64 : 0);
        text(r.t, {c.x + 50, c.y + 8, tw_, 20}, 14, r.done ? th.dim : th.text, LEFT, 600);
        text(when_text(r.due, r.rep), {c.x + 50, c.y + 29, tw_, 18}, 12, late ? rgb(0xff8a5c) : th.dim);
        if (o > .1f) {
            iconbtn(ke, {c.r() - 72, c.cy() - 15, 30, 30}, 0xE70F, [this, r] { edit(r); }, T(L"Change", L"تعديل"), 12);
            iconbtn(kx, {c.r() - 40, c.cy() - 15, 30, 30}, 0xE74D, [i = r.id] { drop(i); }, T(L"Remove", L"إزالة"), 12);
        }
        y += 60;
    }
    void paint() override {
        load();
        const float M = 18;
        Rc r = Rc{0, 0, W(), H()}.in(M);
        shadow(r, 26 * th.radius, M, .10f), glass(r, 26 * th.radius, .45f);
        hit(id("blank"), r, [this](const Ev&) { focus = nullptr; });
        hit(id("drag"), {r.x, r.y, r.w, 58}, [this](const Ev&) { drag(); }, DOWN);
        glyph(0xEA8F, {r.x + 24, r.y + 14, 28, 34}, 18, th.accent);
        text(T(L"Reminders", L"التذكيرات"), {r.x + 60, r.y + 14, 300, 34}, 20, th.text, LEFT, 700);
        iconbtn(id("x"), {r.r() - 48, r.y + 14, 34, 34}, 0xE711, [this] { hide(true); }, L"", 12);
        float x = r.x + 24, w = r.w - 48, y = r.y + 62;
        field(id("rq"), {x, y, w - 112, 44}, q, day ? T(L"Something for this day, at 5...", L"إشي لهاليوم، الساعة 5...") : T(L"In an hour call mum, tomorrow at 5 meeting...", L"بعد ساعة اتصل بأمي، بكرا الساعة 5 اجتماع..."), 0xE710);
        button(id("ra"), {x + w - 104, y, 104, 44}, 0, editing ? T(L"Save", L"احفظ") : T(L"Add", L"أضف"), [this] { go(); }, true);
        y += 48;
        wstring say = T(L"Also: every day at 8, on Friday, after Maghrib, 25/6 at 14:00", L"وكمان: كل يوم الساعة 8، يوم الجمعة، بعد المغرب، 25/6 الساعة 2");
        Col sc = th.dim;
        if (!trim(q.t).empty()) {
            When a = read_now(q.t, day);
            say = a.ok ? (a.t.empty() ? L"" : a.t + L"  ←  ") + when_text(a.at, a.rep) : a.past ? T(L"That time is over", L"هالوقت راح") : T(L"Write when as well: in an hour, tomorrow at 5", L"اكتب متى كمان: بعد ساعة، بكرا الساعة 5");
            if (!ar) if (size_t p = say.find(L'←'); p != wstring::npos) say[p] = L'→';
            sc = a.ok ? th.accent : wrong ? rgb(0xff6b6b) : th.dim;
        }
        text(say, {x + 4, y, w - 8, 22}, 12.5f, sc, LEFT, 500), y += 34;
        calendar({x, y, 266, 270});
        // the list
        Rc c{x + 292, y - 2, w - 292, r.b() - y - 14};
        size_t from = hits.size();
        clip(c);
        float at = to(id("scroll"), scroll, 24), y0 = c.y - at;
        y = y0;
        Sec now = now_(), t0 = now - now % DAY;
        auto list = rems;
        std::stable_sort(list.begin(), list.end(), [](auto& a, auto& b) { return a.due < b.due; });
        auto part_ = [&](const wchar_t* head, auto want, bool late = false) {
            bool any = false;
            for (auto& e : list) {
                if (!want(e)) continue;
                if (!any) any = true, text(head, {c.x + 4, y, c.w, 22}, 12.5f, late ? rgb(0xff8a5c) : th.accent, LEFT, 700), y += 26;
                row(e, c.x, y, c.w - 8, late);
            }
            if (any) y += 8;
        };
        if (day) {
            wstring h_ = day_text(day);
            text(h_, {c.x + 4, y, c.w - 120, 24}, 14, th.text, LEFT, 650);
            button(id("rall"), {c.r() - 108, y - 1, 100, 26}, 0, T(L"Show all", L"اعرض الكل"), [this] { day = 0; }), y += 34;
            float was = y;
            part_(L"", [&](auto& e) { Sec b = e.due - e.due % DAY; return !e.done && (b == day || (e.rep && day > b && (e.rep == L'd' || weekday(day) == weekday(b)))); });
            if (y == was) text(T(L"Nothing on this day", L"ما في إشي بهاليوم"), {c.x + 4, y, c.w, 30}, 13, th.dim);
        } else {
            part_(T(L"Not done yet", L"لسا ما خلصت"), [&](auto& e) { return !e.done && e.due <= now; }, true);
            part_(T(L"Today", L"اليوم"), [&](auto& e) { return !e.done && e.due > now && e.due < t0 + DAY; });
            part_(T(L"Tomorrow", L"بكرة"), [&](auto& e) { return !e.done && e.due >= t0 + DAY && e.due < t0 + 2 * DAY; });
            part_(T(L"Later", L"بعدين"), [&](auto& e) { return !e.done && e.due >= t0 + 2 * DAY; });
            part_(T(L"Done", L"خلصت"), [&](auto& e) { return e.done; });
            if (list.empty()) glyph(0xEA8F, {c.x, y + 40, c.w, 50}, 30, fade(th.dim, .6f)), text(T(L"No reminders yet", L"لسا ما في تذكيرات"), {c.x, y + 92, c.w, 26}, 14, th.dim, CENTER);
        }
        most = std::max(0.f, y - y0 - c.h);
        if (scroll > most) scroll = most;
        unclip(), trim_hits(from, c);
    }
};
static Reminds* win = nullptr;
void Reminds::closed() { dead = true, win = nullptr; }
static void win_touch() { if (win) win->touch(); }
void remind_open(const wstring& typed) {
    if (!win) win = new Reminds, win->start(820, 600, T(L"Reminders", L"التذكيرات"));
    if (!typed.empty()) win->q.put(typed);
    win->show(true), activate(win->h);
}
void remind_open_day(int y, int m, int d) {
    remind_open(L"");
    win->day = sec_of({(WORD)y, (WORD)m, 0, (WORD)d}), win->scroll = 0;
    SYSTEMTIME t = today();
    win->month = (y - t.wYear) * 12 + m - t.wMonth, win->touch();
}

// ================================================================ at their time
static vector<int> ring; // what the island shows
#ifdef BARQ_PROF
static const int SHOWN = 9000; // for tests
ULONGLONG test_touch = 0;
#else
static const int SHOWN = 60000;
#endif
static void ring_show(int ms, bool first) {
    auto stop = [] { ring.clear(), note_drop(); };
    int snooze = (int)cfg.f("remind.snooze", 10);
    if (ring.size() == 1) {
        Rem* r = find(ring[0]);
        if (!r) return;
        int i = r->id;
        bool late = now_() - r->at > 180;
        wstring sub = (late ? T(L"Missed · ", L"فاتك · ") : L"") + when_text(r->at);
        note_ask({L"\U000023F0", 0, r->t, sub}, ms, {{T(L"Done", L"تم"), [=] { stop(), finish(i); }, true}, {fmt(T(L"In %d min", L"بعد %d د"), snooze), [=] { stop(), put_off(i, snooze); }}, {T(L"In an hour", L"بعد ساعة"), [=] { stop(), put_off(i, 60); }}}, [] { remind_open(L""); });
        if (first) banner_show(L"\U000023F0", r->t, sub, 9000, !cfg.b("island.on", true));
    } else {
        wstring t = fmt(!ar ? L"%d reminders are waiting" : ring.size() == 2 ? L"في تذكيرين بستنوك" : ring.size() > 10 ? L"في %d تذكير بستناك" : L"في %d تذكيرات بستنوك", (int)ring.size()), sub;
        for (int i : ring) if (Rem* r = find(i)) sub += (sub.empty() ? L"" : T(L", ", L"، ")) + r->t;
        auto all = ring;
        note_ask({L"\U000023F0", 0, t, sub}, ms, {{T(L"Show them", L"اعرضهم"), [=] { for (int i : all) if (Rem* r = find(i)) r->said = 3; save(), stop(), remind_open(L""); }, true}, {T(L"All done", L"كلهم تم"), [=] { stop(); for (int i : all) finish(i); }}, {T(L"In an hour", L"بعد ساعة"), [=] { stop(); for (int i : all) put_off(i, 60); }}}, [] { remind_open(L""); });
        if (first) banner_show(L"\U000023F0", t, sub.substr(0, 60), 9000, !cfg.b("island.on", true));
    }
    if (first) halo(HALO_REMIND);
    if (first && cfg.b("remind.sound", true) && !tone(TONE_REMIND)) MessageBeep(MB_ICONASTERISK);
}
void remind_tick(bool busy) { // busy: a game, or a locked screen
    static ULONGLONG since = 0, until = 0;
    static const ULONGLONG born = GetTickCount64();
    static bool away = false;
    ULONGLONG t = GetTickCount64();
    if (demo || !cfg.b("remind.on", true)) return;
    load();
    if (static int m = -1; win && m != today().wMinute) m = today().wMinute, win->touch();
    if (rems.empty() || t - born < 5000) return; // the island has just been made
    if (busy) { if (!ring.empty()) ring.clear(), note_drop(); return; }
    Sec now = now_();
    vector<int> due;
    for (auto& r : rems) if (!r.done && r.due <= now && r.said < 3) due.push_back(r.id);
    if (due != ring) {
        bool more = due.size() > ring.size();
        ring = due;
        if (ring.empty()) return note_drop();
        since = t, until = t + SHOWN, away = false;
        return ring_show(SHOWN, more);
    }
    if (ring.empty()) return;
    LASTINPUTINFO li{sizeof li};
    GetLastInputInfo(&li);
    ULONGLONG hand = t - (GetTickCount() - li.dwTime); // when somebody last touched the PC
#ifdef BARQ_PROF
    hand = std::max(hand, test_touch);
#endif
    if (t < until) { if (!note_busy()) ring_show((int)(until - t), false); return; } // another word had come in between
    if (!away && hand < since) away = true; // nobody was there: it waits for them
    if (away) { if (hand > until) away = false, since = t, until = t + SHOWN, ring_show(SHOWN, true); return; }
    for (int i : ring) if (Rem* r = find(i)) r->said++, r->due = r->said < 3 ? now + 300 : r->due; // twice more, then it only stays in the list
    ring.clear(), save();
}

#ifdef BARQ_PROF
void remind_test(const wstring& q) { When w = read_now(q); write_file(data_dir() + L"\\typed.txt", utf8(w.t + L" | " + stamp(w.at))); if (w.ok) add(w, 0); }
#endif
Surface* demo_remind(int x, int y) {
    SYSTEMTIME t = today();
    t.wHour = t.wMinute = t.wSecond = 0;
    Sec d = sec_of(t);
    rems = {{1, d + 13 * 3600, d + 13 * 3600, 3, false, 0, T(L"Call the dentist", L"اتصل بدكتور الأسنان")}, {2, d + 17 * 3600, d + 17 * 3600, 0, false, 0, T(L"Meeting with Sara", L"اجتماع مع سارة")}, {3, d + DAY + 8 * 3600, d + DAY + 8 * 3600, 0, false, L'd', T(L"Medicine", L"الدوا")},
        {4, d + 11 * DAY + 10 * 3600, d + 11 * DAY + 10 * 3600, 0, false, 0, T(L"Renew the passport", L"تجديد الجواز")}, {5, d + 9 * 3600, d + 9 * 3600, 0, true, 0, T(L"Send the design", L"أبعت التصميم")}};
    auto* w = new Reminds;
    w->q.put(T(L"tomorrow at 5 buy flowers", L"بكرا الساعة 5 جيب ورد")), w->create(false), w->place(x, y, 820, 600);
    return w;
}
bool selftest_remind() {
    const int m[6] = {369, 456, 759, 923, 1066, 1149};
    const Sec now = sec_of({2027, 1, 0, 4, 14, 9, 41}); // a Monday
    bool ok = weekday(now) == 1;
    struct { const wchar_t *q, *at, *t; wchar_t rep; } a[] = {
        {L"remind me in an hour to call", L"2027-01-04 15:09:41", L"Call"},
        {L"remind me to call Omar in 1h30m", L"2027-01-04 15:39:41", L"Call Omar"},
        {L"remind me in half an hour tea", L"2027-01-04 14:39:41", L"Tea"},
        {L"remind me in an hour and a half to leave", L"2027-01-04 15:39:41", L"Leave"},
        {L"remind me in 2 hours and 15 minutes to eat", L"2027-01-04 16:24:41", L"Eat"},
        {L"remind me tomorrow at 5 meeting", L"2027-01-05 17:00:00", L"Meeting"},
        {L"remind me at 5 to buy 6 eggs", L"2027-01-04 17:00:00", L"Buy 6 eggs"},
        {L"remind me at 9 to sleep", L"2027-01-04 21:00:00", L"Sleep"},
        {L"remind me at 1 to eat", L"2027-01-05 13:00:00", L"Eat"},
        {L"remind me 5:30pm gym", L"2027-01-04 17:30:00", L"Gym"},
        {L"remind me tomorrow morning to run", L"2027-01-05 09:00:00", L"Run"},
        {L"remind me on friday at 8 am trip", L"2027-01-08 08:00:00", L"Trip"},
        {L"remind me monday at 10 am report", L"2027-01-11 10:00:00", L"Report"},
        {L"remind me on 5/6 at 14:00 exam", L"2027-06-05 14:00:00", L"Exam"},
        {L"remind me june 5 exam", L"2027-06-05 09:00:00", L"Exam"},
        {L"remind me every day at 8 to take the medicine", L"2027-01-05 08:00:00", L"Take the medicine", L'd'},
        {L"remind me every friday at 11 am call home", L"2027-01-08 11:00:00", L"Call home", L'w'},
        {L"remind me 10 minutes before maghrib to pray", L"2027-01-04 17:36:00", L"Pray"},
        {L"remind me the day after tomorrow at noon lunch", L"2027-01-06 12:00:00", L"Lunch"},
        {L"remind me tonight at 9 film", L"2027-01-04 21:00:00", L"Film"},
        {L"remind me in 3 days at 4 pm visit", L"2027-01-07 16:00:00", L"Visit"},
        {L"ذكرني بعد ساعة اتصل", L"2027-01-04 15:09:41", L"اتصل"},
        {L"ذكرني بكرا الساعة 5 اجتماع", L"2027-01-05 17:00:00", L"اجتماع"},
        {L"ذكّرني بكرة الساعة ٥ ونص اجتماع الشغل", L"2027-01-05 17:30:00", L"اجتماع الشغل"},
        {L"ذكرني بعد نص ساعة أشرب مي", L"2027-01-04 14:39:41", L"أشرب مي"},
        {L"ذكرني بعد ساعة ونص الدوا", L"2027-01-04 15:39:41", L"الدوا"},
        {L"ذكرني بعد ساعتين وربع اطلع", L"2027-01-04 16:24:41", L"اطلع"},
        {L"ذكرني بعد عشر دقايق الشاي", L"2027-01-04 14:19:41", L"الشاي"},
        {L"ذكرني بعد خمسة وعشرين دقيقة الشاي", L"2027-01-04 14:34:41", L"الشاي"},
        {L"ذكرني اتصل بأمي كمان ساعتين", L"2027-01-04 16:09:41", L"اتصل بأمي"},
        {L"ذكرني الساعة 8 الصبح الدوا", L"2027-01-05 08:00:00", L"الدوا"},
        {L"ذكرني الساعة 6 إلا ربع أطلع", L"2027-01-04 17:45:00", L"أطلع"},
        {L"ذكرني يوم الجمعة الساعة 10 الصبح رحلة", L"2027-01-08 10:00:00", L"رحلة"},
        {L"ذكرني الخميس 7 المسا عشاء عند خالي", L"2027-01-07 19:00:00", L"عشاء عند خالي"},
        {L"ذكرني بعد المغرب أمشي", L"2027-01-04 18:06:00", L"أمشي"},
        {L"ذكرني قبل العشاء بعشر دقايق أتوضى", L"2027-01-04 18:59:00", L"أتوضى"},
        {L"ذكرني بعد بكرا الساعة 3 العصر دكتور", L"2027-01-06 15:00:00", L"دكتور"},
        {L"ذكرني كل يوم الساعة 9 بالليل أقرأ", L"2027-01-04 21:00:00", L"أقرأ", L'd'},
        {L"ذكرني كل جمعة الساعة 11 الصبح الكهف", L"2027-01-08 11:00:00", L"الكهف", L'w'},
        {L"ذكرني 25/6 الساعة 2 تخرج", L"2027-06-25 14:00:00", L"تخرج"},
        {L"ذكرني بعد أسبوع فاتورة", L"2027-01-11 14:09:41", L"فاتورة"},
        {L"ذكرني بعد تلت ساعات أنام", L"2027-01-04 17:09:41", L"أنام"},
        {L"ذكرني بعد تلت ساعة أنام", L"2027-01-04 14:29:41", L"أنام"},
        {L"remind me at half past 5 to cook", L"2027-01-04 17:30:00", L"Cook"},
        {L"remind me at quarter to 6 pm to leave", L"2027-01-04 17:45:00", L"Leave"},
        {L"remind me about the call at work on sunday", L"2027-01-10 09:00:00", L"The call at work"},
        {L"remind me next monday x", L"2027-01-11 09:00:00", L"X"},
        {L"remind me this evening x", L"2027-01-04 19:00:00", L"X"},
        {L"remind me at 17:30 to buy 2 books", L"2027-01-04 17:30:00", L"Buy 2 books"},
        {L"ذكرني اشتري 5 كيلو تفاح بعد ساعة", L"2027-01-04 15:09:41", L"اشتري 5 كيلو تفاح"},
        {L"ذكرني بعد ساعة أصلي العصر", L"2027-01-04 15:09:41", L"أصلي العصر"},
        {L"ذكرني العصر أمر على أحمد", L"2027-01-04 15:23:00", L"أمر على أحمد"},
        {L"ذكرني بكرا العصر زيارة", L"2027-01-05 15:23:00", L"زيارة"},
        {L"ذكرني عالساعة 8 أحضر المباراة", L"2027-01-04 20:00:00", L"أحضر المباراة"},
        {L"ذكرني يوم الأحد الجاي الساعة ١٠ وربع الصبح امتحان", L"2027-01-10 10:15:00", L"امتحان"},
        {L"ذكرني الساعة 12 بالليل نوم", L"2027-01-05 00:00:00", L"نوم"},
    };
    for (auto& x : a) {
        When w = read(x.q, now, 0, m);
        if (w.asked && w.ok && stamp(w.at) == x.at && w.t == x.t && w.rep == x.rep) continue;
        ok = false;
        string s = "  " + utf8(wstring(x.q) + L" -> " + stamp(w.at) + L" [" + w.t + L"]") + "\n";
        DWORD n;
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s.data(), (DWORD)s.size(), &n, nullptr);
    }
    ok &= !read(L"remind me to call", now, 0, m).ok && read(L"remind me today at 9 am x", now, 0, m).past && !read(L"reminders app", now, 0, m).asked;
    ok &= stamp(read(L"5 pm dentist", now, now - now % DAY + 3 * DAY, m).at) == L"2027-01-07 17:00:00" && stamp(read(L"dentist", now, now - now % DAY + 3 * DAY, m).at) == L"2027-01-07 09:00:00";
    ok &= stamp(read(L"every day 5/1/2027 17:00 x", now, 0, m).at) == L"2027-01-05 17:00:00";
    ok &= stamp(read(L"remind me in a month x", sec_of({2027, 1, 0, 31, 10}), 0, m).at) == L"2027-02-28 10:00:00";
    vector<Rem> v = {{1, now, now + 600, 2, false, 0, L"a | b"}, {2, now, now, 0, true, L'w', L"مرحبا"}};
    auto b = read_rems(write_rems(v));
    ok &= b.size() == 2 && b[0].t == L"a | b" && b[0].due == now + 600 && b[0].said == 2 && !b[0].done && b[1].done && b[1].rep == L'w' && b[1].t == L"مرحبا";
    return ok;
}
