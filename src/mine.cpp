// Cards of one's own: lines made of blocks (text, clock, weather, a button, a picture...), put together in a window with a live
// picture of the card. Each card is one small readable file in the folder "cards", which can be given to others.
// Such a file can say what a card looks like and nothing else: it is read strictly, with limits; it can not reach the internet or
// other computers; and a button that came with a file does nothing before somebody has seen its full target here and allowed it.
#include "filewin.h"
#include <commdlg.h>
#include <set>

enum { TEXT_, CLOCK, DAY_, CPU, RAM, DISK, BATTERY, NET, WEATHER, PRAYER, COUNT, BUTTON, PICTURE, BAR, KINDS };
struct What { const wchar_t *id, *en, *arb; wchar_t icon; float size, lo, hi; };
static const What whats[KINDS] = {
    {L"text", L"Text", L"نص", 0xE8D2, 15, 9, 72}, {L"clock", L"Clock", L"ساعة", 0xE823, 46, 12, 110}, {L"date", L"Date", L"تاريخ", 0xE787, 15, 9, 60},
    {L"cpu", L"CPU", L"المعالج", 0xE950, 14, 9, 60}, {L"ram", L"Memory", L"الرام", 0xE9D9, 14, 9, 60}, {L"disk", L"Disk", L"القرص", 0xEDA2, 14, 9, 60},
    {L"battery", L"Battery", L"البطارية", 0xE83F, 14, 9, 60}, {L"network", L"Network", L"الشبكة", 0xE968, 14, 9, 60}, {L"weather", L"Weather", L"الطقس", 0xE706, 18, 9, 60},
    {L"prayer", L"Next prayer", L"الصلاة الجاية", 0xE823, 15, 9, 60}, {L"countdown", L"Countdown", L"عدّاد أيام", 0xE916, 15, 9, 60}, {L"button", L"Button", L"زر", 0xE8A7, 13.5f, 11, 24},
    {L"picture", L"Picture", L"صورة", 0xEB9F, 110, 24, 300}, {L"bar", L"Bar", L"شريط", 0xE9D2, 8, 4, 30},
};
static const wchar_t* const bars_[] = {L"cpu", L"ram", L"disk", L"battery", L"day", L"prayer"};
static const unsigned NONE = 0xff000000;
struct Block { int kind = 0; wstring v, name, args; float size = 15; unsigned col = NONE; bool bold = false, dim = false, bare = false; bool operator==(const Block&) const = default; };
struct Line { int align = CENTER; vector<Block> b; bool operator==(const Line&) const = default; };
struct Mine { wstring title; int width = 320; unsigned back = NONE, ink = NONE; vector<Line> lines; bool operator==(const Mine&) const = default; };
static const size_t MOST_LINES = 12, MOST_BLOCKS = 6, MOST_CARDS = 24;
static const float PAD = 16, GAP = 4, HIGHEST = 440;

static float block_h(const Block& b) { return b.kind == BUTTON ? b.size * 2.7f : b.kind == PICTURE ? b.size : b.kind == BAR ? b.size + 8 : std::ceil(b.size * 1.42f); }
static float line_h(const Line& l) { float h = 0; for (auto& b : l.b) h = std::max(h, block_h(b)); return l.b.empty() ? 14.f : h; }
static float high(const Mine& m) { float h = 8 + 2 * PAD + (m.title.empty() ? 0 : 30); for (auto& l : m.lines) h += line_h(l) + GAP; return std::max(64.f, h - GAP); }

// ================================================================ what a file may say
static bool plain(const wstring& s, size_t most) { // no signs that are not seen: they could make a target look like another one
    if (s.size() > most) return false;
    for (wchar_t c : s) if (c < 32 || c == 0x7f || (c >= 0x80 && c < 0xa0) || c == 0x61C || (c >= 0x200B && c <= 0x200F) || (c >= 0x2028 && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F) || c == 0xFEFF || c == 0xFFFD) return false;
    return true;
}
static bool local_path(const wstring& p) { // C:\..., never another computer
    if (p.size() < 4 || !iswalpha(p[0]) || p[0] > 'z' || p[1] != L':' || p[2] != L'\\' || p[3] == L'\\' || p.find(L'/') != wstring::npos || p.find(L"\\\\") != wstring::npos || p.find(L"..") != wstring::npos) return false;
    return p.find_first_of(L"*?\"<>|:", 2) == wstring::npos;
}
static bool target_ok(const wstring& t) {
    if (t.empty() || !plain(t, 400)) return false;
    auto from = [&](const wchar_t* s) { return t.rfind(s, 0) == 0; };
    auto rest = [&](size_t n, const wchar_t* also) { return t.size() > n && std::all_of(t.begin() + n, t.end(), [&](wchar_t c) { return (c < 128 && iswalnum(c)) || wcschr(also, c); }); };
    if (from(L"https://") || from(L"http://")) return t.size() > 10 && t.find_first_of(L" \"<>\\^`{}|") == wstring::npos;
    if (from(L"barq:")) return t.find_first_of(L"\"<>|") == wstring::npos && !from(L"barq:picture:");
    if (from(L"steam://rungameid/")) return std::all_of(t.begin() + 18, t.end(), [](wchar_t c) { return c >= '0' && c <= '9'; }) && t.size() > 18;
    if (t.size() > 1 && t[1] == L':') return local_path(t);
    return t[0] != L'\\' && t.find(L"..") == wstring::npos && rest(0, L"._-!{}\\ ()+&"); // the name Windows has for an installed program
}
static bool colour(const wstring& s, unsigned& c) {
    if (s.size() != 7 || s[0] != L'#' || !std::all_of(s.begin() + 1, s.end(), [](wchar_t x) { return x < 128 && iswxdigit(x); })) return false;
    c = (unsigned)wcstoul(s.c_str() + 1, nullptr, 16);
    return true;
}
static bool number(const wstring& s, float lo, float hi, float& f) {
    if (s.empty() || s.size() > 6 || !std::all_of(s.begin(), s.end(), [](wchar_t c) { return (c >= '0' && c <= '9') || c == '.'; })) return false;
    f = (float)_wtof(s.c_str());
    return f >= lo && f <= hi;
}
static bool day_read(const wstring& s, SYSTEMTIME& d) { // 2027-03-01
    if (s.size() != 10 || s[4] != L'-' || s[7] != L'-') return false;
    for (int i : {0, 1, 2, 3, 5, 6, 8, 9}) if (s[i] < '0' || s[i] > '9') return false;
    d = {(WORD)_wtoi(s.c_str()), (WORD)_wtoi(s.c_str() + 5), 0, (WORD)_wtoi(s.c_str() + 8)};
    FILETIME f;
    return d.wYear >= 2000 && d.wYear < 2200 && SystemTimeToFileTime(&d, &f);
}
static bool value_ok(const Block& b) {
    switch (b.kind) {
    case TEXT_: return plain(b.v, 200);
    case CLOCK: return b.v.empty() || b.v == L"HH:mm" || b.v == L"h:mm" || b.v == L"HH:mm:ss" || b.v == L"h:mm:ss";
    case DAY_: return b.v.size() <= 40 && std::all_of(b.v.begin(), b.v.end(), [](wchar_t c) { return wcschr(L"dMy /.,-\u060C", c); });
    case DISK: return b.v.empty() || (b.v.size() == 1 && b.v[0] >= 'A' && b.v[0] <= 'Z');
    case COUNT: { SYSTEMTIME d; return day_read(b.v, d); }
    case BUTTON: return b.v.empty() || target_ok(b.v);
    case PICTURE: return b.v.empty() || (plain(b.v, 400) && local_path(b.v));
    case BAR: return std::any_of(std::begin(bars_), std::end(bars_), [&](auto* x) { return b.v == x; });
    }
    return b.v.empty();
}
static bool card_read(const string& bytes, Mine& m, int& bad) { // bad: the line that is not understood
    m = {}, bad = 1;
    if (bytes.empty() || bytes.size() > 32768) return false;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), (int)bytes.size(), nullptr, 0)) return false;
    auto v = split(wide(bytes), L'\n');
    int n = 0;
    std::set<wstring> seen; // each may be said once
    for (auto& raw_ : v) {
        bad = ++n;
        wstring l = raw_;
        if (n == 1 && !l.empty() && l[0] == 0xFEFF) l.erase(0, 1);
        if (!l.empty() && l.back() == L'\r') l.pop_back();
        size_t a = l.find_first_not_of(L' ');
        l = a == wstring::npos ? L"" : l.substr(a);
        if (n == 1) { if (l != L"barq card 1") return false; continue; }
        if (l.empty()) continue;
        if (!plain(l, 460)) return false;
        size_t p = l.find(L' ');
        wstring w = l.substr(0, p), x = p == wstring::npos ? L"" : l.substr(p + 1);
        float f = 0;
        bool top = m.lines.empty();
        Block* b = top || m.lines.back().b.empty() ? nullptr : &m.lines.back().b.back();
        if (w == L"line") {
            if (m.lines.size() >= MOST_LINES || (x != L"" && x != L"start" && x != L"center" && x != L"end")) return false;
            m.lines.push_back({x == L"start" ? LEFT : x == L"end" ? RIGHT : CENTER, {}}), seen.clear();
            continue;
        }
        int k = 0;
        while (k < KINDS && w != whats[k].id) ++k;
        if (k < KINDS) {
            if (top || m.lines.back().b.size() >= MOST_BLOCKS) return false;
            Block q;
            q.kind = k, q.v = x, q.size = whats[k].size;
            if (!value_ok(q)) return false;
            m.lines.back().b.push_back(q), seen.clear();
            continue;
        }
        if (!seen.insert(w).second) return false;
        if (top) {
            if (w == L"title" && x.size() <= 60) m.title = x;
            else if (w == L"width" && number(x, 160, 420, f)) m.width = (int)f;
            else if (w == L"back" && colour(x, m.back)) {}
            else if (w == L"ink" && colour(x, m.ink)) {}
            else return false;
        } else if (!b) return false;
        else if (w == L"size" && number(x, whats[b->kind].lo, whats[b->kind].hi, f)) b->size = f;
        else if (w == L"color" && colour(x, b->col)) {}
        else if (w == L"bold" && x.empty()) b->bold = true;
        else if (w == L"dim" && x.empty()) b->dim = true;
        else if (w == L"bare" && x.empty()) b->bare = true;
        else if (w == L"name" && x.size() <= 60) b->name = x;
        else if (w == L"args" && b->kind == BUTTON && x.size() <= 400) b->args = x;
        else return false;
    }
    return high(m) <= HIGHEST;
}
static string card_write(const Mine& m) {
    wstring o = L"barq card 1\n";
    if (!m.title.empty()) o += L"title " + m.title + L"\n";
    o += fmt(L"width %d\n", m.width);
    if (m.back != NONE) o += fmt(L"back #%06x\n", m.back);
    if (m.ink != NONE) o += fmt(L"ink #%06x\n", m.ink);
    for (auto& l : m.lines) {
        o += wstring(L"\nline ") + (l.align == LEFT ? L"start" : l.align == RIGHT ? L"end" : L"center") + L"\n";
        for (auto& b : l.b) {
            o += wstring(L" ") + whats[b.kind].id + (b.v.empty() ? L"" : L" " + b.v) + L"\n";
            if (!b.name.empty()) o += L"  name " + b.name + L"\n";
            if (!b.args.empty()) o += L"  args " + b.args + L"\n";
            if (b.size != whats[b.kind].size) o += L"  size " + fmt(b.size == std::floor(b.size) ? L"%.0f" : L"%.1f", b.size) + L"\n";
            if (b.col != NONE) o += fmt(L"  color #%06x\n", b.col);
            for (auto& [on, w] : {std::pair{b.bold, L"bold"}, {b.dim, L"dim"}, {b.bare, L"bare"}}) if (on) o += wstring(L"  ") + w + L"\n";
        }
    }
    return utf8(o);
}
static wstring clean(wstring s, size_t most) { std::erase_if(s, [](wchar_t c) { return !plain(wstring(1, c), 1); }); return trim(s.substr(0, most)); } // what is typed or pasted

