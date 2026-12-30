// The settings window. Every option is one row, every change shows on the screen at once.
#include "core.h"
#include <commdlg.h>
#include <psapi.h>

void settings_cities(vector<City> v);

struct Settings : Surface {
    wstring page = L"look";
    float scroll = 0, most = 0, x = 0, w = 0, y = 0;
    int sure = 0; // the page's dangerous button was pressed once
    Edit city;
    vector<City> cities;
    vector<Startup> starts;
    static constexpr float SW = 224;

    Settings() {
        focusable = true, rtl = ar;
        city.enter = [this] { city_find(trim(city.t), [](vector<City> v) { settings_cities(v); }); };
    }
    void closed() override;
    LRESULT message(UINT m, WPARAM, LPARAM l, bool&) override {
        if (m == WM_MOVE) {
            px = (short)LOWORD(l), py = (short)HIWORD(l);
            HMONITOR n = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
            if (n != mon) mon = n;
            touch();
        }
        return 0;
    }
    bool key(WPARAM k) override { if (k == VK_ESCAPE) return hide(true), true; return false; }
    void wheel(int d) override { scroll = std::clamp(scroll - d * 84.f, 0.f, most); }

    // ------------------------------------------------------------ rows
    void title(const wchar_t* t, const wchar_t* sub) {
        text(t, {x, y, w, 38}, 27, th.text, LEFT, 700), y += 40;
        text(sub, {x, y, w, 22}, 13.5f, th.dim), y += 36;
    }
    void head(const wchar_t* t) { y += 12, text(t, {x + 4, y, w, 22}, 13, th.accent, LEFT, 700), y += 28; }
    Rc row(const wstring& t, const wstring& sub, float h_ = 58, float right = 210, wchar_t ic = 0) {
        Rc r{x, y, w, h_};
        fill(r, 14 * th.radius, th.fill);
        float tx = r.x + 18;
        if (ic) glyph(ic, {r.x + 14, r.y, 24, r.h}, 16, th.accent), tx += 34;
        float tw_ = r.r() - tx - right;
        if (sub.empty()) text(t, {tx, r.y, tw_, r.h - 1}, 14, th.text, LEFT, 600);
        else text(t, {tx, r.cy() - 20, tw_, 20}, 14, th.text, LEFT, 600), text(sub, {tx, r.cy() + 1, tw_, 18}, 12, th.dim);
        y += h_ + 6;
        return r;
    }
    void sw(const wchar_t* t, const wchar_t* sub, const char* k, bool def) {
        Rc r = row(t, sub, 58, 80);
        toggle(id(k), {r.r() - 62, r.cy() - 12, 44, 24}, cfg.b(k, def), [k](bool v) { cfg.set(k, v); });
    }
    void num(const wchar_t* t, const wchar_t* sub, const char* k, float lo, float hi, float def, const wchar_t* f, float step = 1, float show = 1) {
        Rc r = row(t, sub, 58, 270);
        float v = cfg.f(k, def);
        text(fmt(f, v * show), {r.r() - 262, r.y, 56, r.h}, 13, th.dim, RIGHT, 600);
        slider(id(k), {r.r() - 192, r.cy() - 3, 172, 6}, (v - lo) / (hi - lo), [=](float n) { cfg.set(k, lo + std::round(n * (hi - lo) / step) * step); });
    }
    void pick(const wchar_t* t, const wchar_t* sub, const char* k, const wchar_t* def, vector<std::pair<const wchar_t*, const wchar_t*>> o, float wide_ = 0) {
        float sw_ = wide_ > 0 ? wide_ : std::min(w * .62f, o.size() * 100.f);
        Rc r = row(t, sub, 58, sw_ + 24);
        vector<wstring> l;
        int cur = -1;
        wstring now = cfg.s(k, def);
        for (size_t i = 0; i < o.size(); ++i) { l.push_back(o[i].second); if (now == o[i].first) cur = (int)i; }
        segs(id(k), {r.r() - sw_ - 12, r.cy() - 18, sw_, 36}, l, cur, [k, o](int i) { cfg.set(k, wstring(o[i].first)); });
    }
    // A row of a list that can be sorted: up, down, other side, away.
    void entry(uint64_t k, wchar_t ic, ID2D1Bitmap* pic, const wstring& name, float ex, float ew, std::function<void(int)> move, std::function<void()> away, std::function<void()> side) {
        Rc r{ex, y, ew, 42};
        fill(r, 12 * th.radius, mix(th.fill, th.fill2, hov(k)));
        hit(k, r, nullptr);
        if (pic) img(pic, {r.x + 11, r.cy() - 10, 20, 20});
        else glyph(ic, {r.x + 10, r.y, 22, r.h}, 14, th.accent);
        int n = side ? 4 : 3;
        text(name, {r.x + 42, r.y, r.w - 50 - n * 28, r.h - 1}, 13, th.text, LEFT, 500);
        float bx = r.r() - 6 - 28;
        iconbtn(k + 1, {bx, r.y + 7, 28, 28}, 0xE711, away, T(L"Remove", L"إزالة"), 10), bx -= 28;
        if (side) iconbtn(k + 2, {bx, r.y + 7, 28, 28}, 0xE8AB, side, T(L"To the other side", L"للجهة الثانية"), 12), bx -= 28;
        iconbtn(k + 3, {bx, r.y + 7, 28, 28}, 0xE70D, [move] { move(1); }, L"", 11), bx -= 28;
        iconbtn(k + 4, {bx, r.y + 7, 28, 28}, 0xE70E, [move] { move(-1); }, L"", 11);
        y += 46;
    }
    void chips(vector<std::pair<wstring, std::function<void()>>> v, uint64_t seed) {
        float cx = x;
        for (size_t i = 0; i < v.size(); ++i) {
            float cw = tw(v[i].first, 13, 500) + 46;
            if (cx + cw > x + w) cx = x, y += 40;
            Rc r{cx, y, cw, 34};
            uint64_t k = id("chip", seed + i);
            fill(r, 17 * th.radius, mix(th.fill, th.accent, hov(k) * .9f));
            Col c = mix(th.text, th.on_accent, hov(k));
            glyph(0xE710, {r.x + 10, r.y, 16, r.h}, 11, c), text(v[i].first, {r.x + 31, r.y, cw - 34, r.h - 1}, 13, c, LEFT, 500);
            hit(k, r, [f = v[i].second](const Ev&) { f(); });
            cx += cw + 8;
        }
        if (!v.empty()) y += 44;
    }

