//! Start: what is pinned, every program, what was used last, and one field that finds all of it.
use crate::daily::{self, Job};
use crate::panels::sheet;
use crate::shell::{Act, Cx, Item, View};
use dusk_core::config::Pin;
use dusk_core::dates::{ago, from_filetime};
use dusk_core::edit::Edit;
use dusk_core::files::{self, Kind, kind};
use dusk_core::orders::{self, Order};
use dusk_core::{calc, money, remind, search, units};
use dusk_platform::session::Power;
use dusk_ui::theme::tile_of;
use dusk_ui::ui::vk;
use dusk_ui::*;
use std::sync::atomic::{AtomicU8, Ordering};
use std::sync::{Arc, Mutex};

/// Pages of the Windows settings people look for, in both languages.
const PAGES: [(&str, &str, &str); 26] = [
    ("display", "Display settings", "إعدادات الشاشة"),
    ("sound", "Sound settings", "إعدادات الصوت"),
    ("network", "Network and internet", "الشبكة والإنترنت"),
    ("network-wifi", "Wi-Fi", "واي فاي"),
    ("bluetooth", "Bluetooth and devices", "بلوتوث والأجهزة"),
    ("windowsupdate", "Windows Update", "تحديث ويندوز"),
    ("printers", "Printers", "الطابعات"),
    ("mousetouchpad", "Mouse", "الماوس"),
    ("personalization-background", "Wallpaper", "خلفية الشاشة"),
    ("personalization-colors", "Colors", "الألوان"),
    ("appsfeatures", "Installed apps", "التطبيقات المثبتة"),
    ("defaultapps", "Default apps", "التطبيقات الافتراضية"),
    ("startupapps", "Startup apps", "تطبيقات بدء التشغيل"),
    ("powersleep", "Power and sleep", "الطاقة والسكون"),
    ("storagesense", "Storage", "التخزين"),
    ("dateandtime", "Date and time", "التاريخ والوقت"),
    ("regionlanguage", "Language and keyboard", "اللغة ولوحة المفاتيح"),
    ("notifications", "Notifications", "الإشعارات"),
    ("nightlight", "Night light", "الإضاءة الليلية"),
    ("privacy", "Privacy", "الخصوصية"),
    ("signinoptions", "Sign-in options", "خيارات تسجيل الدخول"),
    ("yourinfo", "Your account", "حسابك"),
    ("taskbar", "Taskbar", "شريط المهام"),
    ("fonts", "Fonts", "الخطوط"),
    ("about", "About this PC", "حول هذا الجهاز"),
    ("recovery", "Recovery", "الاسترداد"),
];
pub const OWN: [(&str, &str, &str); 10] = [
    ("files", "File Explorer", "مستكشف الملفات"),
    ("tasks", "Task Manager", "مدير المهام"),
    ("settings", "Settings", "الإعدادات"),
    ("zones", "Zones", "المناطق"),
    ("bin", "Recycle Bin", "سلة المحذوفات"),
    ("windows", "Windows", "النوافذ"),
    ("displays", "Displays", "الشاشات"),
    ("clips", "Clipboard", "الحافظة"),
    ("timers", "Timers and reminders", "المؤقتات والتذكيرات"),
    ("start", "Start", "ابدأ"),
];