// ================================================================ the cards there are
static std::map<int, Mine> all;
static bool loaded = false;
static wstring dir_() { return data_dir() + L"\\cards"; }
static wstring path_(int n) { return dir_() + fmt(L"\\%d.barqcard", n); }
static std::map<int, Mine>& cards_() {
    if (!loaded && !demo) {
        loaded = true;
        for (int i = 1; i <= 99 && all.size() < MOST_CARDS; ++i) if (PathFileExistsW(path_(i).c_str())) { Mine m; int bad; if (card_read(read_file(path_(i)), m, bad)) all[i] = m; }
    }
    return all;
}
static int num_of(const wstring& k) { return k.size() > 4 && k.size() < 7 && k.rfind(L"mine", 0) == 0 && iswdigit(k[4]) ? _wtoi(k.c_str() + 4) : 0; }
static Mine* mine_of(const wstring& k) { int n = num_of(k); if (!n) return nullptr; auto i = cards_().find(n); return i == all.end() ? nullptr : &i->second; }
static wstring mine_name(int n, const Mine& m) {
    if (!m.title.empty()) return m.title;
    for (auto& l : m.lines) for (auto& b : l.b) if (b.kind == TEXT_ && !b.v.empty()) return b.v.substr(0, 30);
    return fmt(T(L"Card %d", L"كرت %d"), n);
}
// What its buttons may open: written down here and never in the card's file, so a file can not bring its own permission along.
static std::set<wstring> allowed;
static bool allowed_read = false;
static wstring allow_line(int n, const Block& b) { return fmt(L"%d\t", n) + b.v + L"\t" + b.args; }
static bool may(int n, const Block& b) {
    if (!allowed_read && !demo) { allowed_read = true; for (auto& l : split(wide(read_file(dir_() + L"\\allowed.txt")), L'\n')) if (!l.empty()) allowed.insert(l); }
    return allowed.count(allow_line(n, b)) > 0;
}
static void allow_save() { string o; for (auto& l : allowed) o += utf8(l) + "\n"; write_file(dir_() + L"\\allowed.txt", o); }
static void allow(int n, const Block& b) { may(n, b), allowed.insert(allow_line(n, b)), allow_save(); }
static void allow_none(int n) { may(n, {}); wstring p = fmt(L"%d\t", n); std::erase_if(allowed, [&](auto& l) { return l.rfind(p, 0) == 0; }), allow_save(); }

struct MineWin;
static void win_touch();
static void changed_(int n, bool size) {
    CreateDirectoryW(dir_().c_str(), nullptr), write_file(path_(n), card_write(all[n]));
    if (size && cfg.s("cards").find(fmt(L"mine%d:", n)) != wstring::npos) cards_build(); else cards_tick(true);
    settings_touch();
}
static int free_() { for (int i = 1; i <= 99; ++i) if (!cards_().count(i)) return cards_().size() < MOST_CARDS ? i : 0; return 0; }

