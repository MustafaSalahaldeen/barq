// "50 دولار", "20 usd to jod": currencies, for the search in Start. The rates come once a day from open.er-api.com, as one
// table that is the same for everybody: what is typed never leaves the PC. Off until somebody switches it on.
#include "core.h"
#include <unknwn.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <ctime>
namespace js = winrt::Windows::Data::Json;

namespace { struct Cur { const wchar_t *id, *en, *arb, *also; }; } // also: as norm() writes it
static const Cur curs[] = {
    {L"JOD", L"Jordanian dinar", L"دينار أردني", L"jod,jd,jds,dinar,dinars,دينار,دنانير,دينار اردني,اردني"},
    {L"USD", L"US dollar", L"دولار أمريكي", L"usd,$,us$,dollar,dollars,bucks,دولار,دولارات,دولار امريكي"},
    {L"EUR", L"Euro", L"يورو", L"eur,€,euro,euros,يورو,اورو"},
    {L"SAR", L"Saudi riyal", L"ريال سعودي", L"sar,riyal,riyals,ريال,ريالات,ريال سعودي,سعودي"},
    {L"AED", L"UAE dirham", L"درهم إماراتي", L"aed,dhs,dirham,dirhams,درهم,دراهم,درهم اماراتي,اماراتي"},
    {L"ILS", L"Israeli shekel", L"شيكل", L"ils,nis,₪,shekel,shekels,شيكل,شيقل,شواكل"},
    {L"EGP", L"Egyptian pound", L"جنيه مصري", L"egp,جنيه,جنيهات,جنيه مصري,مصري"},
    {L"TRY", L"Turkish lira", L"ليرة تركية", L"₺,tl,lira,ليره,ليرات,ليره تركيه,ليره تركي,تركي"},
    {L"GBP", L"British pound", L"جنيه إسترليني", L"gbp,£,sterling,british pound,british pounds,استرليني,جنيه استرليني,باوند استرليني"},
    {L"KWD", L"Kuwaiti dinar", L"دينار كويتي", L"kwd,دينار كويتي,كويتي"},
    {L"QAR", L"Qatari riyal", L"ريال قطري", L"qar,ريال قطري,قطري"},
    {L"BHD", L"Bahraini dinar", L"دينار بحريني", L"bhd,دينار بحريني,بحريني"},
    {L"OMR", L"Omani rial", L"ريال عماني", L"omr,ريال عماني,عماني"},
    {L"IQD", L"Iraqi dinar", L"دينار عراقي", L"iqd,دينار عراقي,عراقي"},
    {L"SYP", L"Syrian pound", L"ليرة سورية", L"syp,ليره سوريه,ليره سوري,سوري"},
    {L"LBP", L"Lebanese pound", L"ليرة لبنانية", L"lbp,ليره لبنانيه,ليره لبناني,لبناني"},
    {L"MAD", L"Moroccan dirham", L"درهم مغربي", L"درهم مغربي,مغربي"},
    {L"TND", L"Tunisian dinar", L"دينار تونسي", L"tnd,دينار تونسي,تونسي"},
    {L"DZD", L"Algerian dinar", L"دينار جزائري", L"dzd,دينار جزائري,جزائري"},
    {L"CHF", L"Swiss franc", L"فرنك سويسري", L"chf,franc,francs,فرنك,فرنك سويسري"},
    {L"CAD", L"Canadian dollar", L"دولار كندي", L"cad,ca$,دولار كندي,كندي"},
    {L"AUD", L"Australian dollar", L"دولار أسترالي", L"aud,دولار استرالي,استرالي"},
    {L"JPY", L"Japanese yen", L"ين ياباني", L"jpy,¥,yen,ين,ين ياباني"},
    {L"CNY", L"Chinese yuan", L"يوان صيني", L"cny,rmb,yuan,يوان,يوان صيني"},
    {L"INR", L"Indian rupee", L"روبية هندية", L"inr,₹,rupee,rupees,روبيه,روبيه هنديه"},
    {L"KRW", L"Korean won", L"وون كوري", L"krw,₩,won,وون"}, {L"RUB", L"Russian rouble", L"روبل روسي", L"rub,₽,rouble,ruble,rubles,روبل"},
    {L"SEK", L"Swedish krona", L"كرونة سويدية", L"sek,كرونه,كرونه سويديه"}, {L"BRL", L"Brazilian real", L"ريال برازيلي", L"brl,ريال برازيلي"}, {L"MYR", L"Malaysian ringgit", L"رينغيت ماليزي", L"myr,ringgit,رينغيت,رنجيت"},
};
static std::map<wstring, double> rates;     // how much one dollar is
static long long fetched = 0;               // in seconds
static bool read_ = false, asking = false;
static ULONGLONG again = 0;
static bool on() { return cfg.b("money.on", false); }
static wstring file_() { return data_dir() + L"\\rates.txt"; }
static long long now_s() { return (long long)time(nullptr); }
static wstring home_cur() { return cfg.s("money.home", L"JOD"); }