    // ------------------------------------------------------------ pages
    void p_look() {
        title(T(L"Look", L"المظهر"), T(L"Colours and glass for everything. You see it at once.", L"الألوان والزجاج لكل القطع. التغيير بيبيّن فوراً."));
        pick(T(L"Language", L"اللغة"), L"", "general.lang", L"auto", {{L"auto", T(L"Windows", L"ويندوز")}, {L"ar", L"العربية"}, {L"en", L"English"}});
        pick(T(L"Style", L"الستايل"), L"", "look.style", L"glass", {{L"glass", T(L"Glass", L"زجاج")}, {L"black", T(L"Black", L"أسود")}, {L"light", T(L"Light", L"فاتح")}, {L"neon", T(L"Neon", L"نيون")}});
        // accent
        Rc r = row(T(L"Accent", L"لون التمييز"), T(L"The first one follows your wallpaper", L"الأول بيتبع خلفيتك"), 58, 340);
        const wchar_t* cs[] = {L"auto", L"7c8cff", L"3ea6ff", L"22c7a9", L"6fd34f", L"ffc53d", L"ff8a3d", L"ff5d6c", L"f26bd0", L"b07cff"};
        wstring now = cfg.s("look.accent", L"auto");
        for (int i = 0; i < 10; ++i) {
            Rc c{r.r() - 14 - (10 - i) * 32.f, r.cy() - 13, 26, 26};
            uint64_t k = id("acc", i);
            float g = hov(k) * 1.5f;
            fill(c.in(-g), 13 + g, i ? rgb(wcstoul(cs[i], nullptr, 16)) : wall_accent);
            if (!i) glyph(0xE790, c, 12, rgb(0x101014));
            if (now == cs[i]) stroke(c.in(-4), 17, th.text, 2);
            hit(k, c, [v = wstring(cs[i])](const Ev&) { cfg.set("look.accent", v); });
        }
        num(T(L"See-through", L"الشفافية"), T(L"How much of the wallpaper shines through", L"قديش بتبين الخلفية"), "look.glass", 0, 1, .5f, L"%.0f%%", .05f, 100);
        num(T(L"Blur", L"قوة البلور"), L"", "look.blur", .1f, 1, .5f, L"%.0f%%", .1f, 100);
        num(T(L"Round corners", L"تدوير الزوايا"), L"", "look.radius", 0, 1, 1, L"%.0f%%", .1f, 100);
        sw(T(L"Shadows", L"الظلال"), L"", "look.shadow", true);
        sw(T(L"Movement", L"الحركة"), T(L"Off: everything jumps into place, for the slowest PCs", L"إذا طفيتها كل إشي بيظهر مباشرة، للأجهزة الضعيفة"), "look.motion", true);
        pick(T(L"Clock", L"الساعة"), L"", "general.clock", L"auto", {{L"auto", T(L"Windows", L"ويندوز")}, {L"12", T(L"12 hours", L"12 ساعة")}, {L"24", T(L"24 hours", L"24 ساعة")}});
    }
    vector<std::pair<const wchar_t*, const wchar_t*>> where() { return {{L"all", T(L"All", L"الكل")}, {L"main", T(L"Main", L"الرئيسية")}, {L"side", T(L"Others", L"الباقي")}}; }
    void p_bar() {
        title(T(L"Bar", L"البار"), T(L"Add, remove and sort. Right-click a widget on the bar does the same.", L"أضف وشيل ورتّب. وكليك يمين على أي قطعة بالبار بيعمل نفس الإشي."));
        sw(T(L"Show the bar", L"إظهار البار"), L"", "bar.on", true);
        auto L_ = cfg.list("bar.left", bar_left), R_ = cfg.list("bar.right", bar_right);
        float top = y, low = y, cw = (w - 12) / 2;
        for (int z = 0; z < 2; ++z) {
            y = top;
            auto& a = z ? R_ : L_;
            auto& b = z ? L_ : R_;
            const char *ka = z ? "bar.right" : "bar.left", *kb = z ? "bar.left" : "bar.right";
            float ex = x + ((z == 1) != rtl ? cw + 12 : 0); // left stays left, in Arabic as well
            y += 12, text(z ? T(L"Right side", L"الجهة اليمين") : T(L"Left side", L"الجهة اليسار"), {ex + 4, y, cw, 22}, 13, th.accent, LEFT, 700), y += 28;
            for (int i = 0; i < (int)a.size(); ++i)
                for (auto& k : bar_kinds) {
                    if (a[i] != k.id) continue;
                    entry(idw("be", a[i]), k.icon, nullptr, T(k.en, k.arb), ex, cw,
                        [a, i, ka](int d) mutable { int t = i + d; if (t >= 0 && t < (int)a.size()) std::swap(a[i], a[t]), cfg.setlist(ka, a); },
                        [a, i, ka]() mutable { a.erase(a.begin() + i), cfg.setlist(ka, a); },
                        [a, b, i, ka, kb]() mutable { b.push_back(a[i]), a.erase(a.begin() + i), cfg.setlist(ka, a), cfg.setlist(kb, b); });
                }
            low = std::max(low, y);
        }
        y = low;
        vector<std::pair<wstring, std::function<void()>>> c;
        for (auto& k : bar_kinds)
            if (std::find(L_.begin(), L_.end(), k.id) == L_.end() && std::find(R_.begin(), R_.end(), k.id) == R_.end())
                c.push_back({T(k.en, k.arb), [R_, n = wstring(k.id)]() mutable { R_.insert(R_.begin(), n), cfg.setlist("bar.right", R_); }});
        if (!c.empty()) head(T(L"Add", L"إضافة")), chips(c, 100);
        head(T(L"Shape", L"الشكل"));
        pick(T(L"Form", L"القالب"), L"", "bar.shape", L"islands", {{L"islands", T(L"Islands", L"جزر")}, {L"pills", T(L"Pills", L"كبسولات")}, {L"full", T(L"Full width", L"عرض كامل")}});
        num(T(L"Height", L"الارتفاع"), L"", "bar.h", 26, 48, 34, L"%.0f", 1);
        pick(T(L"Screens", L"الشاشات"), L"", "bar.screens", L"all", where());
        sw(T(L"Join maximised windows", L"التحم مع النوافذ المكبّرة"), T(L"The bar fills its strip, so no wallpaper shows around it", L"البار بيعبّي مكانه كامل، وما بيبيّن فراغ حواليه"), "bar.join", true);
        sw(T(L"Window title", L"عنوان النافذة"), T(L"Beside the name of the program", L"جنب اسم البرنامج"), "bar.titles", false);
        vector<std::pair<const wchar_t*, const wchar_t*>> d;
        static wchar_t names[8][4], keys[8][2];
        for (size_t i = 0; i < std::min<size_t>(8, stats.disks.size()); ++i) swprintf_s(names[i], L"%c:", stats.disks[i].letter), keys[i][0] = stats.disks[i].letter, d.push_back({keys[i], names[i]});
        if (d.size() > 1) pick(T(L"Which disk", L"أي قرص"), L"", "bar.disk", L"C", d, d.size() * 52.f);
    }
    void p_dock() {
        title(T(L"Dock", L"الدوك"), T(L"Your programs, at the bottom of the screen.", L"برامجك أسفل الشاشة."));
        sw(T(L"Show the dock", L"إظهار الدوك"), L"", "dock.on", true);
        num(T(L"Size", L"الحجم"), L"", "dock.size", 28, 72, 44, L"%.0f", 2);
        num(T(L"Magnification", L"التكبير تحت الماوس"), L"", "dock.mag", 0, 1, .45f, L"%.0f%%", .05f, 100);
        pick(T(L"Hiding", L"الإخفاء"), T(L"Smart: only while a window needs the room", L"الذكي: بس لما نافذة تحتاج المساحة"), "dock.mode", L"smart", {{L"always", T(L"Never", L"ظاهر دايماً")}, {L"smart", T(L"Smart", L"ذكي")}, {L"auto", T(L"Always", L"مخفي دايماً")}}, 320);
        pick(T(L"Screens", L"الشاشات"), L"", "dock.screens", L"all", where());
        sw(T(L"Only windows of the same screen", L"نوافذ نفس الشاشة فقط"), T(L"Each dock shows what is open on its own screen", L"كل دوك بيعرض المفتوح على شاشته"), "dock.here", true);
        sw(T(L"Preview windows", L"معاينة النوافذ"), T(L"Live pictures when you point at a program", L"صورة حية لما توقف على البرنامج"), "dock.peek", true);
        sw(T(L"Start button", L"زر ابدأ"), L"", "dock.start", true);
        sw(T(L"Recycle Bin", L"سلة المحذوفات"), L"", "dock.bin", true);
        head(T(L"Pinned programs", L"البرامج المثبتة"));
        for (int i = 0; i < (int)pins.size(); ++i)
            entry(idw("pe", pins[i].key), 0xE8FC, icon(pins[i].target), pins[i].name, x, w,
                [i](int d) { int t = i + d; if (t >= 0 && t < (int)pins.size()) std::swap(pins[i], pins[t]), pins_save(), shell_update(true); },
                [i] { pins.erase(pins.begin() + i), pins_save(), shell_update(true); }, nullptr);
        y += 4;
        button(id("padd"), {x, y, 190, 38}, 0xE710, T(L"Add a program", L"إضافة برنامج"), [this] {
            wchar_t f[MAX_PATH]{};
            OPENFILENAMEW o{sizeof o, h};
            o.lpstrFilter = L"*.exe\0*.exe\0", o.lpstrFile = f, o.nMaxFile = MAX_PATH, o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
            if (!GetOpenFileNameW(&o)) return;
            Win q{nullptr, L"", lower(f), f};
            pin({app_name(q), f, L"", app_key(f), L""}, true), shell_update(true);
        }, true);
        text(T(L"or right-click any program in Start", L"أو كليك يمين على أي برنامج بقائمة ابدأ"), {x + 204, y, w - 210, 38}, 12.5f, th.dim);
        y += 48;
    }
    void p_island() {
        title(T(L"Island", L"الجزيرة"), T(L"The pill in the middle grows when something happens.", L"الكبسولة اللي بالنص بتكبر لما يصير إشي."));
        sw(T(L"Show the island", L"إظهار الجزيرة"), L"", "island.on", true);
        pick(T(L"Colour", L"اللون"), L"", "island.look", L"black", {{L"black", T(L"Dark", L"غامق")}, {L"glass", T(L"Glass", L"زجاج")}});
        sw(T(L"Grow when you point at it", L"تكبر لما توقف عليها"), T(L"Player, or date and weather", L"مشغل الموسيقى، أو التاريخ والطقس"), "island.hover", true);
        sw(T(L"Springy", L"حركة مرنة"), L"", "island.bounce", true);
        sw(T(L"Date beside the clock", L"التاريخ جنب الساعة"), L"", "island.date", true);
        head(T(L"What it tells you", L"شو بتخبرك"));
        sw(T(L"Volume", L"مستوى الصوت"), L"", "island.volume", true);
        sw(T(L"New song", L"أغنية جديدة"), L"", "island.track", true);
        sw(T(L"Keyboard language", L"لغة الكيبورد"), T(L"Arabic or English, the moment you switch", L"عربي أو إنجليزي، لحظة ما تبدّل"), "island.lang", true);
        sw(T(L"Copied", L"تم النسخ"), L"", "island.copy", true);
        sw(T(L"Timer is over", L"انتهاء المؤقت"), L"", "island.timer", true);
    }
    void p_panels() {
        title(T(L"Panels and weather", L"اللوحات والطقس"), T(L"Start, clipboard, keys and the town for the weather.", L"قائمة ابدأ، الحافظة، الأزرار، ومدينة الطقس."));
        head(T(L"Weather", L"الطقس"));
        row(cfg.s("weather.city", L"Amman"), T(L"From open-meteo.com: free, no account. Only the position of the town is sent.", L"من open-meteo.com: مجاني وبدون حساب. بنبعت بس موقع المدينة."), 58, 20, 0xE819);
        field(id("city"), {x, y, w - 130, 42}, city, T(L"Another town", L"مدينة ثانية"), 0xE721);
        button(id("cgo"), {x + w - 120, y, 120, 42}, 0, T(L"Find", L"ابحث"), [this] { city.enter(); }, true), y += 50;
        for (size_t i = 0; i < cities.size(); ++i) {
            auto& c = cities[i];
            Rc r{x, y, w, 36};
            uint64_t k = id("city", 50 + i);
            fill(r, 10 * th.radius, fade(th.fill2, .4f + .6f * hov(k))), text(c.name, r.in(16, 0), 13.5f, th.text);
            hit(k, r, [this, c](const Ev&) {
                cfg.v["weather.lat"] = fmt(L"%.4f", c.lat), cfg.v["weather.lon"] = fmt(L"%.4f", c.lon);
                cfg.set("weather.city", c.name), weather_load();
                ui([] { settings_cities({}); });
            });
            y += 40;
        }
        pick(T(L"Unit", L"الوحدة"), L"", "weather.unit", L"c", {{L"c", L"°C"}, {L"f", L"°F"}});
        head(T(L"Keys", L"الأزرار"));
        sw(T(L"The Windows key opens Barq's Start", L"زر الويندوز بيفتح قائمة برق"), T(L"Win+V opens Barq's clipboard. All other shortcuts stay as they are.", L"و Win+V بيفتح حافظة برق. باقي الاختصارات زي ما هي."), "keys.win", true);
        head(T(L"Clipboard", L"الحافظة"));
        sw(T(L"Remember what I copy", L"تذكّر اللي بنسخه"), T(L"In memory only. Passwords from password managers are left out.", L"بالذاكرة بس. وكلمات السر من برامج كلمات السر ما بتنحفظ."), "clip.on", true);
        sw(T(L"Paste with one click", L"لصق بكبسة وحدة"), T(L"Into the window you were in", L"بالنافذة اللي كنت فيها"), "clip.paste", true);
        num(T(L"How many", L"كم عنصر"), L"", "clip.max", 5, 100, 25, L"%.0f", 5);
        head(T(L"Search and calendar", L"البحث والتقويم"));
        pick(T(L"Search the web with", L"محرك البحث"), L"", "start.web", L"https://www.google.com/search?q=", {{L"https://www.google.com/search?q=", L"Google"}, {L"https://duckduckgo.com/?q=", L"DuckDuckGo"}, {L"https://www.bing.com/search?q=", L"Bing"}}, 320);
        sw(T(L"The week begins on Sunday", L"الأسبوع بيبدأ الأحد"), L"", "general.sunday", true);
    }
    void p_cards() {
        title(T(L"Desktop cards", L"كروت سطح المكتب"), T(L"Drag them where you like. Right-click one to change or remove it.", L"اسحبها وين ما بدك. وكليك يمين على الكرت بتغيّره أو بتشيله."));
        sw(T(L"Show the cards", L"إظهار الكروت"), L"", "cards.on", true);
        num(T(L"Glass", L"الزجاج"), T(L"All the way down: only the text", L"على الصفر: الكتابة بس"), "cards.glass", 0, 1, 1, L"%.0f", 1);
        auto v = cfg.list("cards", L"", L';');
        if (!v.empty()) head(T(L"On your desktop", L"الموجودة عندك"));
        for (int i = 0; i < (int)v.size(); ++i) {
            auto f = split(v[i], L':');
            if (f.size() < 3) continue;
            for (auto& k : card_kinds) {
                if (f[0] != k.id) continue;
                float z = f.size() > 3 ? (float)_wtof(f[3].c_str()) : 1;
                Rc r = row(T(k.en, k.arb), L"", 50, 300, k.icon);
                text(fmt(L"%.0f%%", z * 100), {r.r() - 290, r.y, 56, r.h}, 13, th.dim, RIGHT, 600);
                slider(id("cz", i), {r.r() - 222, r.cy() - 3, 150, 6}, (z - .7f) / 1.5f, [v, i, f](float n) mutable { v[i] = f[0] + L":" + f[1] + L":" + f[2] + fmt(L":%.2f", .7f + n * 1.5f), cfg.setlist("cards", v, L';'); });
                iconbtn(id("cx", i), {r.r() - 46, r.y + 9, 32, 32}, 0xE711, [v, i]() mutable { v.erase(v.begin() + i), cfg.setlist("cards", v, L';'); }, T(L"Remove", L"إزالة"), 11);
            }
        }
        head(T(L"Add", L"إضافة"));
        vector<std::pair<wstring, std::function<void()>>> c;
        for (auto& k : card_kinds) c.push_back({T(k.en, k.arb), [v, n = wstring(k.id)]() mutable {
            RECT r;
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
            int s_ = (int)v.size(); // each new one a little further down
            v.push_back(n + fmt(L":%d:%d:1", r.right - 380 - (s_ / 4) * 360, r.top + 30 + (s_ % 4) * 200)), cfg.setlist("cards", v, L';');
        }});
        chips(c, 200);
    }
    void p_glass() {
        title(T(L"Window glass", L"زجاج النوافذ"), T(L"Blurred wallpaper behind the programs you choose.", L"خلفيتك المبلورة ورا البرامج اللي بتختارها."));
        sw(T(L"Glass behind windows", L"زجاج خلف النوافذ"), T(L"Everything goes back to normal when you switch it off or quit Barq", L"كل إشي بيرجع طبيعي لما تطفيها أو تسكّر برق"), "glass.on", false);
        num(T(L"How much", L"القوة"), T(L"More glass makes text a little paler", L"كل ما زاد الزجاج بهتت الكتابة شوي"), "glass.much", .1f, 1, .5f, L"%.0f%%", .1f, 100);
        head(T(L"For these programs", L"للبرامج هاي"));
        auto v = cfg.list("glass.apps", L"explorer.exe,notepad.exe");
        for (int i = 0; i < (int)v.size(); ++i) {
            Rc r = row(v[i], L"", 46, 60, 0xE737);
            iconbtn(id("gx", i), {r.r() - 44, r.y + 7, 32, 32}, 0xE711, [v, i]() mutable { v.erase(v.begin() + i), cfg.setlist("glass.apps", v); }, L"", 11);
        }
        vector<std::pair<wstring, std::function<void()>>> c;
        vector<wstring> had;
        for (auto& q : wins) {
            wstring e = q.key.substr(q.key.find_last_of(L'\\') + 1);
            if (q.path.size() < 3 || q.path[1] != L':') continue;
            if (std::find(v.begin(), v.end(), e) != v.end() || std::find(had.begin(), had.end(), e) != had.end()) continue;
            had.push_back(e), c.push_back({app_name(q), [v, e]() mutable { v.push_back(e), cfg.setlist("glass.apps", v); }});
        }
        if (!c.empty()) head(T(L"Open right now", L"المفتوحة هسا")), chips(c, 300);
    }
    void p_calm() {
        title(T(L"Calm screen", L"شاشة الهدوء"), T(L"While you are away: a blurred wallpaper, the time and what is playing.", L"لما تبعد: خلفية مبلورة، الساعة، واللي شغّال."));
        sw(T(L"Calm screen", L"شاشة الهدوء"), T(L"Never during films, calls and games", L"ما بتطلع وقت الأفلام والمكالمات والألعاب"), "calm.on", true);
        num(T(L"After", L"بعد"), T(L"Minutes without mouse and keyboard", L"دقائق بدون ماوس وكيبورد"), "calm.min", 1, 60, 5, L"%.0f", 1);
        sw(T(L"Clock on the main screen only", L"الساعة على الشاشة الرئيسية بس"), T(L"The others are just blurred", L"الباقي بس بلور"), "calm.main", true);
        button(id("calmnow"), {x, y + 6, 170, 38}, 0xE7F8, T(L"Try it now", L"جرّبها هسا"), [] { cfg.v["calm.now"] = L"1"; }, true), y += 56;
    }
    void p_over() {
        title(T(L"Game monitor", L"مراقب الألعاب"), T(L"Load and temperature on top of games. Clicks go through it. Ctrl+Alt+O", L"الاستهلاك والحرارة فوق اللعبة، والكبسات بتمر من خلاله. Ctrl+Alt+O"));
        sw(T(L"Show it", L"إظهاره"), T(L"For games in a borderless window. It never touches the game.", L"للألعاب بوضع Borderless. ما بيلمس اللعبة أبداً."), "overlay.on", false);
        pick(T(L"Corner", L"الزاوية"), L"", "overlay.at", L"1", {{L"0", T(L"Top left", L"فوق يسار")}, {L"1", T(L"Top right", L"فوق يمين")}, {L"2", T(L"Low left", L"تحت يسار")}, {L"3", T(L"Low right", L"تحت يمين")}}, 380);
        num(T(L"Size", L"الحجم"), L"", "overlay.size", .8f, 1.8f, 1, L"%.0f%%", .1f, 100);
        num(T(L"Background", L"الخلفية"), L"", "overlay.back", 0, 1, .6f, L"%.0f%%", .1f, 100);
        head(T(L"What it shows", L"شو بيعرض"));
        struct { const wchar_t *k, *n; } it[] = {{L"gpu", T(L"Graphics and temperature (NVIDIA)", L"كرت الشاشة وحرارته (NVIDIA)")}, {L"vram", T(L"Graphics memory (NVIDIA)", L"ذاكرة كرت الشاشة (NVIDIA)")}, {L"cpu", T(L"Processor", L"المعالج")}, {L"ram", T(L"Memory", L"الرام")}, {L"net", T(L"Internet", L"النت")}, {L"clock", T(L"Clock", L"الساعة")}};
        auto v = cfg.list("overlay.items", L"gpu,vram,cpu,ram,net,clock");
        for (int i = 0; i < 6; ++i) {
            auto at = std::find(v.begin(), v.end(), it[i].k);
            bool on = at != v.end();
            Rc r = row(it[i].n, L"", 46, 80);
            toggle(id("oi", i), {r.r() - 62, r.cy() - 12, 44, 24}, on, [v, k = wstring(it[i].k)](bool n) mutable { if (n) v.push_back(k); else std::erase(v, k); cfg.setlist("overlay.items", v); });
        }
    }
    void p_clean() {
        if (junk.empty() && !junk_busy && !demo) junk_scan();
        title(T(L"Cleaner", L"التنظيف"), T(L"Only things programs build again by themselves. Nothing goes before you say so.", L"بس الأشياء اللي البرامج بتعيد بناءها لحالها. وما بينحذف إشي قبل ما توافق."));
        for (auto& d : stats.disks) {
            if (d.letter != L'C') continue;
            Rc r{x, y, w, 74};
            float f = (float)(1 - d.free_ / d.total);
            fill(r, 16 * th.radius, th.fill);
            text(fmt(T(L"%s free on C:", L"الفاضي على C: %s"), size_text(d.free_).c_str()), {r.x + 18, r.y + 10, 320, 26}, 16, th.text, LEFT, 650);
            text(size_text(d.total), {r.r() - 160, r.y + 10, 142, 26}, 13, th.dim, RIGHT);
            fill({r.x + 18, r.y + 46, r.w - 36, 10}, 5, th.fill2), fill({r.x + 18, r.y + 46, (r.w - 36) * f, 10}, 5, f > .92f ? rgb(0xff6b6b) : th.accent);
            y += 84;
        }
        double sum = 0;
        for (size_t i = 0; i < junk.size(); ++i) {
            auto& j = junk[i];
            if (j.on && j.bytes > 0) sum += j.bytes;
            Rc r = row(j.name, j.sub, 56, 190);
            text(j.bytes < 0 ? L"..." : size_text(j.bytes), {r.r() - 180, r.y, 100, r.h}, 14, th.text, RIGHT, 650);
            toggle(id("jk", i), {r.r() - 62, r.cy() - 12, 44, 24}, j.on, [this, i](bool v) { junk[i].on = v, sure = 0; });
        }
        y += 8;
        wstring t = junk_busy ? T(L"Looking...", L"بفحص...") : sure ? fmt(T(L"Yes, delete %s for good", L"أكيد، احذف %s نهائياً"), size_text(sum).c_str()) : fmt(T(L"Clean %s", L"نظّف %s"), size_text(sum).c_str());
        button(id("jgo"), {x, y, 270, 42}, junk_busy ? 0 : 0xE74D, t, [this, sum] { if (junk_busy || sum <= 0) return; if (!sure) { sure = 1; return; } sure = 0, junk_clean(); }, true);
        button(id("jre"), {x + 280, y, 130, 42}, 0xE72C, T(L"Look again", L"افحص من جديد"), [this] { sure = 0, junk_scan(); });
        if (junk_freed > 0) text(fmt(T(L"%s freed", L"تحرّر %s"), size_text(junk_freed).c_str()), {x + 424, y, 200, 42}, 14, th.accent, LEFT, 650);
        y += 52;
    }
    void p_light() {
        title(T(L"Quieter Windows", L"تخفيف الويندوز"), T(L"The value from before is written down, so each switch goes back exactly.", L"القيمة القديمة بتنحفظ أول، فكل مفتاح بيرجع زي ما كان بالضبط."));
        for (size_t i = 0; i < tweaks.size(); ++i) {
            auto& t = tweaks[i];
            if (t.admin && !tweaks[i - 1].admin) head(T(L"Windows asks for an administrator", L"الويندوز بيطلب صلاحية مسؤول"));
            Rc r = row(T(t.en, t.arb), T(t.en2, t.arb2), 58, 80, t.admin ? 0xEA18 : 0);
            toggle(id("tw", i), {r.r() - 62, r.cy() - 12, 44, 24}, demo ? i % 3 != 1 : tweak_on(t), [i](bool v) { tweak_set(tweaks[i], v); });
        }
    }
    void p_start() {
        title(T(L"Startup programs", L"برامج بدء التشغيل"), T(L"The fewer start with Windows, the faster it is ready. Nothing is deleted.", L"كل ما قلّوا، الجهاز بيجهز أسرع. وما بينحذف إشي."));
        if (starts.empty() && !demo) starts = startup_list();
        for (size_t i = 0; i < starts.size(); ++i) {
            auto& s_ = starts[i];
            wstring n = s_.name;
            if (n.size() > 4 && lower(n).ends_with(L".lnk")) n.resize(n.size() - 4);
            Rc r = row(n, s_.cmd, 56, 80, s_.root == HKEY_LOCAL_MACHINE ? 0xEA18 : 0xE7E8);
            toggle(id("su", i), {r.r() - 62, r.cy() - 12, 44, 24}, s_.on, [this, i](bool v) { startup_set(starts[i], v), starts.clear(); });
        }
        text(T(L"A shield means it is there for all users, so Windows asks for an administrator.", L"الدرع يعني إنه لكل المستخدمين، فالويندوز بيطلب صلاحية مسؤول."), {x + 4, y, w, 24}, 12.5f, th.dim), y += 30;
    }
    void p_about() {
        title(L"Barq  برق", T(L"Fast as lightning, light as air. Version " BARQ_VERSION, L"سريع زي البرق وخفيف زي الهوا. الإصدار " BARQ_VERSION));
        PROCESS_MEMORY_COUNTERS_EX m{sizeof m};
        GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&m, sizeof m);
        Rc r = row(T(L"Memory Barq uses right now", L"الرام اللي بيستخدمها برق هسا"), T(L"With this window open", L"مع هاي النافذة مفتوحة"), 58, 150, 0xE950);
        text(demo ? L"-" : size_text((double)m.PrivateUsage), {r.r() - 150, r.y, 132, r.h}, 17, th.accent, RIGHT, 700);
        r = row(T(L"Start with Windows", L"شغّله مع الويندوز"), L"", 58, 80);
        toggle(id("self"), {r.r() - 62, r.cy() - 12, 44, 24}, !demo && self_start(), [](bool v) { set_self_start(v); });
        Rc q = row(T(L"In place of the Windows taskbar", L"بدل شريط مهام الويندوز"), T(L"Ctrl+Alt+B switches back and forth at any time", L"Ctrl+Alt+B بتبدّل بينهم بأي وقت"), 58, 80);
        toggle(id("repl"), {q.r() - 62, q.cy() - 12, 44, 24}, cfg.b("bar.replace", true) && !try_mode, [](bool v) { if (!try_mode) cfg.set("bar.replace", v); });
        if (!installed_copy() && !demo) {
            r = row(T(L"Install", L"تثبيت"), T(L"Puts Barq in your programs folder and in Start. No administrator needed.", L"بيحط برق بمجلد برامجك وقائمة ابدأ. بدون صلاحية مسؤول."), 58, 140);
            button(id("inst"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Install", L"ثبّت"), [] { run(exe_path(), L"--install"); }, true);
        }
        y += 8;
        button(id("reset"), {x, y, 260, 40}, 0xE7A7, sure ? T(L"Really start over?", L"أكيد بدك ترجّع كل إشي؟") : T(L"All settings back to default", L"رجّع كل الإعدادات للأصل"), [this] { if (!sure) { sure = 1; return; } sure = 0, cfg.erase(""), pins_load(), shell_update(true); });
        button(id("fold"), {x + 270, y, 190, 40}, 0xE8B7, T(L"Settings folder", L"مجلد الإعدادات"), [] { run(L"explorer.exe", L"\"" + data_dir() + L"\""); });
        button(id("quit"), {x + 470, y, 130, 40}, 0xE7E8, T(L"Quit", L"إغلاق برق"), [] { PostMessageW(host, WM_CLOSE, 0, 0); });
        y += 56;
        text(T(L"Free and open source, MIT license. No account, no tracking, no browser inside. The network is used for the weather only.", L"مجاني ومفتوح المصدر برخصة MIT. بدون حساب ولا تتبع ولا متصفح جواته. وبيستخدم النت للطقس بس."), {x + 4, y, w - 8, 44}, 13, th.dim, LEFT, 400, TF_WRAP | TF_TOP), y += 44;
    }

    void paint() override {
        const float M = 18;
        Rc r = Rc{0, 0, W(), H()}.in(M);
        shadow(r, 26 * th.radius, M, .10f);
        glass(r, 26 * th.radius, .45f);
        hit(id("drag"), {r.x, r.y, r.w, 54}, [this](const Ev&) { held = 0, ReleaseCapture(), SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, 0); }, DOWN);
        hit(id("blank"), {r.x, r.y + 54, r.w, r.h - 54}, [this](const Ev&) { focus = nullptr; });
        // sidebar
        fill({r.x + 8, r.y + 8, SW, r.h - 16}, 20 * th.radius, th.fill);
        Rc lg{r.x + 24, r.y + 24, 34, 34};
        fill(lg, 11 * th.radius, th.accent), glyph(0xE945, lg, 19, th.on_accent);
        text(ar ? L"برق" : L"Barq", {r.x + 70, r.y + 20, 130, 26}, 19, th.text, LEFT, 750);
        text(T(L"Settings", L"الإعدادات"), {r.x + 70, r.y + 43, 130, 18}, 12, th.dim);
        struct P { const wchar_t *k, *n; wchar_t i; };
        const P ps[] = {{L"look", T(L"Look", L"المظهر"), 0xE790}, {L"bar", T(L"Bar", L"البار"), 0xE700}, {L"dock", T(L"Dock", L"الدوك"), 0xE90E}, {L"island", T(L"Island", L"الجزيرة"), 0xE7F4}, {L"panels", T(L"Panels and weather", L"اللوحات والطقس"), 0xE71D},
            {L"cards", T(L"Desktop cards", L"كروت سطح المكتب"), 0xF0E2}, {L"glass", T(L"Window glass", L"زجاج النوافذ"), 0xE737}, {L"calm", T(L"Calm screen", L"شاشة الهدوء"), 0xE708}, {L"", L"", 0},
            {L"clean", T(L"Cleaner", L"التنظيف"), 0xEA99}, {L"light", T(L"Quieter Windows", L"تخفيف الويندوز"), 0xEA18}, {L"startup", T(L"Startup", L"بدء التشغيل"), 0xE7B5}, {L"over", T(L"Game monitor", L"مراقب الألعاب"), 0xE7FC}, {L"", L"", 0}, {L"about", T(L"About Barq", L"عن برق"), 0xE946}};
        float sy = r.y + 80;
        for (auto& p : ps) {
            if (!p.i) { line(r.x + 26, sy + 6, r.x + SW - 12, sy + 6, th.line), sy += 13; continue; }
            Rc c{r.x + 16, sy, SW - 16, 36};
            uint64_t k = idw("page", p.k);
            bool on = page == p.k;
            float o = to(k ^ 9, on ? 1.f : 0.f, 24);
            fill(c, 11 * th.radius, fade(th.fill2, std::max(o, hov(k) * .6f)));
            if (o > .03f) fill({c.x + 3, c.cy() - 8 * o, 3, 16 * o}, 2, th.accent);
            glyph(p.i, {c.x + 10, c.y, 24, c.h}, 15, mix(th.dim, th.accent, o));
            text(p.n, {c.x + 44, c.y, c.w - 50, c.h - 1}, 13.5f, mix(th.dim, th.text, std::max(o, hov(k))), LEFT, on ? 650 : 500);
            hit(k, c, [this, n = wstring(p.k)](const Ev&) { go(n); });
            sy += 38;
        }
        // the page
        Rc c{r.x + SW + 32, r.y + 22, r.w - SW - 32 - 30, r.h - 40};
        size_t from = hits.size();
        clip({c.x - 4, r.y + 1, c.w + 12, r.h - 2});
        float at = to(id("scroll"), scroll, 24);
        x = c.x, w = c.w, y = c.y - at;
        float y0 = y;
        if (page == L"bar") p_bar();
        else if (page == L"dock") p_dock();
        else if (page == L"island") p_island();
        else if (page == L"panels") p_panels();
        else if (page == L"cards") p_cards();
        else if (page == L"glass") p_glass();
        else if (page == L"calm") p_calm();
        else if (page == L"over") p_over();
        else if (page == L"clean") p_clean();
        else if (page == L"light") p_light();
        else if (page == L"startup") p_start();
        else if (page == L"about") p_about();
        else p_look();
        most = std::max(0.f, y - y0 - c.h + 16);
        if (scroll > most) scroll = most;
        unclip();
        trim_hits(from, {c.x - 4, r.y + 1, c.w + 12, r.h - 2});
        iconbtn(id("x"), {r.r() - 48, r.y + 14, 34, 34}, 0xE711, [this] { hide(true); }, L"", 12);
        if (most > 0) { // where we are
            float hh = c.h * c.h / (c.h + most);
            fill({r.r() - 12, c.y + (c.h - hh) * (at / std::max(1.f, most)), 4, hh}, 2, th.fill2);
        }
    }
    void go(const wstring& p) { page = p, scroll = 0, sure = 0, set_to(id("scroll"), 0), starts.clear(), focus = nullptr, touch(); }
};
static Settings* win = nullptr;
void Settings::closed() { dead = true, win = nullptr, junk.clear(), junk_freed = 0; }
void settings_cities(vector<City> v) { if (win) win->cities = v, win->city.put(L""), win->touch(); }
void settings_touch() { if (win) win->touch(); }
void settings_open(const wchar_t* page) {
    if (!win) {
        win = new Settings;
        win->create(false, L"Barq");
        SetWindowLongW(win->h, GWL_EXSTYLE, (GetWindowLongW(win->h, GWL_EXSTYLE) & ~WS_EX_TOOLWINDOW) | WS_EX_APPWINDOW);
        POINT p;
        GetCursorPos(&p);
        win->mon = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), win->s = dpi_of(win->mon);
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(win->mon, &mi);
        RECT r = mi.rcWork;
        int w = std::min((int)(1000 * win->s), (int)(r.right - r.left)), h = std::min((int)(720 * win->s), (int)(r.bottom - r.top));
        win->place((r.left + r.right - w) / 2, (r.top + r.bottom - h) / 2, w, h);
    }
    if (*page) win->go(page);
    win->show(true);
    activate(win->h);
}
void settings_language() { if (win) win->rtl = ar, win->touch(); }
Surface* demo_settings(const wchar_t* page, int x, int y) {
    auto* s = new Settings;
    s->page = page, s->create(false), s->place(x, y, 1000, 720);
    return s;
}
