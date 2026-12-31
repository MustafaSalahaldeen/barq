// "5 kg", "30 inch to cm", "100 f", "5 كيلو", "30 انش كم سم": units, for the search in Start.
#include "core.h"

enum { LEN, WEIGHT, TEMP, VOL, SPEED, DATA, RATE };
struct Unit {
    const wchar_t* id;
    int kind;
    double k, add;       // times k, plus add, is the first unit of its kind
    const wchar_t *en, *arb;
    const wchar_t* also; // how people write it: small letters, the Arabic ones without hamza and dots (see norm() in panels.cpp)
    const wchar_t* to;   // what is shown when nobody says into what
    bool shy = false;    // only after a number that is followed by a target: "5k" is rarely Kelvin
};
static const Unit units[] = {
    {L"m", LEN, 1, 0, L"m", L"متر", L"m,meter,meters,metre,metres,م,متر,امتار,مترات", L"ft,in"},
    {L"cm", LEN, .01, 0, L"cm", L"سم", L"cm,cms,centimeter,centimeters,centimetre,centimetres,سم,سنتي,سنتيمتر,سنتمتر,سانتي", L"in,ft"},
    {L"mm", LEN, .001, 0, L"mm", L"ملم", L"mm,millimeter,millimeters,millimetre,millimetres,ملم,مم,ميلي,ملي,مليمتر,ميليمتر", L"cm,in"},
    {L"km", LEN, 1000, 0, L"km", L"كم", L"km,kms,kilometer,kilometers,kilometre,kilometres,كم,كيلومتر,كيلو متر,كيلومترات", L"mi,m"},
    {L"in", LEN, .0254, 0, L"in", L"إنش", L"in,inch,inches,\",″,”,انش,انشات,بوصه,بوصات,انج", L"cm"},
    {L"ft", LEN, .3048, 0, L"ft", L"قدم", L"ft,foot,feet,قدم,اقدام,فوت", L"cm,m"},
    {L"yd", LEN, .9144, 0, L"yd", L"ياردة", L"yd,yds,yard,yards,يارد,يارده,ياردات", L"m"},
    {L"mi", LEN, 1609.344, 0, L"mi", L"ميل", L"mi,mile,miles,ميل,اميال", L"km"},
    {L"nmi", LEN, 1852, 0, L"nmi", L"ميل بحري", L"nmi,nautical mile,nautical miles,ميل بحري", L"km"},
    {L"kg", WEIGHT, 1, 0, L"kg", L"كغم", L"kg,kgs,kilo,kilos,kilogram,kilograms,كغ,كغم,كجم,كيلو,كيلوغرام,كيلوجرام,كيلو غرام,كيلو جرام", L"lb,g"},
    {L"g", WEIGHT, .001, 0, L"g", L"غم", L"g,gr,gram,grams,غ,غم,جم,غرام,جرام,غرامات,جرامات", L"oz,kg"},
    {L"mg", WEIGHT, 1e-6, 0, L"mg", L"ملغم", L"mg,milligram,milligrams,ملغ,ملغم,مليغرام,ميليغرام,ملليجرام", L"g"},
    {L"t", WEIGHT, 1000, 0, L"t", L"طن", L"t,ton,tons,tonne,tonnes,طن,اطنان", L"kg,lb"},
    {L"lb", WEIGHT, .45359237, 0, L"lb", L"باوند", L"lb,lbs,pound,pounds,باوند,باوندات,رطل", L"kg,g"},
    {L"oz", WEIGHT, .028349523125, 0, L"oz", L"أونصة", L"oz,ounce,ounces,اونصه,اونصات,اونس", L"g"},
    {L"st", WEIGHT, 6.35029318, 0, L"st", L"ستون", L"st,stone,stones,ستون", L"kg"},
    {L"c", TEMP, 1, 0, L"°C", L"°م", L"c,°c,celsius,centigrade,degrees c,degrees celsius,°م,مئويه,مئوي,درجه مئويه,سيليزيوس,سلسيوس", L"f"},
    {L"f", TEMP, 5 / 9., -160 / 9., L"°F", L"°ف", L"f,°f,fahrenheit,degrees f,degrees fahrenheit,ف,°ف,فهرنهايت,درجه فهرنهايت,درجه فهرنهايتيه", L"c"},
    {L"k", TEMP, 1, -273.15, L"K", L"كلفن", L"kelvin,كلفن,كالفن", L"c"},
    {L"k", TEMP, 1, -273.15, L"K", L"كلفن", L"k", L"c", true},
    {L"l", VOL, 1, 0, L"L", L"لتر", L"l,lt,ltr,liter,liters,litre,litres,لتر,ليتر,لترات", L"gal,ml"},
    {L"ml", VOL, .001, 0, L"ml", L"مل", L"ml,milliliter,milliliters,millilitre,millilitres,مل,ملل,مليلتر,ميليلتر", L"floz,l"},
    {L"m3", VOL, 1000, 0, L"m³", L"م³", L"m3,m³,cubic meter,cubic meters,متر مكعب,م3,م³", L"l"},
    {L"gal", VOL, 3.785411784, 0, L"gal", L"غالون", L"gal,gallon,gallons,غالون,جالون,غالونات", L"l"},
    {L"qt", VOL, .946352946, 0, L"qt", L"كوارت", L"qt,quart,quarts,كوارت", L"l"},
    {L"pt", VOL, .473176473, 0, L"pt", L"باينت", L"pt,pint,pints,باينت", L"ml"},
    {L"cup", VOL, .2365882365, 0, L"cups", L"كوب", L"cup,cups,كوب,كاسه,اكواب", L"ml"},
    {L"floz", VOL, .0295735295625, 0, L"fl oz", L"أونصة سائلة", L"floz,fl oz,fluid ounce,fluid ounces,اونصه سائله", L"ml"},
    {L"tbsp", VOL, .01478676478125, 0, L"tbsp", L"ملعقة كبيرة", L"tbsp,tablespoon,tablespoons,ملعقه كبيره,ملاعق كبيره", L"ml"},
    {L"tsp", VOL, .00492892159375, 0, L"tsp", L"ملعقة صغيرة", L"tsp,teaspoon,teaspoons,ملعقه صغيره,ملاعق صغيره", L"ml"},
    {L"kmh", SPEED, 1, 0, L"km/h", L"كم/س", L"km/h,kmh,kph,kmph,كم/س,كم/ساعه,كم بالساعه,كيلو بالساعه,كيلومتر بالساعه", L"mph,ms"},
    {L"mph", SPEED, 1.609344, 0, L"mph", L"ميل/س", L"mph,mi/h,miles per hour,ميل/س,ميل/ساعه,ميل بالساعه", L"kmh"},
    {L"ms", SPEED, 3.6, 0, L"m/s", L"م/ث", L"m/s,mps,meters per second,م/ث,م/ثانيه,متر بالثانيه", L"kmh"},
    {L"kn", SPEED, 1.852, 0, L"kn", L"عقدة", L"kn,knot,knots,عقده,عقد", L"kmh"},
    {L"fts", SPEED, 1.09728, 0, L"ft/s", L"قدم/ث", L"ft/s,fps,قدم/ث", L"ms"},
    {L"b", DATA, 1, 0, L"bytes", L"بايت", L"b,byte,bytes,بايت", L"kb"},
    {L"kb", DATA, 1e3, 0, L"KB", L"KB", L"kb,kilobyte,kilobytes,كيلوبايت,كيلو بايت", L"mb"},
    {L"mb", DATA, 1e6, 0, L"MB", L"MB", L"mb,meg,megabyte,megabytes,ميغا,ميجا,ميغابايت,ميجابايت,ميجا بايت", L"gb,mib"},
    {L"gb", DATA, 1e9, 0, L"GB", L"GB", L"gb,gig,gigs,gigabyte,gigabytes,غيغا,جيجا,غيغابايت,جيجابايت,جيجا بايت", L"mb,gib"},
    {L"tb", DATA, 1e12, 0, L"TB", L"TB", L"tb,terabyte,terabytes,تيرا,تيرابايت,تيرا بايت", L"gb,gib"},
    {L"kib", DATA, 1024, 0, L"KiB", L"KiB", L"kib,kibibyte", L"kb"},
    {L"mib", DATA, 1048576, 0, L"MiB", L"MiB", L"mib,mebibyte", L"mb"},
    {L"gib", DATA, 1073741824., 0, L"GiB", L"GiB", L"gib,gibibyte", L"gb"},
    {L"tib", DATA, 1099511627776., 0, L"TiB", L"TiB", L"tib,tebibyte", L"tb"},
    {L"mbps", RATE, 1, 0, L"Mbps", L"Mbps", L"mbps,mbit/s,mbit,megabit,megabits,ميجابت,ميغابت", L"mbs"},
    {L"gbps", RATE, 1000, 0, L"Gbps", L"Gbps", L"gbps,gbit/s,gbit,gigabit,جيجابت,غيغابت", L"mbs"},
    {L"kbps", RATE, .001, 0, L"Kbps", L"Kbps", L"kbps,kbit/s,kbit", L"kbs"},
    {L"mbs", RATE, 8, 0, L"MB/s", L"MB/s", L"mb/s,ميجا بالثانيه,ميغا بالثانيه", L"mbps"},
    {L"kbs", RATE, .008, 0, L"KB/s", L"KB/s", L"kb/s", L"mbps"},
};
static const Unit* unit_by(const wstring& w, bool shy) { // the whole of it
    if (w.empty()) return nullptr;
    for (auto& u : units) if (!u.shy || shy) for (auto& a : split(u.also, L',')) if (a == w) return &u;
    return nullptr;
}
static const Unit* unit_id(const wstring& w) {
    for (auto& u : units) if (w == u.id) return &u;
    return nullptr;
}
static bool number(const wstring& s, size_t& i, double& v) { // 1,000.5 and ١٢٫٥ as well
    wstring n;
    size_t p = i, comma = 0, after = 0;
    if (p < s.size() && (s[p] == L'-' || s[p] == L'+')) n += s[p++];
    size_t from = n.size();
    bool dot = false;
    for (; p < s.size(); ++p) {
        wchar_t c = s[p];
        if (c >= 0x660 && c <= 0x669) c = L'0' + (c - 0x660);
        if (c >= 0x6f0 && c <= 0x6f9) c = L'0' + (c - 0x6f0);
        if (c >= L'0' && c <= L'9') n += c, after += comma != 0;
        else if ((c == L'.' || c == 0x66b) && !dot) n += L'.', dot = true;
        else if ((c == L',' || c == 0x66c) && !dot && n.size() > from && (!comma || after == 3)) ++comma, after = 0, n += L',';
        else break;
    }
    if (n.size() == from || n == L"." || n.back() == L',') return false;
    if (comma == 1 && !dot && after != 3) n[n.find(L',')] = L'.'; // 2,5
    std::erase(n, L',');
    wchar_t* e;
    v = wcstod(n.c_str(), &e), i = p;
    return !*e;
}
bool units_number(const wstring& s, size_t& i, double& v) { return number(s, i, v); }
wstring unit_number(double v) {
    double a = std::abs(v);
    if (a && (a >= 1e15 || a < 1e-9)) return fmt(L"%.5g", v);
    int d = a >= 1000 ? 1 : a >= 1 || !a ? 3 : std::min(12, 3 - (int)std::floor(std::log10(a)));
    wstring s = fmt(L"%.*f", d, v);
    if (s.find(L'.') != wstring::npos) { while (s.back() == L'0') s.pop_back(); if (s.back() == L'.') s.pop_back(); }
    return s == L"-0" ? L"0" : s;
}
vector<UnitHit> units_find(const wstring& q) { // q as norm() makes it
    vector<UnitHit> o;
    wstring s = trim(q);
    for (const wchar_t* ask : {L"كم في ", L"كم ", L"how much is ", L"convert ", L"حول "}) // "how many cm are 30 inches" is left to the web
        if (s.rfind(ask, 0) == 0) { s = trim(s.substr(wcslen(ask))); break; }
    while (!s.empty() && (s.back() == L'?' || s.back() == L'؟' || s.back() == L'=')) s.pop_back(), s = trim(s);
    size_t i = 0;
    double v = 0;
    if (!number(s, i, v)) return o;
    s = trim(s.substr(i));
    if (s.empty()) return o;
    for (size_t n; (n = s.find(L"  ")) != wstring::npos;) s.erase(n, 1);
    const Unit *from = unit_by(s, false), *to = nullptr;
    if (!from) // "inch to cm", "انش كم سم", "انش للسم"
        for (size_t c = s.size(); c-- > 1 && !to;) {
            if (s[c] != L' ' && s[c] != L'=' && s[c] != L'>') continue;
            wstring a = trim(s.substr(0, c)), b = trim(s.substr(c + 1));
            while (!a.empty() && (a.back() == L'=' || a.back() == L'-' || a.back() == L'>')) a.pop_back(), a = trim(a);
            const Unit* f = unit_by(a, true);
            if (!f) continue;
            vector<wstring> ways{b};
            for (const wchar_t* w : {L"to ", L"in ", L"into ", L"as ", L"= ", L"> ", L"-> ", L"الى ", L"ل ", L"كم ", L"ب ", L"بال ", L"في "}) if (b.rfind(w, 0) == 0) ways.push_back(trim(b.substr(wcslen(w))));
            for (const wchar_t* w : {L"لل", L"بال", L"ال", L"ل", L"ب"}) for (size_t k = 0, all = ways.size(); k < all; ++k) if (ways[k].rfind(w, 0) == 0) ways.push_back(ways[k].substr(wcslen(w)));
            for (auto& w : ways) if (const Unit* t = unit_by(w, true); t && t->kind == f->kind) { from = f, to = t; break; }
        }
    if (!from || (from->kind != TEMP && v < 0)) return o;
    double base = v * from->k + from->add;
    if (from->kind == TEMP && base < -273.15 - 1e-9) return o;
    vector<const Unit*> goals;
    if (to) goals = {to};
    else for (auto& w : split(from->to, L',')) goals.push_back(unit_id(w));
    for (auto* t : goals) o.push_back({unit_number((base - t->add) / t->k) + L" " + T(t->en, t->arb), unit_number(v) + L" " + T(from->en, from->arb)});
    return o;
}

