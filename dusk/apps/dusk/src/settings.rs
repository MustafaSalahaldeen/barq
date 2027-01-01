//! All settings in one window. Every line says what it is, so that the search goes through all pages at once.
use crate::chrome::Chrome;
use crate::daily::Job;
use crate::shell::{Act, Cx, Item, Slot, View, taken};
use dusk_core::config::{Config, Hide, Mode, Pin, View as Look};
use dusk_core::edit::Edit;
use dusk_core::prayer::{self, METHODS, Place};
use dusk_platform::{files as disk, input, net, screens, session};
use dusk_ui::ui::vk;
use dusk_ui::*;
use std::path::PathBuf;

const PAGES: [(&str, &str, &str, &str); 14] = [
    ("general", "settings", "General", "عام"),
    ("appearance", "palette", "Appearance", "المظهر"),
    ("displays", "monitor", "Displays", "الشاشات"),
    ("bar", "panels-top-left", "Upper bar", "الشريط العلوي"),
    ("dock", "app-window", "Dock", "المرسى"),
    ("desktop", "layout-dashboard", "Desktop", "سطح المكتب"),
    ("prayer", "moon", "Prayer and weather", "الصلاة والطقس"),
    ("daily", "alarm-clock", "Daily helpers", "مساعدات يومية"),
    ("modes", "layers", "Modes and night light", "الأوضاع والضوء الليلي"),
    ("zones", "layout-grid", "Zones", "المناطق"),
    ("apps", "folder", "Files and tasks", "الملفات والمهام"),
    ("keys", "keyboard", "Shortcuts", "الاختصارات"),
    ("backup", "save", "Profiles and backup", "الملفات الشخصية والنسخ"),
    ("recovery", "shield-check", "Recovery and about", "الاستعادة وحول"),
];
const ACCENTS: [u32; 8] = [0x409CFF, 0x5B8CFF, 0xAC91FF, 0xE879C6, 0xFF6577, 0xFF9F5A, 0x3FC79A, 0x35BFD6];
const LEFT: [(&str, &str, &str); 4] = [
    ("app", "Program in front", "البرنامج الحالي"),
    ("media", "Music", "الموسيقى"),
    ("prayer", "Next prayer", "الصلاة القادمة"),
    ("numbers", "Processor and memory", "المعالج والذاكرة"),
];
const RIGHT: [(&str, &str, &str); 11] = [
    ("search", "Search", "بحث"),
    ("windows", "Window navigator", "متصفح النوافذ"),
    ("displays", "Screen navigator", "متصفح الشاشات"),
    ("network", "Network", "الشبكة"),
    ("volume", "Volume", "الصوت"),
    ("battery", "Battery", "البطارية"),
    ("language", "Keyboard language", "لغة الكتابة"),
    ("control", "Control center", "مركز التحكم"),
    ("clips", "Clipboard", "الحافظة"),
    ("timers", "Timers and reminders", "المؤقتات والتذكيرات"),
    ("profile", "Profile", "الملف الشخصي"),
];

/// What a menu answers.
#[derive(Clone)]
enum Choice {
    Method,
    Zone(String),
    FirstPage,
    Corner(usize),
    Money(bool),
}
pub struct Settings {
    chrome: Chrome,
    page: usize,
    find: Edit,
    /// Written when the mouse is let go: everything on the screen is made anew then.
    relook: bool,
    save: bool,
    town: Edit,
    city: Edit,
    towns: Option<Slot<Option<Vec<Place>>>>,
    found: Option<Vec<Place>>,
    choice: Option<Choice>,
    /// The shortcut that is being pressed.
    catching: Option<usize>,
    picked: Option<(u8, String, Slot<Option<String>>)>,
    name: Edit,
    profiles: Vec<String>,
    /// Taken from Windows once: whether it starts Dusk.
    auto: bool,
    remove: Option<String>,
    /// The mode that is being changed, and its name as it is typed.
    mode: usize,
    mode_name: Edit,
    drop_mode: bool,
    /// Go down to the modes once the lines are known.
    jump: bool,
    /// Of all lines, as the last frame had them.
    height: f32,
}
/// Where the next line goes, and which lines are wanted.
struct Rows {
    x: f32,
    y: f32,
    w: f32,
    view: Rect,
    find: String,
    n: usize,
    shown: usize,
}
impl Rows {
    fn wanted(&mut self, words: &[&str]) -> bool {
        self.n += 1;
        let w = self.find.is_empty() || words.iter().any(|w| w.to_lowercase().contains(&self.find));
        self.shown += w as usize;
        w
    }
    /// A line with a sign, a name and a few words about it. What is returned is its place, to put something at its end.
    fn row(&mut self, ui: &mut Ui, icon: &str, name: &str, about: &str) -> Option<Rect> {
        if !self.wanted(&[name, about]) {
            return None;
        }
        let t = ui.t.clone();
        let r = rect(self.x, self.y, self.w, 60.0);
        self.y += 68.0;
        if r.b() < self.view.y - 40.0 || r.y > self.view.b() + 40.0 {
            return Some(r); // still there for the keyboard
        }
        ui.card(r);
        ui.icon(icon, r.x + 18.0, r.cy(), 18.0, t.blue);
        let w = (r.w * 0.56).min(r.w - 54.0 - 276.0).max(150.0);
        if about.is_empty() {
            ui.text(rect(r.x + 54.0, r.y, w, r.h), name, t.strong());
        } else {
            ui.text(rect(r.x + 54.0, r.y + 9.0, w, 22.0), name, t.strong());
            ui.text(rect(r.x + 54.0, r.y + 31.0, w, 20.0), about, t.small());
        }
        Some(r)
    }
    fn head(&mut self, ui: &mut Ui, s: &str) {
        if self.find.is_empty() {
            ui.text(rect(self.x, self.y + 6.0, self.w, 28.0), s, ui.t.clone().strong().color(ui.t.text2));
            self.y += 38.0;
        }
    }
    fn toggle(&mut self, ui: &mut Ui, icon: &str, name: &str, about: &str, v: &mut bool) -> bool {
        self.row(ui, icon, name, about).is_some_and(|r| ui.toggle(id(name, 1), r.r() - 18.0, r.cy(), v))
    }
    #[allow(clippy::too_many_arguments)]
    fn slider(&mut self, ui: &mut Ui, icon: &str, name: &str, about: &str, v: &mut f32, lo: f32, hi: f32, say: impl Fn(f32) -> String) -> bool {
        let Some(r) = self.row(ui, icon, name, about) else { return false };
        let mut k = (*v - lo) / (hi - lo);
        let did = ui.slider(id(name, 1), rect(r.r() - 262.0, r.cy() - 10.0, 180.0, 20.0), &mut k);
        if did {
            *v = lo + k * (hi - lo);
        }
        ui.text(rect(r.r() - 78.0, r.y, 60.0, r.h), &say(*v), ui.t.clone().body().tab().end());
        did
    }
    fn pick<T: Copy + PartialEq>(&mut self, ui: &mut Ui, icon: &str, name: &str, about: &str, v: &mut T, of: &[(&str, T)]) -> bool {
        let Some(r) = self.row(ui, icon, name, about) else { return false };
        let s: Vec<&str> = of.iter().map(|o| o.0).collect();
        let w = (s.len() as f32 * 92.0).min(r.w * 0.46);
        let mut at = of.iter().position(|o| o.1 == *v).unwrap_or(0);
        let did = ui.segments(id(name, 1), rect(r.r() - 18.0 - w, r.cy() - 17.0, w, 34.0), &s, false, &mut at);
        if did {
            *v = of[at].1;
        }
        did
    }
    /// Buttons at the end of a line.
    fn buttons(&mut self, ui: &mut Ui, icon: &str, name: &str, about: &str, of: &[(&str, &str, Btn)]) -> Option<usize> {
        let r = self.row(ui, icon, name, about)?;
        let (mut x, mut hit) = (r.r() - 14.0, None);
        for (i, (ic, s, k)) in of.iter().enumerate().rev() {
            let w = if s.is_empty() { 34.0 } else { ui.button_width(ic, s) };
            x -= w;
            let b = rect(x, r.cy() - 17.0, w, 34.0);
            if if s.is_empty() { ui.icon_button(id(name, 10 + i), b, ic, 16.0, "") } else { ui.button(id(name, 10 + i), b, ic, s, *k) } {
                hit = Some(i);
            }
            x -= 10.0;
        }
        hit
    }
}

