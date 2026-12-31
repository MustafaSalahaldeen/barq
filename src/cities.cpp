// What time it is in other cities. Windows knows the zones and when their summer time begins; which city
// lies in which zone stands here, so nothing is asked from the internet.
#include "core.h"

namespace { struct Town { const wchar_t *id, *en, *arb, *also, *zone; }; } // also: other names it is found by
static const Town all_[] = {
    {L"amman", L"Amman", L"عمّان", L"jordan الأردن", L"Jordan Standard Time"}, {L"irbid", L"Irbid", L"إربد", L"jordan الأردن", L"Jordan Standard Time"},
    {L"aqaba", L"Aqaba", L"العقبة", L"jordan الأردن", L"Jordan Standard Time"}, {L"jerusalem", L"Jerusalem", L"القدس", L"palestine فلسطين al quds", L"West Bank Standard Time"},
    {L"gaza", L"Gaza", L"غزة", L"palestine فلسطين", L"West Bank Standard Time"}, {L"ramallah", L"Ramallah", L"رام الله", L"palestine فلسطين", L"West Bank Standard Time"},
    {L"damascus", L"Damascus", L"دمشق", L"syria سوريا الشام", L"Syria Standard Time"}, {L"beirut", L"Beirut", L"بيروت", L"lebanon لبنان", L"Middle East Standard Time"},
    {L"baghdad", L"Baghdad", L"بغداد", L"iraq العراق", L"Arabic Standard Time"}, {L"mecca", L"Mecca", L"مكة", L"makkah saudi السعودية", L"Arab Standard Time"},
    {L"medina", L"Medina", L"المدينة المنورة", L"madinah saudi السعودية", L"Arab Standard Time"}, {L"riyadh", L"Riyadh", L"الرياض", L"saudi السعودية", L"Arab Standard Time"},
    {L"jeddah", L"Jeddah", L"جدة", L"saudi السعودية", L"Arab Standard Time"}, {L"kuwait", L"Kuwait City", L"الكويت", L"", L"Arab Standard Time"},
    {L"doha", L"Doha", L"الدوحة", L"qatar قطر", L"Arab Standard Time"}, {L"manama", L"Manama", L"المنامة", L"bahrain البحرين", L"Arab Standard Time"},
    {L"dubai", L"Dubai", L"دبي", L"emirates uae الإمارات", L"Arabian Standard Time"}, {L"abudhabi", L"Abu Dhabi", L"أبو ظبي", L"emirates uae الإمارات", L"Arabian Standard Time"},
    {L"muscat", L"Muscat", L"مسقط", L"oman عمان", L"Arabian Standard Time"}, {L"sanaa", L"Sanaa", L"صنعاء", L"yemen اليمن", L"Arab Standard Time"},
    {L"cairo", L"Cairo", L"القاهرة", L"egypt مصر", L"Egypt Standard Time"}, {L"khartoum", L"Khartoum", L"الخرطوم", L"sudan السودان", L"Sudan Standard Time"},
    {L"tripoli", L"Tripoli", L"طرابلس", L"libya ليبيا", L"Libya Standard Time"}, {L"tunis", L"Tunis", L"تونس", L"tunisia", L"W. Central Africa Standard Time"},
    {L"algiers", L"Algiers", L"الجزائر", L"algeria", L"W. Central Africa Standard Time"}, {L"casablanca", L"Casablanca", L"الدار البيضاء", L"morocco rabat المغرب الرباط", L"Morocco Standard Time"},
    {L"istanbul", L"Istanbul", L"إسطنبول", L"turkey ankara تركيا أنقرة", L"Turkey Standard Time"}, {L"tehran", L"Tehran", L"طهران", L"iran إيران", L"Iran Standard Time"},
    {L"london", L"London", L"لندن", L"england uk britain بريطانيا", L"GMT Standard Time"}, {L"dublin", L"Dublin", L"دبلن", L"ireland إيرلندا", L"GMT Standard Time"},
    {L"lisbon", L"Lisbon", L"لشبونة", L"portugal البرتغال", L"GMT Standard Time"}, {L"paris", L"Paris", L"باريس", L"france فرنسا", L"Romance Standard Time"},
    {L"madrid", L"Madrid", L"مدريد", L"spain barcelona إسبانيا برشلونة", L"Romance Standard Time"}, {L"berlin", L"Berlin", L"برلين", L"germany munich ألمانيا ميونخ", L"W. Europe Standard Time"},
    {L"vienna", L"Vienna", L"فيينا", L"austria النمسا", L"W. Europe Standard Time"}, {L"rome", L"Rome", L"روما", L"italy milan إيطاليا ميلانو", L"W. Europe Standard Time"},
    {L"amsterdam", L"Amsterdam", L"أمستردام", L"netherlands holland هولندا", L"W. Europe Standard Time"}, {L"brussels", L"Brussels", L"بروكسل", L"belgium بلجيكا", L"Romance Standard Time"},
    {L"zurich", L"Zurich", L"زيورخ", L"switzerland geneva سويسرا جنيف", L"W. Europe Standard Time"}, {L"stockholm", L"Stockholm", L"ستوكهولم", L"sweden السويد", L"W. Europe Standard Time"},
    {L"oslo", L"Oslo", L"أوسلو", L"norway النرويج", L"W. Europe Standard Time"}, {L"copenhagen", L"Copenhagen", L"كوبنهاغن", L"denmark الدنمارك", L"Romance Standard Time"},
    {L"athens", L"Athens", L"أثينا", L"greece اليونان", L"GTB Standard Time"}, {L"warsaw", L"Warsaw", L"وارسو", L"poland بولندا", L"Central European Standard Time"},
    {L"kyiv", L"Kyiv", L"كييف", L"ukraine kiev أوكرانيا", L"FLE Standard Time"}, {L"moscow", L"Moscow", L"موسكو", L"russia روسيا", L"Russian Standard Time"},
    {L"karachi", L"Karachi", L"كراتشي", L"pakistan islamabad باكستان", L"Pakistan Standard Time"}, {L"delhi", L"New Delhi", L"نيودلهي", L"india mumbai الهند مومباي", L"India Standard Time"},
    {L"dhaka", L"Dhaka", L"دكا", L"bangladesh بنغلادش", L"Bangladesh Standard Time"}, {L"bangkok", L"Bangkok", L"بانكوك", L"thailand تايلاند", L"SE Asia Standard Time"},
    {L"jakarta", L"Jakarta", L"جاكرتا", L"indonesia إندونيسيا", L"SE Asia Standard Time"}, {L"kualalumpur", L"Kuala Lumpur", L"كوالالمبور", L"malaysia ماليزيا", L"Singapore Standard Time"},
    {L"singapore", L"Singapore", L"سنغافورة", L"", L"Singapore Standard Time"}, {L"hongkong", L"Hong Kong", L"هونغ كونغ", L"", L"China Standard Time"},
    {L"beijing", L"Beijing", L"بكين", L"china shanghai الصين شنغهاي", L"China Standard Time"}, {L"seoul", L"Seoul", L"سيول", L"korea كوريا", L"Korea Standard Time"},
    {L"tokyo", L"Tokyo", L"طوكيو", L"japan اليابان", L"Tokyo Standard Time"}, {L"sydney", L"Sydney", L"سيدني", L"australia melbourne أستراليا ملبورن", L"AUS Eastern Standard Time"},
    {L"auckland", L"Auckland", L"أوكلاند", L"new zealand نيوزيلندا", L"New Zealand Standard Time"}, {L"newyork", L"New York", L"نيويورك", L"usa washington boston أمريكا واشنطن", L"Eastern Standard Time"},
    {L"miami", L"Miami", L"ميامي", L"usa florida أمريكا", L"Eastern Standard Time"}, {L"toronto", L"Toronto", L"تورنتو", L"canada montreal كندا مونتريال", L"Eastern Standard Time"},
    {L"chicago", L"Chicago", L"شيكاغو", L"usa houston dallas أمريكا هيوستن دالاس", L"Central Standard Time"}, {L"denver", L"Denver", L"دنفر", L"usa أمريكا", L"Mountain Standard Time"},
    {L"losangeles", L"Los Angeles", L"لوس أنجلوس", L"usa san francisco california أمريكا كاليفورنيا", L"Pacific Standard Time"}, {L"vancouver", L"Vancouver", L"فانكوفر", L"canada كندا", L"Pacific Standard Time"},
    {L"mexico", L"Mexico City", L"مكسيكو سيتي", L"المكسيك", L"Central Standard Time (Mexico)"}, {L"saopaulo", L"São Paulo", L"ساو باولو", L"brazil sao paulo البرازيل", L"E. South America Standard Time"},
    {L"buenosaires", L"Buenos Aires", L"بوينس آيرس", L"argentina الأرجنتين", L"Argentina Standard Time"}, {L"lagos", L"Lagos", L"لاغوس", L"nigeria نيجيريا", L"W. Central Africa Standard Time"},
    {L"nairobi", L"Nairobi", L"نيروبي", L"kenya كينيا", L"E. Africa Standard Time"}, {L"johannesburg", L"Johannesburg", L"جوهانسبرغ", L"south africa جنوب أفريقيا", L"South Africa Standard Time"},
};
static const Town* city(const wstring& i) { for (auto& c : all_) if (i == c.id) return &c; return nullptr; }