bool selftest_units() {
    bool was = ar, ok = true;
    for (auto& u : units) for (auto& w : split(u.to, L',')) ok &= unit_id(w) && unit_id(w)->kind == u.kind;
    auto is = [&](const wchar_t* q, const wchar_t* want) {
        auto v = units_find(q);
        bool good = want ? !v.empty() && v[0].out == want : v.empty();
#ifdef BARQ_PROF
        if (!good) OutputDebugStringW(q);
#endif
        ok &= good;
    };
    ar = false;
    is(L"5 kg", L"11.023 lb"), is(L"5kg", L"11.023 lb"), is(L"30 inch to cm", L"76.2 cm"), is(L"30 in in cm", L"76.2 cm"), is(L"100 f", L"37.778 °C"), is(L"-40 c", L"-40 °F");
    is(L"37,5 °c", L"99.5 °F"), is(L"1,000 m to km", L"1 km"), is(L"1 mm to km", L"0.000001 km"), is(L"100 km/h", L"62.137 mph"), is(L"1 tb in gib", L"931.323 GiB"), is(L"100 mbps", L"12.5 MB/s"), is(L"2 l = ml", L"2000 ml"), is(L"300 k to c", L"26.85 °C");
    is(L"7 zip", nullptr), is(L"5", nullptr), is(L"5k", nullptr), is(L"5 kg to cm", nullptr), is(L"kg", nullptr), is(L"-5 kg", nullptr), is(L"-300 c", nullptr), is(L"3d viewer", nullptr), is(L"", nullptr), is(L"1.2.3 m", nullptr);
    ar = true;
    is(L"5 كيلو", L"11.023 باوند"), is(L"30 انش", L"76.2 سم"), is(L"٣٠ انش كم سم", L"76.2 سم"), is(L"30 انش للسم", L"76.2 سم"), is(L"30 ميل كم", L"48.28 كم"), is(L"100 فهرنهايت", L"37.778 °م"), is(L"١٢٫٥ متر الى سم", L"1250 سم"), is(L"كم 5 قدم بالمتر", L"1.524 متر"), is(L"3 كيلو متر", L"1.864 ميل"), is(L"80 كيلو بالساعه", L"49.71 ميل/س");
    ar = was;
    return ok;
}