// ================================================================ painting
static std::map<wstring, ComPtr<ID2D1Bitmap>> pics;
static ID2D1Bitmap* pic_of(const wstring& p, int w, int h) {
    wstring k = p + fmt(L"|%dx%d", w, h);
    if (auto i = pics.find(k); i != pics.end()) return i->second.Get();
    if (demo || w < 1 || h < 1 || w > 2000 || h > 2000) return nullptr;
    if (pics.size() > 24) pics.clear();
    pics[k] = nullptr;
    bg([p, k, w, h] {
        vector<uint32_t> px;
        WIN32_FILE_ATTRIBUTE_DATA a;
        UINT t = GetDriveTypeW(p.substr(0, 3).c_str());
        bool ok = (t == DRIVE_FIXED || t == DRIVE_REMOVABLE) && GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a) && !(a.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE)) && !a.nFileSizeHigh && a.nFileSizeLow < (40 << 20) && picture_read(p, w, h, px);
        if (ok) ui([k, w, h, px = std::move(px)] { pics[k] = make_bitmap(px.data(), w, h), cards_tick(true), win_touch(); });
    });
    return nullptr;
}
static int pct_battery() { SYSTEM_POWER_STATUS p; return GetSystemPowerStatus(&p) && !(p.BatteryFlag & 128) && p.BatteryLifePercent <= 100 ? p.BatteryLifePercent : -1; }
static const Disk* disk_of(const wstring& v) { for (auto& d : stats.disks) if (d.letter == (v.empty() ? L'C' : v[0])) return &d; return nullptr; }
static wstring say_(const Block& b) {
    auto with = [&](const wchar_t* def, const wstring& t) { return b.bare ? t : (b.name.empty() ? wstring(def) : b.name) + L"  " + t; };
    const auto& w = whats[b.kind];
    switch (b.kind) {
    case TEXT_: return b.v;
    case CLOCK: {
        if (b.v.empty() || demo) return time_text();
        wchar_t t[32]{};
        GetTimeFormatEx(L"en-US", 0, nullptr, b.v.c_str(), t, 32);
        return t;
    }
    case DAY_: return date_text(b.v.empty() ? (ar ? L"dddd، d MMMM" : L"dddd, d MMMM") : b.v.c_str());
    case CPU: return with(T(w.en, w.arb), ltr(fmt(L"%.0f%%", stats.cpu * 100)));
    case RAM: return with(T(w.en, w.arb), ltr(fmt(L"%.0f%%", stats.ram * 100)));
    case DISK: { auto* d = disk_of(b.v); wstring n = (b.v.empty() ? L"C" : b.v) + L":"; return with(n.c_str(), d ? sz(d->free_) + T(L" free", L" فاضي") : L"\u2013"); }
    case BATTERY: { int p = demo ? 82 : pct_battery(); return with(T(w.en, w.arb), p < 0 ? wstring(T(L"none here", L"ما في")) : ltr(fmt(L"%d%%", p))); }
    case NET: return ltr(L"\u2193 " + size_text(stats.down) + L"/s   \u2191 " + size_text(stats.up) + L"/s");
    case WEATHER: return weather.ok ? ltr(fmt(L"%.0f°", weather.t)) + (b.bare ? L"" : L"  " + weather_text(weather.code)) : L"\u2013";
    case PRAYER: {
        if (!pray_ready()) return T(L"Choose your town in the settings", L"اختار مدينتك من الإعدادات");
        PrayNow p = pray_now();
        return wstring(pray_name(p.next)) + L"  " + clock_text(p.m[p.next]) + (b.bare ? L"" : L"  ·  " + left_text(p.left));
    }
    case COUNT: {
        SYSTEMTIME d, t = today();
        if (!day_read(b.v, d)) return L"\u2013";
        t.wHour = t.wMinute = t.wSecond = t.wMilliseconds = 0;
        FILETIME x, y;
        SystemTimeToFileTime(&d, &x), SystemTimeToFileTime(&t, &y);
        int n = (int)(((long long)((ULONGLONG)x.dwHighDateTime << 32 | x.dwLowDateTime) - (long long)((ULONGLONG)y.dwHighDateTime << 32 | y.dwLowDateTime)) / 864000000000ll);
        return (b.name.empty() ? L"" : b.name + L"  ") + (n >= 0 ? days_text(n) : fmt(T(L"%d days ago", L"قبل %d يوم"), -n));
    }
    case BUTTON: return b.name.empty() ? b.v.empty() ? wstring(T(L"Opens nothing yet", L"لسا ما بيفتح إشي")) : act_name({L"", b.v}) : b.name;
    }
    return L"";
}
static float part_of(const wstring& v) {
    if (v == L"cpu") return stats.cpu;
    if (v == L"ram") return stats.ram;
    if (v == L"disk") { auto* d = disk_of(L""); return d && d->total > 0 ? (float)(1 - d->free_ / d->total) : 0.f; }
    if (v == L"battery") return std::max(0, demo ? 82 : pct_battery()) / 100.f;
    if (v == L"prayer") return pray_ready() ? pray_now().part : 0.f;
    auto t = today();
    return (t.wHour * 60 + t.wMinute) / 1440.f;
}
static void press(int n, const Block& b);
static void mine_paint(Surface& u, int n, const Mine& m, Rc r, const std::function<void(int, int)>& pick, int sl = -1, int sb = -1) { // pick: in the window where it is made
    Col ink = m.ink != NONE ? rgb(m.ink) : th.text;
    if (m.back != NONE) {
        Col c = rgb(m.back, .95f);
        u.fill(r, 26 * th.radius, c);
        if (m.ink == NONE) ink = c.r * .3f + c.g * .59f + c.b * .11f > .55f ? rgb(0x17171c) : rgb(0xf6f6fa);
    }
    float y = r.y + PAD, x0 = r.x + PAD, w = r.w - 2 * PAD;
    if (!m.title.empty()) u.text(m.title, {x0, y, w, 26}, 16, ink, LEFT, 700), y += 30;
    for (int i = 0; i < (int)m.lines.size(); ++i) {
        auto& l = m.lines[i];
        float lh = line_h(l), sum = 0, gaps = std::max(0, (int)l.b.size() - 1) * 10.f;
        int flex = 0;
        vector<float> ws;
        for (auto& b : l.b) {
            float bw = 0;
            if (b.kind == PICTURE || b.kind == BAR) ++flex;
            else bw = std::ceil(u.tw(say_(b), b.size, b.bold ? 700 : b.kind == BUTTON ? 600 : 450)) + 3 + (b.kind == BUTTON ? 46 : b.kind == WEATHER ? b.size * 1.7f : 0);
            ws.push_back(bw), sum += bw;
        }
        float room = w - gaps - flex * 46.f; // what is too wide gives way, the widest first
        for (int turn = 0; turn < 20 && sum > room && !ws.empty(); ++turn) { auto z = std::max_element(ws.begin(), ws.end()); float cut = std::min(sum - room, *z * .5f); *z -= cut, sum -= cut; }
        float rest = flex ? (w - gaps - sum) / flex : 0, x = x0;
        if (!flex) x += l.align == CENTER ? (w - sum - gaps) / 2 : l.align == RIGHT ? w - sum - gaps : 0;
        if (pick && i == sl) u.fill({r.x + 5, y - 2, 3, lh + 4}, 1.5f, th.accent);
        if (pick) u.hit(id("mln", i), {r.x, y - 2, r.w, lh + 4}, [pick, i](const Ev&) { pick(i, -1); });
        for (int j = 0; j < (int)l.b.size(); ++j) {
            auto& b = l.b[j];
            Col c = b.col != NONE ? rgb(b.col) : ink;
            if (b.dim) c = fade(c, .62f);
            float bw = ws[j] ? ws[j] : rest, bh = block_h(b);
            Rc q{x, y + (lh - bh) / 2, bw, bh};
            uint64_t k = id("mbl", i * 16 + j);
            if (b.kind == PICTURE) {
                auto* p = b.v.empty() ? nullptr : pic_of(b.v, (int)(q.w * u.s), (int)(q.h * u.s));
                if (p) u.img(p, q, 14 * th.radius); else u.fill(q, 14 * th.radius, fade(ink, .1f)), u.glyph(0xEB9F, q, 20, fade(ink, .5f));
            } else if (b.kind == BAR) {
                Rc z{q.x, q.y + 4, q.w, b.size};
                float v = std::clamp(part_of(b.v), 0.f, 1.f);
                u.fill(z, b.size / 2, fade(ink, .16f)), u.fill({z.x, z.y, std::max(b.size, z.w * v), z.h}, b.size / 2, b.col != NONE ? c : th.accent);
            } else if (b.kind == BUTTON) {
                bool ok = may(n, b) || demo;
                u.fill(q, 11 * th.radius, b.col != NONE ? rgb(b.col, .85f + .15f * u.hov(k)) : fade(ink, .12f + .08f * u.hov(k)));
                Col t = b.col != NONE ? (c.r * .3f + c.g * .59f + c.b * .11f > .55f ? rgb(0x17171c) : rgb(0xffffff)) : ink;
                Rc ic{q.x + 11, q.cy() - b.size * .65f, b.size * 1.3f, b.size * 1.3f};
                if (b.v.empty()) u.glyph(0xE8A7, ic, b.size, t); else if (ok) act_icon(u, {L"", b.v}, ic, t); else u.glyph(0xE72E, ic, b.size, t);
                u.text(say_(b), {ic.r() + 7, q.y, q.r() - ic.r() - 13, q.h - 1}, b.size, t, LEFT, b.bold ? 700 : 600);
                if (!pick) u.hit(k, q, [n, b](const Ev&) { press(n, b); }, CLICK, ok ? L"" : T(L"Not allowed yet", L"لسا مش مسموح"));
            } else if (b.kind == WEATHER) {
                float e = b.size * 1.6f;
                u.emoji(weather_emoji(weather.code, weather.day), {q.x, q.y - 2, e, q.h + 4}, b.size * 1.05f), u.text(say_(b), {q.x + e, q.y, q.w - e, q.h}, b.size, c, LEFT, b.bold ? 700 : 450);
            } else u.text(say_(b), q, b.size, c, l.b.size() == 1 ? l.align : LEFT, b.bold ? 700 : 450);
            if (pick) {
                if (i == sl && j == sb) u.stroke(q.in(-3, -1), 7, th.accent, 1.6f); else if (float o = u.hov(k); o > .02f) u.stroke(q.in(-3, -1), 7, fade(th.accent, .5f * o), 1);
                u.hit(k, q.in(-2, 0), [pick, i, j](const Ev&) { pick(i, j); });
            }
            x += bw + 10;
        }
        y += lh + GAP;
    }
}
bool mine_size(const wstring& k, SIZE& z) {
    if (!num_of(k)) return false;
    auto* m = mine_of(k);
    z = m ? SIZE{m->width + 8, (LONG)high(*m)} : SIZE{220, 80};
    return true;
}
bool mine_card(Surface& u, const wstring& k, Rc r) {
    if (!num_of(k)) return false;
    if (auto* m = mine_of(k)) mine_paint(u, num_of(k), *m, r, nullptr); else u.text(T(L"This card's file is gone", L"ملف هالكرت مش موجود"), r, 13, th.dim, CENTER);
    return true;
}
bool mine_click(const wstring& k) { return num_of(k) > 0; } // beside its buttons a click does nothing
bool mine_glass(const wstring& k) { auto* m = mine_of(k); return m && m->back != NONE; }
bool mine_second(const wstring& k) {
    auto* m = mine_of(k);
    if (!m) return false;
    bool live = false;
    for (auto& l : m->lines) for (auto& b : l.b) { if (b.kind == CLOCK && b.v.ends_with(L"ss")) return true; live |= (b.kind >= CPU && b.kind <= NET) || (b.kind == BAR && b.v != L"day"); }
    static std::map<wstring, ULONGLONG> at;
    ULONGLONG t = GetTickCount64();
    return live && t - at[k] > 3900 ? at[k] = t, true : false;
}
vector<Kind> mine_kinds() { // for the window where cards are arranged
    static vector<std::pair<wstring, wstring>> keep;
    keep.clear();
    for (auto& [n, m] : cards_()) keep.push_back({fmt(L"mine%d", n), mine_name(n, m)});
    vector<Kind> v;
    for (auto& [i, n] : keep) v.push_back({i.c_str(), n.c_str(), n.c_str(), 0xE70F});
    return v;
}