static bool take(const string& s) { // our own file: "at <seconds>", then "JOD 0.709"
    std::map<wstring, double> m;
    long long at = 0;
    for (auto& l : split(wide(s), L'\n')) {
        size_t p = l.find(L' ');
        if (p == wstring::npos) continue;
        wstring k = l.substr(0, p);
        double v = _wtof(l.c_str() + p);
        if (k == L"at") at = _wtoi64(l.c_str() + p);
        else if (k.size() == 3 && v > 0 && std::isfinite(v)) m[k] = v;
    }
    if (m.size() < 20 || m.find(L"JOD") == m.end() || std::abs(m[L"USD"] - 1) > 1e-6) return false;
    rates = m, fetched = std::min(at, now_s());
    return true;
}
static void load() { if (!read_) read_ = true, take(read_file(file_())); }
static string answer(const string& s) { // what the site says, as our file
    string o;
    try {
        auto j = js::JsonObject::Parse(wide(s));
        if (j.GetNamedString(L"result", L"") != L"success" || j.GetNamedString(L"base_code", L"") != L"USD") return "";
        o = "at " + std::to_string(now_s()) + "\n";
        for (auto const& k : j.GetNamedObject(L"rates")) {
            wstring n{k.Key()};
            if (n.size() == 3 && k.Value().ValueType() == js::JsonValueType::Number) o += utf8(n + fmt(L" %.10g\n", k.Value().GetNumber()));
        }
    } catch (...) { return ""; }
    return o;
}
static void fetch() {
    if (asking || demo) return;
    asking = true, again = GetTickCount64() + 3600000; // it did not work: in an hour
    bg([] {
        string o = answer(http_get(L"https://open.er-api.com/v6/latest/USD"));
        ui([o] { asking = false; if (on() && take(o)) write_file(file_(), o); settings_touch(), panels_touch(); });
    });
}
void money_tick(bool locked) {
    if (locked || play.on || !on() || GetTickCount64() < again) return;
    static ULONGLONG look = 0;
    if (GetTickCount64() < look) return;
    look = GetTickCount64() + 60000, load();
    if (now_s() - fetched > 24 * 3600) fetch();
}
void money_changed() {
    if (!on()) { rates.clear(), read_ = false, fetched = 0; return; }
    load();
    if (now_s() - fetched > 24 * 3600) fetch();
}

