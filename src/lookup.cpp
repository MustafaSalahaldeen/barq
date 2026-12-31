// The search of the settings. Nobody keeps a list for it: the pages are gone through once without painting, in both
// languages, and whatever they would have shown is what can be found. A new setting is found by itself.
#include "core.h"

bool gathering = false;
std::function<void(int, const wstring&, const wstring&, Rc)> row_heard;

static wstring ease(const wstring& s) { // letters people mix up, vowels and signs do not matter
    wstring o;
    for (wchar_t c : lower(s)) {
        if (c >= 0x64B && c <= 0x652 || c == 0x640 || c == 0x200E || c == 0x200F || c == 0x200D) continue;
        if (c == L'أ' || c == L'إ' || c == L'آ' || c == 0x671) c = L'ا';
        else if (c == L'ة') c = L'ه';
        else if (c == L'ى' || c == L'ئ') c = L'ي';
        else if (c == L'ؤ') c = L'و';
        else if (!iswalnum(c) && c != L'+') c = L' ';
        if (c != L' ' || (!o.empty() && o.back() != L' ')) o += c;
    }
    while (!o.empty() && o.back() == L' ') o.pop_back();
    return o;
}
static vector<wstring> words_of(const wstring& s) { return split(ease(s), L' '); }
static bool starts_with(const wstring& s, const wstring& a) { return s.compare(0, a.size(), a) == 0; }
// 2: a word begins with it, 1: it is somewhere, 0: no
static int holds(const wstring& hay, const wstring& w) {
    for (size_t i = hay.find(w); i != wstring::npos; i = hay.find(w, i + 1)) {
        if (!i || hay[i - 1] == L' ') return 2;
        if (i >= 2 && hay[i - 1] == L'ل' && hay[i - 2] == L'ا' && (i == 2 || hay[i - 3] == L' ')) return 2; // "the" in Arabic is part of the word
    }
    return w.size() > 1 && hay.find(w) != wstring::npos;
}
static bool near_(const wstring& a, const wstring& b) { // one letter wrong, missing, too many, or two that changed places
    if (a.size() > b.size() + 1 || b.size() > a.size() + 1) return false;
    size_t i = 0, e = 0;
    while (i < a.size() && i < b.size() && a[i] == b[i]) ++i;
    while (e < a.size() - i && e < b.size() - i && a[a.size() - 1 - e] == b[b.size() - 1 - e]) ++e;
    size_t x = a.size() - i - e, y = b.size() - i - e;
    return (x <= 1 && y <= 1) || (x == 2 && y == 2 && a[i] == b[i + 1] && a[i + 1] == b[i]);
}
static bool like(const wstring& a, const wstring& b) { return near_(a, b) || (a.size() >= 5 && b.size() > a.size() && near_(a, b.substr(0, a.size()))); } // or the beginning of a longer word
static vector<wstring> ways(const wstring& w) { // the word itself, without "the", and what others call the same thing
    static const wchar_t* same[][2] = {{L"taskbar", L"bar"}, {L"شريط", L"بار"}, {L"dark", L"black"}, {L"دارك", L"غامق"}, {L"لايت", L"فاتح"}, {L"ثيم", L"ستايل"}, {L"theme", L"style"},
        {L"فاره", L"ماوس"}, {L"wallpaper", L"خلفيات"}, {L"اذان", L"صلاه"}, {L"azan", L"prayer"}, {L"adhan", L"prayer"}, {L"hotkey", L"shortcut"}, {L"كيبورد", L"اختصار"}, {L"font", L"clock"},
        {L"widget", L"card"}, {L"ويدجت", L"كروت"}, {L"pet", L"character"}, {L"update", L"release"}, {L"تحديث", L"اصدار"}, {L"monitor", L"screen"}, {L"password", L"pin"}, {L"باسورد", L"pin"}, {L"uninstall", L"remove"}};
    vector<wstring> v{w};
    if (w.size() > 4 && starts_with(w, L"ال")) v.push_back(w.substr(2));
    for (size_t i = 0, n = v.size(); i < n; ++i) for (auto& s : same) if (v[i] == s[0]) v.push_back(s[1]);
    return v;
}
void lookup_ready(Lookup& e) {
    e.n1 = ease(e.title), e.n2 = ease(e.other), e.more = ease(e.extra + L" " + e.where + L" " + e.where2), e.little = ease(e.sub + L" " + e.sub2);
}
static float worth(const Lookup& e, const vector<vector<wstring>>& q, const wstring& all, int loose) { // 0: every word as it is, 1: with a mistake in it, 2: some words may be missing
    float sum = 0;
    for (auto& w : q) {
        float best = 0;
        for (size_t i = 0; i < w.size(); ++i) {
            float less = !i || (i == 1 && w[0] == L"ال" + w[1]) ? 1 : .7f; // another word for it
            auto in = [&](const wstring& hay, float start, float some) { int h = holds(hay, w[i]); best = std::max(best, less * (h == 2 ? start : h ? some : 0)); };
            in(e.n1, 100, 55), in(e.n2, 90, 45), in(e.more, 32, 18), in(e.little, 20, 10);
        }
        if (!best && loose && w[0].size() >= 4)
            for (auto* hay : {&e.n1, &e.n2, &e.more}) for (auto& x : split(*hay, L' '))
                for (auto& a : w) if (like(a, x) || (x.size() > 4 && starts_with(x, L"ال") && like(a, x.substr(2)))) best = std::max(best, hay == &e.more ? 15.f : 40.f);
        if (!best && loose < 2) return 0;
        sum += best;
    }
    if (sum <= 0) return 0;
    sum /= q.size();
    if (e.n1 == all || e.n2 == all) sum += 60;
    else if (starts_with(e.n1, all) || starts_with(e.n2, all)) sum += 25;
    return sum + (e.kind == LK_PAGE ? 12 : e.kind == LK_ROW ? 4 : 0) - (e.off ? 8 : 0);
}
vector<int> lookup(const vector<Lookup>& l, const wstring& text) {
    vector<vector<wstring>> q;
    for (auto& w : words_of(text)) if (!w.empty()) q.push_back(ways(w));
    vector<std::pair<float, int>> v;
    if (!q.empty()) for (int loose = 0; loose < (q.size() > 1 ? 3 : 2); ++loose) {
        for (size_t i = 0; i < l.size(); ++i) if (float f = worth(l[i], q, ease(text), loose); f > 0) v.push_back({f, (int)i});
        if (!v.empty()) break;
    }
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first > b.first; });
    vector<int> o;
    for (auto& e : v) { if (o.size() >= 60) break; o.push_back(e.second); }
    return o;
}
bool selftest_lookup() {
    auto e = [](int kind, const wchar_t* a, const wchar_t* b, const wchar_t* sub, const wchar_t* extra, const wchar_t* page) { Lookup x; x.kind = kind, x.title = a, x.other = b, x.sub = sub, x.extra = extra, x.where = page; lookup_ready(x); return x; };
    vector<Lookup> l{e(LK_PAGE, L"الدوك", L"Dock", L"برامجك أسفل الشاشة", L"", L"الدوك"), e(LK_ROW, L"الحجم", L"Size", L"", L"", L"الدوك Dock"), e(LK_ROW, L"إضاءة الليل", L"Night light", L"ألوان أدفى", L"", L"يومك"),
        e(LK_ROW, L"الستايل", L"Style", L"", L"زجاج أسود فاتح نيون", L"المظهر Look"), e(LK_BUTTON, L"أضف اختصار", L"Add a shortcut", L"", L"", L"اللوحات"), e(LK_ROW, L"العصر على المذهب الحنفي", L"Asr by the Hanafi school", L"", L"", L"الصلاة")};
    auto first = [&](const wchar_t* q) { auto v = lookup(l, q); return v.empty() ? -1 : v[0]; };
    bool ok = first(L"دوك") == 0 && first(L"الدوك") == 0 && first(L"DOCK") == 0 && first(L"حجم الدوك") == 1 && first(L"dock size") == 1 && first(L"اضاءه") == 2 && first(L"night") == 2 && first(L"ليل") == 2;
    ok &= first(L"نيون") == 3 && first(L"theme") == 3 && first(L"hotkey") == 4 && first(L"hanfi") == 5 && first(L"nihgt") == 2 && first(L"  ") == -1 && first(L"") == -1 && first(L"!!") == -1 && first(L"zzzzzz") == -1 && first(L"dock zzzzzz") == 0 && first(L"shrotcu") == 4;
    ok &= first(wstring(5000, L'x').c_str()) == -1 && lookup({}, L"a").empty() && near_(L"abcd", L"abdc") && near_(L"abc", L"abcd") && !near_(L"abcd", L"dcba") && near_(L"", L"a");
    return ok;
}
