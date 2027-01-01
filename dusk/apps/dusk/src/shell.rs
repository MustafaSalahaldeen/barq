//! What ties everything together: the state all views share, the commands they can give, and the windows they live in.
use crate::daily::Isle;
use crate::work::{Live, Worker};
use dusk_core::anim::{Spring, speed};
use dusk_core::config::{Config, Hide, Loaded, Pin};
use dusk_core::dates::{Day, Now};
use dusk_core::geom::{PxRect, auto_scale, rescue};
use dusk_core::prayer::{self, Status};
use dusk_core::weather::Weather;
use dusk_platform::apps::{self, App, Image};
use dusk_platform::input::Layout;
use dusk_platform::media::{Track, Volume};
use dusk_platform::net::Adapter;
use dusk_platform::screens::Screen;
use dusk_platform::session::{self, Battery, Power, User};
use dusk_platform::stats::Drive;
use dusk_platform::wins::{self, Win};
use dusk_platform::{screens, taskbar, util};
use dusk_ui::window::{self, Ev, Kind, Nc, Window};
use dusk_ui::*;
use std::collections::{HashMap, HashSet};
use std::path::PathBuf;
use std::sync::mpsc::{Receiver, channel};
use std::sync::{Arc, Mutex};
use std::time::Instant;

/// Room around a panel for its shadow.
pub const PAD: f32 = 22.0;