// ================================================================ what was typed
static const Cur* by_id(const wstring& i) { for (auto& c : curs) if (i == c.id) return &c; return nullptr; }
static wstring cur_name(const wstring& i) { auto* c = by_id(i); return c ? T(c->en, c->arb) : i; }
static wstring which(const wstring& w, bool sure) { // sure: the other side is a currency as well, so any code will do
    if (w.empty()) return L"";
    wstring h = home_cur();
    auto dinar = [&](std::initializer_list<const wchar_t*> l) { for (auto* k : l) if (h == k) return true; return false; };
    if ((w == L"دينار" || w == L"دنانير" || w == L"dinar" || w == L"dinars") && dinar({L"KWD", L"BHD", L"IQD", L"TND", L"DZD"})) return h; // one's own
    if ((w == L"ليره" || w == L"ليرات" || w == L"lira") && dinar({L"JOD", L"SYP", L"LBP"})) return h; // in Jordan that is the dinar
    if ((w == L"ريال" || w == L"ريالات" || w == L"riyal") && dinar({L"QAR", L"OMR"})) return h;
    if ((w == L"درهم" || w == L"دراهم" || w == L"dirham") && h == L"MAD") return h;
    for (auto& c : curs) for (auto& a : split(c.also, L',')) if (a == w) return c.id;
    if (w.size() == 3 && std::all_of(w.begin(), w.end(), [](wchar_t c) { return c >= L'a' && c <= L'z'; })) {
        wstring u;
        for (wchar_t c : w) u += (wchar_t)(c - 32);
        if (sure && (by_id(u) || rates.count(u))) return u;
    }
    return L"";
}
bool units_number(const wstring& s, size_t& i, double& v);
wstring unit_number(double v);
static bool parse(const wstring& typed, double& v, wstring& from, wstring& to) {
    wstring s = trim(typed);
    for (const wchar_t* a : {L"كم ", L"قديش ", L"how much is ", L"convert ", L"حول "}) if (s.rfind(a, 0) == 0) { s = trim(s.substr(wcslen(a))); break; }
    while (!s.empty() && (s.back() == L'?' || s.back() == L'؟' || s.back() == L'=')) s.pop_back(), s = trim(s);
    wstring sign;
    if (!s.empty() && wcschr(L"$€£¥₪₺₹₩₽", s[0])) sign = s.substr(0, 1), s = trim(s.substr(1)); // $50
    size_t i = 0;
    bool num = units_number(s, i, v);
    if (!num) v = 1, i = 0;
    if (v < 0 || v > 1e15) return false;
    s = trim(s.substr(i));
    if (!sign.empty()) s = s.empty() ? sign : sign + L" " + s;
    for (size_t n; (n = s.find(L"  ")) != wstring::npos;) s.erase(n, 1);
    from = which(s, false), to = L"";
    if (!from.empty()) return num; // "dinar" alone is just a word
    for (size_t c = s.size(); c-- > 1;) {
        if (s[c] != L' ' && s[c] != L'=' && s[c] != L'>') continue;
        wstring a = trim(s.substr(0, c)), b = trim(s.substr(c + 1));
        while (!a.empty() && wcschr(L"=->", a.back())) a.pop_back(), a = trim(a);
        for (const wchar_t* w : {L" to", L" in", L" كم", L" الى", L" ب"}) if (a.ends_with(w)) { a = trim(a.substr(0, a.size() - wcslen(w))); break; }
        wstring f = which(a, true);
        if (f.empty()) continue;
        vector<wstring> ways{b};
        for (const wchar_t* w : {L"to ", L"in ", L"into ", L"الى ", L"ل ", L"كم ", L"ب "}) if (b.rfind(w, 0) == 0) ways.push_back(trim(b.substr(wcslen(w))));
        for (size_t k = 0, all = ways.size(); k < all; ++k) for (const wchar_t* w : {L"لل", L"بال", L"ال", L"ل", L"ب"}) if (ways[k].rfind(w, 0) == 0) ways.push_back(ways[k].substr(wcslen(w)));
        for (size_t k = 0, all = ways.size(); k < all; ++k) if (size_t p = ways[k].find(L" ال"); p != wstring::npos) ways.push_back(ways[k].substr(0, p + 1) + ways[k].substr(p + 3)); // بالدينار الاردني
        for (auto& w : ways) if (wstring t = which(w, true); !t.empty() && t != f) return from = f, to = t, true;
    }
    return false;
}
static wstring amount(double v) {
    if (v && v < .1) return unit_number(v);
    wstring s = fmt(L"%.2f", v);
    if (s.ends_with(L".00")) s.resize(s.size() - 3);
    size_t dot = s.find(L'.');
    for (int p = (int)(dot == wstring::npos ? s.size() : dot) - 3; p > 0; p -= 3) s.insert(p, 1, L',');
    return s;
}
bool money_typed(const wstring& q, MoneyHit& o) {
    double v;
    wstring a, b;
    if (on()) load();
    if (!parse(q, v, a, b)) return false;
    if (b.empty()) b = a != home_cur() ? home_cur() : cfg.s("money.second", L"USD");
    if (a == b) b = a == L"USD" ? L"EUR" : L"USD";
    o.in = amount(v) + L" " + cur_name(a);
    if (!on()) { o.ask = true, o.out = T(L"Currency rates are switched off", L"أسعار العملات مطفية"), o.sub = T(L"Enter: where they are switched on", L"Enter: لوين بتتشغّل"); return true; }
    if (!rates.count(a) || !rates.count(b)) {
        if (asking || rates.empty()) { o.ask = true, o.out = T(L"The rates are on their way", L"الأسعار بالطريق"), o.sub = o.in; return true; }
        return false;
    }
    o.out = amount(v * rates[b] / rates[a]) + L" " + cur_name(b);
    long long days = (now_s() - fetched) / 86400;
    o.sub = days < 2 ? wstring(T(L"rate of today", L"سعر اليوم")) : fmt(T(L"rate from %d days ago", L"سعر قبل %d يوم"), (int)days);
    return true;
}
static void choose(const char* key) {
    vector<std::pair<int, wstring>> v;
    int n = 0;
    for (auto& c : curs) v.push_back({++n, wstring(T(c.en, c.arb)) + L"  ·  " + c.id});
    POINT p;
    GetCursorPos(&p);
    if (int r = popup(host, p, v)) cfg.set(key, wstring(curs[r - 1].id));
}
void money_rows(Surface& u, Rows& s) {
    s.head(T(L"Currencies in Start", L"العملات بقائمة ابدأ"));
    s.sw(T(L"Currency rates", L"أسعار العملات"), T(L"Type \"50 usd\" or \"20 dinar to euro\" in Start. The table of rates comes once a day; what you type stays here.", L"اكتب \"50 دولار\" أو \"20 دينار باليورو\" بقائمة ابدأ. جدول الأسعار بينزل مرة باليوم، واللي بتكتبه ما بيطلع من جهازك."), "money.on", false);
    if (!on()) return;
    for (int i = 0; i < 2; ++i) {
        const char* k = i ? "money.second" : "money.home";
        wstring n = cur_name(i ? cfg.s(k, L"USD") : home_cur());
        Rc r = s.row(i ? T(L"And from yours into", L"ومن عملتك لـ") : T(L"Your currency", L"عملتك"), i ? L"" : T(L"Everything is turned into it when you do not say into what", L"كل إشي بيتحوّل إلها إذا ما حكيت لإيش"), 58, 240);
        float w = std::min(220.f, u.tw(n, 13, 600) + 36);
        u.button(id("mon", i), {r.r() - w - 12, r.cy() - 17, w, 34}, 0, n, [k] { choose(k); });
    }
    wstring when = asking ? T(L"They are on their way", L"بالطريق") : rates.empty() ? T(L"None yet", L"لسا ما في") : fmt(T(L"%d currencies, %d hours old", L"\u200F%d عملة، من %d ساعة"), (int)rates.size(), (int)((now_s() - fetched) / 3600));
    Rc r = s.row(T(L"Rates", L"الأسعار"), when, 58, 150);
    u.button(id("monnow"), {r.r() - 126, r.cy() - 17, 114, 34}, 0, T(L"Fetch now", L"جيبهم هسا"), [] { if (now_s() - fetched > 600) fetch(); });
    u.text(T(L"Rates By Exchange Rate API (exchangerate-api.com). Rates of the banks and exchange offices differ a little.", L"الأسعار من Exchange Rate API (exchangerate-api.com). سعر البنك أو الصراف بيختلف شوي."), {s.x + 4, s.y, s.w - 8, 38}, 12.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP), s.y += 42;
}