#[derive(Clone, Debug, PartialEq)]
enum What {
    App(Pin),
    File(files::Item),
    Setting(Pin),
    Web(String),
    Sum(String),
    Order(Order),
    Remind(remind::Sec, remind::Repeat, String),
    /// A page of Dusk's settings, where something is missing.
    Page(&'static str),
    /// Only says what it waits for.
    Hint,
}
#[derive(Clone, Debug)]
struct Found {
    what: What,
    name: String,
    about: String,
    group: usize,
}
pub struct Start {
    q: Edit,
    all: bool,
    tab: usize,
    at: usize,
    found: Arc<Mutex<Vec<files::Item>>>,
    busy: Arc<AtomicU8>,
    first: bool,
    /// What ends everything is asked twice.
    sure: Option<Order>,
}
impl Start {
    pub fn new(cx: &mut Cx) -> Start {
        cx.fetch_recent();
        if cx.apps.is_empty() {
            cx.fetch_apps();
        }
        Start { q: Edit::default(), all: false, tab: 0, at: 0, found: Default::default(), busy: Default::default(), first: true, sure: None }
    }
    /// Files are looked for where people keep them, and only as long as the question stays the same.
    fn look(&mut self, cx: &Cx) {
        self.busy.store(1, Ordering::Relaxed);
        self.at = 0;
        self.sure = None;
        self.found = Default::default();
        let q = self.q.text().trim().to_string();
        if q.chars().count() < 2 {
            return;
        }
        let stop = Arc::new(AtomicU8::new(0));
        self.busy = stop.clone();
        let (out, tell) = (self.found.clone(), cx.work.nudge("start"));
        cx.work.run(
            move || {
                std::thread::sleep(std::time::Duration::from_millis(140));
                let mut n = 0;
                for (_, d) in dusk_platform::files::known() {
                    if stop.load(Ordering::Relaxed) != 0 || n >= 60 {
                        break;
                    }
                    dusk_platform::files::search(&d, &q, &stop, &mut |i| {
                        n += 1;
                        let mut v = out.lock().unwrap_or_else(|e| e.into_inner());
                        if !i.hidden && !v.iter().any(|x| x.path == i.path) {
                            v.push(i);
                            if v.len() % 8 == 1 {
                                tell();
                            }
                        }
                        n < 60
                    });
                }
                stop.store(2, Ordering::Relaxed);
            },
            |_, cx, _| {
                cx.redraw.insert("start");
            },
        );
    }
    fn results(&self, cx: &Cx) -> Vec<Found> {
        let (q, ar) = (self.q.text(), cx.ar());
        let (q, n) = (q.trim().to_string(), search::normal(q.trim()));
        let mut v: Vec<(i32, Found)> = vec![];
        for (k, en, a) in &OWN[..9] {
            let s = search::score(&search::normal(en), &n).max(search::score(&search::normal(a), &n));
            let name = if ar { a } else { en };
            v.push((
                s * 11 / 10,
                Found {
                    what: What::App(Pin { name: name.to_string(), target: format!("dusk:{k}"), args: String::new() }),
                    name: name.to_string(),
                    about: "Dusk".into(),
                    group: 1,
                },
            ));
        }
        for a in cx.apps.iter() {
            v.push((
                search::score(&search::normal(&a.name), &n),
                Found {
                    what: What::App(Pin { name: a.name.clone(), target: a.target.clone(), args: String::new() }),
                    name: a.name.clone(),
                    about: cx.t("App", "تطبيق").into(),
                    group: 1,
                },
            ));
        }
        for (k, en, a) in PAGES {
            let s = search::score(&search::normal(en), &n).max(search::score(&search::normal(a), &n));
            let name = if ar { a } else { en };
            v.push((
                s * 8 / 10,
                Found {
                    what: What::Setting(Pin { name: name.into(), target: format!("ms-settings:{k}"), args: String::new() }),
                    name: name.into(),
                    about: cx.t("Windows settings", "إعدادات ويندوز").into(),
                    group: 4,
                },
            ));
        }
        for i in self.found.lock().unwrap_or_else(|e| e.into_inner()).iter() {
            let s = search::score(&search::normal(&i.name), &n).max(1);
            let dir = files::parent(&i.path).unwrap_or_default();
            let about = format!("{} · {}", if i.dir { cx.t("Folder", "مجلد") } else { cx.t("File", "ملف") }, dir.rsplit('\\').next().unwrap_or(""));
            v.push((s * 9 / 10, Found { what: What::File(i.clone()), name: i.name.clone(), about, group: if i.dir { 3 } else { 2 } }));
        }
        v.retain(|x| x.0 > 0);
        v.sort_by_key(|x| -x.0);
        let mut v: Vec<Found> = v.into_iter().map(|x| x.1).collect();
        v.splice(0..0, self.answers(cx, &q));
        v.push(Found {
            what: What::Web(q.clone()),
            name: format!("{} “{q}”", cx.t("Search for", "ابحث عن")),
            about: cx.t("In the browser", "في المتصفح").into(),
            group: 5,
        });
        // Best first, then by kind, and not too many of one.
        let want = |g: usize| match self.tab {
            0 => true,
            1 => g <= 1 || g == 4,
            2 => g == 2,
            3 => g == 3,
            _ => g == 5,
        };
        v.retain(|f| want(f.group));
        let most = if self.tab == 0 { 4 } else { 60 };
        let mut out: Vec<Found> = vec![];
        if !v.is_empty() {
            out.push(v.remove(0));
        }
        for g in [0, 1, 2, 3, 4, 5] {
            out.extend(v.iter().filter(|f| f.group == g).take(most).cloned());
        }
        out
    }
    /// What the words themselves ask for.
    fn answers(&self, cx: &Cx, q: &str) -> Vec<Found> {
        let (ar, now, sun) = (cx.ar(), cx.sec(), cx.sun());
        let mut v = vec![];
        let mut put = |what, name: String, about: String| v.push(Found { what, name, about, group: 0 });
        if cx.cfg.daily.orders
            && let Some(o) = orders::read(q, now, sun.as_ref())
                .or_else(|| dusk_core::modes::find(q, &cx.cfg.modes).map(|i| Order { what: orders::Do::Mode, n: Some(i as f64), at: None }))
        {
            let (_, name, mut about) = daily::describe(cx, &o);
            if self.sure.as_ref() == Some(&o) {
                about = cx.t("Enter once more", "اضغط Enter مرة أخرى").into();
            } else if daily::needs_two(&o) {
                about = cx.t("Everything open is closed", "سيُغلق كل ما هو مفتوح").into();
            }
            put(What::Order(o), name, about);
        }
        let w = remind::read(q, now, sun.as_ref());
        if w.asked {
            let text = if w.text.is_empty() { cx.t("Reminder", "تذكير").to_string() } else { w.text.clone() };
            if w.ok {
                let when = remind::say(w.at, w.rep, now, ar, &cx.clock((w.at.rem_euclid(remind::DAY) / 60) as i32));
                put(What::Remind(w.at, w.rep, w.text), text, when);
            } else if w.no_town {
                put(What::Page("prayer"), text, cx.t("Choose your town first", "اختر مدينتك أولًا").into());
            } else if w.past {
                put(What::Hint, text, cx.t("That is over already", "هذا الوقت مضى").into());
            } else {
                put(What::Hint, text, cx.t("When? “in an hour”, “tomorrow at 5”", "متى؟ «بعد ساعة»، «غدا الساعة 5»").into());
            }
        }
        if let Some(x) = calc::eval(q) {
            let s = calc::show(x);
            put(What::Sum(s.clone()), format!("= {s}"), cx.t("Calculator · Enter copies it", "الحاسبة · Enter للنسخ").into());
        }
        for (out, given) in units::find(q, ar).into_iter().take(4) {
            put(What::Sum(out.clone()), out, given);
        }
        let m = &cx.cfg.money;
        if let Some(h) = money::find(q, &m.home, &m.second, cx.daily.rates.as_ref(), ar) {
            match (h.out, &cx.daily.rates) {
                (Some(out), Some(r)) => {
                    let d = dusk_core::dates::from_number(r.at.div_euclid(86400));
                    let about = format!("{} · {} {} {}", h.given, cx.t("rate of", "سعر"), d.d, dusk_core::dates::month_name(d.m, ar, true));
                    put(What::Sum(out.clone()), out, about);
                }
                _ if !m.on => put(What::Page("daily"), h.given, cx.t("Switched off · Enter: settings", "غير مفعلة · Enter: الإعدادات").into()),
                _ if cx.daily.fetching => put(What::Hint, h.given, cx.t("The rates are on their way", "جارٍ جلب الأسعار").into()),
                _ => put(What::Hint, h.given, cx.t("The rates could not be reached", "تعذّر الوصول إلى الأسعار").into()),
            }
        }
        v
    }
    fn take(&mut self, ui: &mut Ui, cx: &mut Cx, f: &Found) {
        if let What::Order(o) = &f.what
            && daily::needs_two(o)
            && self.sure.as_ref() != Some(o)
        {
            self.sure = Some(*o);
            return ui.again();
        }
        Start::go(cx, f);
    }
    fn go(cx: &mut Cx, f: &Found) {
        match &f.what {
            What::App(p) | What::Setting(p) => cx.act(Act::Open(p.clone())),
            What::File(i) if i.dir => cx.act(Act::App("files", i.path.clone())),
            What::File(i) => cx.act(Act::Open(Pin { name: i.name.clone(), target: i.path.clone(), args: String::new() })),
            What::Web(q) => cx.act(Act::Open(Pin { name: q.clone(), target: format!("https://www.google.com/search?q={}", escape(q)), args: String::new() })),
            What::Sum(s) => cx.act(Act::Copy(s.clone())),
            What::Order(o) => cx.act(Act::Do(Job::Order(*o))),
            What::Remind(at, rep, s) => cx.act(Act::Do(Job::Remind(*at, *rep, s.clone()))),
            What::Page(p) => return cx.act(Act::App("settings", p.to_string())),
            What::Hint => return,
        }
        cx.act(Act::ClosePopups);
    }
    fn pins(cx: &Cx) -> Vec<Pin> {
        if !cx.cfg.start_pins.is_empty() {
            return cx.cfg.start_pins.clone();
        }
        // Nothing chosen yet: what the dock has, and then programs as they come.
        let mut v = cx.cfg.pins.clone();
        for (k, en, ar) in &OWN[1..5] {
            if !v.iter().any(|p| p.target == format!("dusk:{k}")) {
                v.push(Pin { name: cx.t(en, ar).into(), target: format!("dusk:{k}"), args: String::new() });
            }
        }
        for a in cx.apps.iter().filter(|a| !a.name.to_lowercase().contains("uninstall")) {
            if v.len() >= 18 {
                break;
            }
            if !v.iter().any(|p| p.name.eq_ignore_ascii_case(&a.name) || p.target == a.target) {
                v.push(Pin { name: a.name.clone(), target: a.target.clone(), args: String::new() });
            }
        }
        v
    }
    fn name(cx: &Cx, p: &Pin) -> String {
        OWN.iter().find(|o| p.target.strip_prefix("dusk:") == Some(o.0)).map_or(p.name.clone(), |o| cx.t(o.1, o.2).into())
    }
    fn app_menu(ui: &Ui, cx: &mut Cx, p: &Pin) {
        let at = cx.px(ui, ui.mouse().0, ui.mouse().1);
        let (start, dock) = (cx.cfg.start_pins.iter().any(|x| x.target == p.target), cx.cfg.pins.iter().any(|x| x.target == p.target));
        let mut v = vec![Item::new("play", cx.t("Open", "فتح"), Act::Open(p.clone()))];
        if !p.target.starts_with("dusk:") {
            v.push(Item::new("shield-check", cx.t("Run as administrator", "تشغيل كمسؤول"), Act::RunAsAdmin(p.target.clone())));
        }
        v.push(Item::line());
        v.push(if start {
            Item::new("pin-off", cx.t("Unpin from Start", "إلغاء التثبيت من ابدأ"), Act::PinStart(p.clone(), false))
        } else {
            Item::new("pin", cx.t("Pin to Start", "تثبيت في ابدأ"), Act::PinStart(p.clone(), true))
        });
        v.push(if dock {
            Item::new("pin-off", cx.t("Unpin from dock", "إلغاء التثبيت من الشريط"), Act::Pin(p.clone(), false))
        } else {
            Item::new("pin", cx.t("Keep in dock", "تثبيت في الشريط"), Act::Pin(p.clone(), true))
        });
        cx.act(Act::Menu(v, at));
    }
}
pub fn escape(s: &str) -> String {
    s.bytes().map(|b| if b.is_ascii_alphanumeric() || b"-_.~".contains(&b) { (b as char).to_string() } else { format!("%{b:02X}") }).collect()
}

impl View for Start {
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        if self.first {
            self.first = false;
            ui.focus(id("q", 0));
        }
        let t = ui.t.clone();
        // Esc empties the field first.
        if !self.q.is_empty() && ui.inp.key(vk::ESC) {
            self.q = Edit::default();
            self.look(cx);
            ui.again();
        }
        if ui.inp.combo(0x4B, true, false, false) {
            ui.focus(id("q", 0));
            self.q.select_all();
        }
        let r = sheet(ui, cx, 28.0, Glass::Panel);
        let c = r.inset(29.0, 0.0);
        let found = if self.q.text().trim().is_empty() { vec![] } else { self.results(cx) };
        // ---- arrows belong to the list
        if !found.is_empty() {
            let n = found.len();
            self.at = self.at.min(n - 1);
            if ui.inp.key(vk::DOWN) {
                self.at = (self.at + 1) % n;
            }
            if ui.inp.key(vk::UP) {
                self.at = (self.at + n - 1) % n;
            }
        }
        // ---- the field
        let f = rect(c.x, r.y + 26.0, c.w, 53.0);
        ui.fill(f, 16.0, if t.dark { C::hex(0x0C1830).a(0.55) } else { C::hex(0xFFFFFF).a(0.6) });
        ui.stroke(f, 16.0, t.line.fade(1.3), 1.0);
        ui.icon("search", f.x + 19.0, f.cy(), 19.0, t.text);
        let e = ui.edit(
            id("q", 0),
            rect(f.x + 51.0, f.y + 1.0, f.w - 160.0, f.h - 2.0),
            &mut self.q,
            cx.t("Search apps, files, and settings", "ابحث عن التطبيقات والملفات والإعدادات"),
            t.body().size(16.5),
        );
        let x = ui.keycap(f.r() - 18.0, f.cy(), "K");
        ui.keycap(x - 5.0, f.cy(), "Ctrl");
        if e.changed {
            self.look(cx);
        }
        if e.enter
            && let Some(f) = found.get(self.at)
        {
            self.take(ui, cx, f);
        }
        let body = rect(c.x, f.b() + 14.0, c.w, r.b() - 68.0 - f.b() - 14.0);
        if !found.is_empty() {
            self.list(ui, cx, body, &found);
        } else if self.all {
            self.every(ui, cx, body);
        } else {
            self.home(ui, cx, body);
        }
        // ---- foot
        let y = r.b() - 66.0;
        ui.divider(c.x, y, c.w);
        let me = rect(c.x - 6.0, y + 10.0, 200.0, 46.0);
        let h = ui.hit(id("me", 0), me);
        ui.wash(id("me", 0), me, 14.0, &h);
        let name = cx.user.name.clone();
        ui.avatar(c.x + 1.0, y + 33.0, 33.0, &name);
        ui.text(rect(c.x + 55.0, y + 10.0, 140.0, 46.0), &name, t.strong());
        if h.click {
            cx.act(Act::Menu(
                vec![
                    Item::new("user", cx.t("Manage profile", "إدارة الملف الشخصي"), Act::Open(Pin { target: "ms-settings:yourinfo".into(), ..Default::default() })),
                    Item::new("users", cx.t("Switch account", "تبديل الحساب"), Act::Power(Power::SwitchUser)),
                    Item::new("log-out", cx.t("Sign out", "تسجيل الخروج"), Act::Power(Power::SignOut)),
                ],
                cx.px(ui, me.x + 6.0, me.y - 4.0),
            ));
        }
        let b = |i: f32| rect(c.r() - 29.0 - i, y + 16.0, 36.0, 34.0);
        if ui.icon_button(id("files", 0), b(111.0), "folder", 19.0, cx.t("File Explorer", "مستكشف الملفات")) {
            cx.act(Act::App("files", String::new()));
        }
        if ui.icon_button(id("set", 0), b(71.0), "settings", 19.0, cx.t("Settings", "الإعدادات")) {
            cx.act(Act::App("settings", String::new()));
        }
        ui.vline(c.r() - 47.0, y + 24.0, 18.0);
        if ui.icon_button(id("power", 0), b(0.0), "power", 20.0, cx.t("Power", "الطاقة")) {
            let at = cx.px(ui, c.r() - 210.0, y - 2.0);
            cx.act(Act::Menu(
                vec![
                    Item::new("lock", cx.t("Lock", "قفل"), Act::Power(Power::Lock)),
                    Item::new("moon", cx.t("Sleep", "سكون"), Act::Power(Power::Sleep)),
                    Item::new("power", cx.t("Shut down", "إيقاف التشغيل"), Act::Power(Power::ShutDown)),
                    Item::new("rotate-cw", cx.t("Restart", "إعادة التشغيل"), Act::Power(Power::Restart)),
                ],
                at,
            ));
        }
    }
}
impl Start {
    fn home(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        ui.text(rect(r.x + 4.0, r.y + 7.0, 200.0, 34.0), cx.t("Pinned", "المثبتة"), t.head());
        let s = cx.t("All apps", "كل التطبيقات");
        let w = ui.button_width("chevron-right", s);
        if ui.button(id("all", 0), rect(r.r() - w - 4.0, r.y + 7.0, w, 34.0), ui.dir("chevron-left", "chevron-right"), s, Btn::Glass) {
            self.all = true;
            ui.again();
        }
        let cols = ((r.w / 105.0) as usize).clamp(3, 8);
        let pitch = r.w / cols as f32;
        let rows = (((r.h - 220.0) / 89.0) as usize).clamp(1, 4);
        let pins = Start::pins(cx);
        for (i, p) in pins.iter().take(cols * rows).enumerate() {
            let b = rect(r.x + (i % cols) as f32 * pitch + 6.0, r.y + 48.0 + (i / cols) as f32 * 89.0, pitch - 12.0, 84.0);
            let n = id("pin", i);
            let h = ui.hit(n, b);
            ui.wash(n, b, 14.0, &h);
            let key = cx.icon(ui.g, &p.target);
            ui.app_icon(rect(b.cx() - 22.5, b.y + 6.0, 45.0, 45.0), &key, &p.name);
            ui.text(rect(b.x, b.y + 54.0, b.w, 24.0), &Start::name(cx, p), Style::new(13.0, t.text).weight(450).center());
            if h.click {
                cx.act(Act::Open(p.clone()));
            }
            if h.right {
                Start::app_menu(ui, cx, p);
            }
        }
        // ---- what was used last
        let y = r.y + 48.0 + rows as f32 * 89.0 + 10.0;
        ui.text(rect(r.x + 4.0, y, 200.0, 32.0), cx.t("Continue", "تابع العمل"), t.head());
        let s = cx.t("Recent files", "الملفات الأخيرة");
        let w = ui.measure(s, &t.small()) + 32.0;
        let b = rect(r.r() - w - 2.0, y, w, 32.0);
        let h = ui.hit(id("rec", 0), b);
        ui.wash(id("rec", 0), b, 10.0, &h);
        ui.text(rect(b.x + 6.0, b.y, b.w, b.h), s, t.small());
        ui.icon(ui.dir("chevron-left", "chevron-right"), b.r() - 20.0, b.cy(), 15.0, t.text);
        if h.click {
            cx.act(Act::App("files", String::new()));
        }
        let list = cx.recent.clone();
        if list.is_empty() {
            ui.text(rect(r.x + 4.0, y + 40.0, r.w, 30.0), cx.t("Files you open will appear here.", "ستظهر هنا الملفات التي تفتحها."), t.small());
        }
        let half = r.w / 2.0;
        let most = ((r.b() - y - 40.0) / 57.0).max(1.0) as usize * 2;
        for (i, (path, at)) in list.iter().take(most).enumerate() {
            let b = rect(r.x + (i % 2) as f32 * (half + 6.0), y + 38.0 + (i / 2) as f32 * 57.0, half - 8.0, 55.0);
            let n = id("last", i);
            let h = ui.hit(n, b);
            ui.wash(n, b, 12.0, &h);
            let name = path.rsplit('\\').next().unwrap_or(path);
            file_icon(ui, cx, rect(b.x + 6.0, b.y + 7.0, 41.0, 41.0), path, *at, false);
            ui.text(rect(b.x + 59.0, b.y + 7.0, b.w - 66.0, 21.0), name, t.strong().size(14.0));
            ui.text(rect(b.x + 59.0, b.y + 27.0, b.w - 66.0, 20.0), &ago(from_filetime(*at), cx.now, cx.ar()), t.small());
            if h.click {
                cx.act(Act::Open(Pin { name: name.into(), target: path.clone(), args: String::new() }));
                cx.act(Act::ClosePopups);
            }
            if h.right {
                let p = cx.px(ui, ui.mouse().0, ui.mouse().1);
                cx.act(Act::Menu(
                    vec![
                        Item::new("folder-open", cx.t("Show in folder", "إظهار في المجلد"), Act::App("files", files::parent(path).unwrap_or_default())),
                        Item::new("copy", cx.t("Copy path", "نسخ المسار"), Act::Copy(path.clone())),
                    ],
                    p,
                ));
            }
        }
    }
    fn every(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        ui.text(rect(r.x, r.y + 7.0, 300.0, 36.0), cx.t("All apps", "كل التطبيقات"), t.head().size(22.0));
        let s = cx.t("Pinned", "المثبتة");
        let w = ui.button_width("layout-grid", s);
        if ui.button(id("pinned", 0), rect(r.r() - w, r.y + 9.0, w, 34.0), "layout-grid", s, Btn::Glass) {
            self.all = false;
            ui.again();
        }
        let mut v: Vec<Pin> = OWN[..5].iter().map(|o| Pin { name: cx.t(o.1, o.2).into(), target: format!("dusk:{}", o.0), args: String::new() }).collect();
        v.extend(cx.apps.iter().map(|a| Pin { name: a.name.clone(), target: a.target.clone(), args: String::new() }));
        v.sort_by(|a, b| files::natural(&a.name, &b.name));
        let view = rect(r.x - 8.0, r.y + 52.0, r.w + 16.0, r.h - 56.0);
        let half = (r.w - 27.0) / 2.0;
        let sc = ui.scroll(id("all", 1), view, v.len().div_ceil(2) as f32 * 51.0 + 4.0);
        ui.clip(view);
        for (i, p) in v.iter().enumerate() {
            let b = rect(r.x + (i % 2) as f32 * (half + 27.0), view.y + (i / 2) as f32 * 51.0 - sc, half, 50.0);
            if !ui.visible(b) {
                continue;
            }
            let n = id("app", i);
            let h = ui.hit(n, b);
            ui.wash(n, b.inset(-6.0, 1.0), 11.0, &h);
            let key = cx.icon(ui.g, &p.target);
            ui.app_icon(rect(b.x, b.y + 9.0, 32.0, 32.0), &key, &p.name);
            ui.text(rect(b.x + 47.0, b.y, b.w - 50.0, b.h), &p.name, t.body().size(14.5));
            ui.divider(b.x, b.b(), b.w);
            if h.click {
                cx.act(Act::Open(p.clone()));
            }
            if h.right {
                Start::app_menu(ui, cx, p);
            }
        }
        ui.unclip();
    }
    fn list(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect, v: &[Found]) {
        let t = ui.t.clone();
        let tabs = [cx.t("All", "الكل"), cx.t("Apps", "تطبيقات"), cx.t("Documents", "مستندات"), cx.t("Folders", "مجلدات"), cx.t("Web", "الويب")];
        if ui.segments(id("tab", 0), rect(r.x, r.y + 7.0, 470.0f32.min(r.w), 46.0), &tabs, false, &mut self.tab) {
            self.at = 0;
        }
        if self.busy.load(Ordering::Relaxed) == 0 && self.q.len() > 1 {
            ui.spinner(r.r() - 26.0, r.y + 30.0, 18.0);
        }
        let wide = r.w > 560.0;
        let lw = if wide { r.w - 325.0 } else { r.w };
        let view = rect(r.x - 4.0, r.y + 66.0, lw + 8.0, r.h - 70.0);
        let heads = ["", cx.t("APPS", "تطبيقات"), cx.t("FILES", "ملفات"), cx.t("FOLDERS", "مجلدات"), cx.t("SETTINGS", "إعدادات"), cx.t("WEB", "الويب")];
        // Where each one stands.
        let (mut y, mut last, mut at) = (0.0, 99, vec![]);
        for (i, f) in v.iter().enumerate() {
            let g = if i == 0 { 100 } else { f.group };
            let head = g != last;
            if head {
                y += 34.0;
            }
            last = g;
            let h = if i == 0 {
                65.0
            } else if f.group == 5 {
                44.0
            } else {
                53.0
            };
            at.push((y, h, head));
            y += h;
        }
        let sc = ui.scroll(id("found", 0), view, y + 10.0);
        if let Some((y, h, _)) = at.get(self.at) {
            ui.scroll_into(id("found", 0), view.h, y - 34.0, y + h);
        }
        ui.clip(view);
        for (i, f) in v.iter().enumerate() {
            let (y, h, head) = at[i];
            let b = rect(r.x, view.y + y - sc, lw, h);
            if head {
                ui.text(
                    rect(b.x + 12.0, b.y - 25.0, lw, 20.0),
                    if i == 0 { cx.t("BEST MATCH", "أفضل نتيجة") } else { heads[f.group] },
                    Style::new(11.5, t.text2).weight(500),
                );
            }
            if !ui.visible(b) {
                continue;
            }
            let n = id("f", i);
            let m = ui.hit(n, b);
            if i == self.at {
                ui.fill(b, 13.0, t.accent.a(0.46));
            }
            ui.wash(n, b, 13.0, &m);
            if f.group == 5 {
                ui.icon("globe", b.x + 12.0, b.cy(), 17.0, t.text);
                ui.text(rect(b.x + 41.0, b.y, b.w - 50.0, b.h), &f.name, t.body().size(14.5));
            } else if i == 0 {
                self.pic(ui, cx, rect(b.x + 12.0, b.y + 15.0, 35.0, 35.0), f);
                ui.text(rect(b.x + 57.0, b.y + 11.0, b.w - 64.0, 23.0), &f.name, t.strong());
                ui.text(rect(b.x + 57.0, b.y + 33.0, b.w - 64.0, 20.0), &f.about, t.small());
            } else {
                self.pic(ui, cx, rect(b.x + 10.0, b.y + 10.0, 33.0, 33.0), f);
                ui.text(rect(b.x + 55.0, b.y, b.w - 62.0, b.h), &f.name, t.body().size(14.5));
            }
            if m.click {
                if self.at == i || !wide || m.double {
                    self.take(ui, cx, f);
                }
                self.at = i;
                ui.again();
            }
        }
        ui.unclip();
        // ---- more about the chosen one
        let Some(f) = v.get(self.at).filter(|_| wide) else { return };
        let d = rect(r.r() - 303.0, r.y + 75.0, 303.0, (r.h - 84.0).min(395.0));
        ui.card(d);
        self.pic(ui, cx, rect(d.cx() - 44.0, d.y + 22.0, 88.0, 88.0), f);
        ui.text(rect(d.x + 14.0, d.y + 110.0, d.w - 28.0, 34.0), &f.name, t.head().size(21.0).center());
        let about = match &f.what {
            What::File(i) => files::crumbs(&files::parent(&i.path).unwrap_or_default()).iter().rev().take(3).rev().map(|c| c.0.clone()).collect::<Vec<_>>().join(" / "),
            _ => f.about.clone(),
        };
        ui.text(rect(d.x + 14.0, d.y + 148.0, d.w - 28.0, 24.0), &about, t.small().center());
        let (open, icon) = match &f.what {
            What::File(i) if i.dir => (cx.t("Open folder", "فتح المجلد"), "folder-open"),
            What::Web(_) => (cx.t("Search", "بحث"), "globe"),
            What::Sum(_) => (cx.t("Copy", "نسخ"), "copy"),
            What::Order(o) if self.sure.as_ref() == Some(o) => (cx.t("Yes, do it", "نعم، نفّذ"), "check"),
            What::Order(_) => (cx.t("Do it", "تنفيذ"), "check"),
            What::Remind(..) => (cx.t("Remind me", "ذكّرني"), "bell"),
            What::Page(_) => (cx.t("Settings", "الإعدادات"), "settings"),
            What::Hint => ("", ""),
            _ => (cx.t("Open", "فتح"), "arrow-up-right"),
        };
        let mut rows: Vec<(&str, &str, Btn, Option<Act>)> = if open.is_empty() { vec![] } else { vec![(icon, open, Btn::Primary, None)] };
        let (pin, path) = match &f.what {
            What::App(p) | What::Setting(p) => (Some(p.clone()), None),
            What::File(i) => (Some(Pin { name: i.name.clone(), target: i.path.clone(), args: String::new() }), Some(i.path.clone())),
            _ => (None, None),
        };
        if let Some(p) = pin {
            rows.push(if cx.cfg.start_pins.iter().any(|x| x.target == p.target) {
                ("pin-off", cx.t("Unpin from Start", "إلغاء التثبيت"), Btn::Glass, Some(Act::PinStart(p, false)))
            } else {
                ("pin", cx.t("Pin to Start", "تثبيت في ابدأ"), Btn::Glass, Some(Act::PinStart(p, true)))
            });
        }
        if let What::App(p) = &f.what
            && !p.target.starts_with("dusk:")
        {
            rows.push(("shield-check", cx.t("Run as administrator", "تشغيل كمسؤول"), Btn::Glass, Some(Act::RunAsAdmin(p.target.clone()))));
        }
        if let Some(p) = path {
            rows.push(("copy", cx.t("Copy path", "نسخ المسار"), Btn::Glass, Some(Act::Copy(p))));
        }
        let rows: Vec<(String, String, Btn, Option<Act>)> = rows.into_iter().map(|(a, b, c, d)| (a.into(), b.into(), c, d)).collect();
        for (i, (icon, label, kind, a)) in rows.into_iter().enumerate() {
            let w = ui.button_width(&icon, &label);
            let b = rect(d.cx() - w / 2.0, d.y + 211.0 + i as f32 * 47.0, w, 34.0);
            if b.b() < d.b() && ui.button(id("do", i), b, &icon, &label, kind) {
                match a {
                    Some(a) => cx.act(a),
                    None => self.take(ui, cx, f),
                }
            }
        }
    }
    fn pic(&self, ui: &mut Ui, cx: &mut Cx, r: Rect, f: &Found) {
        match &f.what {
            What::App(p) => {
                let k = cx.icon(ui.g, &p.target);
                ui.app_icon(r, &k, &p.name);
            }
            What::File(i) => file_icon(ui, cx, r, &i.path, i.modified, i.dir),
            What::Setting(_) => ui.tile(r, "settings"),
            What::Web(_) => ui.icon_in("globe", r, r.w * 0.6, ui.t.blue),
            What::Sum(_) => ui.icon_in("calculator", r, r.w * 0.6, ui.t.blue),
            What::Order(o) => ui.icon_in(daily::describe(cx, o).0, r, r.w * 0.6, if daily::needs_two(o) { ui.t.bad } else { ui.t.blue }),
            What::Remind(..) => ui.icon_in("bell", r, r.w * 0.6, ui.t.warn),
            What::Page(_) => ui.tile(r, "settings"),
            What::Hint => ui.icon_in("clock", r, r.w * 0.6, ui.t.text2),
        }
    }
}
/// A small picture of pictures, the program's own icon for programs, and a drawn one for everything else.
pub fn file_icon(ui: &mut Ui, cx: &mut Cx, r: Rect, path: &str, stamp: u64, dir: bool) {
    let name = path.rsplit('\\').next().unwrap_or(path);
    let k = kind(name, dir);
    let want = match k {
        Kind::Image | Kind::Video => Some(cx.thumb(ui.g, path, stamp, if r.w > 60.0 { 256 } else { 96 })),
        Kind::Program => Some(cx.icon(ui.g, path)),
        _ => None,
    };
    if let Some(key) = want
        && ui.g.has_image(&key)
    {
        ui.image(&key, r, if k == Kind::Program { 0.0 } else { (r.w * 0.18).min(24.0) });
        return;
    }
    ui.tile(r, tile_of(k));
}