#[derive(Clone, Debug, PartialEq)]
pub enum Act {
    /// A panel that comes and goes: "start", "windows", "displays", "prayer", "language", "profile", "control", "calendar".
    Toggle(&'static str),
    ClosePopups,
    /// "files", "tasks", "settings", with where to begin.
    App(&'static str, String),
    Open(Pin),
    RunAsAdmin(String),
    /// The window that gave the command.
    CloseMe,
    MinimizeMe,
    MaximizeMe,
    /// The window that gave the command goes along with the mouse, and was let go.
    MoveMe(i32, i32),
    Moved,
    CloseNamed(&'static str),
    Activate(isize),
    Minimize(isize),
    Maximize(isize, bool),
    CloseWin(isize),
    Top(isize, bool),
    MoveTo(isize, isize),
    Snap(isize, usize),
    Power(Power),
    Layout(isize),
    Menu(Vec<Item>, (i32, i32)),
    /// An answer from a menu for the view that opened it.
    Tell(u32),
    Pin(Pin, bool),
    PinStart(Pin, bool),
    Volume(f32),
    Mute(bool, bool),
    Media(i32),
    Do(crate::daily::Job),
    /// Into the window in front, if that is wished.
    Paste(String),
    Identify,
    ZoneEditor,
    /// Settings were changed: save them, and make everything anew that depends on them.
    Saved,
    Relook,
    /// The shortcuts for everywhere were changed.
    Keys,
    Copy(String),
    /// Files that were dragged out of the window.
    DragOut(Vec<String>),
    ExplorerBar(bool),
    Quit,
    Restart,
    RecoverWindows,
}
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Item {
    pub icon: &'static str,
    pub label: String,
    pub hint: String,
    pub act: Option<Act>,
    pub danger: bool,
    pub checked: bool,
    pub off: bool,
}
impl Item {
    pub fn new(icon: &'static str, label: impl Into<String>, act: Act) -> Item {
        Item { icon, label: label.into(), act: Some(act), ..Default::default() }
    }
    pub fn line() -> Item {
        Item::default()
    }
    pub fn hint(self, s: &str) -> Item {
        Item { hint: s.into(), ..self }
    }
    pub fn danger(self) -> Item {
        Item { danger: true, ..self }
    }
    pub fn checked(self, checked: bool) -> Item {
        Item { checked, ..self }
    }
    pub fn off(self, off: bool) -> Item {
        Item { off, ..self }
    }
}

/// What is shown in one window.
pub trait View {
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx);
    /// Once a second. True: draw again.
    fn tick(&mut self, _cx: &mut Cx) -> bool {
        false
    }
    fn tell(&mut self, _code: u32, _cx: &mut Cx) {}
    fn dropped(&mut self, _files: Vec<String>, _cx: &mut Cx) {}
    /// Opened once more with something else.
    fn open(&mut self, _arg: &str, _cx: &mut Cx) {}
    /// False: it still needs an answer.
    fn may_close(&mut self, _cx: &mut Cx) -> bool {
        true
    }
}
/// Filled by another thread, taken by a view.
pub type Slot<T> = Arc<Mutex<Option<T>>>;
pub fn taken<T>(s: &Slot<T>) -> Option<T> {
    s.lock().unwrap_or_else(|e| e.into_inner()).take()
}

/// What all views know.
pub struct Cx {
    pub cfg: Config,
    pub th: Theme,
    pub now: Now,
    pub hijri: Day,
    /// The day it was asked for, with the days that are added.
    hijri_of: Day,
    pub prayer: Option<Status>,
    pub screens: Vec<Screen>,
    pub wins: Vec<Win>,
    /// The window of the user that was in front last, not a panel of ours.
    pub front: isize,
    /// Program names by path.
    pub names: HashMap<String, String>,
    pub user: User,
    pub volume: Option<Volume>,
    pub mic: Option<Volume>,
    pub net: Option<Adapter>,
    pub battery: Option<Battery>,
    pub layouts: Vec<Layout>,
    pub layout: Layout,
    pub weather: Option<Weather>,
    pub track: Option<Track>,
    pub apps: Arc<Vec<App>>,
    pub recent: Arc<Vec<(String, u64)>>,
    pub drives: Arc<Vec<Drive>>,
    pub live: Live,
    pub work: Worker,
    pub cmds: Vec<Act>,
    pub redraw: HashSet<&'static str>,
    pub file: PathBuf,
    /// Of the window that is drawn now.
    pub me: isize,
    pub my_rect: PxRect,
    pub my_scale: f32,
    pub my_screen: isize,
    pub my_max: bool,
    pub my_active: bool,
    /// What is open: names of panels and windows.
    pub open: Vec<&'static str>,
    pub gaming: bool,
    pub toast: Option<(String, Instant)>,
    /// Where on the desktop the button was that opens the next panel.
    pub anchor: i32,
    /// Counts up whenever the folder of apps, the clipboard of files or the like has changed.
    pub asked: HashSet<String>,
    pub alerted: Option<Instant>,
    pub daily: crate::daily::State,
    pub modes: crate::modes::State,
    pub faith: crate::faith::State,
    /// Safe mode, or only a picture is made: nothing in Windows is changed.
    pub hands_off: bool,
}
impl Cx {
    fn new(cfg: Config, th: Theme, screens: Vec<Screen>, work: Worker, file: PathBuf) -> Cx {
        Cx {
            cfg,
            th,
            now: Now::default(),
            hijri: Day::default(),
            hijri_of: Day::default(),
            prayer: None,
            screens,
            wins: vec![],
            front: 0,
            names: Default::default(),
            user: User::default(),
            volume: None,
            mic: None,
            net: None,
            battery: None,
            layouts: vec![],
            layout: Layout::default(),
            weather: None,
            track: None,
            apps: Default::default(),
            recent: Default::default(),
            drives: Default::default(),
            live: Live::default(),
            work,
            cmds: vec![],
            redraw: Default::default(),
            file,
            me: 0,
            my_rect: PxRect::default(),
            my_scale: 1.0,
            my_screen: 0,
            my_max: false,
            my_active: true,
            open: vec![],
            gaming: false,
            toast: None,
            anchor: 0,
            asked: Default::default(),
            alerted: None,
            daily: Default::default(),
            modes: Default::default(),
            faith: Default::default(),
            hands_off: false,
        }
    }
    pub fn ar(&self) -> bool {
        self.cfg.general.arabic
    }
    pub fn t<'a>(&self, en: &'a str, ar: &'a str) -> &'a str {
        if self.ar() { ar } else { en }
    }
    pub fn act(&mut self, a: Act) {
        self.cmds.push(a);
    }
    pub fn touch(&mut self, names: &[&'static str]) {
        self.redraw.extend(names);
    }
    pub fn clock(&self, minutes: i32) -> String {
        dusk_core::dates::clock(minutes, self.cfg.general.clock_24h)
    }
    pub fn screen(&self, h: isize) -> &Screen {
        self.screens.iter().find(|s| s.handle == h).or(self.screens.iter().find(|s| s.primary)).unwrap_or(&self.screens[0])
    }
    /// "Main", "Left", "Right 2": from where they stand around the main one.
    pub fn screen_name(&self, s: &Screen) -> String {
        if s.primary {
            return self.t("Main", "الرئيسية").into();
        }
        let Some(m) = self.screens.iter().find(|s| s.primary) else { return s.device.clone() };
        let side = |s: &Screen| {
            if s.full.r() <= m.full.x {
                0
            } else if s.full.x >= m.full.r() {
                1
            } else if s.full.b() <= m.full.y {
                2
            } else {
                3
            }
        };
        let k = side(s);
        let n = self.screens.iter().filter(|o| !o.primary && side(o) == k).count();
        let at = self.screens.iter().filter(|o| !o.primary && side(o) == k).position(|o| o.id == s.id).unwrap_or(0) + 1;
        let w = [("Left", "اليسار"), ("Right", "اليمين"), ("Above", "الأعلى"), ("Below", "الأسفل")][k as usize];
        let w = self.t(w.0, w.1);
        if n > 1 { format!("{w} {at}") } else { w.into() }
    }
    pub fn place(&self) -> Option<&prayer::Place> {
        Some(&self.cfg.prayer.place).filter(|p| p.known())
    }
    pub fn refresh_time(&mut self) {
        let n = session::now();
        let day = n.day.plus(self.cfg.prayer.hijri_shift as i64);
        if self.hijri_of != day {
            (self.hijri, self.hijri_of) = (session::hijri(day), day);
        }
        self.now = n;
        self.refresh_fasting();
        let mut fajr = 0;
        self.prayer = self.place().map(|p| {
            let c = &self.cfg.prayer;
            let m = prayer::method(if c.method.is_empty() { prayer::method_of_zone(&session::zone_name()).unwrap_or("mwl") } else { &c.method });
            let of = |d: Day| {
                let mut t = prayer::times(d, p.lat, p.lon, session::zone_hours(d), m, c.hanafi, self.hijri.m == 9);
                t.iter_mut().zip(c.adjust).for_each(|(a, b)| *a += b);
                t
            };
            let next = of(n.day.plus(1));
            fajr = next[0];
            prayer::status(of(n.day), next, of(n.day.plus(-1))[5], n.sec)
        });
        self.faith.fajr = fajr;
    }
    /// The name under which the picture of a program lies; asks for it if it is not there yet.
    pub fn icon(&mut self, g: &Gfx, target: &str) -> String {
        if let Some(d) = target.strip_prefix("dusk:") {
            return format!("tile:{d}");
        }
        let key = format!("i:{target}");
        if !target.is_empty() && !g.has_image(&key) && self.asked.insert(key.clone()) {
            self.work.icon(key.clone(), target.into(), 96, false);
        }
        key
    }
    pub fn thumb(&mut self, g: &Gfx, path: &str, stamp: u64, size: i32) -> String {
        let key = format!("t:{stamp}:{size}:{path}");
        if !g.has_image(&key) && self.asked.insert(key.clone()) {
            self.work.icon(key.clone(), path.into(), size, true);
        }
        key
    }
    pub fn name_of(&mut self, w: &Win) -> String {
        match w.path.as_str() {
            "dusk:files" => self.t("File Explorer", "مستكشف الملفات").into(),
            "dusk:tasks" => self.t("Task Manager", "مدير المهام").into(),
            "dusk:settings" => self.t("Settings", "الإعدادات").into(),
            "dusk:zones" => self.t("Zones", "المناطق").into(),
            "" => w.title.clone(),
            p => self.names.entry(p.into()).or_insert_with(|| apps::program_name(p)).clone(),
        }
    }
    pub fn say(&mut self, s: impl Into<String>) {
        self.toast = Some((s.into(), Instant::now()));
    }
    /// From the design to the desktop.
    pub fn px(&self, ui: &Ui, x: f32, y: f32) -> (i32, i32) {
        let x = if ui.rtl { ui.w - x } else { x };
        (self.my_rect.x + (x * self.my_scale) as i32, self.my_rect.y + (y * self.my_scale) as i32)
    }
    pub fn save(&mut self) {
        self.cmds.push(Act::Saved);
    }
}

pub struct Surf {
    pub name: &'static str,
    pub win: Window,
    pub view: Box<dyn View>,
    mem: Mem,
    inp: Input,
    pub scale: f32,
    pub screen: isize,
    show: Spring,
    closing: bool,
    need: bool,
    last: Instant,
    /// The window a menu answers to.
    owner: isize,
    /// Which notice it shows.
    title: String,
    active: bool,
}
impl Surf {
    fn to_design(&self, x: i32, y: i32) -> (f32, f32) {
        (x as f32 / self.scale, y as f32 / self.scale)
    }
    fn place(&mut self, r: PxRect) {
        if self.win.rect != r {
            self.win.rect = r;
            self.need = true;
        }
    }
}

pub type Later = Box<dyn FnOnce(&mut Cx, &mut Gfx) + Send>;
pub struct Shell {
    pub cx: Cx,
    pub g: Gfx,
    pub surfs: Vec<Surf>,
    pub host: Window,
    later: Receiver<Later>,
    strips: Vec<(isize, taskbar::Strip)>,
    edit_screens: Instant,
    pub quit: bool,
    pub restart: bool,
    pub offline: bool,
    zones: crate::zones::Snapper,
    hot: HashMap<i32, &'static str>,
    closed: Option<(&'static str, Instant)>,
    dock_out: HashMap<isize, bool>,
    told: Option<(Day, usize)>,
    saved_look: dusk_core::config::Appearance,
    saved_displays: std::collections::BTreeMap<String, dusk_core::config::Display>,
    windows_changed: bool,
    following: bool,
    safe: bool,
}

impl Shell {
    pub fn new(offline: Option<(Config, Vec<Screen>)>) -> Result<Shell, String> {
        window::register();
        let host = Window::new(Kind::Host, "Dusk host", PxRect::new(0, 0, 0, 0)).map_err(|e| e.to_string())?;
        dusk_platform::input::own_clipboard(host.hwnd);
        let (tx, later) = channel();
        let work = Worker::new(tx, host.hwnd);
        let file = util::data_dir().join("dusk.toml");
        let (mut cfg, how) = match &offline {
            Some((c, _)) => (c.clone(), Loaded::Fine),
            None => Config::load(&file),
        };
        let mut note = None;
        if let Loaded::Broken(p) = &how {
            util::log(&format!("settings were broken; kept as {}", p.display()));
            note = Some("The settings could not be read. The last good copy is used.".to_string());
        }
        if offline.is_none() && !cfg.imported {
            cfg.imported = true;
            if let Some(d) = util::data_dir().parent() {
                let did = dusk_core::legacy::import(&d.join("Barq"), &mut cfg);
                if !did.is_empty() {
                    note = Some(format!("Taken over from Barq: {}", did.join(", ")));
                }
            }
        }
        let th = Theme::new(&cfg.appearance, session::windows_is_dark());
        let g = Gfx::new(cfg.appearance.gpu).map_err(|e| e.to_string())?;
        let list = offline.as_ref().map_or_else(screens::all, |o| o.1.clone());
        let mut cx = Cx::new(cfg, th, list, work, file);
        cx.toast = note.map(|n| (n, Instant::now()));
        cx.refresh_time();
        cx.hands_off = offline.is_some();
        let saved_look = cx.cfg.appearance.clone();
        let saved_displays = cx.cfg.displays.clone();
        Ok(Shell {
            cx,
            g,
            surfs: vec![],
            host,
            later,
            strips: vec![],
            edit_screens: Instant::now(),
            quit: false,
            restart: false,
            offline: offline.is_some(),
            zones: Default::default(),
            hot: Default::default(),
            closed: None,
            dock_out: Default::default(),
            told: None,
            saved_look,
            saved_displays,
            windows_changed: true,
            following: false,
            safe: false,
        })
    }
}

impl Shell {
    /// Bars, docks, and what lies on the desktop: one for each screen that should have them. Panels are closed.
    pub fn build(&mut self) {
        let keep = |n: &str| ["files", "tasks", "settings", "zones"].contains(&n);
        self.strips.clear();
        self.surfs.retain(|s| keep(s.name));
        let screens = self.cx.screens.clone();
        if screens.is_empty() {
            return;
        }
        let all: Vec<PxRect> = screens.iter().map(|s| s.work).collect();
        for s in &mut self.surfs {
            s.win.reread();
            let r = rescue(s.win.rect, &all);
            if r != s.win.rect {
                wins::place(s.win.hwnd, r);
                s.win.rect = r;
            }
            s.need = true;
        }
        for s in &screens {
            let k = self.scale(s);
            if self.cx.cfg.bar.on && self.cx.cfg.display(&s.id).bar && (s.primary || self.cx.cfg.bar.all_screens) {
                let r = crate::bar::place(s, k);
                self.add("bar", Kind::Shell, "Dusk bar", r, s, Box::new(crate::bar::Bar));
                if self.cx.cfg.bar.reserve && !self.offline {
                    let h = self.surfs[self.surfs.len() - 1].win.hwnd;
                    let strip = taskbar::Strip::new(h, window::APPBAR);
                    strip.set(s.full, (64.0 * k) as i32);
                    self.strips.push((s.handle, strip));
                }
            }
            if self.cx.cfg.dock.on && self.cx.cfg.display(&s.id).dock && (s.primary || self.cx.cfg.dock.all_screens) {
                let r = crate::dock::place(s, k, &self.cx);
                self.add("dock", Kind::Shell, "Dusk dock", r, s, Box::new(crate::dock::Dock::default()));
            }
            for i in (0..4).filter(|i| !self.cx.cfg.daily.corners[*i].is_empty()).collect::<Vec<_>>() {
                let (x, y) = (if i % 2 == 0 { s.full.x } else { s.full.r() - 2 }, if i < 2 { s.full.y } else { s.full.b() - 2 });
                self.add("corner", Kind::Shell, "Dusk corner", PxRect::new(x, y, 2, 2), s, Box::new(crate::daily::Corner::new(i)));
            }
            for (i, w) in self.cx.cfg.widgets.clone().iter().enumerate() {
                if w.display == s.id || (w.display.is_empty() && s.primary) {
                    let v = crate::desk::Desk::new(i, w);
                    let r = crate::desk::place(w, s, k, v.size(&self.cx));
                    self.add("desk", Kind::Desk, "Dusk widget", r, s, Box::new(v));
                }
            }
        }
        self.look_at_wallpapers();
        self.cx.redraw.insert("all");
    }
    pub fn scale(&self, s: &Screen) -> f32 {
        auto_scale(s.full.w, s.full.h, s.dpi, self.cx.cfg.appearance.scale * self.cx.cfg.display(&s.id).scale)
    }
    pub fn add(&mut self, name: &'static str, kind: Kind, title: &str, r: PxRect, s: &Screen, view: Box<dyn View>) -> usize {
        let Ok(win) = Window::new(kind, title, r) else {
            util::log(&format!("window {name} could not be made"));
            return usize::MAX;
        };
        if kind == Kind::Desk && !self.offline {
            win.to_bottom();
        }
        let k = self.scale(s);
        let quiet = self.offline || !self.cx.th.motion || kind == Kind::Overlay;
        self.surfs.push(Surf {
            name,
            win,
            view,
            mem: Mem::default(),
            inp: Input::default(),
            scale: k,
            screen: s.handle,
            show: Spring::at(if quiet { 1.0 } else { 0.0 }),
            closing: false,
            need: true,
            last: Instant::now(),
            owner: 0,
            title: String::new(),
            active: false,
        });
        self.surfs.len() - 1
    }
    fn look_at_wallpapers(&mut self) {
        let (b, sat) = (self.cx.cfg.appearance.blur, self.cx.cfg.appearance.saturation);
        for s in self.cx.screens.clone() {
            let (w, h) = ((s.full.w / 4).max(1) as u32, (s.full.h / 4).max(1) as u32);
            if self.offline {
                let i = Image { w, h, px: dusk_core::scene::dusk(w as usize, h as usize) };
                self.g.put_image(&format!("wall:{}", s.id), &i);
                self.g.set_wallpaper(s.handle, s.full, i, b, sat);
                continue;
            }
            self.cx.work.run(
                {
                    let s = s.clone();
                    move || screens::wallpaper(&s).and_then(|f| apps::picture(&f, w, h))
                },
                move |i: Option<Image>, cx, g| {
                    if let Some(i) = i {
                        g.put_image(&format!("wall:{}", s.id), &i);
                        g.set_wallpaper(s.handle, s.full, i, b, sat);
                        cx.redraw.insert("all");
                    }
                },
            );
        }
    }
    fn find(&self, h: isize) -> Option<usize> {
        self.surfs.iter().position(|s| s.win.hwnd == h)
    }
    /// Where a panel opens that no button belongs to.
    fn middle(&self) -> i32 {
        let s = self.under_mouse();
        s.full.x + s.full.w / 2
    }
    fn under_mouse(&self) -> Screen {
        let (x, y) = dusk_platform::input::mouse();
        self.cx.screens.iter().find(|s| s.full.has(x, y)).unwrap_or(self.cx.screen(0)).clone()
    }

    // ------------------------------------------------------------------ panels
    pub fn toggle(&mut self, name: &'static str) {
        if let Some(i) = self.surfs.iter().position(|s| s.name == name && !s.closing) {
            return self.close(i);
        }
        // The click that should close it has already taken the keyboard from it, which closed it.
        if self.closed.is_some_and(|(n, t)| n == name && t.elapsed().as_millis() < 250) {
            return;
        }
        self.close_popups();
        let s = if self.cx.my_screen != 0 { self.cx.screen(self.cx.my_screen).clone() } else { self.under_mouse() };
        let k = self.scale(&s);
        let Some((view, size, at)) = crate::panels::make(name, &mut self.cx, &s, k) else { return };
        let (w, h) = (((size.0 + 2.0 * PAD) * k) as i32, ((size.1 + 2.0 * PAD) * k) as i32);
        let (x, y) = match at {
            crate::panels::At::Middle(top) => (s.full.x + (s.full.w - w) / 2, s.full.y + ((top - PAD) * k) as i32),
            crate::panels::At::Anchor => {
                ((self.cx.anchor - w / 2).clamp(s.full.x - (6.0 * k) as i32, s.full.r() - w + (6.0 * k) as i32), s.full.y + ((70.0 - PAD) * k) as i32)
            }
        };
        let y = y.min(s.full.b() - h + (PAD * k) as i32).max(s.full.y - (PAD * k) as i32);
        let i = self.add(name, Kind::Popup, name, PxRect::new(x, y, w, h), &s, view);
        if i != usize::MAX {
            self.cx.redraw.extend(["bar", "dock"]);
        }
    }
    fn menu(&mut self, items: Vec<Item>, at: (i32, i32)) {
        let owner = self.cx.me;
        self.surfs.retain(|s| s.name != "menu");
        let s = self.cx.screens.iter().find(|s| s.full.has(at.0, at.1)).unwrap_or(self.cx.screen(0)).clone();
        let k = self.scale(&s);
        let v = crate::menu::Menu::new(items, &mut self.g);
        let (w, h) = (((v.size.0 + 2.0 * PAD) * k) as i32, ((v.size.1 + 2.0 * PAD) * k) as i32);
        let p = (PAD * k) as i32;
        let (mut x, mut y) = (if self.cx.ar() { at.0 - w + p } else { at.0 - p }, at.1 - p);
        if y + h - p > s.full.b() {
            y = at.1 - h + p;
        }
        x = x.clamp(s.full.x - p, (s.full.r() - w + p).max(s.full.x - p));
        y = y.clamp(s.full.y - p, (s.full.b() - h + p).max(s.full.y - p));
        let i = self.add("menu", Kind::Popup, "menu", PxRect::new(x, y, w, h), &s, Box::new(v));
        if let Some(s) = self.surfs.get_mut(i) {
            s.owner = owner;
        }
    }
    fn close(&mut self, i: usize) {
        let s = &mut self.surfs[i];
        s.closing = true;
        if s.win.kind == Kind::Popup && s.name != "menu" {
            self.closed = Some((s.name, Instant::now()));
        }
        if self.offline || !self.cx.th.motion {
            s.show = Spring::at(0.0);
        }
        self.cx.redraw.extend(["bar", "dock"]);
    }
    pub fn close_popups(&mut self) {
        for i in 0..self.surfs.len() {
            if self.surfs[i].win.kind == Kind::Popup && !self.surfs[i].closing {
                self.close(i);
            }
        }
    }
    pub fn app(&mut self, name: &'static str, arg: &str) {
        self.close_popups();
        if let Some(i) = self.surfs.iter().position(|s| s.name == name && !s.closing)
            && !(name == "files" && arg == "new")
        {
            let s = &mut self.surfs[i];
            s.view.open(arg, &mut self.cx);
            s.need = true;
            wins::activate(s.win.hwnd);
            return;
        }
        let s = if self.offline { self.cx.screen(0).clone() } else { self.under_mouse() };
        let k = self.scale(&s);
        let (w, h) = if s.portrait() { (((s.full.w as f32 / k - 32.0) * k) as i32, (900.0 * k) as i32) } else { ((1280.0 * k) as i32, (693.0 * k) as i32) };
        let (w, h) = (w.min(s.full.w - 24), h.min(s.full.h - (150.0 * k) as i32).max((420.0 * k) as i32));
        let n = self.surfs.iter().filter(|s| s.win.kind == Kind::App).count() as i32;
        let d = (n % 6) * (26.0 * k) as i32;
        let mut r = PxRect::new(s.full.x + (s.full.w - w) / 2 + d, s.full.y + (88.0 * k) as i32 + d, w, h);
        if let Some(p) = self.cx.cfg.places.get(name).filter(|p| n == 0 && p.w >= 400 && p.h >= 300 && !self.offline) {
            r = rescue(*p, &self.cx.screens.iter().map(|s| s.work).collect::<Vec<_>>());
        }
        let (title, view): (&str, Box<dyn View>) = match name {
            "files" => (self.cx.t("File Explorer", "مستكشف الملفات"), Box::new(crate::files::Files::new(if arg == "new" { "" } else { arg }, &mut self.cx))),
            "tasks" => (self.cx.t("Task Manager", "مدير المهام"), Box::new(crate::tasks::Tasks::new(arg, &mut self.cx))),
            "settings" => (self.cx.t("Settings", "الإعدادات"), Box::new(crate::settings::Settings::new(arg, &self.cx))),
            "zones" => (self.cx.t("Zones", "المناطق"), Box::new(crate::zones::Editor::new(&self.cx, &s))),
            _ => return,
        };
        let title = title.to_string();
        self.add(name, Kind::App, &title, r, &s, view);
        self.windows_changed = true;
    }

    // ------------------------------------------------------------------ commands
    fn run(&mut self, a: Act, me: isize) {
        match a {
            Act::Toggle(n) => self.toggle(n),
            Act::ClosePopups => self.close_popups(),
            Act::App(n, arg) => self.app(n, &arg),
            Act::Open(p) => {
                self.close_popups();
                match p.target.strip_prefix("dusk:") {
                    Some("files") => self.app("files", &p.args),
                    Some("tasks") => self.app("tasks", &p.args),
                    Some("settings") => self.app("settings", &p.args),
                    Some("bin") => self.app("files", "bin:"),
                    Some("windows") => self.toggle("windows"),
                    Some("displays") => self.toggle("displays"),
                    Some(n @ ("clips" | "timers")) => {
                        self.cx.anchor = self.middle();
                        self.toggle(if n == "clips" { "clips" } else { "timers" });
                    }
                    Some("zones") => self.run(Act::ZoneEditor, me),
                    _ => {
                        let t = self.cx.t("It could not be opened", "تعذّر الفتح").to_string();
                        self.cx.work.run(
                            move || (apps::open_with(&p.target, &p.args, ""), p),
                            move |(ok, p), cx, _| {
                                if !ok {
                                    cx.say(format!("{t}: {}", p.name))
                                }
                            },
                        );
                    }
                }
            }
            Act::RunAsAdmin(t) => {
                self.close_popups();
                self.cx.work.run(move || apps::open_with(&t, "", "runas"), |_, _, _| {});
            }
            Act::CloseMe => {
                if let Some(i) = self.find(me) {
                    self.try_close(i);
                }
            }
            Act::MinimizeMe => wins::minimize(me),
            Act::MaximizeMe => wins::maximize(me, !self.cx.my_max),
            Act::MoveMe(x, y) => {
                if let Some(i) = self.find(me) {
                    let r = self.surfs[i].win.rect;
                    self.surfs[i].place(PxRect::new(x, y, r.w, r.h));
                }
            }
            Act::Moved => {
                let Some(i) = self.find(me) else { return };
                let r = self.surfs[i].win.rect;
                self.cx.cfg.adhkar.at = Some([r.x + r.w / 2, r.y + r.h / 2]);
                self.run(Act::Saved, me);
                let (screen, r) = crate::faith::place(&self.cx, |s| self.scale(s));
                let k = self.scale(self.cx.screen(screen));
                let s = &mut self.surfs[i];
                (s.screen, s.scale) = (screen, k);
                s.place(r);
            }
            Act::CloseNamed(n) => {
                if let Some(i) = self.surfs.iter().position(|s| s.name == n && !s.closing) {
                    self.close(i);
                }
            }
            Act::Activate(w) => {
                self.close_popups();
                wins::activate(w);
            }
            Act::Minimize(w) => wins::minimize(w),
            Act::Maximize(w, on) => wins::maximize(w, on),
            Act::CloseWin(w) => wins::close(w),
            Act::Top(w, on) => wins::set_top(w, on),
            Act::MoveTo(w, screen) => {
                if let Some(x) = self.cx.wins.iter().find(|x| x.hwnd == w) {
                    wins::move_to(x, self.cx.screen(x.screen).work, self.cx.screen(screen).work);
                }
            }
            Act::Snap(w, zone) => {
                let s = self.cx.wins.iter().find(|x| x.hwnd == w).map_or(self.cx.my_screen, |x| x.screen);
                if let Some(r) = crate::zones::rects(&self.cx, self.cx.screen(s)).get(zone) {
                    wins::place(w, *r);
                }
            }
            Act::Power(p) => {
                self.close_popups();
                if let Err(e) = session::power(p) {
                    self.cx.say(e.message());
                }
            }
            Act::Layout(l) => dusk_platform::input::set_layout(l, self.cx.front),
            Act::Menu(v, at) => self.menu(v, at),
            Act::Tell(code) => {
                let Some(o) = self.find(me).map(|i| if self.surfs[i].name == "menu" { self.surfs[i].owner } else { me }) else { return };
                if let Some(i) = self.find(o) {
                    self.set_me(i);
                    let s = &mut self.surfs[i];
                    s.view.tell(code, &mut self.cx);
                    s.need = true;
                }
            }
            Act::Pin(p, on) => {
                self.cx.cfg.pins.retain(|x| x.target != p.target);
                if on {
                    self.cx.cfg.pins.push(p);
                }
                self.run(Act::Saved, me);
                self.cx.touch(&["dock", "start"]);
            }
            Act::PinStart(p, on) => {
                self.cx.cfg.start_pins.retain(|x| x.target != p.target);
                if on {
                    self.cx.cfg.start_pins.push(p);
                }
                self.run(Act::Saved, me);
                self.cx.touch(&["start"]);
            }
            Act::Do(j) => crate::daily::run(&mut self.cx, j),
            Act::Paste(s) => {
                self.close_popups();
                let (w, copied) = (self.cx.front, self.cx.t("Copied", "تم النسخ").to_string());
                if !self.cx.cfg.clipboard.paste || w == 0 {
                    dusk_platform::input::set_clipboard(&s);
                    return self.cx.say(copied);
                }
                wins::activate(w);
                self.cx.work.run(
                    move || dusk_platform::paste::into(w, &s),
                    |did, cx, _| {
                        if !did {
                            cx.say(copied)
                        }
                    },
                );
            }
            Act::Volume(v) => {
                self.cx.volume = self.cx.volume.map(|o| Volume { level: v, mute: o.mute && v == 0.0 });
                self.cx.isle(Isle::Volume(v, false));
                self.cx.work.run(
                    move || {
                        dusk_platform::media::set_volume(v);
                        if v > 0.0 {
                            dusk_platform::media::set_mute(false, false);
                        }
                    },
                    |_, _, _| {},
                );
            }
            Act::Mute(mic, on) => {
                let v = if mic { &mut self.cx.mic } else { &mut self.cx.volume };
                v.iter_mut().for_each(|v| v.mute = on);
                let i = if mic { Isle::Mic(on) } else { Isle::Volume(v.map_or(0.0, |v| v.level), on) };
                self.cx.isle(i);
                self.cx.work.run(move || dusk_platform::media::set_mute(mic, on), |_, _, _| {});
                self.cx.redraw.insert("bar");
            }
            Act::Media(d) => self.cx.work.media(d),
            Act::Identify => {
                for (i, s) in self.cx.screens.clone().iter().enumerate() {
                    let k = self.scale(s);
                    let (w, h) = ((300.0 * k) as i32, (220.0 * k) as i32);
                    let r = PxRect::new(s.full.x + (s.full.w - w) / 2, s.full.y + (s.full.h - h) / 2, w, h);
                    self.add("identify", Kind::Overlay, "identify", r, s, Box::new(crate::displays::Number(i + 1, self.cx.screen_name(s), Instant::now())));
                }
            }
            Act::ZoneEditor => self.app("zones", ""),
            Act::Saved => {
                if !self.offline
                    && !self.safe
                    && let Err(e) = self.cx.cfg.save(&self.cx.file)
                {
                    self.cx.say(e);
                }
            }
            Act::Keys => {
                let lost = self.keys();
                if !lost.is_empty() {
                    self.cx.say(format!("{}: {}", self.cx.t("Another program has", "يستخدمه برنامج آخر"), lost.join(", ")));
                }
            }
            Act::Relook => {
                let a = self.cx.cfg.appearance.clone();
                self.cx.th = Theme::new(&a, session::windows_is_dark());
                if (a.blur, a.saturation) != (self.saved_look.blur, self.saved_look.saturation) {
                    self.look_at_wallpapers();
                }
                let sized = a.scale != self.saved_look.scale || self.saved_displays != self.cx.cfg.displays;
                self.saved_displays = self.cx.cfg.displays.clone();
                self.saved_look = a;
                for s in &mut self.surfs {
                    if sized && s.win.kind == Kind::App {
                        let m = self.cx.screens.iter().find(|m| m.handle == s.screen);
                        s.scale = m.map_or(s.scale, |m| auto_scale(m.full.w, m.full.h, m.dpi, self.cx.cfg.appearance.scale * self.cx.cfg.display(&m.id).scale));
                    }
                }
                self.run(Act::Saved, me);
                self.cx.refresh_time();
                self.build();
            }
            Act::DragOut(v) => {
                dusk_platform::files::drag_out(me, &v);
                if let Some(i) = self.find(me) {
                    let s = &mut self.surfs[i];
                    (s.inp.down, s.inp.released, s.need) = (false, true, true);
                }
            }
            Act::Copy(s) => {
                dusk_platform::input::set_clipboard(&s);
                let t = self.cx.t("Copied", "تم النسخ").to_string();
                self.cx.say(t);
            }
            Act::ExplorerBar(hide) => {
                self.cx.cfg.general.hide_taskbar = hide;
                if hide && !taskbar::hide() {
                    self.cx.cfg.general.hide_taskbar = false;
                    let t = self
                        .cx
                        .t("The taskbar stays: dusk-recovery.exe, which would bring it back, is missing", "سيبقى شريط المهام: الملف dusk-recovery.exe الذي يعيده مفقود")
                        .to_string();
                    self.cx.say(t);
                }
                if !hide {
                    taskbar::restore();
                }
                self.run(Act::Saved, me);
            }
            Act::RecoverWindows => {
                let all: Vec<PxRect> = self.cx.screens.iter().map(|s| s.work).collect();
                for w in wins::all().iter().filter(|w| !w.minimized) {
                    let r = rescue(w.rect, &all);
                    if r != w.rect {
                        wins::place(w.hwnd, r);
                    }
                }
                let t = self.cx.t("Every window is on a display again", "كل النوافذ على الشاشات من جديد").to_string();
                self.cx.say(t);
            }
            Act::Quit => self.quit = true,
            Act::Restart => (self.quit, self.restart) = (true, true),
        }
    }
    fn try_close(&mut self, i: usize) {
        self.set_me(i);
        if !self.surfs[i].view.may_close(&mut self.cx) {
            self.surfs[i].need = true;
            return;
        }
        let s = &self.surfs[i];
        if s.win.kind == Kind::App && !self.cx.my_max && !self.offline {
            let (n, r) = (s.name.to_string(), s.win.rect);
            self.cx.cfg.places.insert(n, r);
            self.cx.cmds.push(Act::Saved);
        }
        self.close(i);
        self.windows_changed = true;
    }
    fn commands(&mut self) {
        for _ in 0..8 {
            let v = std::mem::take(&mut self.cx.cmds);
            if v.is_empty() {
                break;
            }
            let me = self.cx.me;
            for a in v {
                self.run(a, me);
            }
        }
    }
    fn set_me(&mut self, i: usize) {
        let s = &self.surfs[i];
        let c = &mut self.cx;
        (c.me, c.my_rect, c.my_scale, c.my_screen, c.my_active) = (s.win.hwnd, s.win.rect, s.scale, s.screen, s.active);
        c.my_max = s.win.kind == Kind::App && wins::is_max(s.win.hwnd);
    }

    // ------------------------------------------------------------------ drawing
    /// True: something still moves, so another frame is needed at once.
    pub fn frame(&mut self) -> bool {
        self.cx.open = self.surfs.iter().filter(|s| !s.closing).map(|s| s.name).collect();
        let red = std::mem::take(&mut self.cx.redraw);
        if red.contains("dock") || red.contains("all") {
            self.place_docks();
        }
        let mut busy = false;
        for i in 0..self.surfs.len() {
            if i >= self.surfs.len() {
                break;
            }
            let s = &mut self.surfs[i];
            s.need |= red.contains(s.name) || red.contains("all");
            if s.win.kind == Kind::App && wins::minimized(s.win.hwnd) {
                continue; // nobody sees it, so it also stops asking for numbers
            }
            busy |= self.draw(i);
            self.commands();
        }
        self.surfs.retain(|s| !(s.closing && s.show.x <= 0.004));
        self.toast();
        self.notices();
        self.adhkar();
        busy || !self.cx.redraw.is_empty()
    }
    fn draw(&mut self, i: usize) -> bool {
        self.set_me(i);
        let ar = self.cx.ar();
        let s = &mut self.surfs[i];
        let dt = s.last.elapsed().as_secs_f32().clamp(0.001, 0.05);
        s.last = Instant::now();
        // Coming and going is done by Windows with the finished picture.
        let to = if s.closing { 0.0 } else { 1.0 };
        let fading = s.show.x != to;
        if fading {
            s.show.step(to, dt, if s.win.kind == Kind::App { speed::WINDOW } else { speed::MENU });
        }
        let mut again = s.show.x != to;
        let content = s.need || s.mem.moving() || s.inp.busy();
        if content && !s.closing {
            for pass in 0..3 {
                let clip = if s.need || s.mem.all || pass > 0 { None } else { s.mem.dirty };
                s.need = false;
                let (k, size) = (s.scale, (s.win.rect.w as f32 / s.scale, s.win.rect.h as f32 / s.scale));
                let had = s.inp.busy();
                let (view, mem, inp, cx, screen) = (&mut s.view, &mut s.mem, &mut s.inp, &mut self.cx, s.screen);
                let th = cx.th.clone();
                let ok = s.win.draw(&mut self.g, k, screen, clip, |g| {
                    let mut ui = Ui::new(g, &th, mem, inp, size, ar, if pass == 0 { dt } else { 0.0005 });
                    view.draw(&mut ui, cx);
                    ui.show_tip();
                    ui.finish();
                });
                if !ok {
                    util::log("the drawing target was lost and is made anew");
                    match Gfx::new(self.cx.cfg.appearance.gpu) {
                        Ok(g) => self.g = g,
                        Err(e) => util::log(&format!("no drawing target: {e}")),
                    }
                    self.cx.asked.clear();
                    self.look_at_wallpapers();
                    self.cx.redraw.insert("all");
                    return true;
                }
                s.inp.pressed = false;
                s.inp.released = false;
                s.inp.double = false;
                s.inp.right = false;
                s.inp.middle = false;
                s.inp.wheel = (0.0, 0.0);
                s.inp.keys.clear();
                s.inp.chars.clear();
                if !had {
                    break;
                }
            }
            let (k, h) = (1.0 / s.scale, &s.mem.hits);
            window::set_nc(
                s.win.hwnd,
                Nc { k, caption: s.mem.drag.clone(), hits: h.iter().map(|h| h.r).collect(), body: None, min: ((620.0 * s.scale) as i32, (420.0 * s.scale) as i32) },
            );
        }
        again |= s.mem.moving() && !s.closing;
        if content || fading {
            let lift = if s.win.kind == Kind::App || s.win.kind == Kind::Desk { 0.0 } else { (1.0 - s.show.x) * 10.0 * s.scale };
            s.win.present(s.show.x, if s.name == "dock" { lift } else { -lift } as i32);
            if !s.win.shown && !self.offline {
                let front = matches!(s.win.kind, Kind::Popup | Kind::App);
                s.win.show(front);
                self.windows_changed |= s.win.kind == Kind::App;
            }
        }
        again
    }
    fn place_docks(&mut self) {
        for i in 0..self.surfs.len() {
            if self.surfs[i].name == "dock" {
                let s = self.cx.screen(self.surfs[i].screen).clone();
                let r = crate::dock::place(&s, self.surfs[i].scale, &self.cx);
                self.surfs[i].place(r);
            }
        }
    }
    /// One at a time below the bar. What comes during a game waits for its end.
    fn notices(&mut self) {
        if self.cx.gaming {
            return;
        }
        let there = self.surfs.iter().position(|s| s.name == "notice" && !s.closing);
        let Some(n) = self.cx.daily.notices.front_mut() else {
            if let Some(i) = there {
                self.close(i);
            }
            return;
        };
        n.shown();
        let n = n.clone();
        if let Some(i) = there {
            if self.surfs[i].title == n.title() {
                return;
            }
            self.close(i);
        }
        let m = self.cx.screen(0).clone();
        let (k, s) = (self.scale(&m), crate::daily::Card::size(&n));
        let (w, h) = (((s.0 + 2.0 * PAD) * k) as i32, ((s.1 + 2.0 * PAD) * k) as i32);
        let title = n.title().to_string();
        let i = self.add(
            "notice",
            Kind::Shell,
            &title,
            PxRect::new(m.full.x + (m.full.w - w) / 2, m.full.y + ((70.0 - PAD) * k) as i32, w, h),
            &m,
            Box::new(crate::daily::Card::new(n)),
        );
        if let Some(s) = self.surfs.get_mut(i) {
            s.title = title;
        }
        self.cx.redraw.insert("notice");
    }
    /// The card of the adhkar comes and goes as `faith` wants it.
    fn adhkar(&mut self) {
        if self.cx.gaming {
            return;
        }
        let there = self.surfs.iter().position(|s| s.name == "adhkar" && !s.closing);
        let title = self.cx.faith.card.map(|p| crate::faith::name(p, false));
        if let Some(i) = there {
            if title == Some(self.surfs[i].title.as_str()) {
                return;
            }
            self.close(i);
            self.cx.redraw.insert("adhkar");
        }
        let (Some(title), Some(p)) = (title, self.cx.faith.card) else { return };
        let (screen, r) = crate::faith::place(&self.cx, |s| self.scale(s));
        let s = self.cx.screen(screen).clone();
        let i = self.add("adhkar", Kind::Shell, title, r, &s, Box::new(crate::faith::Card::new(p)));
        if let Some(s) = self.surfs.get_mut(i) {
            s.title = title.into();
        }
        self.cx.redraw.insert("adhkar");
    }
    fn toast(&mut self) {
        if self.cx.gaming {
            return;
        }
        let Some((s, t)) = self.cx.toast.clone() else { return };
        let there = self.surfs.iter().position(|s| s.name == "toast" && !s.closing);
        let old = t.elapsed().as_millis() > 3600;
        match there {
            Some(i) if old => {
                self.close(i);
                self.cx.toast = None;
            }
            None if !old => {
                let m = self.under_mouse();
                let k = self.scale(&m);
                let v = crate::menu::Toast::new(&s, &mut self.g, &self.cx.th);
                let (w, h) = (((v.w + 2.0 * PAD) * k) as i32, ((46.0 + 2.0 * PAD) * k) as i32);
                let r = PxRect::new(m.full.x + (m.full.w - w) / 2, m.full.b() - (165.0 * k) as i32, w, h);
                self.add("toast", Kind::Overlay, "toast", r, &m, Box::new(v));
                self.host.timer(3, 3700);
            }
            _ => {}
        }
    }

    // ------------------------------------------------------------------ what happens
    pub fn start(&mut self) {
        self.host.timer(1, 1000);
        wins::watch(|e, w| EVENTS.with_borrow_mut(|v| v.push((e, w))));
        let c = &mut self.cx;
        c.layouts = dusk_platform::input::layouts();
        c.work.run(session::user, |u, cx, _| {
            if let Some(p) = u.picture.clone() {
                cx.work.icon("user".into(), p, 128, true);
            }
            cx.user = u;
            cx.redraw.extend(["bar", "start"]);
        });
        c.work.begin();
        c.load_daily(util::data_dir().parent().map(|d| d.join("Barq")));
        dusk_platform::paste::watch(self.host.hwnd, true);
        self.keys();
        if self.cx.cfg.general.hide_taskbar {
            self.run(Act::ExplorerBar(true), 0);
        }
        self.build();
    }
    /// Nothing that could be the reason for a fault: the settings stay as they are on the disk.
    pub fn safe_mode(&mut self) {
        let c = &mut self.cx.cfg;
        c.general.hide_taskbar = false;
        c.appearance.gpu = false;
        c.appearance.reduce_transparency = true;
        c.appearance.reduce_motion = true;
        c.bar.reserve = false;
        c.zones.on = false;
        c.widgets.clear();
        self.cx.th = Theme::new(&self.cx.cfg.appearance, session::windows_is_dark());
        self.safe = true;
        self.cx.hands_off = true;
        let t = self
            .cx
            .t("Safe mode: Dusk failed to start several times. Changes to the settings are not kept.", "الوضع الآمن: تعذّر تشغيل Dusk عدة مرات. لن تُحفظ تغييرات الإعدادات.")
            .to_string();
        self.cx.say(t);
    }
    /// The shortcuts for everywhere. One that another program has is told, not fought for.
    pub fn keys(&mut self) -> Vec<String> {
        let k = self.cx.cfg.keys.clone();
        let mut lost = vec![];
        (1..40).for_each(|i| dusk_platform::input::no_hotkey(self.host.hwnd, i));
        self.hot.clear();
        for (i, (c, n)) in [
            (&k.start, "start"),
            (&k.windows, "windows"),
            (&k.displays, "displays"),
            (&k.tasks, "tasks"),
            (&k.files, "files"),
            (&k.recover, "recover"),
            (&k.clips, "clips"),
            (&k.plain, "plain"),
            (&k.mic, "mic"),
            (&k.twist, "twist"),
        ]
        .into_iter()
        .enumerate()
        {
            self.hot.insert(i as i32 + 1, n);
            if !c.is_empty() && !dusk_platform::input::hotkey(self.host.hwnd, i as i32 + 1, c) {
                lost.push(c.clone());
            }
        }
        if !k.snap.is_empty() && self.cx.cfg.zones.on {
            for (i, n) in ["snap left", "snap right", "snap up", "snap down"].into_iter().enumerate() {
                self.hot.insert(20 + i as i32, n);
                let c = format!("{}+{}", k.snap, &n[5..]);
                if !dusk_platform::input::hotkey(self.host.hwnd, 20 + i as i32, &c) {
                    lost.push(c);
                }
            }
        }
        if self.cx.cfg.modes.keys {
            for i in 1..=self.cx.cfg.modes.list.len().min(9) as i32 {
                let c = format!("Ctrl+Alt+{i}");
                self.hot.insert(30 + i, "mode");
                if !dusk_platform::input::hotkey(self.host.hwnd, 30 + i, &c) {
                    lost.push(c);
                }
            }
        }
        if !lost.is_empty() {
            util::log(&format!("shortcuts that another program has: {}", lost.join(", ")));
        }
        lost
    }
    pub fn pump(&mut self) {
        for (e, w) in EVENTS.take() {
            self.zones.event(e, w, &mut self.cx);
            self.windows_changed |= e != wins::event::MOVED || self.cx.cfg.dock.hide == Hide::Smart;
        }
        while let Ok(f) = self.later.try_recv() {
            f(&mut self.cx, &mut self.g);
        }
        while let Some((h, e)) = window::take() {
            if h == self.host.hwnd {
                self.host_event(e);
            } else if let Some(i) = self.find(h) {
                self.event(i, e);
            }
        }
        self.commands();
        let d = self.zones.dragging();
        if d != self.following {
            self.following = d;
            self.host.timer(5, if d { 15 } else { 0 });
        }
        self.zone_overlay();
    }
    fn zone_overlay(&mut self) {
        let want = self.zones.screen();
        let there = self.surfs.iter().position(|s| s.name == "snap" && !s.closing);
        match (want, there) {
            (None, Some(i)) => self.close(i),
            (Some(m), Some(i)) if self.surfs[i].screen != m => self.surfs[i].closing = true,
            (Some(m), None) => {
                let s = self.cx.screen(m).clone();
                self.add("snap", Kind::Overlay, "snap", s.work, &s, Box::new(crate::zones::Overlay(self.zones.shared.clone())));
            }
            (Some(_), Some(i)) if self.zones.changed() => self.surfs[i].need = true,
            _ => {}
        }
    }
    fn host_event(&mut self, e: Ev) {
        match e {
            Ev::Timer(1) => self.second(),
            Ev::Timer(2) => {
                self.host.timer(2, 0);
                self.cx.screens = screens::all();
                self.build();
                crate::modes::displays(&mut self.cx);
            }
            Ev::Timer(5) => self.zone_timer(),
            Ev::Timer(n) => self.host.timer(n, 0),
            Ev::Hotkey(k) => {
                self.cx.my_screen = 0;
                self.cx.anchor = self.middle();
                // Which window is in front must be true now, not a second ago: text may go there.
                self.windows_changed = true;
                self.windows();
                match self.hot.get(&k) {
                    Some(&"tasks") => self.app("tasks", ""),
                    Some(&"files") => self.app("files", ""),
                    Some(&"recover") => self.run(Act::RecoverWindows, 0),
                    Some(&"mode") => {
                        if let Some(id) = self.cx.cfg.modes.list.get(k as usize - 31).map(|m| m.id.clone()) {
                            crate::modes::toggle(&mut self.cx, &id);
                        }
                    }
                    Some(&"plain") => crate::daily::plain(&mut self.cx),
                    Some(&"twist") => crate::daily::twist(&mut self.cx),
                    Some(&"mic") => {
                        if let Some(m) = self.cx.mic {
                            self.run(Act::Mute(true, !m.mute), 0);
                        }
                    }
                    Some(d) if d.starts_with("snap") => crate::zones::step(&mut self.cx, d),
                    Some(n) => self.toggle(n),
                    None => {}
                }
            }
            Ev::Clipboard => self.cx.copied(),
            // Windows tells it several times while displays come and go.
            Ev::Displays | Ev::Power(true) => self.host.timer(2, 700),
            Ev::Settings if self.edit_screens.elapsed().as_secs() > 2 => {
                self.edit_screens = Instant::now();
                self.look_at_wallpapers();
                let th = Theme::new(&self.cx.cfg.appearance, session::windows_is_dark());
                if th != self.cx.th {
                    self.cx.th = th;
                    self.cx.redraw.insert("all");
                }
            }
            Ev::End | Ev::Close => self.quit = true,
            _ => {}
        }
    }
    fn second(&mut self) {
        let minute = self.cx.now.sec / 60;
        self.cx.refresh_time();
        let full = self.cx.cfg.general.gaming_mode && wins::full_screen().is_some();
        if full != self.cx.gaming {
            self.cx.gaming = full;
            self.cx.work.slow(full);
            // What lies above windows stands aside; nothing is drawn over a game.
            for s in self.surfs.iter_mut().filter(|s| s.win.kind == Kind::Shell) {
                if full { s.win.hide() } else { s.win.show(false) }
            }
        }
        crate::daily::second(&mut self.cx);
        crate::modes::second(&mut self.cx);
        crate::faith::second(&mut self.cx);
        if full {
            return;
        }
        if self.cx.cfg.general.hide_taskbar && !self.offline {
            taskbar::hide();
        }
        for s in self.cx.screens.iter_mut().filter(|_| !self.offline) {
            if let Some(w) = screens::work(s.handle).filter(|w| *w != s.work) {
                s.work = w;
                self.cx.redraw.insert("dock");
            }
        }
        let l = dusk_platform::input::layout_now();
        if l != self.cx.layout && l.id != 0 {
            if self.cx.layout.id != 0 {
                self.cx.isle(Isle::Lang(l.name.clone()));
            }
            self.cx.layout = l;
            self.cx.redraw.extend(["bar", "language"]);
        }
        if minute != self.cx.now.sec / 60 || self.cx.cfg.bar.seconds {
            self.cx.redraw.extend(["bar", "desk", "prayer"]);
            self.remind();
        }
        for i in 0..self.surfs.len() {
            self.set_me(i);
            let s = &mut self.surfs[i];
            s.need |= s.view.tick(&mut self.cx);
        }
        self.windows();
    }
    fn remind(&mut self) {
        let (Some(p), n) = (&self.cx.prayer, self.cx.cfg.prayer.notify_before) else { return };
        let key = (self.cx.now.day, p.next);
        if n > 0 && p.left <= n * 60 && self.told != Some(key) {
            self.told = Some(key);
            let ar = self.cx.ar();
            let s = format!("{} {} · {}", prayer::NAMES[ar as usize][p.next], self.cx.clock(p.next_at), prayer::left_text(p.left, ar));
            self.cx.say(s);
        }
    }
    /// Reads anew which windows there are, if something has changed.
    pub fn windows(&mut self) {
        if !std::mem::take(&mut self.windows_changed) || self.offline {
            return;
        }
        let mut v = wins::all();
        for w in v.iter_mut() {
            if let Some(s) = self.surfs.iter().find(|s| s.win.hwnd == w.hwnd) {
                w.path = format!("dusk:{}", s.name);
            }
        }
        v.retain(|w| !w.path.starts_with("dusk:") || self.surfs.iter().any(|s| s.win.hwnd == w.hwnd && s.win.kind == Kind::App));
        let f = wins::foreground();
        let front = if v.iter().any(|w| w.hwnd == f && !w.minimized) {
            f
        } else if self.surfs.iter().any(|s| s.win.hwnd == f) {
            self.cx.front
        } else {
            0
        };
        if v != self.cx.wins || front != self.cx.front {
            self.cx.wins = v;
            self.cx.front = front;
            self.cx.redraw.extend(["bar", "dock", "windows", "displays"]);
            self.hide_docks();
        }
    }
    fn hide_docks(&mut self) {
        let how = self.cx.cfg.dock.hide;
        for s in self.surfs.iter_mut().filter(|s| s.name == "dock") {
            let r = s.win.rect;
            let body = PxRect::new(r.x + r.w / 6, r.y + r.h / 2, r.w * 2 / 3, r.h / 2);
            let out = match how {
                Hide::Never => false,
                Hide::Always => true,
                Hide::Smart => self.cx.wins.iter().any(|w| !w.minimized && w.rect.overlap(&body) > 0),
            };
            if self.dock_out.insert(s.win.hwnd, out) != Some(out) {
                s.view.tell(out as u32, &mut self.cx);
                s.need = true;
            }
        }
    }
    pub fn event(&mut self, i: usize, e: Ev) {
        let click = matches!(e, Ev::Down(..) | Ev::Up(..) | Ev::Right(..) | Ev::Middle(..) | Ev::Key(_));
        if click && (self.surfs[i].inp.pressed || self.surfs[i].inp.released || self.surfs[i].inp.right) {
            self.draw(i); // one after the other
            self.commands();
            if i >= self.surfs.len() {
                return;
            }
        }
        let all: Vec<(isize, PxRect, f32)> = self.cx.screens.iter().map(|m| (m.handle, m.full, self.scale(m))).collect();
        let s = &mut self.surfs[i];
        let (k, name) = (s.scale, s.name);
        match e {
            Ev::Move(x, y) | Ev::Down(x, y) | Ev::Up(x, y) | Ev::Double(x, y) | Ev::Right(x, y) | Ev::Middle(x, y) => {
                s.inp.mouse = s.to_design(x, y);
                s.inp.inside = true;
                let inside = s.inp.mouse;
                s.mem.hover(inside.0, inside.1, true);
                (s.inp.ctrl, s.inp.shift) = (dusk_platform::input::down_ctrl(), dusk_platform::input::down_shift());
                match e {
                    Ev::Down(..) => (s.inp.down, s.inp.pressed) = (true, true),
                    Ev::Up(..) => (s.inp.down, s.inp.released) = (false, true),
                    Ev::Double(..) => s.inp.double = true,
                    Ev::Right(..) => s.inp.right = true,
                    Ev::Middle(..) => s.inp.middle = true,
                    _ => s.need |= name == "dock" || s.mem.grabbed(),
                }
                if s.mem.tip_since.is_some() {
                    self.host.timer(4, 600);
                }
            }
            Ev::Leave => {
                s.inp.inside = false;
                s.mem.hover(-1.0, -1.0, false);
                s.need |= name == "dock";
            }
            Ev::Wheel(x, y) => {
                s.inp.wheel.0 += x;
                s.inp.wheel.1 += y;
            }
            Ev::Key(q) => s.inp.keys.push(q),
            Ev::Char(c) => s.inp.chars.push(c),
            Ev::Active(on) => {
                s.active = on;
                if s.win.kind == Kind::App {
                    s.need = true;
                    self.windows_changed = true;
                } else if !on && s.win.kind == Kind::Popup && !s.closing {
                    // A menu belongs to the panel it came from: only when both are left do they go.
                    let f = wins::foreground();
                    let ours = self.surfs.iter().any(|o| o.win.hwnd == f && o.name == "menu");
                    if !ours {
                        self.close_popups();
                    }
                }
            }
            // Only these can be moved by somebody else.
            Ev::Placed if s.win.kind == Kind::App => {
                let old = s.win.rect;
                if s.win.reread() {
                    s.need = true;
                }
                if s.win.rect != old {
                    let c = (s.win.rect.x + s.win.rect.w / 2, s.win.rect.y + s.win.rect.h / 2);
                    if let Some(m) = all.iter().find(|m| m.1.has(c.0, c.1))
                        && m.0 != s.screen
                    {
                        (s.screen, s.scale) = (m.0, m.2);
                    }
                    s.need = true; // the glass shows another part of the wallpaper
                }
                self.windows_changed = true;
            }
            Ev::Dragging(on) => {
                let h = s.win.hwnd;
                let e = if on { wins::event::DRAG_START } else { wins::event::DRAG_END };
                s.win.timer(9, if on { 15 } else { 0 });
                if !on {
                    s.inp.down = false;
                }
                self.zones.event(e, h, &mut self.cx);
            }
            Ev::Close => self.try_close(i),
            Ev::Drop(v) => {
                self.set_me(i);
                let s = &mut self.surfs[i];
                s.view.dropped(v, &mut self.cx);
                s.need = true;
            }
            _ => {}
        }
        let _ = k;
    }
    /// For a look from outside of Windows' loop, while a window is being dragged.
    pub fn zone_timer(&mut self) {
        if self.zones.dragging() {
            self.zones.follow(&mut self.cx);
            self.zone_overlay();
        }
    }
}
thread_local!(static EVENTS: std::cell::RefCell<Vec<(u32, isize)>> = const { std::cell::RefCell::new(vec![]) });