impl Settings {
    pub fn new(at: &str, cx: &Cx) -> Settings {
        let mut s = Settings {
            chrome: Default::default(),
            page: PAGES.iter().position(|p| Some(p.0) == at.split(':').next()).unwrap_or(0),
            find: Edit::default(),
            relook: false,
            save: false,
            town: Edit::default(),
            city: Edit::default(),
            towns: None,
            found: None,
            choice: None,
            catching: None,
            picked: None,
            name: Edit::default(),
            profiles: vec![],
            auto: session::autostart(),
            remove: None,
            mode: 0,
            mode_name: Edit::default(),
            drop_mode: false,
            jump: false,
            height: 0.0,
        };
        s.go_to_mode(at, cx);
        s
    }
    /// "modes:work"
    fn go_to_mode(&mut self, at: &str, cx: &Cx) {
        let i = at.strip_prefix("modes:").and_then(|id| cx.cfg.modes.list.iter().position(|m| m.id == id));
        self.jump = i.is_some();
        self.choose_mode(i.unwrap_or(self.mode), cx);
    }
    fn choose_mode(&mut self, i: usize, cx: &Cx) {
        self.mode = i;
        self.drop_mode = false;
        self.mode_name = Edit::new(cx.cfg.modes.list.get(i).map_or("", |m| &m.name));
    }
    fn profile_dir(cx: &Cx) -> PathBuf {
        cx.file.with_file_name("profiles")
    }
    fn read_profiles(&mut self, cx: &Cx) {
        self.profiles = std::fs::read_dir(Self::profile_dir(cx))
            .into_iter()
            .flatten()
            .flatten()
            .filter_map(|f| f.file_name().to_str()?.strip_suffix(".toml").map(String::from))
            .collect();
        self.profiles.sort();
    }
    /// Takes settings from elsewhere. Notes and places of windows are not settings and stay.
    fn take(&mut self, cx: &mut Cx, file: &std::path::Path) {
        let c = std::fs::read_to_string(file).ok().and_then(|s| Config::from_toml(&s));
        let Some(mut c) = c else {
            return cx.say(cx.t("This file does not hold settings of Dusk. Nothing was changed.", "لا يحتوي هذا الملف على إعدادات Dusk. لم يتغير شيء.").to_string());
        };
        (c.notes, c.places, c.imported) = (cx.cfg.notes.clone(), cx.cfg.places.clone(), true);
        // The way back belongs to this PC, not to the file.
        (c.modes.now, c.modes.was, c.quiet) = (cx.cfg.modes.now.clone(), cx.cfg.modes.was.clone(), cx.cfg.quiet);
        let bar = c.general.hide_taskbar;
        let was = cx.cfg.general.hide_taskbar;
        cx.cfg = c;
        if bar != was {
            cx.act(Act::ExplorerBar(bar));
        }
        cx.act(Act::Keys);
        cx.act(Act::Relook);
        cx.fetch_weather();
        cx.say(cx.t("The settings were taken over", "تم تطبيق الإعدادات").to_string());
    }
    /// Asks Windows for a file. The answer comes in `picked`.
    fn ask(&mut self, cx: &Cx, what: u8, for_: &str, save: bool, name: &str, kinds: &'static str) {
        let (me, name) = (cx.me, name.to_string());
        self.picked = Some((what, for_.to_string(), cx.work.slot("settings", move || disk::ask_file(me, save, &name, kinds))));
    }
}