// ================================================================ the question before a button from a file does anything
static void open_(const Block& b) {
    App a{b.name, b.v, b.args};
    if (b.v.size() > 1 && b.v[1] == L':') a.key = app_key(b.v, b.args);
    if (!only_said(L"open " + b.v + (b.args.empty() ? L"" : L" with " + b.args))) act_go(a);
}
struct AllowWin : WinFrame {
    int n;
    Block b;
    AllowWin(int n_, const Block& b_) : WinFrame(0xE72E, T(L"May this button do that?", L"تسمح لهالزر؟")), n(n_), b(b_) {}
    void closed() override;
    void paint() override {
        Rc r = frame_();
        text(T(L"The button came with a card from a file. It wants to open:", L"الزر إجا مع كرت من ملف. وبده يفتح:"), {r.x, r.y, r.w, 24}, 13.5f, th.text);
        Rc q{r.x, r.y + 32, r.w, r.h - 124};
        const float fs = b.v.size() + b.args.size() > 180 ? 12.f : 13.5f; // all of it has to be seen, or it is no question
        fill(q, 14 * th.radius, th.fill);
        text(ltr(b.v), {q.x + 16, q.y + 12, q.w - 32, b.args.empty() ? q.h - 24 : q.h / 2 - 14}, fs, th.text, LEFT, 600, TF_WRAP | TF_TOP);
        if (!b.args.empty()) text(T(L"with: ", L"مع: ") + ltr(b.args), {q.x + 16, q.y + q.h / 2, q.w - 32, q.h / 2 - 10}, std::min(fs, 12.5f), th.text, LEFT, 400, TF_WRAP | TF_TOP);
        text(T(L"Allow it only if you know what this is. It is asked once for each target.", L"اسمحله بس إذا بتعرف شو هاد. بينسأل مرة وحدة لكل هدف."), {r.x, r.b() - 84, r.w, 24}, 12.5f, th.dim);
        button(id("no"), {r.x, r.b() - 42, 110, 40}, 0, T(L"No", L"لأ"), [this] { hide(true); });
        button(id("yes"), {r.r() - 150, r.b() - 42, 150, 40}, 0xE73E, T(L"Allow it", L"اسمحله"), [this] { allow(n, b), cards_tick(true), win_touch(), hide(true); }, true);
    }
};
static AllowWin* ask_ = nullptr;
void AllowWin::closed() { dead = true; if (ask_ == this) ask_ = nullptr; }
static void ask_for(int n, const Block& b) {
    if (ask_) ask_->hide();
    ask_ = new AllowWin(n, b), ask_->start(560, b.v.size() + b.args.size() > 180 ? 620 : 390, T(L"May this button do that?", L"تسمح لهالزر؟")), ask_->show(true), activate(ask_->h);
}
static void press(int n, const Block& b) { if (b.v.empty()) return; if (may(n, b)) open_(b); else ask_for(n, b); } // allowing and opening are two clicks