bool selftest_money() {
    auto keep = cfg.v;
    auto was = rates;
    auto at = fetched;
    bool l = ar, r = read_, ok = true;
    cfg.v.erase("money.home"), cfg.v.erase("money.second");
    ok &= answer("{}").empty() && answer("no").empty() && answer("{\"result\":\"error\"}").empty() && !take("") && !take("at 5\nUSD 1\nJOD 0.7\n");
    string js_ = "{\"result\":\"success\",\"base_code\":\"USD\",\"rates\":{\"USD\":1,\"JOD\":0.709,\"EUR\":0.8,\"SAR\":3.75,\"ALL\":84,\"KWD\":0.307,\"TRY\":40,\"X\":3,\"BAD\":-1";
    for (int i = 0; i < 20; ++i) js_ += ",\"Q" + string(1, 'A' + i) + "Z\":2";
    ok &= take(answer(js_ + "}}")) && rates.size() == 27 && !rates.count(L"X") && !rates.count(L"BAD");
    read_ = true, ar = false;
    MoneyHit h;
    auto is = [&](const wchar_t* q, const wchar_t* want) { h = {}; bool y = money_typed(q, h); ok &= want ? y && h.out == want : !y; };
    cfg.v["money.on"] = L"0", ok &= money_typed(L"50 usd", h) && h.ask;
    cfg.v["money.on"] = L"1", read_ = true;
    is(L"50 دولار", L"35.45 Jordanian dinar"), is(L"50 دولار بالدينار", L"35.45 Jordanian dinar"), is(L"$50", L"35.45 Jordanian dinar"), is(L"50$ to eur", L"40 Euro"), is(L"100 jod", L"141.04 US dollar"), is(L"usd to jod", L"0.71 Jordanian dinar");
    is(L"10 ليرات", L"14.10 US dollar"), is(L"1000000 usd", L"709,000 Jordanian dinar"), is(L"10 دينار كويتي للدولار", L"32.57 US dollar"), is(L"5 all to usd", L"0.05952 US dollar"), is(L"100 ريال كم دولار", L"26.67 US dollar"), is(L"20 دولار بالدينار الاردني", L"14.18 Jordanian dinar");
    is(L"دينار", nullptr), is(L"5 kg", nullptr), is(L"3 all", nullptr), is(L"-5 usd", nullptr), is(L"top 10", nullptr), is(L"", nullptr), is(L"$", nullptr), is(L"50", nullptr), is(L"dollar shave club", nullptr), is(L"5 usd to kg", nullptr);
    cfg.v = keep, rates = was, fetched = at, ar = l, read_ = r;
    return ok;
}