static const DYNAMIC_TIME_ZONE_INFORMATION* zone(const wchar_t* key) {
    static std::map<wstring, DYNAMIC_TIME_ZONE_INFORMATION> z;
    if (z.empty()) {
        DYNAMIC_TIME_ZONE_INFORMATION d;
        for (DWORD i = 0; EnumDynamicTimeZoneInformation(i, &d) == ERROR_SUCCESS; ++i) z[d.TimeZoneKeyName] = d;
    }
    auto i = z.find(key);
    return i == z.end() ? nullptr : &i->second;
}
static bool there(const Town& c, const SYSTEMTIME& utc, SYSTEMTIME& t) { auto* z = zone(c.zone); return z && SystemTimeToTzSpecificLocalTimeEx(z, &utc, &t); }
static int apart(const SYSTEMTIME& a, const SYSTEMTIME& b) { // minutes from a to b
    FILETIME x, y;
    SystemTimeToFileTime(&a, &x), SystemTimeToFileTime(&b, &y);
    auto n = [](FILETIME f) { return (long long)((ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime); };
    return (int)std::lround((n(y) - n(x)) / 600000000.0);
}
static wstring apart_text(int m) { // "2 h ahead"
    if (!m) return T(L"the same time as here", L"نفس الوقت هون");
    int h = std::abs(m) / 60, r = std::abs(m) % 60;
    wstring n = r ? fmt(L"%d:%02d", h, r) : std::to_wstring(h);
    if (!ar) return n + (m > 0 ? L" h ahead" : L" h behind");
    wstring w = r ? n + L" ساعة" : h == 1 ? L"ساعة" : h == 2 ? L"ساعتين" : n + (h <= 10 ? L" ساعات" : L" ساعة");
    return (m > 0 ? L"أسبق منا بـ " : L"متأخرة عنا بـ ") + w;
}
static wstring day_word(const SYSTEMTIME& here, const SYSTEMTIME& t) {
    SYSTEMTIME a = here, b = t;
    a.wHour = b.wHour = 12, a.wMinute = b.wMinute = a.wSecond = b.wSecond = a.wMilliseconds = b.wMilliseconds = 0;
    int d = apart(a, b);
    return d > 0 ? T(L"tomorrow", L"بكرة") : d < 0 ? T(L"yesterday", L"مبارح") : T(L"today", L"اليوم");
}
static vector<wstring> mine() { vector<wstring> v; for (auto& i : cfg.list("city.list", L"", L',')) if (city(trim(i))) v.push_back(trim(i)); return v; }
static void mine_set(const vector<wstring>& v) { cfg.setlist("city.list", v, L','), cards_tick(true); }
static vector<const Town*> find(const wstring& q) {
    vector<const Town*> a, b, c;
    wstring n = norm(trim(q));
    if (n.empty()) return a;
    for (auto& x : all_) {
        wstring e = norm(x.en), r = norm(x.arb), o = L" " + norm(x.also);
        if (!e.rfind(n, 0) || !r.rfind(n, 0) || !r.rfind(L"ال" + n, 0)) a.push_back(&x);
        else if (o.find(L" " + n) != wstring::npos || o.find(L" ال" + n) != wstring::npos) b.push_back(&x);
        else if (e.find(n) != wstring::npos || r.find(n) != wstring::npos) c.push_back(&x);
    }
    a.insert(a.end(), b.begin(), b.end()), a.insert(a.end(), c.begin(), c.end());
    return a;
}

// ================================================================ the third page of "barq:clock"
static void row_of(Surface& u, Rc r, const Town& c, const SYSTEMTIME& utc, float room) { // one city; room: what is kept free at its end
    SYSTEMTIME t, here;
    SystemTimeToTzSpecificLocalTime(nullptr, &utc, &here);
    if (!there(c, utc, t)) { u.text(T(c.en, c.arb), {r.x + 56, r.y, r.w - 60, r.h}, 14, th.text, LEFT, 600); return; }
    bool day = t.wHour >= 6 && t.wHour < 18;
    Rc g{r.x + 12, r.cy() - 16, 32, 32};
    u.fill(g, 16, day ? rgb(0xffc44d, .24f) : rgb(0x6f7dff, .24f)), u.glyph(day ? 0xE706 : 0xE708, g, 14, day ? rgb(th.light ? 0xc98500 : 0xffc44d) : rgb(th.light ? 0x5a62d8 : 0xa9b2ff));
    u.text(T(c.en, c.arb), {r.x + 56, r.cy() - 20, r.w - 170 - room, 21}, 14.5f, th.text, LEFT, 650);
    u.text(day_word(here, t) + L"  ·  " + apart_text(apart(here, t)), {r.x + 56, r.cy() + 1, r.w - 156 - room, 18}, 12, th.dim);
    u.text(clock_text(t.wHour * 60 + t.wMinute), {r.r() - room - 116, r.y, 104, r.h - 1}, 22, th.text, RIGHT, 650);
}
static SYSTEMTIME utc_() { SYSTEMTIME t; GetSystemTime(&t); if (demo) t = {2027, 1, 1, 4, 13, 40, 0, 0}; return t; }
void cities_paint(Surface& u, Rc r, Edit& q, float& scroll, float& most) {
    u.field(id("cityq"), {r.x, r.y, r.w, 42}, q, T(L"A city, in English or Arabic", L"مدينة، بالعربي أو بالإنجليزي"), 0xE721);
    Rc l{r.x, r.y + 52, r.w, r.h - 52};
    auto have = mine();
    auto hits = find(q.t);
    bool look = !trim(q.t).empty();
    size_t n = look ? hits.size() : have.size();
    if (!n) {
        u.glyph(look ? 0xE721 : 0xE774, {l.x, l.cy() - 60, l.w, 40}, 30, th.dim);
        u.text(look ? T(L"This city is not on Barq's list. A large one in the same country has the same time", L"هاي المدينة مش بقائمة برق. جرّب مدينة كبيرة بنفس البلد، الوقت نفسه") : T(L"Type the name of a city above. It then stays here", L"اكتب اسم مدينة فوق، وبتضل هون"), {l.x + 60, l.cy() - 8, l.w - 120, 60}, 13.5f, th.dim, CENTER, 500, TF_WRAP | TF_TOP);
        most = scroll = 0;
        return;
    }
    const float H = 62;
    most = std::max(0.f, n * H - l.h), scroll = std::min(scroll, most);
    float at = u.to(id("cityy"), scroll, 24), y = l.y - at;
    SYSTEMTIME now = utc_();
    u.clip(l);
    size_t from = u.hits.size();
    for (size_t i = 0; i < n; ++i, y += H) {
        if (y > l.b() || y < l.y - H) continue;
        const Town& c = look ? *hits[i] : *city(have[i]);
        wstring k = c.id;
        Rc b{l.x, y, l.w, H - 6};
        uint64_t h = idw("city", k);
        bool on = std::find(have.begin(), have.end(), k) != have.end();
        u.fill(b, 14 * th.radius, mix(th.fill, th.fill2, look ? u.hov(h) * .8f : 0));
        if (look) {
            row_of(u, b, c, now, 40), u.glyph(on ? 0xE73E : 0xE710, {b.r() - 42, b.y, 32, b.h}, 14, on ? th.accent : th.dim);
            u.hit(h, b, [k, &q](const Ev&) { auto v = mine(); auto p = std::find(v.begin(), v.end(), k); if (p == v.end()) v.push_back(k); else v.erase(p); mine_set(v), q.put(L""); });
        } else {
            row_of(u, b, c, now, 78);
            if (i) u.iconbtn(h + 1, {b.r() - 76, b.cy() - 16, 32, 32}, 0xE70E, [i] { auto v = mine(); if (i && i < v.size()) std::swap(v[i], v[i - 1]), mine_set(v); }, T(L"Further up", L"لفوق"), 11);
            u.iconbtn(h + 2, {b.r() - 42, b.cy() - 16, 32, 32}, 0xE711, [k] { auto v = mine(); std::erase(v, k), mine_set(v); }, T(L"Remove", L"إزالة"), 11);
        }
    }
    u.trim_hits(from, l), u.unclip();
}

// ================================================================ the card
bool cities_size(const wstring& k, SIZE& z) { return k == L"cities" ? z = {340, 46 + 52 * std::clamp((int)mine().size(), 2, 8)}, true : false; }
bool cities_card(Surface& u, const wstring& k, Rc r) {
    if (k != L"cities") return false;
    auto v = mine();
    u.glyph(0xE774, {r.x + 18, r.y + 9, 20, 24}, 14, th.accent), u.text(T(L"Around the world", L"حول العالم"), {r.x + 44, r.y + 9, r.w - 60, 24}, 13, th.dim, LEFT, 600);
    if (v.empty()) { u.text(T(L"Click to choose cities", L"اكبس لتختار مدن"), {r.x + 20, r.y + 40, r.w - 40, r.h - 56}, 14.5f, th.dim, CENTER, 500); return true; }
    SYSTEMTIME now = utc_();
    for (size_t i = 0; i < v.size() && i < 8; ++i) row_of(u, {r.x + 6, r.y + 35 + i * 52.f, r.w - 12, 52}, *city(v[i]), now, 0);
    return true;
}

bool selftest_cities() {
    bool ok = std::size(all_) >= 60;
    SYSTEMTIME u{2027, 1, 0, 15, 12, 0}, t;
    std::map<wstring, int> once;
    for (auto& c : all_) if (!there(c, u, t) || once[c.id]++) printf("  no zone: %ls\n", c.en), ok = false;
    auto at = [&](const wchar_t* i, SYSTEMTIME x) { return there(*city(i), x, t) ? t.wDay * 10000 + t.wHour * 100 + t.wMinute : -1; };
    ok &= at(L"amman", u) == 151500 && at(L"london", u) == 151200 && at(L"newyork", u) == 150700 && at(L"tokyo", u) == 152100 && at(L"delhi", u) == 151730 && at(L"auckland", u) == 160100;
    ok &= at(L"amman", {2027, 7, 0, 15, 12, 0}) == 151500 && at(L"london", {2027, 7, 0, 15, 12, 0}) == 151300 && at(L"newyork", {2027, 7, 0, 15, 12, 0}) == 150800 && at(L"sydney", {2027, 7, 0, 15, 12, 0}) == 152200;
    ok &= at(L"newyork", {2027, 3, 0, 14, 6, 59}) == 140159 && at(L"newyork", {2027, 3, 0, 14, 7, 0}) == 140300; // the night in which summer time begins
    auto first = [](const wchar_t* q, const wchar_t* i) { auto v = find(q); return !v.empty() && wstring(v[0]->id) == i; };
    ok &= first(L"لندن", L"london") && first(L"new y", L"newyork") && first(L"القاهره", L"cairo") && first(L"قاهرة", L"cairo") && first(L"عمان", L"amman") && first(L"اسطنبول", L"istanbul") && first(L"اليابان", L"tokyo") && first(L"makkah", L"mecca") && find(L"xyz").empty() && find(L"  ").empty();
    return ok;
}