// ================================================================ the window where they are made
static const unsigned paints[] = {NONE, 0xf6f6fa, 0x17171c, 0xff6b6b, 0xff9f43, 0xffd95e, 0x5fd38a, 0x4cc3ff, 0x7c8cff, 0xd58cff};
static Mine fresh() {
    Mine m;
    auto b = [](int k, const wchar_t* v = L"") { Block x; x.kind = k, x.v = v, x.size = whats[k].size; return x; };
    m.lines = {{CENTER, {b(CLOCK)}}, {CENTER, {b(DAY_)}}, {CENTER, {b(WEATHER)}}, {CENTER, {b(BAR, L"day")}}};
    m.lines[0].b[0].bold = m.lines[1].b[0].dim = true;
    return m;
}
struct MineWin : WinFrame {
    int n = 0, sl = 0, sb = 0;
    int sure = 0;
    float was_h = 0;
    int was_w = 0;
    Edit title, val, nam;
    wstring says;
    MineWin() : WinFrame(0xE70F, T(L"Cards of your own", L"كروت من تصميمك")) {
        title.changed = [this] { if (auto* m = now()) m->title = clean(title.t, 60), later(); };
        nam.changed = [this] { if (auto* b = blk()) b->name = clean(nam.t, 60), later(); };
        val.changed = [this] {
            auto* b = blk();
            if (!b) return;
            if (b->kind == TEXT_) b->v = clean(val.t, 200), later();
            else if (b->kind == COUNT) { SYSTEMTIME d; if (date_read(val.t, d)) b->v = fmt(L"%04d-%02d-%02d", d.wYear, d.wMonth, d.wDay), later(); }
        };
        if (!cards_().empty()) choose(all.begin()->first);
    }
    void closed() override;
    Mine* now() { auto i = all.find(n); return i == all.end() ? nullptr : &i->second; }
    Block* blk() { auto* m = now(); return m && sl >= 0 && sl < (int)m->lines.size() && sb >= 0 && sb < (int)m->lines[sl].b.size() ? &m->lines[sl].b[sb] : nullptr; }
    void later() { touch(), SetTimer(host, 343, 500, [](HWND h, UINT, UINT_PTR t, DWORD) { KillTimer(h, t), flush(); }); }
    static void flush();
    void choose(int k) { flush(), n = k, sure = 0, says.clear(), scroll = 0, focus = nullptr; if (auto* m = now()) title.put(m->title), was_h = high(*m), was_w = m->width, pick(0, 0); }
    void pick(int l, int b) {
        sl = l, sb = b, focus = nullptr;
        auto* x = blk();
        val.put(x ? x->v : L""), nam.put(x ? x->name : L"");
        touch();
    }
    void make(const Mine& m, bool own) {
        int k = free_();
        if (!k) { says = T(L"These are all the cards there can be", L"هاد أكثر عدد كروت ممكن"); return touch(); }
        flush(), allow_none(k), all[k] = m;
        if (own) for (auto& l : m.lines) for (auto& b : l.b) if (b.kind == BUTTON && !b.v.empty()) allow(k, b);
        changed_(k, false), choose(k);
    }
    void add(int kind) {
        auto* m = now();
        if (!m) return;
        if (m->lines.empty()) m->lines.push_back({});
        sl = std::clamp(sl, 0, (int)m->lines.size() - 1);
        auto was = m->lines;
        if (m->lines[sl].b.size() >= MOST_BLOCKS || ((kind == CLOCK || kind == PICTURE) && !m->lines[sl].b.empty())) { if (m->lines.size() >= MOST_LINES) return full(); m->lines.insert(m->lines.begin() + ++sl, Line{}); }
        Block b;
        b.kind = kind, b.size = whats[kind].size;
        if (kind == TEXT_) b.v = T(L"Text", L"نص");
        if (kind == BAR) b.v = L"cpu";
        if (kind == COUNT) { auto d = day_plus(today(), 30); b.v = fmt(L"%04d-%02d-%02d", d.wYear, d.wMonth, d.wDay); }
        m->lines[sl].b.push_back(b);
        if (high(*m) > HIGHEST) { m->lines = was; return full(); }
        pick(sl, (int)m->lines[sl].b.size() - 1), later();
        if (kind == TEXT_) focus = &val, val.a = 0, val.c = val.t.size();
        if (kind == BUTTON) target();
        if (kind == PICTURE) picture();
    }
    void full() { says = T(L"The card is full", L"الكرت امتلى"), touch(); }
    void target() {
        auto* b = blk();
        if (!b) return;
        act_ask(ASK_WHAT, T(L"What does the button open?", L"شو بيفتح الزر؟"), {}, App{b->name, b->v, b->args}, [n_ = n, l = sl, j = sb](const Combo&, const App& a) {
            if (!win || win->n != n_ || win->sl != l || win->sb != j) return;
            auto* b = win->blk();
            if (!b || b->kind != BUTTON) return;
            if (!target_ok(a.target) || !plain(a.args, 400)) { win->says = T(L"That can not be on a card", L"هاد ما بينحط على كرت"); return win->touch(); }
            b->v = a.target, b->args = a.args, allow(n_, *b); // picked here with their own hands
            if (b->name.empty()) b->name = clean(act_name(a), 60), win->nam.put(b->name);
            win->later();
        });
    }
    void picture() {
        COMDLG_FILTERSPEC f{T(L"Pictures", L"صور"), L"*.png;*.jpg;*.jpeg;*.bmp;*.webp;*.gif"};
        auto v = files_ask(h, true, &f);
        auto* b = blk();
        if (v.empty() || !b || b->kind != PICTURE) return;
        if (!plain(v[0], 400) || !local_path(v[0])) { says = T(L"Only pictures on this PC", L"بس صور موجودة على هالجهاز"); return touch(); }
        b->v = v[0], later();
    }
    void import_() {
        COMDLG_FILTERSPEC f{L"Barq", L"*.barqcard"};
        if (auto v = files_ask(h, true, &f); !v.empty()) take(v[0]);
    }
    void take(const wstring& file) { // looks at it, and runs nothing
        WIN32_FILE_ATTRIBUTE_DATA a;
        Mine m;
        int bad = 1;
        if (!GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &a) || a.nFileSizeHigh || a.nFileSizeLow > 32768 || !card_read(read_file(file), m, bad)) { says = fmt(T(L"This is no card that Barq understands (line %d). Nothing was taken from it", L"هاد مش كرت برق بيفهمه (سطر %d). وما انأخذ منه إشي"), bad); return touch(); }
        make(m, false);
        int k = 0;
        for (auto& l : m.lines) for (auto& b : l.b) k += b.kind == BUTTON && !b.v.empty();
        says = k ? fmt(T(L"Its buttons do nothing until you allow them: %d", L"أزراره ما بتعمل إشي لحد ما تسمحلها: %d"), k) : wstring(T(L"It is here now", L"صار عندك"));
    }
    void share() {
        auto* m = now();
        if (!m) return;
        wchar_t f[MAX_PATH * 2]{};
        wstring nm = mine_name(n, *m);
        for (auto& c : nm) if (c < 32 || wcschr(L"\\/:*?\"<>|.", c)) c = L' ';
        wcsncpy_s(f, trim(nm).c_str(), _TRUNCATE);
        OPENFILENAMEW o{sizeof o, h};
        o.lpstrFilter = L"Barq (*.barqcard)\0*.barqcard\0", o.lpstrFile = f, o.nMaxFile = _countof(f), o.lpstrDefExt = L"barqcard", o.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
        if (GetSaveFileNameW(&o) && write_file(f, card_write(*m))) says = T(L"Saved. It can be given to others", L"انحفظ، وبتقدر تعطيه لغيرك");
        touch();
    }
    void move_(int dx, int dy) {
        auto* m = now();
        if (!blk()) return;
        auto& l = m->lines;
        if (dx && sb + dx >= 0 && sb + dx < (int)l[sl].b.size()) std::swap(l[sl].b[sb], l[sl].b[sb + dx]), sb += dx;
        if (dy) {
            int t = sl + dy;
            if (t < 0 || t >= (int)l.size() || l[t].b.size() >= MOST_BLOCKS) return;
            Block b = l[sl].b[sb];
            auto was = l;
            l[sl].b.erase(l[sl].b.begin() + sb), l[t].b.push_back(b);
            if (high(*m) > HIGHEST) { l = was; return full(); }
            sl = t, sb = (int)l[t].b.size() - 1;
        }
        later();
    }
    void colours(const char* k, float& y, Rc r, const wchar_t* t, unsigned cur, std::function<void(unsigned)> f) {
        text(t, {r.x, y, 104, 28}, 13, th.dim);
        for (int i = 0; i < (int)std::size(paints); ++i) {
            Rc c{r.x + 108 + i * 29.f, y + 3, 22, 22};
            uint64_t q = id(k, i);
            if (paints[i] == NONE) fill(c, 11, th.fill2), line(c.x + 5, c.b() - 5, c.r() - 5, c.y + 5, th.dim, 1.5f); else fill(c, 11, rgb(paints[i]));
            if (paints[i] == cur) stroke(c.in(-3), 14, th.accent, 2); else stroke(c, 11, th.line);
            hit(q, c.in(-3), [this, f, v = paints[i]](const Ev&) { f(v), later(); }, CLICK, paints[i] == NONE ? T(L"As the theme", L"زي الشكل العام") : L"");
        }
        y += 36;
    }
    void head_(float& y, Rc r, const wstring& t) { text(t, {r.x, y, r.w, 24}, 13.5f, th.accent, LEFT, 700), y += 28; }
    void props(Rc r, Mine& m) {
        float y = r.y - to(id("scr"), scroll, 24), y0 = y;
        head_(y, r, T(L"Add", L"أضف"));
        float x = r.x;
        for (int k = 0; k < KINDS; ++k) {
            wstring t = T(whats[k].en, whats[k].arb);
            float w = tw(t, 12.5f, 600) + 40;
            if (x + w > r.r()) x = r.x, y += 36;
            uint64_t q = id("add", k);
            fill({x, y, w, 30}, 15, mix(th.fill, th.fill2, hov(q))), glyph(whats[k].icon, {x + 9, y, 18, 30}, 13, th.accent), text(t, {x + 30, y, w - 34, 29}, 12.5f, th.text, LEFT, 600);
            hit(q, {x, y, w, 30}, [this, k](const Ev&) { add(k); }), x += w + 6;
        }
        y += 44;
        if (auto* b = blk()) {
            head_(y, r, T(whats[b->kind].en, whats[b->kind].arb));
            float bx = r.r() - 5 * 34; // where it goes
            struct { wchar_t g; const wchar_t* t; std::function<void()> f; } bt[] = {
                {(wchar_t)(rtl ? 0xE76C : 0xE76B), T(L"Before the one beside it", L"قبل اللي جنبه"), [this] { move_(-1, 0); }}, {(wchar_t)(rtl ? 0xE76B : 0xE76C), T(L"After it", L"بعده"), [this] { move_(1, 0); }},
                {0xE70E, T(L"To the line above", L"للسطر اللي فوق"), [this] { move_(0, -1); }}, {0xE70D, T(L"To the line below", L"للسطر اللي تحت"), [this] { move_(0, 1); }},
                {0xE74D, T(L"Remove", L"إزالة"), [this] { auto* m = now(); if (blk()) m->lines[sl].b.erase(m->lines[sl].b.begin() + sb), pick(sl, std::max(0, sb - 1)), later(); }}};
            for (int i = 0; i < 5; ++i) iconbtn(id("mv", i), {bx + i * 34, y - 31, 30, 30}, bt[i].g, bt[i].f, bt[i].t, 12);
            auto set = [this](const wchar_t* const* v) { return [this, v](int i) { if (auto* b = blk()) b->v = v[i], later(); }; };
            auto at = [&](const wchar_t* const* v, int c) { for (int i = 0; i < c; ++i) if (b->v == v[i]) return i; return -1; };
            if (b->kind == TEXT_) field(id("val"), {r.x, y, r.w, 38}, val, T(L"What it says", L"شو مكتوب")), y += 46;
            if (b->kind == CLOCK) { static const wchar_t* f[] = {L"", L"HH:mm", L"h:mm", L"HH:mm:ss"}; segs(id("clk"), {r.x, y, r.w, 34}, {T(L"As Barq", L"زي برق"), L"14:09", L"2:09", L"14:09:41"}, at(f, 4), set(f)), y += 42; }
            if (b->kind == DAY_) { static const wchar_t* f[] = {L"", L"dddd", L"d MMMM", L"dd/MM/yyyy"}; segs(id("dat"), {r.x, y, r.w, 34}, {T(L"All of it", L"كامل"), date_text(L"dddd"), date_text(L"d MMMM"), date_text(L"dd/MM/yyyy")}, at(f, 4), set(f)), y += 42; }
            if (b->kind == BAR) { segs(id("bar"), {r.x, y, r.w, 34}, {T(L"CPU", L"المعالج"), T(L"RAM", L"الرام"), T(L"Disk", L"القرص"), T(L"Batt.", L"بطارية"), T(L"Day", L"اليوم"), T(L"Prayer", L"الصلاة")}, at(bars_, 6), set(bars_)), y += 42; }
            if (b->kind == DISK && stats.disks.size() > 1) {
                vector<wstring> l;
                int cur = 0;
                for (auto& d : stats.disks) { if (l.size() > 5) break; if (!b->v.empty() && b->v[0] == d.letter) cur = (int)l.size(); l.push_back(wstring(1, d.letter) + L":"); }
                segs(id("dsk"), {r.x, y, l.size() * 60.f, 34}, l, cur, [this](int i) { if (auto* b = blk(); b && i < (int)stats.disks.size()) b->v = wstring(1, stats.disks[i].letter), later(); }), y += 42;
            }
            if (b->kind == COUNT) field(id("val"), {r.x, y, r.w, 38}, val, T(L"The day: 2027-03-01", L"اليوم: 2027-03-01"), 0xE787), y += 46;
            if (b->kind == PICTURE) { button(id("pic"), {r.x, y, 150, 36}, 0xEB9F, T(L"Choose", L"اختار"), [this] { picture(); }, b->v.empty()), text(b->v.empty() ? wstring() : ltr(name_of(b->v)), {r.x + 160, y, r.w - 160, 36}, 12.5f, th.dim), y += 44; }
            if (b->kind == BUTTON) {
                button(id("tgt"), {r.x, y, 190, 36}, 0xE8A7, T(L"What does it open?", L"شو بيفتح؟"), [this] { target(); }, b->v.empty());
                if (!b->v.empty() && !may(n, *b)) button(id("alw"), {r.x + 198, y, 190, 36}, 0xE72E, T(L"Not allowed yet...", L"لسا مش مسموح..."), [this] { if (auto* b = blk()) ask_for(n, *b); }, true);
                y += 42;
                if (!b->v.empty()) text(ltr(b->v + (b->args.empty() ? L"" : L"  " + b->args)), {r.x + 2, y - 2, r.w - 4, 38}, 11.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP), y += 38;
            }
            if (b->kind != TEXT_ && b->kind != CLOCK && b->kind != DAY_ && b->kind != NET && b->kind != PICTURE && b->kind != BAR && b->kind != WEATHER && b->kind != PRAYER) field(id("nam"), {r.x, y, r.w, 38}, nam, b->kind == COUNT ? T(L"What for: the trip", L"لشو: الرحلة") : T(L"Another name for it", L"اسم ثاني إله")), y += 46;
            auto& w = whats[b->kind];
            text(T(L"Size", L"الحجم"), {r.x, y, 104, 28}, 13, th.dim), text(fmt(L"%.0f", b->size), {r.r() - 44, y, 44, 28}, 13, th.dim, RIGHT, 600);
            slider(id("siz"), {r.x + 108, y + 11, r.w - 108 - 54, 6}, (b->size - w.lo) / (w.hi - w.lo), [this](float v) {
                auto* m = now(); auto* b = blk();
                if (!b) return;
                float was = b->size;
                b->size = std::round(whats[b->kind].lo + v * (whats[b->kind].hi - whats[b->kind].lo));
                if (high(*m) > HIGHEST) b->size = was; else later();
            }), y += 34;
            if (b->kind != PICTURE) colours("bc", y, r, T(L"Colour", L"اللون"), b->col, [this](unsigned c) { if (auto* b = blk()) b->col = c; });
            if (b->kind != PICTURE && b->kind != BAR) {
                text(T(L"Bold", L"عريض"), {r.x, y, 104, 28}, 13, th.dim), toggle(id("bld"), {r.x + 108, y + 3, 40, 22}, b->bold, [this](bool v) { if (auto* b = blk()) b->bold = v, later(); });
                if (b->kind != BUTTON) text(T(L"Pale", L"باهت"), {r.x + 176, y, 60, 28}, 13, th.dim), toggle(id("dim"), {r.x + 236, y + 3, 40, 22}, b->dim, [this](bool v) { if (auto* b = blk()) b->dim = v, later(); });
                y += 34;
                if (b->kind >= CPU && b->kind <= PRAYER && b->kind != NET) text(T(L"Only the value", L"الرقم بس"), {r.x, y, 104, 28}, 13, th.dim), toggle(id("bar_"), {r.x + 108, y + 3, 40, 22}, b->bare, [this](bool v) { if (auto* b = blk()) b->bare = v, later(); }), y += 34;
            }
            y += 6;
        }
        if (sl >= 0 && sl < (int)m.lines.size()) {
            head_(y, r, fmt(T(L"Line %d", L"السطر %d"), sl + 1));
            segs(id("aln"), {r.x, y, r.w - 118, 34}, {T(L"Start", L"البداية"), T(L"Middle", L"النص"), T(L"End", L"النهاية")}, m.lines[sl].align == LEFT ? 0 : m.lines[sl].align == CENTER ? 1 : 2, [this](int i) { if (auto* m = now(); m && sl < (int)m->lines.size()) m->lines[sl].align = i == 0 ? LEFT : i == 1 ? CENTER : RIGHT, later(); });
            iconbtn(id("lup"), {r.r() - 104, y + 1, 32, 32}, 0xE70E, [this] { auto* m = now(); if (m && sl > 0) std::swap(m->lines[sl], m->lines[sl - 1]), --sl, later(); }, T(L"The line up", L"السطر لفوق"), 12);
            iconbtn(id("ldn"), {r.r() - 70, y + 1, 32, 32}, 0xE70D, [this] { auto* m = now(); if (m && sl + 1 < (int)m->lines.size()) std::swap(m->lines[sl], m->lines[sl + 1]), ++sl, later(); }, T(L"The line down", L"السطر لتحت"), 12);
            iconbtn(id("ldl"), {r.r() - 36, y + 1, 32, 32}, 0xE74D, [this] { auto* m = now(); if (m && sl < (int)m->lines.size()) m->lines.erase(m->lines.begin() + sl), pick(std::max(0, sl - 1), 0), later(); }, T(L"Remove the line", L"احذف السطر"), 12);
            y += 42;
        }
        button(id("nln"), {r.x, y, 150, 34}, 0xE710, T(L"A new line", L"سطر جديد"), [this] {
            auto* m = now();
            if (!m || m->lines.size() >= MOST_LINES || high(*m) + 14 + GAP > HIGHEST) return full();
            sl = std::min(sl + 1, (int)m->lines.size()), m->lines.insert(m->lines.begin() + sl, Line{}), pick(sl, 0), later();
        }), y += 48;
        head_(y, r, T(L"The whole card", L"الكرت كله"));
        field(id("ttl"), {r.x, y, r.w, 38}, title, T(L"A title, if you like", L"عنوان، إذا بدك")), y += 46;
        text(T(L"Width", L"العرض"), {r.x, y, 104, 28}, 13, th.dim), text(std::to_wstring(m.width), {r.r() - 44, y, 44, 28}, 13, th.dim, RIGHT, 600);
        slider(id("wid"), {r.x + 108, y + 11, r.w - 108 - 54, 6}, (m.width - 160) / 260.f, [this](float v) { if (auto* m = now()) m->width = 160 + (int)std::round(v * 26) * 10, later(); }), y += 34;
        colours("cb", y, r, T(L"Background", L"الخلفية"), m.back, [this](unsigned c) { if (auto* m = now()) m->back = c; });
        colours("ci", y, r, T(L"Writing", L"الكتابة"), m.ink, [this](unsigned c) { if (auto* m = now()) m->ink = c; });
        most = std::max(0.f, y - y0 - r.h), scroll = std::min(scroll, most);
    }
    void paint() override {
        Rc r = frame_();
        float x = r.x;
        for (auto& [k, m] : cards_()) { // which one
            wstring t = mine_name(k, m);
            float w = std::min(150.f, tw(t, 13, 600) + 28);
            if (x + w > r.r() - 236) break;
            uint64_t q = id("tab", k);
            fill({x, r.y, w, 34}, 17, k == n ? th.accent : mix(th.fill, th.fill2, hov(q))), text(t, {x + 12, r.y, w - 22, 33}, 13, k == n ? th.on_accent : th.text, CENTER, 600);
            hit(q, {x, r.y, w, 34}, [this, k_ = k](const Ev&) { choose(k_); }), x += w + 6;
        }
        button(id("new"), {r.r() - 226, r.y, 104, 34}, 0xE710, T(L"New", L"جديد"), [this] { make(fresh(), true); }, !now());
        button(id("imp"), {r.r() - 114, r.y, 114, 34}, 0xE8E5, T(L"From a file", L"من ملف"), [this] { import_(); });
        auto* m = now();
        if (!m) {
            glyph(0xE70F, {r.x, r.cy() - 80, r.w, 60}, 40, fade(th.dim, .6f));
            text(T(L"A card for the desktop that shows just what you want", L"كرت لسطح المكتب بيورجيك بس اللي بدك إياه"), {r.x, r.cy() - 6, r.w, 30}, 16, th.text, CENTER, 600);
            text(says.empty() ? wstring(T(L"Start with \"New\"", L"ابدأ بـ \"جديد\"")) : says, {r.x, r.cy() + 26, r.w, 26}, 13, th.dim, CENTER);
            return;
        }
        Rc l{r.x, r.y + 46, 440, r.h - 46}, pv{l.x, l.y, l.w, l.h - 72};
        fill(pv, 18 * th.radius, fade(th.fill, .5f));
        Rc c{pv.cx() - m->width / 2.f, 0, (float)m->width, high(*m) - 8};
        c.y = std::max(pv.y + 6, pv.cy() - c.h / 2);
        if (m->back == NONE) glass(c, 26 * th.radius);
        size_t from = hits.size();
        clip(pv), mine_paint(*this, n, *m, c, [this](int a, int b) { pick(a, b); }, sl, sb), unclip(), trim_hits(from, pv);
        bool there = cfg.s("cards").find(fmt(L"mine%d:", n)) != wstring::npos;
        float y = l.b() - 62;
        button(id("put"), {l.x, y, 186, 36}, there ? 0xE73E : 0xE710, there ? T(L"On the desktop", L"على سطح المكتب") : T(L"To the desktop", L"حطه عسطح المكتب"), [this, there] {
            wstring k = fmt(L"mine%d", n);
            flush();
            if (!there) return card_add(k), touch();
            auto v = cfg.list("cards", L"", L';');
            std::erase_if(v, [&](auto& e) { return e.rfind(k + L":", 0) == 0; }), cfg.setlist("cards", v, L';'), touch();
        }, !there);
        button(id("shr"), {l.x + 194, y, 120, 36}, 0xE72D, T(L"Share", L"شارك"), [this] { flush(), share(); });
        button(id("del"), {l.r() - 118, y, 118, 36}, 0xE74D, sure == n ? T(L"Really?", L"أكيد؟") : T(L"Delete", L"احذف"), [this] {
            if (sure != n) { sure = n; return touch(); }
            KillTimer(host, 343);
            auto v = cfg.list("cards", L"", L';');
            wstring k = fmt(L"mine%d:", n);
            std::erase_if(v, [&](auto& e) { return e.rfind(k, 0) == 0; }), cfg.setlist("cards", v, L';');
            allow_none(n), DeleteFileW(path_(n).c_str()), all.erase(n), n = 0, settings_touch();
            if (!all.empty()) choose(all.begin()->first);
            touch();
        });
        bool paths = false;
        for (auto& q : m->lines) for (auto& b : q.b) paths |= b.v.size() > 1 && b.v[1] == L':' && (b.kind == BUTTON || b.kind == PICTURE);
        text(!says.empty() ? says : paths ? wstring(T(L"A shared file also tells the paths of its buttons and pictures; the pictures stay here", L"الملف اللي بتشاركه بيبيّن مسارات الأزرار والصور، والصور نفسها بتضل عندك")) : wstring(T(L"Click a part of the card to change it", L"اكبس على أي جزء من الكرت لتغيّره")), {l.x + 2, l.b() - 22, l.w - 4, 22}, 12, th.dim);
        Rc p{l.r() + 22, l.y, r.r() - l.r() - 34, l.h};
        from = hits.size();
        clip(p.in(-4, 0)), props(p, *m), unclip(), trim_hits(from, p.in(-4, 0)), bar_(p, scroll);
    }
    static MineWin* win;
};
MineWin* MineWin::win = nullptr;
void MineWin::flush() {
    if (!KillTimer(host, 343) && !win) return;
    auto* m = win ? win->now() : nullptr;
    if (!m) return;
    if (string t = card_write(*m); t == read_file(path_(win->n))) return;
    float h_ = high(*m);
    bool size = h_ != win->was_h || m->width != win->was_w;
    win->was_h = h_, win->was_w = m->width, changed_(win->n, size);
}
void MineWin::closed() { flush(), dead = true; if (win == this) win = nullptr; pics.clear(); }
static void win_touch() { if (MineWin::win) MineWin::win->touch(); }
void mine_open(int n) {
    auto*& w = MineWin::win;
    if (!w) w = new MineWin, w->start(960, 730, T(L"Cards of your own", L"كروت من تصميمك"));
    if (n && cards_().count(n)) w->choose(n);
    w->show(true), activate(w->h);
}
void mine_end() { MineWin::flush(); }
void mine_rows(Surface& u, Rows& s) {
    s.head(T(L"Cards of your own", L"كروت من تصميمك"));
    for (auto& [n, m] : cards_()) {
        Rc r = s.row(mine_name(n, m), L"", 50, 250, 0xE70F);
        u.button(id("mned", n), {r.r() - 238, r.cy() - 16, 96, 32}, 0, T(L"Change", L"عدّل"), [k = n] { mine_open(k); });
        u.button(id("mnad", n), {r.r() - 134, r.cy() - 16, 122, 32}, 0, T(L"To the desktop", L"عسطح المكتب"), [k = n] { card_add(fmt(L"mine%d", k)); }, true);
    }
    u.button(id("mnop"), {s.x, s.y + 2, 260, 38}, 0xE710, T(L"Make a card of your own", L"صمّم كرت من عندك"), [] { mine_open(0); }), s.y += 50;
}