impl View for Settings {
    fn open(&mut self, at: &str, cx: &mut Cx) {
        self.go_to_mode(at, cx);
        if let Some(i) = PAGES.iter().position(|p| Some(p.0) == at.split(':').next()) {
            self.page = i;
            self.find = Edit::default();
        }
    }
    fn tell(&mut self, code: u32, cx: &mut Cx) {
        let i = code as usize;
        match self.choice.take() {
            Some(Choice::Method) => {
                cx.cfg.prayer.method = i.checked_sub(1).and_then(|i| METHODS.get(i)).map_or(String::new(), |m| m.id.to_string());
                self.relook = true;
            }
            Some(Choice::Zone(d)) => {
                if let Some(l) = cx.cfg.zones.layouts.get(i) {
                    cx.cfg.zones.active.insert(d, l.name.clone());
                    self.save = true;
                }
            }
            Some(Choice::FirstPage) => {
                if let Some(p) = crate::tasks::PAGES.get(i) {
                    cx.cfg.tasks.first = p.0.into();
                    self.save = true;
                }
            }
            Some(Choice::Corner(c)) => {
                if let Some(k) = crate::daily::CORNERS.get(i) {
                    cx.cfg.daily.corners[c] = k.0.into();
                    self.relook = true;
                }
            }
            Some(Choice::Money(home)) => {
                if let Some(k) = dusk_core::money::CURRENCIES.get(i) {
                    *if home { &mut cx.cfg.money.home } else { &mut cx.cfg.money.second } = k.0.into();
                    self.save = true;
                }
            }
            None => {}
        }
    }
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let t = ui.t.clone();
        let narrow = ui.w < 760.0;
        let sw = if narrow { 64.0 } else { 237.0 };
        let f = self.chrome.begin(ui, cx, sw);
        self.chrome.title(ui, "settings", cx.t("Settings", "الإعدادات"), narrow);
        // ---- the shortcut that is being pressed comes before everything else that listens to keys
        if let Some(i) = self.catching {
            self.catch(ui, cx, i);
        }
        // ---- pages
        let view = rect(f.side.x, 70.0, sw, ui.h - 84.0);
        let sc = ui.scroll(id("pages", 0), view, PAGES.len() as f32 * 39.0);
        ui.clip(view);
        for (i, p) in PAGES.iter().enumerate() {
            let b = rect(view.x + 13.0, view.y + i as f32 * 39.0 - sc, sw - 26.0, 37.0);
            if ui.nav(id("page", i), b, p.1, if narrow { "" } else { cx.t(p.2, p.3) }, i == self.page && self.find.is_empty()) {
                self.page = i;
                self.find = Edit::default();
                self.catching = None;
                ui.scroll_to(id("rows", 0), 0.0);
                ui.again();
            }
        }
        ui.unclip();
        // ---- top
        let m = f.main;
        let title = if self.find.is_empty() { cx.t(PAGES[self.page].2, PAGES[self.page].3).to_string() } else { cx.t("Search", "بحث").to_string() };
        let right = self.chrome.left - 18.0;
        let w = (right - m.x - 220.0).clamp(120.0, 300.0);
        ui.text(rect(m.x + 26.0, 12.0, right - w - m.x - 40.0, 40.0), &title, t.head().size(20.0));
        ui.field(id("find", 0), rect(right - w, 15.0, w, 34.0), "search", &mut self.find, cx.t("Search settings", "ابحث في الإعدادات"));
        if ui.inp.combo(0x46, true, false, false) {
            ui.focus(id("find", 0));
        }
        ui.divider(m.x, 64.0, m.w);
        // ---- lines
        let v = rect(m.x + 26.0, 65.0, m.w - 52.0, ui.h - 66.0);
        let sc = ui.scroll(id("rows", 0), rect(m.x, v.y, m.w - 4.0, v.h), self.height);
        let mut r = Rows { x: v.x, y: v.y + 18.0 - sc, w: v.w - 8.0, view: v, find: self.find.text().trim().to_lowercase(), n: 0, shown: 0 };
        let top = r.y;
        ui.clip(rect(m.x, v.y, m.w, v.h));
        if r.find.is_empty() {
            self.page(ui, cx, &mut r, PAGES[self.page].0);
        } else {
            for p in PAGES {
                self.page(ui, cx, &mut r, p.0);
            }
            if r.shown == 0 {
                ui.icon_in("search-x", rect(v.x, v.y + 120.0, v.w, 50.0), 36.0, t.blue);
                ui.text(rect(v.x, v.y + 180.0, v.w, 30.0), cx.t("No setting has such a name", "لا يوجد إعداد بهذا الاسم"), t.head().size(18.0).center());
            }
        }
        ui.unclip();
        let all = r.y - top + 30.0;
        if (all - self.height).abs() > 0.5 {
            self.height = all;
            ui.again();
        }
        // ---- what was changed
        if let Some((what, whom, s)) = &self.picked
            && let Some(p) = taken(s)
        {
            let (what, whom) = (*what, whom.clone());
            self.picked = None;
            if let Some(p) = p {
                match what {
                    0 => {
                        let e = cx.cfg.to_toml().and_then(|s| std::fs::write(&p, s).map_err(|e| e.to_string()));
                        let s = cx.t("The settings were written", "كُتبت الإعدادات").to_string();
                        cx.say(e.err().unwrap_or(s));
                    }
                    1 => self.take(cx, std::path::Path::new(&p)),
                    3 => {
                        cx.cfg.daily.photos = dusk_core::files::parent(&p).unwrap_or_default();
                        cx.fetch_photos();
                        self.save = true;
                    }
                    4 => {
                        if let Some(m) = cx.cfg.modes.list.iter_mut().find(|m| m.id == whom) {
                            m.wall = p;
                            self.save = true;
                        }
                    }
                    _ => {
                        let s = cx.screens.iter().find(|s| s.id == whom).cloned();
                        cx.work.run(
                            move || screens::set_wallpaper(s.as_ref(), &p).is_ok(),
                            |ok, cx, _| {
                                if ok {
                                    cx.act(Act::Relook)
                                } else {
                                    cx.say(cx.t("Windows did not take this picture", "لم يقبل ويندوز هذه الصورة").to_string())
                                }
                            },
                        );
                    }
                }
            }
        }
        if let Some(n) = self.remove.clone() {
            let (r, x) = crate::table::dialog(ui, 460.0, 200.0, "settings", cx.t("Delete this profile?", "حذف هذا الملف؟"));
            ui.text(rect(r.x, r.y, r.w, 26.0), &n, t.strong());
            let a = crate::table::answers(ui, r, &[(cx.t("Cancel", "إلغاء"), Btn::Glass), (cx.t("Delete", "حذف"), Btn::Danger)]);
            if a == Some(1) {
                let _ = std::fs::remove_file(Self::profile_dir(cx).join(format!("{n}.toml")));
                self.read_profiles(cx);
            }
            if x || a.is_some() {
                self.remove = None;
                ui.again();
            }
        }
        if self.relook && !ui.inp.down {
            (self.relook, self.save) = (false, false);
            cx.act(Act::Relook);
        } else if self.save && !ui.inp.down {
            self.save = false;
            cx.save();
        }
        self.chrome.end(ui, cx);
    }
}
impl Settings {
    fn catch(&mut self, ui: &mut Ui, cx: &mut Cx, i: usize) {
        let keys = std::mem::take(&mut ui.inp.keys);
        for k in keys {
            if k.vk == vk::ESC {
                self.catching = None;
                ui.again();
                return;
            }
            let name = if [vk::BACK, vk::DEL].contains(&k.vk) && !k.ctrl && !k.alt { Some(String::new()) } else { input::combo_name(k.ctrl, k.alt, k.shift, k.vk) };
            if let Some(s) = name {
                *key_of(cx, i).2 = s;
                self.catching = None;
                cx.act(Act::Keys);
                self.save = true;
                ui.again();
            }
        }
    }
    fn page(&mut self, ui: &mut Ui, cx: &mut Cx, r: &mut Rows, page: &str) {
        let ar = cx.ar();
        let l = move |en: &'static str, a: &'static str| if ar { a } else { en };
        let t = ui.t.clone();
        let (mut look, mut save) = (false, false);
        match page {
            "general" => {
                let g = &mut cx.cfg.general;
                look |= r.pick(
                    ui,
                    "languages",
                    l("Language", "اللغة"),
                    l("Of Dusk itself. Windows keeps its own.", "لغة Dusk فقط. يبقى ويندوز كما هو."),
                    &mut g.arabic,
                    &[("English", false), ("العربية", true)],
                );
                look |= r.toggle(ui, "clock", l("24-hour clock", "نظام 24 ساعة"), "", &mut g.clock_24h);
                look |= r.toggle(ui, "timer", l("Show seconds", "إظهار الثواني"), l("In the upper bar", "في الشريط العلوي"), &mut cx.cfg.bar.seconds);
                if r.toggle(
                    ui,
                    "power",
                    l("Start with Windows", "التشغيل مع ويندوز"),
                    l("Only for you. No administrator rights are needed.", "لحسابك فقط ودون صلاحيات المسؤول."),
                    &mut self.auto,
                ) {
                    if let Err(e) = session::set_autostart(self.auto) {
                        cx.say(e.message());
                    }
                    self.auto = session::autostart();
                    cx.cfg.general.autostart = self.auto;
                    save = true;
                }
                let mut hide = cx.cfg.general.hide_taskbar;
                if r.toggle(
                    ui,
                    "panel-left",
                    l("Hide the Windows taskbar", "إخفاء شريط مهام ويندوز"),
                    l("While Dusk runs. It comes back when Dusk ends, even after a crash.", "أثناء عمل Dusk. ويعود عند إغلاقه حتى بعد الأعطال."),
                    &mut hide,
                ) {
                    cx.act(Act::ExplorerBar(hide));
                }
                save |= r.toggle(
                    ui,
                    "gauge",
                    l("Gaming mode", "وضع الألعاب"),
                    l("Something that fills the screen gets everything: Dusk hides and stops measuring.", "عند ملء الشاشة يختفي Dusk ويوقف القياس."),
                    &mut cx.cfg.general.gaming_mode,
                );
            }
            "appearance" => {
                let a = &mut cx.cfg.appearance;
                look |= r.pick(
                    ui,
                    "moon",
                    l("Mode", "الوضع"),
                    l("System follows Windows", "النظام يتبع ويندوز"),
                    &mut a.mode,
                    &[(l("Dark", "داكن"), Mode::Dark), (l("Light", "فاتح"), Mode::Light), (l("System", "النظام"), Mode::System)],
                );
                if let Some(c) = r.row(ui, "palette", l("Accent color", "لون التمييز"), "") {
                    for (i, k) in ACCENTS.iter().enumerate() {
                        let b = rect(c.r() - 18.0 - (ACCENTS.len() - i) as f32 * 32.0 + 4.0, c.cy() - 13.0, 26.0, 26.0);
                        let h = ui.hit(id("accent", i), b);
                        ui.circle(b.cx(), b.cy(), 9.5 + if h.hover { 1.5 } else { 0.0 }, C::hex(*k));
                        if a.accent == *k {
                            ui.stroke(b, 13.0, t.text, 1.6);
                        }
                        if h.click {
                            a.accent = *k;
                            look = true;
                        }
                    }
                }
                let pc = |v: f32| format!("{:.0}%", v * 100.0);
                look |= r.slider(ui, "type", l("Size", "الحجم"), l("On top of what fits each display", "إضافة إلى ما يناسب كل شاشة"), &mut a.scale, 0.7, 1.5, pc);
                look |= r.slider(
                    ui,
                    "layers",
                    l("Glass tint", "تعتيم الزجاج"),
                    l("Less lets more of the wallpaper through", "الأقل يُظهر الخلفية أكثر"),
                    &mut a.tint,
                    0.0,
                    1.0,
                    pc,
                );
                look |= r.slider(ui, "circle", l("Blur", "الضبابية"), "", &mut a.blur, 0.0, 48.0, |v| format!("{v:.0}"));
                look |= r.slider(ui, "sun", l("Color behind glass", "تشبع الألوان خلف الزجاج"), "", &mut a.saturation, 0.0, 2.0, pc);
                r.head(ui, l("Easier to see", "سهولة الرؤية"));
                look |= r.toggle(
                    ui,
                    "square",
                    l("Reduce transparency", "تقليل الشفافية"),
                    l("Solid surfaces instead of glass", "أسطح مصمتة بدل الزجاج"),
                    &mut a.reduce_transparency,
                );
                look |= r.toggle(ui, "eye", l("High contrast", "تباين عالٍ"), l("Brighter text and clear edges", "نص أوضح وحواف بارزة"), &mut a.high_contrast);
                look |= r.toggle(ui, "activity", l("Reduce motion", "تقليل الحركة"), l("Things appear at once", "تظهر العناصر مباشرة"), &mut a.reduce_motion);
                let mut gpu = a.gpu;
                if r.toggle(
                    ui,
                    "gpu",
                    l("Draw with the graphics card", "الرسم بكرت الشاشة"),
                    l("From the next start on. Uses more memory.", "من التشغيل القادم. يستهلك ذاكرة أكثر."),
                    &mut gpu,
                ) {
                    a.gpu = gpu;
                    save = true;
                }
            }
            "displays" => {
                for s in cx.screens.clone() {
                    let name = cx.screen_name(&s);
                    r.head(ui, &format!("{name} · {} × {} · {} Hz", s.full.w, s.full.h, s.hz));
                    let d = cx.cfg.displays.entry(s.id.clone()).or_default();
                    look |= r.slider(
                        ui,
                        "maximize",
                        &format!("{} · {name}", l("Size", "الحجم")),
                        l("Of everything Dusk shows there", "لكل ما يعرضه Dusk عليها"),
                        &mut d.scale,
                        0.6,
                        1.6,
                        |v| format!("{:.0}%", v * 100.0),
                    );
                    look |= r.toggle(ui, "panels-top-left", &format!("{} · {name}", l("Upper bar", "الشريط العلوي")), "", &mut d.bar);
                    look |= r.toggle(
                        ui,
                        "app-window",
                        &format!("{} · {name}", l("Dock", "المرسى")),
                        l("If it is not only on the main display", "إن لم يكن على الرئيسية فقط"),
                        &mut d.dock,
                    );
                }
                match r.buttons(
                    ui,
                    "monitor",
                    l("Resolution and order", "الدقة والترتيب"),
                    l("Windows keeps these", "يتولاها ويندوز"),
                    &[("eye", l("Identify", "تعريف"), Btn::Glass), ("external-link", l("Open", "فتح"), Btn::Glass)],
                ) {
                    Some(0) => cx.act(Act::Identify),
                    Some(_) => cx.act(Act::Open(Pin { name: "Windows".into(), target: "ms-settings:display".into(), args: String::new() })),
                    None => {}
                }
            }
            "bar" => {
                let b = &mut cx.cfg.bar;
                look |= r.toggle(ui, "panels-top-left", l("Upper bar", "الشريط العلوي"), "", &mut b.on);
                look |= r.toggle(ui, "monitor", l("Upper bar on every display", "الشريط على كل الشاشات"), "", &mut b.all_screens);
                look |= r.toggle(
                    ui,
                    "maximize",
                    l("Keep room for the bar", "حجز مكان للشريط"),
                    l("Maximized windows end below it", "تنتهي النوافذ المكبرة أسفله"),
                    &mut b.reserve,
                );
                r.head(ui, l("At the start", "في البداية"));
                look |= parts(ui, r, &mut b.left, &LEFT, l);
                r.head(ui, l("At the end", "في النهاية"));
                look |= parts(ui, r, &mut b.right, &RIGHT, l);
            }
            "dock" => {
                let d = &mut cx.cfg.dock;
                look |= r.toggle(ui, "app-window", l("Dock", "المرسى"), "", &mut d.on);
                look |= r.toggle(ui, "monitor", l("Dock on every display", "المرسى على كل الشاشات"), "", &mut d.all_screens);
                look |= r.pick(
                    ui,
                    "eye",
                    l("Hide", "الإخفاء"),
                    l("Smart: while a window needs the room", "الذكي: عندما تحتاج نافذة إلى المكان"),
                    &mut d.hide,
                    &[(l("Never", "أبدًا"), Hide::Never), (l("Smart", "ذكي"), Hide::Smart), (l("Always", "دائمًا"), Hide::Always)],
                );
                look |= r.toggle(
                    ui,
                    "activity",
                    l("Show running programs", "إظهار البرامج المفتوحة"),
                    l("Also those that are not pinned", "حتى غير المثبتة"),
                    &mut d.show_running,
                );
                look |= r.slider(ui, "image", l("Icon size", "حجم الأيقونات"), "", &mut d.icon, 32.0, 72.0, |v| format!("{v:.0}"));
                look |= r.slider(ui, "search", l("Magnification", "التكبير"), l("Under the mouse", "تحت المؤشر"), &mut d.magnify, 0.0, 0.8, |v| {
                    format!("{:.0}%", v * 100.0)
                });
            }
            "desktop" => {
                r.head(ui, l("Cards on the desktop", "بطاقات سطح المكتب"));
                for (k, en, a) in crate::desk::KINDS {
                    let icon = match k {
                        "clock" => "clock",
                        "prayer" => "moon",
                        "notes" => "notebook-pen",
                        "system" => "activity",
                        "media" => "music",
                        "calendar" => "calendar",
                        "cities" => "globe",
                        "photo" => "image",
                        _ => "cloud",
                    };
                    let mut on = cx.cfg.widgets.iter().any(|w| w.kind == k);
                    if r.toggle(ui, icon, l(en, a), "", &mut on) {
                        if on {
                            crate::desk::add(cx, k)
                        } else {
                            cx.cfg.widgets.retain(|w| w.kind != k)
                        }
                        look = true;
                    }
                }
                r.head(ui, l("Wallpaper", "الخلفية"));
                for s in cx.screens.clone() {
                    let n = cx.screen_name(&s);
                    if r.buttons(
                        ui,
                        "image",
                        &format!("{} · {n}", l("Wallpaper", "الخلفية")),
                        l("Changes the wallpaper of Windows", "يغيّر خلفية ويندوز"),
                        &[("folder-open", l("Choose", "اختيار"), Btn::Glass)],
                    )
                    .is_some()
                    {
                        self.ask(cx, 2, &s.id, false, "", "*.jpg;*.jpeg;*.png;*.bmp;*.webp");
                    }
                }
            }
            "daily" => self.daily(ui, cx, r, &mut save),
            "modes" => self.modes(ui, cx, r, &mut save),
            "prayer" => self.prayer(ui, cx, r, &mut look, &mut save),
            "zones" => {
                let z = &mut cx.cfg.zones;
                if r.toggle(ui, "layout-grid", l("Zones", "المناطق"), l("Windows that are dragged snap into them", "تنطبق فيها النوافذ عند سحبها"), &mut z.on)
                {
                    save = true;
                    cx.cmds.push(Act::Keys);
                }
                let mut k = ["shift", "ctrl", "alt"].iter().position(|k| *k == z.key).unwrap_or(0);
                if r.pick(
                    ui,
                    "keyboard",
                    l("Key while dragging", "المفتاح أثناء السحب"),
                    l("The zones show while it is held", "تظهر المناطق أثناء الضغط عليه"),
                    &mut k,
                    &[("Shift", 0), ("Ctrl", 1), ("Alt", 2)],
                ) {
                    z.key = ["shift", "ctrl", "alt"][k].into();
                    save = true;
                }
                for (icon, n, v) in [
                    ("columns-3", l("Space between zones", "المسافة بين المناطق"), &mut z.gap),
                    ("maximize", l("Space at the edge", "المسافة عند الحافة"), &mut z.margin),
                ] {
                    let mut f = *v as f32;
                    if r.slider(ui, icon, n, "", &mut f, 0.0, 48.0, |v| format!("{v:.0}")) {
                        *v = f.round() as i32;
                        save = true;
                    }
                }
                save |= r.toggle(ui, "list", l("Numbers in zones", "أرقام في المناطق"), "", &mut z.numbers);
                for s in cx.screens.clone() {
                    let n = cx.screen_name(&s);
                    let now = cx.cfg.layout_for(&s.id, s.portrait()).name.clone();
                    if let Some(b) = r.row(ui, "monitor", &format!("{} · {n}", l("Layout", "التخطيط")), "") {
                        let w = ui.button_width("chevron-down", &now);
                        let k = rect(b.r() - 14.0 - w, b.cy() - 17.0, w, 34.0);
                        if ui.button(id(&s.id, 3), k, "chevron-down", &now, Btn::Glass) {
                            self.choice = Some(Choice::Zone(s.id.clone()));
                            let v = cx
                                .cfg
                                .zones
                                .layouts
                                .iter()
                                .enumerate()
                                .map(|(i, x)| Item::new("layout-grid", x.name.clone(), Act::Tell(i as u32)).checked(x.name == now))
                                .collect();
                            let at = cx.px(ui, k.x, k.b() + 4.0);
                            cx.act(Act::Menu(v, at));
                        }
                    }
                }
                if r.buttons(
                    ui,
                    "pencil",
                    l("Layouts", "التخطيطات"),
                    l("Make your own, for any display", "أنشئ تخطيطاتك لأي شاشة"),
                    &[("layout-grid", l("Open the editor", "فتح المحرر"), Btn::Primary)],
                )
                .is_some()
                {
                    cx.act(Act::ZoneEditor);
                }
            }
            "apps" => {
                r.head(ui, l("File Explorer", "مستكشف الملفات"));
                let f = &mut cx.cfg.files;
                save |= r.pick(
                    ui,
                    "list",
                    l("View", "العرض"),
                    "",
                    &mut f.view,
                    &[
                        (l("Details", "تفاصيل"), Look::Details),
                        (l("Icons", "أيقونات"), Look::Grid),
                        (l("List", "قائمة"), Look::List),
                        (l("Columns", "أعمدة"), Look::Columns),
                    ],
                );
                save |= r.toggle(ui, "eye", l("Show hidden files", "إظهار الملفات المخفية"), "", &mut f.hidden);
                save |= r.toggle(ui, "panel-right", l("Preview", "المعاينة"), "", &mut f.preview);
                save |= r.toggle(
                    ui,
                    "trash-2",
                    l("Ask before deleting", "السؤال قبل الحذف"),
                    l("Deleting for good always asks", "الحذف النهائي يسأل دائمًا"),
                    &mut f.confirm_delete,
                );
                r.head(ui, l("Task Manager", "مدير المهام"));
                let k = &mut cx.cfg.tasks;
                save |= r.pick(ui, "refresh-cw", l("Measure", "القياس"), "", &mut k.interval_ms, &[("0.5 s", 500), ("1 s", 1000), ("2 s", 2000), ("5 s", 5000)]);
                save |= r.toggle(
                    ui,
                    "bell",
                    l("Tell me when something runs out", "التنبيه عند نفاد الموارد"),
                    l("Memory, processor or a drive, while they are measured", "الذاكرة أو المعالج أو القرص أثناء القياس"),
                    &mut k.alerts,
                );
                let now = crate::tasks::PAGES.iter().find(|p| p.0 == k.first).map_or("", |p| l(p.2, p.3));
                if r.buttons(ui, "app-window", l("Opens with", "يفتح على"), "", &[("chevron-down", now, Btn::Glass)]).is_some() {
                    self.choice = Some(Choice::FirstPage);
                    let v = crate::tasks::PAGES
                        .iter()
                        .enumerate()
                        .map(|(i, p)| Item::new(p.1, l(p.2, p.3), Act::Tell(i as u32)).checked(p.0 == cx.cfg.tasks.first))
                        .collect();
                    let at = cx.px(ui, ui.mouse().0 - 160.0, ui.mouse().1 + 16.0);
                    cx.act(Act::Menu(v, at));
                }
            }
            "keys" => {
                for i in [0, 1, 2, 3, 4, 5, 7, 8, 9, 10, 6] {
                    let (en, a, v) = key_of(cx, i);
                    let v = v.clone();
                    let here = self.catching == Some(i);
                    let about = if here {
                        l("Press the keys now. Esc leaves it, Delete switches it off.", "اضغط المفاتيح الآن. Esc للإلغاء وDelete للتعطيل.")
                    } else if i == 6 {
                        l("With an arrow. Write only what is held.", "مع سهم. المفاتيح المضغوطة فقط.")
                    } else if i == 8 {
                        l("Without colors, sizes and links", "دون ألوان وأحجام وروابط")
                    } else if i == 10 {
                        l("Turns selected text like “lvpfh” into “مرحبا”, and back", "يحوّل النص المحدد مثل «اثممخ» إلى «hello» والعكس")
                    } else {
                        ""
                    };
                    if i == 6 {
                        let mut k = ["Ctrl+Alt", "Win+Ctrl", ""].iter().position(|k| *k == v).unwrap_or(0);
                        if r.pick(ui, "keyboard", l(en, a), about, &mut k, &[("Ctrl+Alt", 0), ("Win+Ctrl", 1), (l("Off", "معطل"), 2)]) {
                            *key_of(cx, 6).2 = ["Ctrl+Alt", "Win+Ctrl", ""][k].into();
                            cx.act(Act::Keys);
                            save = true;
                        }
                        continue;
                    }
                    let s = if here {
                        l("Listening…", "بانتظار المفاتيح…").to_string()
                    } else if v.is_empty() {
                        l("Off", "معطل").into()
                    } else {
                        v
                    };
                    if r.buttons(ui, "keyboard", l(en, a), about, &[("", &s, if here { Btn::Primary } else { Btn::Glass })]).is_some() {
                        self.catching = if here { None } else { Some(i) };
                        ui.mem.focus = None;
                        ui.again();
                    }
                }
            }
            "backup" => {
                match r.buttons(
                    ui,
                    "save",
                    l("All settings as a file", "كل الإعدادات في ملف"),
                    l("To keep or to take to another PC", "للحفظ أو النقل إلى جهاز آخر"),
                    &[("arrow-up", l("Export", "تصدير"), Btn::Glass), ("download", l("Import", "استيراد"), Btn::Glass)],
                ) {
                    Some(0) => self.ask(cx, 0, "", true, "dusk-settings.toml", "*.toml"),
                    Some(_) => self.ask(cx, 1, "", false, "", "*.toml"),
                    None => {}
                }
                r.head(ui, l("Profiles", "الملفات الشخصية"));
                if let Some(b) = r.row(ui, "user", l("Save as a profile", "حفظ كملف شخصي"), l("Work, home, presentation…", "العمل، المنزل، العرض…"))
                {
                    let s = l("Save", "حفظ");
                    let w = ui.button_width("", s);
                    let did = ui.field(id("profile", 0), rect(b.r() - 24.0 - w - 190.0, b.cy() - 17.0, 190.0, 34.0), "pencil", &mut self.name, l("Name", "الاسم"));
                    if ui.button(id("profile", 1), rect(b.r() - 14.0 - w, b.cy() - 17.0, w, 34.0), "", s, Btn::Primary) || did.enter {
                        let n = self.name.text().trim().to_string();
                        if dusk_core::files::name_problem(&n).is_some() {
                            cx.say(l("This name cannot be used", "لا يمكن استخدام هذا الاسم"));
                        } else if let Err(e) = cx.cfg.save(&Self::profile_dir(cx).join(format!("{n}.toml"))) {
                            cx.say(e);
                        } else {
                            self.name = Edit::default();
                            cx.say(format!("{}: {n}", l("Saved", "تم الحفظ")));
                        }
                        self.read_profiles(cx);
                        ui.again();
                    }
                }
                if r.y < 220.0 && self.profiles.is_empty() {
                    self.read_profiles(cx);
                }
                for n in self.profiles.clone().iter().filter(|n| !n.ends_with(".backup")) {
                    match r.buttons(ui, "user", n, "", &[("trash-2", "", Btn::Plain), ("check", l("Use", "استخدام"), Btn::Glass)]) {
                        Some(0) => self.remove = Some(n.clone()),
                        Some(_) => {
                            let p = Self::profile_dir(cx).join(format!("{n}.toml"));
                            self.take(cx, &p);
                        }
                        None => {}
                    }
                }
            }
            _ => {
                // Lies beside the program when Dusk came as a whole.
                if let Some(d) = std::env::current_exe().ok().and_then(|e| Some(e.parent()?.join("edge"))).filter(|d| d.exists())
                    && r.buttons(
                        ui,
                        "globe",
                        "Microsoft Edge",
                        l("A theme and a glass new tab. Edge adds them itself: how is in README.", "سمة وتبويب زجاجي. يضيفهما Edge بنفسه، والخطوات في README."),
                        &[("folder-open", l("Show", "إظهار"), Btn::Glass)],
                    )
                    .is_some()
                {
                    cx.act(Act::App("files", d.display().to_string()));
                }
                let go = [
                    (
                        "app-window",
                        l("Bring lost windows back", "استعادة النوافذ الضائعة"),
                        l("Moves windows that no display shows", "ينقل النوافذ الخارجة عن الشاشات"),
                        "undo-2",
                        l("Bring back", "استعادة"),
                        Act::RecoverWindows,
                    ),
                    (
                        "panel-left",
                        l("Show the Windows taskbar", "إظهار شريط مهام ويندوز"),
                        l("dusk-recovery.exe does the same without Dusk", "يقوم dusk-recovery.exe بالأمر نفسه دون Dusk"),
                        "eye",
                        l("Show", "إظهار"),
                        Act::ExplorerBar(false),
                    ),
                    (
                        "folder",
                        l("Settings and log", "الإعدادات والسجل"),
                        l("Both stay on this PC", "يبقيان على هذا الجهاز"),
                        "folder-open",
                        l("Open folder", "فتح المجلد"),
                        Act::App("files", cx.file.parent().map_or(String::new(), |p| p.display().to_string())),
                    ),
                    ("refresh-cw", l("Start Dusk again", "إعادة تشغيل Dusk"), "", "refresh-cw", l("Restart", "إعادة التشغيل"), Act::Restart),
                    ("power", l("End Dusk", "إنهاء Dusk"), l("Windows is as it was before", "يعود ويندوز كما كان"), "power", l("Quit", "إنهاء"), Act::Quit),
                ];
                for (icon, a, b, i2, s, act) in go {
                    if r.buttons(ui, icon, a, b, &[(i2, s, Btn::Glass)]).is_some() {
                        cx.act(act);
                    }
                }
                r.row(
                    ui,
                    "info",
                    &format!("Dusk {}", env!("CARGO_PKG_VERSION")),
                    l("Icons: Lucide (ISC licence). Weather and towns: Open-Meteo.", "الأيقونات: Lucide (رخصة ISC). الطقس والمدن: Open-Meteo."),
                );
            }
        }
        self.relook |= look;
        self.save |= save;
    }
    fn modes(&mut self, ui: &mut Ui, cx: &mut Cx, r: &mut Rows, save: &mut bool) {
        let ar = cx.ar();
        let l = move |en: &'static str, a: &'static str| if ar { a } else { en };
        let t = ui.t.clone();
        let top = r.y;
        // ---- night light
        r.head(ui, l("Night light", "الضوء الليلي"));
        let (from, to) = crate::modes::hours(cx);
        let town = cx.sun().is_some();
        let about = if cx.modes.able == Some(false) {
            l("No display here lets programs warm its colors", "لا تسمح أي شاشة هنا بتدفئة ألوانها من البرامج").to_string()
        } else {
            format!("{} {} {} {}", l("Warmer colors from", "ألوان أدفأ من"), cx.clock(from), l("to", "إلى"), cx.clock(to))
        };
        let lit = crate::modes::lit(cx);
        let on = cx.cfg.night.on;
        if let Some(b) = r.row(ui, "lamp", l("Night light", "الضوء الليلي"), &about) {
            let s = if lit { l("Off for now", "إيقافه الآن") } else { l("On for now", "تشغيله الآن") };
            let w = ui.button_width("", s);
            if ui.button(id("night", 2), rect(b.r() - 84.0 - w, b.cy() - 17.0, w, 34.0), "", s, Btn::Glass) {
                crate::modes::by_hand(cx, !lit);
                ui.again();
            }
            let mut v = on;
            if ui.toggle(id("night", 1), b.r() - 18.0, b.cy(), &mut v) {
                cx.cfg.night.on = v;
                cx.modes.free();
                *save = true;
            }
        }
        if r.slider(
            ui,
            "sunset",
            l("How warm", "درجة الدفء"),
            l("Shown for five seconds while you choose", "تظهر خمس ثوانٍ أثناء الاختيار"),
            &mut cx.cfg.night.warm,
            0.05,
            1.0,
            |v| format!("{:.0}%", v * 100.0),
        ) {
            crate::modes::trial(cx);
            *save = true;
        }
        let n = &mut cx.cfg.night;
        *save |= r.pick(
            ui,
            "sunrise",
            l("When", "متى"),
            if town {
                l("Maghrib to Fajr, or your own times", "من المغرب إلى الفجر، أو أوقاتك")
            } else {
                l("Choose your town for Maghrib to Fajr", "اختر مدينتك ليعمل من المغرب إلى الفجر")
            },
            &mut n.sun,
            &[(l("With the sun", "مع الشمس"), true), (l("Own times", "أوقاتي"), false)],
        );
        if !n.sun || !town {
            let h24 = cx.cfg.general.clock_24h;
            let n = &mut cx.cfg.night;
            for (icon, s, v) in [("sunset", l("Begins", "يبدأ"), &mut n.from), ("sunrise", l("Ends", "ينتهي"), &mut n.to)] {
                let mut f = *v as f32;
                if r.slider(ui, icon, s, "", &mut f, 0.0, 1425.0, |v| dusk_core::dates::clock((v / 15.0).round() as i32 * 15, h24)) {
                    *v = (f / 15.0).round() as i32 * 15;
                    *save = true;
                }
            }
        }
        let n = &mut cx.cfg.night;
        let mut f = n.slow as f32;
        if r.slider(
            ui,
            "history",
            l("Slowly, within", "تدريجيًا خلال"),
            l("At the start and at the end", "في البداية والنهاية"),
            &mut f,
            0.0,
            90.0,
            |v| format!("{v:.0} {}", l("min", "د")),
        ) {
            n.slow = f.round() as i32;
            *save = true;
        }
        *save |= r.toggle(
            ui,
            "gamepad-2",
            l("Real colors in games", "الألوان الأصلية في الألعاب"),
            l("Off while something fills the whole screen", "يتوقف عندما يملأ شيء الشاشة كلها"),
            &mut n.games,
        );
        // ---- modes
        if self.jump && self.height > 1.0 {
            self.jump = false;
            ui.scroll_to(id("rows", 0), r.y - top);
            ui.again();
        }
        r.head(ui, l("Modes", "الأوضاع"));
        if r.toggle(
            ui,
            "keyboard",
            l("Shortcuts for modes", "اختصارات للأوضاع"),
            l("Ctrl+Alt+1 for the first one, and so on. Again: back.", "للأول Ctrl+Alt+1 وهكذا، ومرة أخرى للعودة"),
            &mut cx.cfg.modes.keys,
        ) {
            cx.act(Act::Keys);
            *save = true;
        }
        *save |= r.toggle(
            ui,
            "app-window",
            l("Put windows at their places", "وضع النوافذ في أماكنها"),
            l("Going back moves them to where they were", "عند العودة ترجع إلى حيث كانت"),
            &mut cx.cfg.modes.place,
        );
        let count = cx.cfg.modes.list.len();
        if r.find.is_empty() {
            // Which one is changed below.
            let n = count + (count < 9) as usize;
            let w = ((r.w - (n as f32 - 1.0) * 8.0) / n as f32).min(150.0);
            for i in 0..n {
                let b = rect(r.x + i as f32 * (w + 8.0), r.y + 4.0, w, 44.0);
                let m = cx.cfg.modes.list.get(i).cloned();
                let (icon, name) = m.as_ref().map_or(("plus".to_string(), l("New", "جديد").to_string()), |m| (m.icon.clone(), dusk_core::modes::name(m, ar)));
                let h = ui.hit(id("pick", i), b);
                let me = i == self.mode && m.is_some();
                ui.fill(b, 12.0, if me { t.accent.a(0.45) } else { t.fill });
                ui.stroke(b, 12.0, t.line, 1.0);
                ui.wash(id("pick", i), b, 12.0, &h);
                ui.icon(&icon, b.x + 13.0, b.cy(), 17.0, t.text);
                ui.text(rect(b.x + 38.0, b.y, b.w - 44.0, b.h), &name, t.body());
                if h.click {
                    let i = if m.is_some() { i } else { dusk_core::modes::add(&mut cx.cfg.modes) };
                    if m.is_none() {
                        cx.act(Act::Keys);
                        *save = true;
                    }
                    self.choose_mode(i, cx);
                    ui.again();
                }
            }
            r.y += 62.0;
        }
        let Some(mut m) = cx.cfg.modes.list.get(self.mode).cloned() else {
            self.mode = 0;
            return ui.again();
        };
        let old = m.clone();
        let (name, on) = (dusk_core::modes::name(&m, ar), cx.cfg.modes.now == m.id);
        let what = crate::modes::about(cx, &m);
        let what = if what.is_empty() { l("Nothing is chosen for it yet", "لم تختر له شيئًا بعد").to_string() } else { what };
        let (a, b) = (("", if on { l("Do it again", "تطبيقه من جديد") } else { l("Start", "تشغيل") }, Btn::Primary), ("undo-2", l("Back", "العودة"), Btn::Glass));
        let both = [b, a];
        match r.buttons(ui, &m.icon, &name, &what, if on { &both } else { &both[1..] }) {
            Some(0) if on => crate::modes::go(cx, ""),
            Some(_) => {
                let who = m.id.clone();
                crate::modes::go(cx, &who)
            }
            None => {}
        }
        if let Some(b) = r.row(ui, "pencil", l("Name", "الاسم"), "") {
            ui.field(id("mname", 0), rect(b.r() - 254.0, b.cy() - 17.0, 240.0, 34.0), "", &mut self.mode_name, &name);
            m.name = self.mode_name.text().chars().take(24).collect();
        }
        if let Some(b) = r.row(ui, "palette", l("Sign", "الرمز"), "") {
            let n = crate::modes::ICONS.len() as f32;
            let w = ((b.w - 220.0) / n).min(34.0);
            for (i, k) in crate::modes::ICONS.iter().enumerate() {
                let q = rect(b.r() - 14.0 - (n - i as f32) * w, b.cy() - 16.0, w - 2.0, 32.0);
                if m.icon == *k {
                    ui.fill(q, 9.0, t.accent.a(0.5));
                }
                if ui.icon_button(id("micon", i), q, k, 16.0, "") {
                    m.icon = k.to_string();
                }
            }
        }
        let c = [("", l("Take what is open now", "خذ المفتوح الآن"), Btn::Glass)];
        if r.buttons(ui, "rocket", l("Programs", "البرامج"), l("Opened at their places. What runs is not closed.", "تُفتح في أماكنها. لا يُغلق ما يعمل."), &c).is_some()
        {
            m.apps = crate::modes::open_now(cx);
            if m.apps.is_empty() {
                cx.say(l("No program is open", "لا يوجد برنامج مفتوح").to_string());
            }
        }
        if r.find.is_empty() {
            let mut out = None;
            for (i, a) in m.apps.iter().enumerate() {
                let k = rect(r.x + 30.0, r.y, r.w - 30.0, 40.0);
                let pic = cx.icon(ui.g, if a.target.is_empty() { &a.path } else { &a.target });
                ui.image(&pic, rect(k.x + 10.0, k.y + 8.0, 24.0, 24.0), 4.0);
                ui.text(rect(k.x + 46.0, k.y, k.w - 110.0, k.h), &a.name, t.body());
                if ui.icon_button(id("mapp", i), rect(k.r() - 48.0, k.y + 3.0, 34.0, 34.0), "x", 15.0, l("Remove", "إزالة")) {
                    out = Some(i);
                }
                r.y += 42.0;
            }
            if let Some(i) = out {
                m.apps.remove(i);
            }
            if !m.apps.is_empty() {
                r.y += 8.0;
            }
        }
        let wall = if m.wall.is_empty() { l("Stays as it is", "تبقى كما هي").to_string() } else { m.wall.rsplit('\\').next().unwrap_or("").to_string() };
        let c = [("x", "", Btn::Glass), ("folder-open", l("Choose", "اختيار"), Btn::Glass)];
        match r.buttons(ui, "image", l("Wallpaper of this mode", "خلفية هذا الوضع"), &wall, if m.wall.is_empty() { &c[1..] } else { &c }) {
            Some(0) if !m.wall.is_empty() => m.wall.clear(),
            Some(_) => self.ask(cx, 4, &m.id, false, "", "*.jpg;*.jpeg;*.png;*.bmp;*.webp"),
            None => {}
        }
        let mut f = m.volume.max(-5) as f32;
        if m.volume < 0 {
            f = -5.0;
        }
        if r.slider(
            ui,
            "volume-2",
            l("Volume of this mode", "صوت هذا الوضع"),
            l("Far left: it stays as it is", "أقصى البداية: يبقى كما هو"),
            &mut f,
            -5.0,
            100.0,
            |v| {
                if v < 0.0 { "—".into() } else { format!("{v:.0}%") }
            },
        ) {
            m.volume = if f < 0.0 { -1 } else { f.round() as i32 };
        }
        let mut k = ["", "dark", "light"].iter().position(|k| *k == m.look).unwrap_or(0);
        if r.pick(ui, "moon", l("Look of Dusk", "مظهر Dusk"), "", &mut k, &[(l("As it is", "كما هو"), 0), (l("Dark", "داكن"), 1), (l("Light", "فاتح"), 2)])
        {
            m.look = ["", "dark", "light"][k].into();
        }
        r.toggle(
            ui,
            "bell-off",
            l("Quiet", "هدوء"),
            l("No songs, hints or offers. Timers, reminders and prayers still come.", "دون أغانٍ وتلميحات. تبقى المؤقتات والتذكيرات والصلاة."),
            &mut m.quiet,
        );
        let mut gone = false;
        if m.id.starts_with("own") {
            let s = if self.drop_mode { l("Really delete", "تأكيد الحذف") } else { l("Delete", "حذف") };
            if r.buttons(ui, "trash-2", l("Delete this mode", "حذف هذا الوضع"), "", &[("", s, if self.drop_mode { Btn::Danger } else { Btn::Glass })]).is_some()
            {
                gone = std::mem::replace(&mut self.drop_mode, true);
                ui.again();
            }
        }
        if gone {
            if on {
                crate::modes::go(cx, "");
            }
            cx.cfg.modes.list.remove(self.mode);
            self.choose_mode(0, cx);
            cx.act(Act::Keys);
            *save = true;
        } else if m != old {
            cx.cfg.modes.list[self.mode] = m;
            *save = true;
            ui.again();
        }
    }
    fn daily(&mut self, ui: &mut Ui, cx: &mut Cx, r: &mut Rows, save: &mut bool) {
        let ar = cx.ar();
        let l = move |en: &'static str, a: &'static str| if ar { a } else { en };
        let t = ui.t.clone();
        r.head(ui, l("In Start", "في ابدأ"));
        *save |= r.toggle(
            ui,
            "check",
            l("Commands in plain words", "أوامر بكلمات عادية"),
            l("“volume 30”, “shut down in 20 minutes”, “dark mode”", "«الصوت 30»، «أطفئ الجهاز بعد 20 دقيقة»، «وضع داكن»"),
            &mut cx.cfg.daily.orders,
        );
        if r.toggle(
            ui,
            "chart-pie",
            l("Currencies", "العملات"),
            l("Gets one table of rates a day. What you type stays here.", "يجلب جدول أسعار واحدًا يوميًا. ما تكتبه يبقى هنا."),
            &mut cx.cfg.money.on,
        ) {
            *save = true;
            cx.act(Act::Do(Job::Rates));
        }
        if cx.cfg.money.on {
            let (a, b) = (cx.cfg.money.home.clone(), cx.cfg.money.second.clone());
            let n = |c: &str| format!("{c} · {}", dusk_core::money::name(c, ar));
            let about = match &cx.daily.rates {
                Some(x) => {
                    let d = dusk_core::dates::from_number(x.at.div_euclid(86400));
                    format!("{} {} {}. Rates By Exchange Rate API", l("From", "بتاريخ"), d.d, dusk_core::dates::month_name(d.m, ar, true))
                }
                None if cx.daily.fetching => l("On their way", "جارٍ الجلب").into(),
                None => l("The rates could not be reached yet", "تعذّر الوصول إلى الأسعار بعد").into(),
            };
            if let Some(i) = r.buttons(ui, "globe", l("Yours, and the other one", "عملتك والعملة الأخرى"), &about, &[("", &a, Btn::Glass), ("", &b, Btn::Glass)])
            {
                self.choice = Some(Choice::Money(i == 0));
                let now = if i == 0 { a } else { b };
                let v = dusk_core::money::CURRENCIES.iter().enumerate().map(|(i, c)| Item::new("", n(c.0), Act::Tell(i as u32)).checked(c.0 == now)).collect();
                let at = cx.px(ui, ui.mouse().0 - 200.0, ui.mouse().1 + 16.0);
                cx.act(Act::Menu(v, at));
            }
        }
        r.head(ui, l("Clipboard", "الحافظة"));
        if r.toggle(
            ui,
            "clipboard-list",
            l("Remember what was copied", "تذكّر ما نُسخ"),
            l("In memory only. What password managers mark is left out.", "في الذاكرة فقط، دون ما تحميه برامج كلمات المرور."),
            &mut cx.cfg.clipboard.on,
        ) {
            if !cx.cfg.clipboard.on {
                cx.daily.clips.0.clear();
            }
            *save = true;
        }
        *save |= r.pick(
            ui,
            "list",
            l("How many", "العدد"),
            l("Pinned ones always stay", "المثبتة تبقى دائمًا"),
            &mut cx.cfg.clipboard.most,
            &[("10", 10), ("25", 25), ("50", 50), ("100", 100)],
        );
        *save |= r.toggle(
            ui,
            "arrow-up-right",
            l("Paste at once", "اللصق مباشرة"),
            l("What is chosen goes into the window in front", "يُلصق ما تختاره في النافذة الأمامية"),
            &mut cx.cfg.clipboard.paste,
        );
        r.head(ui, l("Time", "الوقت"));
        for (icon, n, v, lo, hi) in [
            ("timer", l("Focus", "التركيز"), &mut cx.cfg.daily.focus_min, 5.0, 90.0),
            ("coffee", l("Break after it", "الاستراحة بعده"), &mut cx.cfg.daily.break_min, 1.0, 30.0),
        ] {
            let mut f = *v as f32;
            if r.slider(ui, icon, n, "", &mut f, lo, hi, |v| format!("{v:.0} {}", l("min", "د"))) {
                *v = f.round() as u32;
                *save = true;
            }
        }
        let d = &mut cx.cfg.daily;
        *save |=
            r.toggle(ui, "eye", l("Rest the eyes", "إراحة العينين"), l("Every 20 minutes: look away for 20 seconds", "كل 20 دقيقة: انظر بعيدًا 20 ثانية"), &mut d.eyes);
        *save |= r.toggle(ui, "volume-2", l("Sound for timers and reminders", "صوت للمؤقتات والتذكيرات"), "", &mut d.sound);
        if let Some(b) = r.row(ui, "globe", l("World clocks", "ساعات العالم"), l("For the card on the desktop", "للبطاقة على سطح المكتب")) {
            ui.field(id("city", 0), rect(b.r() - 254.0, b.cy() - 17.0, 240.0, 34.0), "search", &mut self.city, l("City or country", "مدينة أو دولة"));
            let q = dusk_core::search::normal(self.city.text().trim());
            let mine = cx.cfg.daily.cities.clone();
            let list: Vec<_> = if q.is_empty() {
                mine.iter().filter_map(|c| dusk_core::cities::by_id(c)).collect()
            } else {
                dusk_core::cities::CITIES.iter().filter(|c| [c.1, c.2, c.3].iter().any(|n| dusk_core::search::normal(n).contains(&q))).take(6).collect()
            };
            for (i, c) in list.into_iter().enumerate() {
                let k = rect(b.x + 30.0, r.y, b.w - 30.0, 38.0);
                let n = id("city", 1 + i);
                let h = ui.hit(n, k);
                ui.wash(n, k, 10.0, &h);
                let on = mine.iter().any(|m| m == c.0);
                ui.icon(if on { "circle-check" } else { "circle" }, k.x + 14.0, k.cy(), 16.0, if on { t.ok } else { t.text2 });
                ui.text(rect(k.x + 42.0, k.y, k.w - 60.0, k.h), l(c.1, c.2), t.body());
                if h.click {
                    if on {
                        cx.cfg.daily.cities.retain(|m| m != c.0);
                    } else if mine.len() < 8 {
                        cx.cfg.daily.cities.push(c.0.into());
                    }
                    cx.fetch_cities();
                    self.relook = true;
                    ui.again();
                }
                r.y += 40.0;
            }
            r.y += 8.0;
        }
        let p = cx.cfg.daily.photos.clone();
        let about = if p.is_empty() {
            l("Choose one picture; the card shows its whole folder", "اختر صورة واحدة؛ تعرض البطاقة مجلدها كاملًا").to_string()
        } else {
            p
        };
        if r.buttons(ui, "image", l("Photo card", "بطاقة الصور"), &about, &[("folder-open", l("Choose", "اختيار"), Btn::Glass)]).is_some() {
            self.ask(cx, 3, "", false, "", "*.jpg;*.jpeg;*.png;*.bmp;*.webp");
        }
        r.head(ui, l("Notices", "التنبيهات"));
        let d = &mut cx.cfg.daily;
        *save |= r.toggle(
            ui,
            "volume-1",
            l("Show changes in the bar", "إظهار التغييرات في الشريط"),
            l("Volume, song, keyboard language, microphone", "الصوت والأغنية ولغة الكتابة والميكروفون"),
            &mut d.island,
        );
        *save |= r.toggle(
            ui,
            "camera",
            l("Camera and microphone in use", "استخدام الكاميرا والميكروفون"),
            l("The bar shows who uses them, as Windows notes it", "يُظهر الشريط من يستخدمهما كما يسجله ويندوز"),
            &mut d.uses,
        );
        *save |= r.toggle(
            ui,
            "rocket",
            l("New programs at startup", "برامج جديدة عند البدء"),
            l("Tells when something adds itself", "ينبّه عندما يضيف برنامج نفسه"),
            &mut d.newcomers,
        );
        r.head(ui, l("Hot corners", "زوايا الشاشة"));
        let names = [l("Top left", "أعلى اليسار"), l("Top right", "أعلى اليمين"), l("Bottom left", "أسفل اليسار"), l("Bottom right", "أسفل اليمين")];
        for (i, n) in names.into_iter().enumerate() {
            let now = cx.cfg.daily.corners[i].clone();
            let what = crate::daily::CORNERS.iter().find(|c| c.0 == now).unwrap_or(&crate::daily::CORNERS[0]);
            let about = if i == 0 { l("Rest the mouse there for a moment", "أبقِ المؤشر هناك لحظة") } else { "" };
            if r.buttons(ui, "maximize", n, about, &[("chevron-down", l(what.1, what.2), Btn::Glass)]).is_some() {
                self.choice = Some(Choice::Corner(i));
                let v = crate::daily::CORNERS.iter().enumerate().map(|(i, c)| Item::new("", l(c.1, c.2), Act::Tell(i as u32)).checked(c.0 == now)).collect();
                let at = cx.px(ui, ui.mouse().0 - 160.0, ui.mouse().1 + 16.0);
                cx.act(Act::Menu(v, at));
            }
        }
    }
    fn prayer(&mut self, ui: &mut Ui, cx: &mut Cx, r: &mut Rows, look: &mut bool, save: &mut bool) {
        let ar = cx.ar();
        let l = move |en: &'static str, a: &'static str| if ar { a } else { en };
        let t = ui.t.clone();
        let p = cx.cfg.prayer.place.clone();
        let about = if p.known() {
            format!("{} · {:.2}°, {:.2}°", p.name, p.lat, p.lon)
        } else {
            l("None yet. Without one there are no prayer times and no weather.", "لم تُحدد بعد. بدونها لا تظهر المواقيت ولا الطقس.").into()
        };
        if let Some(b) = r.row(ui, "globe", l("Town", "المدينة"), &about) {
            let did = ui.field(
                id("town", 0),
                rect(b.r() - 254.0, b.cy() - 17.0, 240.0, 34.0),
                "search",
                &mut self.town,
                l("Name of a town, then Enter", "اسم المدينة ثم Enter"),
            );
            let q = self.town.text().trim().to_string();
            if did.enter && q.chars().count() > 1 {
                let u = dusk_core::weather::city_url(&q, ar);
                self.towns = Some(cx.work.slot("settings", move || net::get(&u).map(|s| dusk_core::weather::parse_cities(&s))));
                self.found = None;
            }
            if let Some(s) = &self.towns {
                if let Some(v) = taken(s) {
                    self.towns = None;
                    if v.is_none() {
                        cx.say(l("The list of towns could not be reached", "تعذّر الوصول إلى قائمة المدن"));
                    }
                    self.found = v;
                } else {
                    ui.spinner(b.r() - 272.0, b.cy(), 17.0);
                }
            }
            if let Some(v) = self.found.clone() {
                if v.is_empty() {
                    ui.text(rect(b.x + 54.0, r.y, b.w, 30.0), l("No town has this name", "لا توجد مدينة بهذا الاسم"), t.small());
                    r.y += 36.0;
                }
                for (i, c) in v.iter().take(6).enumerate() {
                    let k = rect(b.x + 30.0, r.y, b.w - 30.0, 40.0);
                    let h = ui.hit(id("found", i), k);
                    ui.wash(id("found", i), k, 10.0, &h);
                    ui.icon("globe", k.x + 14.0, k.cy(), 15.0, t.text2);
                    ui.text(rect(k.x + 42.0, k.y, k.w - 200.0, k.h), &c.name, t.body());
                    ui.text(rect(k.x, k.y, k.w - 14.0, k.h), &format!("{:.2}°, {:.2}°", c.lat, c.lon), t.small().end());
                    if h.click {
                        cx.cfg.prayer.place = c.clone();
                        (self.found, self.town) = (None, Edit::default());
                        cx.fetch_weather();
                        *look = true;
                    }
                    r.y += 42.0;
                }
                r.y += 8.0;
            }
        }
        if r.toggle(
            ui,
            "cloud",
            l("Weather", "الطقس"),
            l("Asks Open-Meteo for the town above, every half hour", "يسأل Open-Meteo عن المدينة أعلاه كل نصف ساعة"),
            &mut cx.cfg.weather.on,
        ) {
            cx.fetch_weather();
            *look = true;
        }
        if r.pick(ui, "thermometer", l("Temperature", "الحرارة"), "", &mut cx.cfg.weather.fahrenheit, &[("°C", false), ("°F", true)]) {
            cx.fetch_weather();
            *look = true;
        }
        r.head(ui, l("Prayer times", "مواقيت الصلاة"));
        let own = cx.cfg.prayer.method.clone();
        let auto = prayer::method_of_zone(&session::zone_name()).unwrap_or("mwl");
        let nm = |id: &str| {
            let m = prayer::method(id);
            l(m.en, m.ar).to_string()
        };
        let now = if own.is_empty() { format!("{}: {}", l("Automatic", "تلقائي"), nm(auto)) } else { nm(&own) };
        if r.buttons(ui, "globe", l("Calculation", "طريقة الحساب"), "", &[("chevron-down", &now, Btn::Glass)]).is_some() {
            self.choice = Some(Choice::Method);
            let mut v = vec![Item::new("check", l("Automatic", "تلقائي"), Act::Tell(0)).checked(own.is_empty())];
            v.extend(METHODS.iter().enumerate().map(|(i, m)| Item::new("moon", l(m.en, m.ar), Act::Tell(1 + i as u32)).checked(m.id == own)));
            let at = cx.px(ui, ui.mouse().0 - 200.0, ui.mouse().1 - 120.0);
            cx.act(Act::Menu(v, at));
        }
        *look |= r.pick(ui, "sun", l("Asr", "العصر"), "", &mut cx.cfg.prayer.hanafi, &[(l("Majority", "الجمهور"), false), (l("Hanafi", "الحنفي"), true)]);
        let q = &mut cx.cfg.prayer;
        *save |= r.pick(
            ui,
            "bell",
            l("Tell me before", "التنبيه قبل"),
            l("Minutes before each prayer", "بالدقائق قبل كل صلاة"),
            &mut q.notify_before,
            &[(l("Off", "معطل"), 0), ("5", 5), ("10", 10), ("15", 15)],
        );
        for (i, n) in prayer::NAMES[ar as usize].iter().enumerate() {
            let s = if q.adjust[i] == 0 { "0".to_string() } else { format!("{:+}", q.adjust[i]) };
            match r.buttons(
                ui,
                prayer::ICONS[i],
                &format!("{} · {n}", l("Correction", "تصحيح")),
                l("In minutes", "بالدقائق"),
                &[("minus", "", Btn::Plain), ("", &s, Btn::Plain), ("plus", "", Btn::Plain)],
            ) {
                Some(0) => q.adjust[i] = (q.adjust[i] - 1).max(-60),
                Some(2) => q.adjust[i] = (q.adjust[i] + 1).min(60),
                Some(_) => q.adjust[i] = 0,
                None => continue,
            }
            *look = true;
        }
        *look |= r.pick(
            ui,
            "calendar",
            l("Hijri date", "التاريخ الهجري"),
            l("Days to add, where the moon was seen on another day", "أيام تُضاف عند اختلاف الرؤية"),
            &mut q.hijri_shift,
            &[("−1", -1), ("0", 0), ("+1", 1)],
        );
        let minutes = move |v: f32| if v < 0.5 { l("Off", "معطل").to_string() } else { format!("{v:.0} {}", l("min", "د")) };
        let known = p.known();
        let town = l("Choose your town above first", "اختر مدينتك أعلاه أولًا");
        r.head(ui, l("Ramadan", "رمضان"));
        let q = &mut cx.cfg.ramadan;
        let words = ["auto", "on", "off"];
        let mut at = words.iter().position(|w| *w == q.mode).unwrap_or(0);
        let about = if known { l("By itself goes by the Hijri date above", "تلقائيًا حسب التاريخ الهجري أعلاه") } else { town };
        if r.pick(ui, "moon-star", l("Ramadan mode", "وضع رمضان"), about, &mut at, &[(l("By itself", "تلقائي"), 0), (l("On", "مفعّل"), 1), (l("Off", "معطل"), 2)])
        {
            q.mode = words[at].into();
            *look = true;
        }
        if q.mode != "off" {
            let bars = ["all", "near", "off"];
            let mut at = bars.iter().position(|w| *w == q.bar).unwrap_or(0);
            if r.pick(
                ui,
                "sunset",
                l("Countdown in the bar", "العد التنازلي في الشريط"),
                l("To iftar, and to the end of suhoor", "إلى الإفطار وإلى الإمساك"),
                &mut at,
                &[(l("All day", "طوال اليوم"), 0), (l("Last hour", "آخر ساعة"), 1), (l("Off", "معطل"), 2)],
            ) {
                q.bar = bars[at].into();
                *look = true;
            }
            let mut v = q.imsak as f32;
            if r.slider(ui, "moon", l("Imsak before Fajr", "الإمساك قبل الفجر"), "", &mut v, 0.0, 30.0, minutes) {
                q.imsak = v.round() as i32;
                *save = true;
            }
            *save |= r.toggle(ui, "bell", l("Tell me at imsak", "التنبيه وقت الإمساك"), "", &mut q.tell);
            let mut v = q.tarawih as f32;
            if r.slider(ui, "moon-star", l("Tarawih", "التراويح"), l("A notice so long after Isha", "تنبيه بعد العشاء بهذه المدة"), &mut v, 0.0, 120.0, minutes)
            {
                q.tarawih = (v / 5.0).round() as i32 * 5;
                *save = true;
            }
        }
        r.head(ui, l("Morning and evening adhkar", "أذكار الصباح والمساء"));
        let q = &mut cx.cfg.adhkar;
        let about = if known { l("Click it to count. It goes when you are through.", "انقر للعد، وتختفي عند الانتهاء.") } else { town };
        *save |= r.toggle(ui, "book-open", l("A card at their time", "بطاقة في وقتها"), about, &mut q.on);
        if q.on {
            for (icon, name, when, after, on, v) in [
                (
                    "sunrise",
                    l("In the morning", "في الصباح"),
                    l("After Fajr, until Dhuhr", "بعد الفجر حتى الظهر"),
                    l("So long after Fajr", "بعد الفجر بـ"),
                    &mut q.morning,
                    &mut q.after_fajr,
                ),
                (
                    "sunset",
                    l("In the evening", "في المساء"),
                    l("After Asr, until Isha", "بعد العصر حتى العشاء"),
                    l("So long after Asr", "بعد العصر بـ"),
                    &mut q.evening,
                    &mut q.after_asr,
                ),
            ] {
                *save |= r.toggle(ui, icon, name, when, on);
                let mut k = *v as f32;
                if *on && r.slider(ui, "timer", after, "", &mut k, 0.0, 120.0, |v| format!("{v:.0} {}", l("min", "د"))) {
                    *v = (k / 5.0).round() as i32 * 5;
                    *save = true;
                }
            }
        }
        if r.buttons(
            ui,
            "book-open",
            l("The card", "البطاقة"),
            l("Also: type “adhkar” in Start", "أو اكتب «أذكار» في ابدأ"),
            &[("", l("Show it now", "إظهارها الآن"), Btn::Glass)],
        )
        .is_some()
        {
            let p = cx.part_now();
            crate::faith::open(cx, p);
        }
    }
}
/// What stands at one end of the bar: on or off, and its place in the order.
fn parts(
    ui: &mut Ui,
    r: &mut Rows,
    v: &mut Vec<String>,
    all: &[(&'static str, &'static str, &'static str)],
    l: impl Fn(&'static str, &'static str) -> &'static str,
) -> bool {
    let mut did = false;
    let mut order: Vec<_> = all.to_vec();
    order.sort_by_key(|a| v.iter().position(|x| x == a.0).unwrap_or(99));
    for (k, en, ar) in order {
        let Some(b) = r.row(ui, "list", l(en, ar), "") else { continue };
        let at = v.iter().position(|x| x == k);
        let mut on = at.is_some();
        if ui.toggle(id(k, 21), b.r() - 18.0, b.cy(), &mut on) {
            if on {
                v.push(k.into())
            } else {
                v.retain(|x| x != k)
            }
            did = true;
        }
        let Some(at) = at else { continue };
        for (i, icon) in ["chevron-up", "chevron-down"].into_iter().enumerate() {
            let to = if i == 0 { at.checked_sub(1) } else { Some(at + 1).filter(|n| *n < v.len()) };
            ui.fade = if to.is_some() { 1.0 } else { 0.35 };
            if ui.icon_button(id(k, 22 + i), rect(b.r() - 146.0 + i as f32 * 36.0, b.cy() - 17.0, 34.0, 34.0), icon, 16.0, "")
                && let Some(to) = to
                && on
            {
                v.swap(at, to);
                did = true;
            }
            ui.fade = 1.0;
        }
    }
    did
}
fn key_of(cx: &mut Cx, i: usize) -> (&'static str, &'static str, &mut String) {
    let k = &mut cx.cfg.keys;
    match i {
        0 => ("Start and search", "ابدأ والبحث", &mut k.start),
        1 => ("Window navigator", "متصفح النوافذ", &mut k.windows),
        2 => ("Screen navigator", "متصفح الشاشات", &mut k.displays),
        3 => ("Task Manager", "مدير المهام", &mut k.tasks),
        4 => ("File Explorer", "مستكشف الملفات", &mut k.files),
        5 => ("Bring windows back", "استعادة النوافذ", &mut k.recover),
        7 => ("Clipboard", "الحافظة", &mut k.clips),
        8 => ("Paste as plain text", "لصق كنص عادي", &mut k.plain),
        9 => ("Microphone on or off", "كتم الميكروفون أو تشغيله", &mut k.mic),
        10 => ("Typed with the wrong keyboard", "نص كُتب بلغة لوحة خاطئة", &mut k.twist),
        _ => ("Move a window to the next zone", "نقل النافذة إلى المنطقة التالية", &mut k.snap),
    }
}