bool selftest_mine() {
    Mine m = fresh(), q;
    int bad = 0;
    m.title = L"صباح الخير", m.back = 0x203040, m.ink = 0xffffff, m.width = 360;
    Block b;
    b.kind = BUTTON, b.size = 13.5f, b.v = L"C:\\Program Files\\A b\\x.exe", b.args = L"--one \"two three\"", b.name = L"Open; it = now", b.bold = true;
    Block p;
    p.kind = PICTURE, p.size = 60, p.v = L"C:\\ص\\1.png";
    Block c;
    c.kind = COUNT, c.v = L"2027-03-01", c.col = 0xff6b6b, c.bare = true;
    m.lines.push_back({RIGHT, {b, c}}), m.lines.push_back({LEFT, {p}});
    bool ok = card_read(card_write(m), q, bad) && q == m;
    string h = "barq card 1\n";
    auto no = [&](const string& s, int line = 0) { Mine x; int l = 0; return !card_read(s, x, l) && (!line || l == line); };
    ok &= card_read(h, q, bad) && card_read(h + "title Hi\r\nwidth 200\r\n\r\nline\r\n text Hello  there\r\n  size 20\r\n", q, bad) && q.lines[0].b[0].v == L"Hello  there" && q.lines[0].b[0].size == 20;
    ok &= no("") && no("hello") && no("barq card 2\n") && no(h + "script x\n", 2) && no(h + "width 9999\n") && no(h + "width 1e3\n") && no(h + "width -5\n") && no(h + "back red\n") && no(h + "text Hi\n") && no(h + "line\n size 12\n", 3) && no(h + "line\n text a\n  size 500\n", 4) && no(h + "line\n text a\n  bold yes\n") && no(h + "line\n text a\n  bold\n  bold\n") && no(h + "line left\n");
    ok &= no(h + string(40000, 'x')) && no(h + "title " + string(61, 'x') + "\n") && no(h + "line\n text " + string(201, 'x') + "\n") && no(h + "title a\xff\xfe\n") && no(h + "title a\tb\n") && no(h + "title a\xE2\x80\xAE" "b\n") && no(h + string("title a\0b\n", 10));
    string l12, b7 = "line\n", tall;
    for (int i = 0; i < 13; ++i) l12 += "line\n";
    for (int i = 0; i < 7; ++i) b7 += " text a\n";
    for (int i = 0; i < 5; ++i) tall += "line\n picture\n  size 200\n";
    ok &= no(h + l12, 14) && no(h + b7) && no(h + tall);
    auto btn = [&](const char* t) { Mine x; int l; return card_read(h + "line\n button " + t + "\n", x, l); };
    ok &= btn("https://example.com/a?b=c") && btn("barq:home") && btn("C:\\Windows\\notepad.exe") && btn("Microsoft.WindowsCalculator_8wekyb3d8bbwe!App") && btn("steam://rungameid/730");
    ok &= !btn("\\\\server\\share\\x.exe") && !btn("file://server/x") && !btn("javascript:alert(1)") && !btn("ms-settings:display") && !btn("C:/x.exe") && !btn("C:\\a\\..\\b.exe") && !btn("C:\\a.txt:x.exe") && !btn("search-ms:query=x") && !btn("shell:startup") && !btn("steam://run/1//x") && !btn("https://a b") && !btn("..\\x.exe") && !btn("\\??\\C:\\x") && !btn("x\\\\..\\y") && !btn("barq:picture:C:\\x");
    ok &= no(h + "line\n picture \\\\server\\a.png\n") && no(h + "line\n picture https://a.b/c.png\n") && no(h + "line\n text a\n  args x\n") && no(h + "line\n countdown 2027-02-30\n") && no(h + "line\n clock 'x'\n") && no(h + "line\n date dddd'%s'\n") && no(h + "line\n bar all\n") && no(h + "line\n disk CC\n") && no(h + "line\n cpu 5\n");
    auto was = allowed; // permission belongs to one card, one target and its words
    bool r_ = allowed_read;
    allowed_read = true, allowed = {allow_line(3, b)};
    Block o = b;
    ok &= may(3, b) && !may(4, b), o.args += L"x", ok &= !may(3, o), o = b, o.v += L"x", ok &= !may(3, o), o = b, o.name = L"other", ok &= may(3, o);
    allowed = was, allowed_read = r_;
    ok &= num_of(L"mine7") == 7 && num_of(L"mine12") == 12 && !num_of(L"mine") && !num_of(L"minex") && !num_of(L"mine1234") && !num_of(L"music");
    return ok && clean(L" a\tb\u202E ", 60) == L"ab";
}
#ifdef BARQ_PROF
void test_mine(int n) { // 0 the window, 1 a new one, 2 takes card.barqcard of the data folder, 3 to the desktop, 4 what it says; 10 + line * 10 + block: picks it; 100 + k: adds one
    mine_open(0);
    auto* w = MineWin::win;
    if (n == 1) w->make(fresh(), true);
    if (n == 2) w->take(data_dir() + L"\\card.barqcard");
    if (n == 3) MineWin::flush(), card_add(fmt(L"mine%d", w->n));
    if (n == 4) write_file(data_dir() + L"\\mine.txt", utf8(w->says + L"\n") + (w->now() ? card_write(*w->now()) : ""));
    if (n == 5) w->hide();
    if (n >= 10 && n < 100) w->pick(n / 10 - 1, n % 10);
    if (n >= 100) w->add(n - 100);
}
#endif
// the same strictness for other files that come from others
bool file_plain(const wstring& s, size_t most) { return plain(s, most); }
bool file_colour(const wstring& s, unsigned& c) { return colour(s, c); }
bool file_number(const wstring& s, float lo, float hi, float& f) { return number(s, lo, hi, f); }
