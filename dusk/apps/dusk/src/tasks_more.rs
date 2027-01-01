//! The other pages of the Task Manager: what starts with Windows, services, the hardware, recordings, connections,
//! installed programs, drives and what fills them, and the benchmark.
use crate::shell::{Act, Cx, Item, Slot, taken};
use crate::table::{Load, col};
use crate::tasks::{Ask, PAGES, Tasks, facts, graphs, hash};
use dusk_core::config::Pin;
use dusk_core::dates::relative;
use dusk_core::{files as names, search, text};
use dusk_platform::bench::{self, Bench};
use dusk_platform::disks::{Disk, disk};
use dusk_platform::net::Conn;
use dusk_platform::services::{self, Do, Program, Service, Startup};
use dusk_platform::session::Login;
use dusk_platform::stats::DriveKind;
use dusk_ui::*;
use std::sync::atomic::{AtomicBool, AtomicU8, AtomicU32, Ordering::*};
use std::sync::{Arc, Mutex};
use std::time::Instant;

#[derive(Default)]
pub struct More {
    pub logins: Load<Login>,
    pub startups: Load<Startup>,
    pub services: Load<Service>,
    pub programs: Load<Program>,
    conns: Load<Conn>,
    disks: Load<(String, Disk)>,
    pub scan: Option<Scan>,
    drive: String,
    bench: Option<(Arc<AtomicU32>, Slot<Bench>)>,
    last: Option<(Bench, String)>,
    svc: Option<Service>,
    prog: Option<Program>,
    listening: bool,
}
#[derive(Clone, Debug)]
struct Part {
    name: String,
    path: String,
    bytes: u64,
    dir: bool,
}
/// How much is in every folder of a folder, found out on another thread.
pub struct Scan {
    path: String,
    parts: Arc<Mutex<Vec<Part>>>,
    stop: Arc<AtomicU8>,
    done: Arc<AtomicBool>,
    began: Instant,
}
impl Drop for Scan {
    fn drop(&mut self) {
        self.stop.store(1, Relaxed);
    }
}
impl Scan {
    fn new(path: &str) -> Scan {
        let s = Scan { path: path.into(), parts: Default::default(), stop: Default::default(), done: Default::default(), began: Instant::now() };
        let (path, parts, stop, done) = (s.path.clone(), s.parts.clone(), s.stop.clone(), s.done.clone());
        std::thread::spawn(move || {
            for i in dusk_platform::files::list(&path).unwrap_or_default() {
                let bytes = if i.link {
                    0
                } else if i.dir {
                    dusk_platform::files::folder_size(&i.path, &stop).0
                } else {
                    i.size
                };
                if stop.load(Relaxed) != 0 {
                    return;
                }
                let mut v = parts.lock().unwrap_or_else(|e| e.into_inner());
                v.push(Part { name: i.name, path: i.path, bytes, dir: i.dir && !i.link });
                v.sort_by_key(|p| std::cmp::Reverse(p.bytes));
            }
            done.store(true, Relaxed);
        });
        s
    }
    pub fn busy(&self) -> bool {
        !self.done.load(Relaxed)
    }
}
impl More {
    pub fn stop(&mut self) {
        self.scan = None;
    }
    pub fn bench_runs(&self) -> bool {
        self.bench.is_some()
    }
    /// 20.. a service, 30.. a program, 40.. a drive, 60.. settings.
    pub fn tell(&mut self, code: u32, cx: &mut Cx, ask: &mut Option<Ask>) {
        match (code, &self.svc, &self.prog) {
            (20..23, Some(s), _) => *ask = Some(Ask::Service(s.name.clone(), [Do::Start, Do::Stop, Do::Restart][code as usize - 20])),
            (30, _, Some(p)) => *ask = Some(Ask::Remove(p.clone())),
            (31, _, Some(p)) => {
                let c = p.modify.clone();
                cx.work.run(move || services::run_command(&c), |_, _, _| {});
            }
            (40..60, ..) => {
                if let Some(d) = cx.drives.get(code as usize - 40) {
                    self.drive = d.letter.clone();
                    self.scan = None;
                }
            }
            (60..80, ..) => {
                cx.cfg.tasks.first = PAGES[(code as usize - 60).min(16)].0.into();
                cx.save();
            }
            (80..84, ..) => {
                cx.cfg.tasks.interval_ms = [500, 1000, 2000, 5000][code as usize - 80];
                cx.save();
            }
            (90..94, ..) => {
                use dusk_core::config::Mode::*;
                cx.cfg.appearance.mode = [System, Dark, Light, Dark][code as usize - 90];
                cx.act(Act::Relook);
            }
            _ => {}
        }
    }
}
pub fn go(s: &str) -> Act {
    Act::Open(Pin { name: s.into(), target: s.into(), args: String::new() })
}
/// A line with an icon, what it is, and what it is about. Returns where something may stand at its right.
pub fn line(ui: &mut Ui, r: Rect, icon: &str, name: &str, about: &str) -> Rect {
    let t = ui.t.clone();
    ui.icon(icon, r.x + 9.0, r.cy(), 19.0, t.blue);
    let w = r.w * 0.66 - 50.0;
    if about.is_empty() {
        ui.text(rect(r.x + 41.0, r.y, w, r.h), name, t.strong());
    } else {
        ui.text(rect(r.x + 41.0, r.cy() - 23.0, w, 24.0), name, t.strong());
        ui.text(rect(r.x + 41.0, r.cy() - 1.0, w, 22.0), about, t.small());
    }
    ui.divider(r.x, r.b() - 1.0, r.w);
    rect(r.x + 41.0 + w, r.y, r.w - 41.0 - w - 8.0, r.h)
}

impl Tasks {
    pub fn others(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        match PAGES[self.page].0 {
            "startup" => self.startup(ui, cx, r),
            "services" => self.services(ui, cx, r),
            "system" => self.system(ui, cx, r),
            "power" => self.power(ui, cx, r),
            "recorder" => self.recorder(ui, cx, r),
            "connections" => self.connections(ui, cx, r),
            "apps" => self.programs(ui, cx, r),
            "drives" => self.drives(ui, cx, r),
            "space" => self.space(ui, cx, r),
            "bench" => self.bench(ui, cx, r),
            _ => self.settings(ui, cx, r),
        }
    }
    fn page_name<'a>(&self, cx: &Cx) -> &'a str {
        cx.t(PAGES[self.page].2, PAGES[self.page].3)
    }
    fn startup(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let title = self.page_name(cx);
        self.more.startups.get(cx, None, services::startups);
        let q = self.wanted();
        let mut v: Vec<Startup> = self.more.startups.data.iter().filter(|s| Tasks::fits(&q, &[&s.name, &s.publisher])).cloned().collect();
        let (by, down) = (self.t[5].sort, self.t[5].down);
        v.sort_by(|a, b| {
            let o = match by {
                Some(1) => a.publisher.to_lowercase().cmp(&b.publisher.to_lowercase()),
                Some(2) => a.on.cmp(&b.on),
                Some(3) => a.machine.cmp(&b.machine),
                _ => search::normal(&a.name).cmp(&search::normal(&b.name)),
            };
            if down { o.reverse() } else { o }
        });
        let key = |s: &Startup| hash(&format!("{}{}{}", s.name, s.command, s.machine));
        let sel = v.iter().find(|s| Some(key(s)) == self.t[5].sel).cloned();
        let label = if sel.as_ref().is_none_or(|s| s.on) { cx.t("Disable", "تعطيل") } else { cx.t("Enable", "تفعيل") };
        let mut flip = None;
        if Tasks::head(ui, r, title, &[("power", label, Btn::Glass)]).is_some() {
            match sel {
                Some(s) => flip = Some(s),
                None => cx.say(cx.t("Choose an app first", "اختر تطبيقًا أولًا").to_string()),
            }
        }
        if self.more.startups.first() {
            return Tasks::loading(ui, r);
        }
        let keys: Vec<u64> = v.iter().map(key).collect();
        let cols = [col(cx.t("Application", "التطبيق"), 2.4), col(cx.t("Publisher", "الناشر"), 1.8), col(cx.t("Status", "الحالة"), 1.2), col(cx.t("For", "لمن"), 1.2)];
        let (en, dis, all, me) = (
            cx.t("Enabled", "مفعّل").to_string(),
            cx.t("Disabled", "معطّل").to_string(),
            cx.t("All users", "كل المستخدمين").to_string(),
            cx.t("Only you", "أنت فقط").to_string(),
        );
        let did = self.t[5].show(ui, id("startups", 0), rect(r.x, r.y + 81.0, r.w, r.h - 130.0), 48.0, &cols, &keys, |ui, i, c, b| {
            let s = &v[i];
            match c {
                0 => {
                    let p = services::exe_of(&s.command).unwrap_or_default();
                    let k = cx.icon(ui.g, &p);
                    ui.app_icon(rect(b.x, b.cy() - 12.0, 24.0, 24.0), &k, &s.name);
                    ui.text(rect(b.x + 36.0, b.y, b.w - 36.0, b.h), &s.name, t.body());
                }
                1 => drop(ui.text(b, if s.publisher.is_empty() { "—" } else { &s.publisher }, t.body())),
                2 if s.on => drop(ui.chip(b.x, b.cy(), &en, t.ok)),
                2 => drop(ui.text(b, &dis, t.small().size(13.5))),
                _ => drop(ui.text(b, if s.machine { &all } else { &me }, t.body())),
            }
        });
        flip = did.double.map(|i| v[i].clone()).or(flip);
        if let Some(s) = flip {
            let on = !s.on;
            cx.work.run(
                move || services::set_startup(&s, on).map_err(|e| e.message()),
                |r, cx, _| {
                    if let Err(e) = r {
                        cx.say(e);
                    }
                },
            );
            self.more.startups.again();
        }
        ui.text(
            rect(r.x, r.b() - 42.0, r.w, 24.0),
            cx.t("Windows does not tell other programs how much each one slows the start.", "لا يخبر ويندوز البرامج الأخرى بمقدار ما يبطئ كل تطبيق بدء التشغيل."),
            t.small(),
        );
    }
    fn services(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let title = self.page_name(cx);
        self.more.services.get(cx, Some(10), services::services);
        let q = self.wanted();
        let mut v: Vec<Service> = self.more.services.data.iter().filter(|s| Tasks::fits(&q, &[&s.name, &s.title]) || s.pid.to_string() == q).cloned().collect();
        let (by, down) = (self.t[6].sort, self.t[6].down);
        v.sort_by(|a, b| {
            let o = match by {
                Some(1) => a.pid.cmp(&b.pid),
                Some(2) => a.title.to_lowercase().cmp(&b.title.to_lowercase()),
                Some(3) => a.state.cmp(&b.state),
                Some(4) => a.start.cmp(b.start),
                Some(5) => a.group.cmp(&b.group),
                _ => a.name.to_lowercase().cmp(&b.name.to_lowercase()),
            };
            if down { o.reverse() } else { o }
        });
        let sel = v.iter().find(|s| Some(hash(&s.name)) == self.t[6].sel).cloned();
        match Tasks::head(
            ui,
            r,
            title,
            &[("rotate-cw", cx.t("Restart service", "إعادة تشغيل الخدمة"), Btn::Glass), ("arrow-up-right", cx.t("Open Services", "فتح الخدمات"), Btn::Glass)],
        ) {
            Some(1) => cx.act(go("services.msc")),
            Some(_) => match &sel {
                Some(s) => self.ask = Some(Ask::Service(s.name.clone(), if s.running() { Do::Restart } else { Do::Start })),
                None => cx.say(cx.t("Choose a service first", "اختر خدمة أولًا").to_string()),
            },
            None => {}
        }
        if self.more.services.first() {
            return Tasks::loading(ui, r);
        }
        let keys: Vec<u64> = v.iter().map(|s| hash(&s.name)).collect();
        let cols = [
            col(cx.t("Name", "الاسم"), 1.9),
            col("PID", 0.7),
            col(cx.t("Description", "الوصف"), 2.6),
            col(cx.t("Status", "الحالة"), 1.1),
            col(cx.t("Starts", "البدء"), 1.0),
            col(cx.t("Group", "المجموعة"), 1.4),
        ];
        let did = self.t[6].show(ui, id("services", 0), rect(r.x, r.y + 81.0, r.w, r.h - 95.0), 46.0, &cols, &keys, |ui, i, c, b| {
            let s = &v[i];
            match c {
                0 => ui.text(b, &s.name, t.body()),
                1 => ui.text(b, &if s.pid > 0 { s.pid.to_string() } else { "—".into() }, t.body().tab()),
                2 => ui.text(b, &s.title, t.body()),
                3 if s.running() => ui.chip(b.x, b.cy(), s.state_name(), t.ok),
                3 => ui.text(b, s.state_name(), t.small().size(13.5)),
                4 => ui.text(b, s.start, t.small().size(13.5)),
                _ => ui.text(b, if s.group.is_empty() { "—" } else { &s.group }, t.body()),
            };
        });
        if let Some(i) = did.right {
            let s = v[i].clone();
            let at = cx.px(ui, ui.mouse().0, ui.mouse().1);
            let on = s.running();
            cx.act(Act::Menu(
                vec![
                    Item::new("play", cx.t("Start", "تشغيل"), Act::Tell(20)).off(on),
                    Item::new("circle-stop", cx.t("Stop", "إيقاف"), Act::Tell(21)).off(!on),
                    Item::new("rotate-cw", cx.t("Restart", "إعادة تشغيل"), Act::Tell(22)).off(!on),
                    Item::line(),
                    Item::new("copy", cx.t("Copy name", "نسخ الاسم"), Act::Copy(s.name.clone())),
                ],
                at,
            ));
            self.more.svc = Some(s);
        }
    }
    fn system(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let title = self.page_name(cx);
        let Some(h) = cx.live.hw.clone() else { return Tasks::loading(ui, r) };
        let s = cx.screens.iter().find(|s| s.primary).cloned();
        let g = h.gpus.first().cloned().unwrap_or_default();
        let (cores, threads) = (cx.t("cores", "أنوية"), cx.t("threads", "خيوط"));
        let modules = {
            let m = &h.modules;
            if !m.is_empty() && m.iter().all(|x| *x == m[0]) {
                format!("{} × {}", m.len(), text::size(m[0]))
            } else {
                m.iter().map(|m| text::size(*m)).collect::<Vec<_>>().join(" + ")
            }
        };
        let some = |s: String| if s.trim().is_empty() { "—".to_string() } else { s };
        let join = |v: &[String]| v.iter().filter(|s| !s.trim().is_empty()).cloned().collect::<Vec<_>>().join(" · ");
        let v: Vec<(&str, &str, String, String)> = vec![
            (
                "cpu",
                cx.t("Processor", "المعالج"),
                some(h.cpu.clone()),
                join(&[
                    format!("{} {cores}", h.cores),
                    format!("{} {threads}", h.logical),
                    if h.cache[2] > 0 { format!("L3 {}", text::size(h.cache[2])) } else { String::new() },
                ]),
            ),
            (
                "gpu",
                cx.t("Graphics", "الرسومات"),
                some(g.name.clone()),
                if g.memory > 0 { format!("{} {}", text::size(g.memory), cx.t("dedicated memory", "ذاكرة مخصصة")) } else { String::new() },
            ),
            (
                "memory-stick",
                cx.t("Memory", "الذاكرة"),
                format!("{} {}", text::size(h.memory.max(cx.live.now.mem_total)), h.mem_kind),
                join(&[modules, if h.mem_speed > 0 { format!("{} MT/s", h.mem_speed) } else { String::new() }]),
            ),
            ("microchip", cx.t("Motherboard", "اللوحة الأم"), some(h.board.clone()), join(&[h.maker.clone(), h.bios.clone()])),
            (
                "monitor",
                cx.t("Primary display", "الشاشة الأساسية"),
                s.as_ref().map_or("—".into(), |s| format!("{} × {}", s.full.w, s.full.h)),
                s.as_ref().map_or(String::new(), |s| format!("{} Hz · {}", s.hz, if s.portrait() { cx.t("Portrait", "طولية") } else { cx.t("Landscape", "عرضية") })),
            ),
            (
                "app-window",
                cx.t("Operating system", "نظام التشغيل"),
                some(h.windows.clone()),
                join(&[h.build.clone(), format!("{} {}", cx.t("up", "يعمل منذ"), text::duration(dusk_platform::session::uptime()))]),
            ),
        ];
        if Tasks::head(ui, r, title, &[("copy", cx.t("Copy details", "نسخ التفاصيل"), Btn::Glass)]).is_some() {
            let mut out: String = v.iter().map(|(_, a, b, c)| format!("{a}: {b} ({c})\r\n")).collect();
            for g in h.gpus.iter().skip(1) {
                out += &format!("{}: {}\r\n", cx.t("Graphics", "الرسومات"), g.name);
            }
            cx.act(Act::Copy(out));
        }
        let (gap, w) = (14.0, (r.w - 14.0) / 2.0);
        let hh = ((r.h - 81.0 - 30.0 - 2.0 * gap) / 3.0).clamp(110.0, 155.0);
        for (i, (icon, a, b, c)) in v.iter().enumerate() {
            let q = rect(r.x + (i % 2) as f32 * (w + gap), r.y + 81.0 + (i / 2) as f32 * (hh + gap), w, hh);
            ui.card(q);
            ui.icon(icon, q.x + 22.0, q.y + 33.0, 21.0, t.blue);
            ui.text(rect(q.x + 57.0, q.y + 20.0, q.w - 70.0, 26.0), a, t.body().color(t.text2));
            ui.text(rect(q.x + 22.0, q.y + 58.0, q.w - 40.0, 36.0), b, t.head().size(21.0));
            ui.text(rect(q.x + 22.0, q.y + 92.0, q.w - 40.0, 24.0), c, t.small());
        }
    }
    fn graph_card(ui: &mut Ui, cx: &Cx, b: Rect, name: &str, value: &str, data: &[f32], top: f32, c: C) {
        let t = ui.t.clone();
        ui.card(b);
        ui.text(rect(b.x + 19.0, b.y + 12.0, b.w, 34.0), name, t.head().size(16.5));
        ui.text(rect(b.x, b.y + 12.0, b.w - 19.0, 34.0), value, t.small().end().tab());
        let p = rect(b.x + 19.0, b.y + 56.0, b.w - 38.0, b.h - 56.0 - 40.0);
        ui.grid(p, 8, 4);
        ui.chart(p, data, 60, top, c, 1.8, 0.24);
        ui.text(rect(p.x, p.b() + 5.0, 200.0, 24.0), &format!("{} {}", 60 * cx.cfg.tasks.interval_ms / 1000, cx.t("seconds ago", "ثانية مضت")), t.small());
        ui.text(rect(p.x, p.b() + 5.0, p.w, 24.0), cx.t("Now", "الآن"), t.small().end());
    }
    fn power(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let title = self.page_name(cx);
        if Tasks::head(ui, r, title, &[("leaf", cx.t("Power settings", "إعدادات الطاقة"), Btn::Glass)]).is_some() {
            cx.act(go("ms-settings:powersleep"));
        }
        let (s, l) = (cx.live.now.clone(), &cx.live);
        let w = (r.w - 14.0) / 2.0;
        let hh = (r.h * 0.44).clamp(200.0, 290.0);
        let mhz = if s.mhz.is_some() { l.series(|s| s.mhz.unwrap_or(0.0)) } else { vec![] };
        let top = mhz.iter().fold(3000f32, |a, b| a.max(*b)) * 1.1;
        Tasks::graph_card(
            ui,
            cx,
            rect(r.x, r.y + 81.0, w, hh),
            cx.t("CPU frequency", "تردد المعالج"),
            &s.mhz.map_or("—".into(), |m| format!("{:.2} GHz", m / 1000.0)),
            &mhz,
            top,
            t.blue,
        );
        let watts = l.series(|s| s.nv.and_then(|n| n.watt).unwrap_or(0.0));
        let limit = s.nv.and_then(|n| n.watt_limit).unwrap_or(200.0);
        let b = rect(r.x + w + 14.0, r.y + 81.0, w, hh);
        if s.nv.and_then(|n| n.watt).is_some() {
            Tasks::graph_card(
                ui,
                cx,
                b,
                cx.t("GPU power, measured by the card", "طاقة البطاقة كما تقيسها هي"),
                &format!("{:.0} W", watts.last().unwrap_or(&0.0)),
                &watts,
                limit,
                t.warn,
            );
        } else {
            ui.card(b);
            ui.text(rect(b.x + 19.0, b.y + 12.0, b.w, 34.0), cx.t("GPU power", "طاقة بطاقة الرسومات"), t.head().size(16.5));
            ui.icon_in("zap", rect(b.x, b.y + 30.0, b.w, b.h - 70.0), 28.0, t.text3);
            ui.text(
                rect(b.x + 30.0, b.cy() + 22.0, b.w - 60.0, 44.0),
                cx.t("Only NVIDIA drivers tell this, and none is installed.", "لا يخبر بذلك إلا تعريف NVIDIA، وهو غير مثبت."),
                t.small().center().wrap(),
            );
        }
        let o = |v: Option<String>| v.unwrap_or_else(|| "—".into());
        let v = [
            (cx.t("GPU core", "نواة البطاقة"), o(s.nv.and_then(|n| n.mhz).map(|m| format!("{} MHz", text::thousands(m as u64))))),
            (cx.t("GPU memory clock", "تردد ذاكرة البطاقة"), o(s.nv.and_then(|n| n.mem_mhz).map(|m| format!("{} MHz", text::thousands(m as u64))))),
            (cx.t("GPU temperature", "حرارة البطاقة"), o(s.nv.and_then(|n| n.temp).map(|m| format!("{m} °C")))),
            (cx.t("GPU fan", "مروحة البطاقة"), o(s.nv.and_then(|n| n.fan).map(|m| format!("{m}%")))),
        ];
        let y = b.b() + 14.0;
        facts(ui, rect(r.x, y, r.w, 50.0), &v.map(|(a, b)| (a.to_string(), b)), 4);
        let a = line(ui, rect(r.x, y + 60.0, r.w, 64.0), "battery", cx.t("Battery", "البطارية"), cx.t("Charge that Windows reports", "الشحن كما يعرضه ويندوز"));
        ui.text(
            a,
            &cx.battery.as_ref().map_or(cx.t("None", "لا توجد").into(), |b| format!("{}%{}", b.percent, if b.charging { " ⚡" } else { "" })),
            t.body().end().tab(),
        );
        ui.text(
            rect(r.x + 8.0, y + 134.0, r.w - 16.0, 44.0),
            cx.t(
                "CPU power, CPU temperature and case fans need a driver with full control of the PC. Dusk installs none, and shows no estimate in their place.",
                "طاقة المعالج وحرارته ومراوح الصندوق تحتاج إلى تعريف له سيطرة كاملة على الجهاز. لا يثبّت Dusk شيئًا كهذا ولا يعرض تقديرًا مكانها.",
            ),
            t.small().wrap(),
        );
    }
    fn recorder(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let title = self.page_name(cx);
        let (run, paused, any) = (cx.live.rec.running, cx.live.rec.paused, !cx.live.rec.samples.is_empty());
        let pause = if paused { ("play", cx.t("Resume", "استئناف"), Btn::Glass) } else { ("pause", cx.t("Pause", "إيقاف مؤقت"), Btn::Glass) };
        let save = ("save", cx.t("Export", "تصدير"), Btn::Glass);
        let b: Vec<(&str, &str, Btn)> = match (run, any) {
            (true, _) => vec![pause, ("square", cx.t("Stop recording", "إيقاف التسجيل"), Btn::Primary)],
            (false, true) => vec![save, ("circle-play", cx.t("New recording", "تسجيل جديد"), Btn::Primary)],
            _ => vec![("circle-play", cx.t("Start recording", "بدء التسجيل"), Btn::Primary)],
        };
        let clock = text::duration(cx.now.sec as u64);
        match (Tasks::head(ui, r, title, &b), run, any) {
            (Some(0), true, _) => cx.live.rec.paused = !paused,
            (Some(1), true, _) => {
                cx.live.rec.running = false;
                let at = cx.live.rec_from.map_or(0.0, |t| t.elapsed().as_secs_f32());
                cx.live.rec.note(at, clock, "Recording stopped", "System");
            }
            (Some(0), false, true) => {
                let (csv, json) = (cx.live.rec.csv(), cx.live.rec.json());
                let n = format!("Dusk recording {}-{:02}-{:02} {}", cx.now.day.y, cx.now.day.m, cx.now.day.d, clock.replace(':', "."));
                cx.work.run(
                    move || {
                        let d = dusk_platform::files::known().into_iter().find(|k| k.0 == "Documents").map(|k| k.1).ok_or("no folder for documents")?;
                        let d = std::path::Path::new(&d).join("Dusk");
                        std::fs::create_dir_all(&d)
                            .and_then(|()| std::fs::write(d.join(format!("{n}.csv")), csv))
                            .and_then(|()| std::fs::write(d.join(format!("{n}.json")), json))
                            .map_err(|e| e.to_string())?;
                        Ok::<_, String>(d.to_string_lossy().into_owned())
                    },
                    |r, cx, _| match r {
                        Ok(d) => cx.say(format!("{} {d}", cx.t("Saved as CSV and JSON in", "حُفظ بصيغتي CSV وJSON في"))),
                        Err(e) => cx.say(e),
                    },
                );
            }
            (Some(_), false, _) => {
                cx.live.rec.start(3600, clock);
                cx.live.rec_from = Some(Instant::now());
                cx.work.want(1000, true);
            }
            _ => {}
        }
        let rec = &cx.live.rec;
        if run {
            let w = ui.chip(r.x, r.y + 91.0, if paused { cx.t("Paused", "متوقف مؤقتًا") } else { cx.t("Recording", "يسجّل") }, if paused { t.warn } else { t.bad });
            ui.text(rect(r.x + w + 14.0, r.y + 78.0, 200.0, 26.0), &cx.live.rec_from.map_or(String::new(), |t| text::duration(t.elapsed().as_secs())), t.strong().tab());
        } else {
            ui.text(
                rect(r.x, r.y + 78.0, r.w, 26.0),
                cx.t("Keeps what the PC does for up to an hour, to find what made it slow.", "يحفظ ما يفعله الجهاز حتى ساعة، لمعرفة سبب البطء."),
                t.small(),
            );
        }
        ui.text(rect(r.x, r.y + 78.0, r.w, 26.0), cx.t("1 second interval", "كل ثانية"), t.small().end());
        let b = rect(r.x, r.y + 114.0, r.w, (r.h * 0.40).clamp(180.0, 255.0));
        let d: Vec<f32> = if any { rec.samples.iter().map(|s| s.cpu).collect() } else { vec![] };
        ui.card(b);
        ui.text(rect(b.x + 19.0, b.y + 12.0, b.w, 34.0), cx.t("CPU activity", "نشاط المعالج"), t.head().size(16.5));
        ui.text(
            rect(b.x, b.y + 12.0, b.w - 19.0, 34.0),
            &d.last().map_or(String::new(), |v| format!("{v:.0}% {}", cx.t("utilization", "استخدام"))),
            t.small().end().tab(),
        );
        let p = rect(b.x + 19.0, b.y + 54.0, b.w - 38.0, b.h - 54.0 - 38.0);
        ui.grid(p, 10, 4);
        ui.chart(p, &d, d.len().max(60), 100.0, t.blue, 1.8, 0.22);
        ui.text(rect(p.x, p.b() + 5.0, 300.0, 24.0), &if any { rec.events.front().map_or(String::new(), |e| e.clock.clone()) } else { String::new() }, t.small().tab());
        ui.text(rect(p.x, p.b() + 5.0, p.w, 24.0), cx.t("Now", "الآن"), t.small().end());
        let ev: Vec<_> = rec.events.iter().rev().cloned().collect();
        let keys: Vec<u64> = (0..ev.len() as u64).collect();
        let cols = [
            col(cx.t("Time", "الوقت"), 1.0),
            col(cx.t("Event", "الحدث"), 2.0),
            col(cx.t("Busiest program", "البرنامج الأكثر نشاطًا"), 2.0),
            col(cx.t("After", "بعد"), 1.0),
        ];
        let y = b.b() + 12.0;
        self.t[8].sort = None;
        self.t[8].show(ui, id("events", 0), rect(r.x, y, r.w, r.b() - y - 10.0), 42.0, &cols, &keys, |ui, i, c, b| {
            let e = &ev[i];
            let s = [e.clock.clone(), e.what.clone(), e.source.clone(), text::duration(e.at as u64)][c].clone();
            ui.text(b, &s, t.body().tab());
        });
    }
    fn connections(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let title = self.page_name(cx);
        self.more.conns.get(cx, Some(2), dusk_platform::net::connections);
        let l = if self.more.listening { cx.t("Only connected", "المتصلة فقط") } else { cx.t("Show everything", "إظهار الكل") };
        match Tasks::head(ui, r, title, &[("list", l, Btn::Glass), ("network", cx.t("All adapters", "كل المحوّلات"), Btn::Glass)]) {
            Some(0) => self.more.listening = !self.more.listening,
            Some(_) => cx.act(go("ms-settings:network-advancedsettings")),
            None => {}
        }
        let g = graphs(cx);
        let w = (r.w - 14.0) / 2.0;
        let hh = (r.h * 0.34).clamp(170.0, 218.0);
        let s = cx.live.now.clone();
        Tasks::graph_card(ui, cx, rect(r.x, r.y + 81.0, w, hh), cx.t("Download", "تنزيل"), &text::bits(s.down), &cx.live.series(|s| s.down as f32), g[3].top, t.blue);
        Tasks::graph_card(ui, cx, rect(r.x + w + 14.0, r.y + 81.0, w, hh), cx.t("Upload", "رفع"), &text::bits(s.up), &cx.live.series(|s| s.up as f32), g[3].top, t.ok);
        let q = self.wanted();
        let procs = cx.live.procs.clone();
        let all = self.more.listening;
        let mut v: Vec<(Conn, String, String)> = self
            .more
            .conns
            .data
            .iter()
            .filter(|c| all || c.state == "Connected")
            .map(|c| {
                let p = procs.iter().find(|p| p.pid == c.pid);
                (c.clone(), p.map_or(format!("PID {}", c.pid), |p| p.name.clone()), p.map(|p| p.path.clone()).unwrap_or_default())
            })
            .filter(|(c, n, _)| Tasks::fits(&q, &[n, &c.remote, &c.local]) || c.pid.to_string() == q)
            .collect();
        let (by, down) = (self.t[3].sort, self.t[3].down);
        v.sort_by(|a, b| {
            let o = match by {
                Some(1) => a.0.udp.cmp(&b.0.udp),
                Some(2) => a.0.state.cmp(b.0.state),
                Some(3) => a.0.remote.cmp(&b.0.remote),
                Some(4) => a.0.local.cmp(&b.0.local),
                _ => a.1.to_lowercase().cmp(&b.1.to_lowercase()),
            };
            (if down { o.reverse() } else { o }).then_with(|| a.0.local.cmp(&b.0.local))
        });
        let keys: Vec<u64> = v.iter().map(|(c, ..)| hash(&format!("{}{}{}{}", c.pid, c.local, c.remote, c.udp))).collect();
        let cols = [
            col(cx.t("Application", "التطبيق"), 2.2),
            col(cx.t("Protocol", "البروتوكول"), 0.8),
            col(cx.t("Status", "الحالة"), 1.1),
            col(cx.t("Remote address", "العنوان البعيد"), 2.0),
            col(cx.t("Local address", "العنوان المحلي"), 2.0),
        ];
        let y = r.y + 81.0 + hh + 14.0;
        let did = self.t[3].show(ui, id("conns", 0), rect(r.x, y, r.w, r.b() - y - 12.0), 43.0, &cols, &keys, |ui, i, c, b| {
            let (k, n, p) = &v[i];
            match c {
                0 => {
                    let key = cx.icon(ui.g, p);
                    ui.app_icon(rect(b.x, b.cy() - 12.0, 24.0, 24.0), &key, n);
                    ui.text(rect(b.x + 36.0, b.y, b.w - 36.0, b.h), n, t.body());
                }
                1 => drop(ui.text(b, if k.udp { "UDP" } else { "TCP" }, t.body())),
                2 => drop(ui.chip(b.x, b.cy(), if k.state.is_empty() { "Open" } else { k.state }, if k.state == "Connected" { t.ok } else { t.text2 })),
                3 => drop(ui.text(b, if k.remote.is_empty() { "—" } else { &k.remote }, t.body().tab())),
                _ => drop(ui.text(b, &k.local, t.small().size(13.5).tab())),
            }
        });
        if let Some(i) = did.right {
            let at = cx.px(ui, ui.mouse().0, ui.mouse().1);
            cx.act(Act::Menu(vec![Item::new("copy", cx.t("Copy address", "نسخ العنوان"), Act::Copy(v[i].0.remote.clone()))], at));
        }
    }
    fn programs(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let title = self.page_name(cx);
        self.more.programs.get(cx, None, services::programs);
        if Tasks::head(ui, r, title, &[("rotate-cw", cx.t("Refresh", "تحديث"), Btn::Glass), ("arrow-up-right", cx.t("Windows settings", "إعدادات ويندوز"), Btn::Glass)])
            .is_some_and(|i| {
                if i == 0 {
                    self.more.programs.again();
                }
                i == 1
            })
        {
            cx.act(go("ms-settings:appsfeatures"));
        }
        if self.more.programs.first() {
            return Tasks::loading(ui, r);
        }
        let q = self.wanted();
        let mut v: Vec<Program> = self.more.programs.data.iter().filter(|p| Tasks::fits(&q, &[&p.name, &p.publisher])).cloned().collect();
        let (by, down) = (self.t[7].sort, self.t[7].down);
        v.sort_by(|a, b| {
            let o = match by {
                Some(1) => names::natural(&a.version, &b.version),
                Some(2) => a.date.cmp(&b.date),
                Some(3) => a.size.cmp(&b.size),
                _ => search::normal(&a.name).cmp(&search::normal(&b.name)),
            };
            (if down { o.reverse() } else { o }).then_with(|| a.name.cmp(&b.name))
        });
        let keys: Vec<u64> = v.iter().map(|p| hash(&format!("{}{}", p.name, p.version))).collect();
        let cols = [
            col(cx.t("Application", "التطبيق"), 3.2),
            col(cx.t("Version", "الإصدار"), 1.4),
            col(cx.t("Installed on", "تاريخ التثبيت"), 1.3),
            col(cx.t("Size", "الحجم"), 1.0),
            col("", 0.4),
        ];
        let mut dots = None;
        let did = self.t[7].show(ui, id("programs", 0), rect(r.x, r.y + 81.0, r.w, r.h - 95.0), 54.0, &cols, &keys, |ui, i, c, b| {
            let p = &v[i];
            match c {
                0 => {
                    let key = cx.icon(ui.g, if p.icon.is_empty() { &p.dir } else { &p.icon });
                    ui.app_icon(rect(b.x, b.cy() - 15.0, 30.0, 30.0), &key, &p.name);
                    ui.text(rect(b.x + 42.0, b.cy() - 20.0, b.w - 42.0, 22.0), &p.name, t.body());
                    ui.text(rect(b.x + 42.0, b.cy(), b.w - 42.0, 20.0), &p.publisher, t.small().size(12.0));
                }
                1 => drop(ui.text(b, if p.version.is_empty() { "—" } else { &p.version }, t.body().tab())),
                2 => drop(ui.text(b, if p.date.is_empty() { "—" } else { &p.date }, t.body().tab())),
                3 => drop(ui.text(b, &if p.size > 0 { text::size(p.size) } else { "—".into() }, t.body().tab())),
                _ => {
                    if ui.icon_button(id("dots", i), rect(b.r() - 30.0, b.cy() - 16.0, 32.0, 32.0), "ellipsis", 16.0, "") {
                        dots = Some(i);
                    }
                }
            }
        });
        if let Some(i) = dots.or(did.right) {
            let p = v[i].clone();
            let at = cx.px(ui, ui.mouse().0, ui.mouse().1);
            let mut m = vec![];
            if !p.dir.is_empty() {
                m.push(Item::new("folder-open", cx.t("Open its folder", "فتح مجلده"), Act::App("files", p.dir.clone())));
            }
            if !p.modify.is_empty() {
                m.push(Item::new("wrench", cx.t("Modify", "تعديل"), Act::Tell(31)));
            }
            m.push(Item::new("trash-2", cx.t("Uninstall", "إزالة"), Act::Tell(30)).danger().off(p.uninstall.is_empty()));
            cx.act(Act::Menu(m, at));
            self.more.prog = Some(p);
        }
    }
    fn drives(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let title = self.page_name(cx);
        if Tasks::head(ui, r, title, &[("hard-drive", cx.t("Manage disks", "إدارة الأقراص"), Btn::Glass)]).is_some() {
            cx.act(go("diskmgmt.msc"));
        }
        let d = cx.drives.clone();
        let letters: Vec<String> = d.iter().filter(|d| matches!(d.kind, DriveKind::Fixed | DriveKind::Removable)).map(|d| d.letter.clone()).collect();
        self.more.disks.get(cx, Some(30), move || letters.into_iter().map(|l| (l.clone(), disk(&l))).collect());
        let real: Vec<_> = d.iter().filter(|d| d.total > 0).collect();
        let cols = 3.min(real.len().max(1));
        let w = (r.w - 14.0 * (cols - 1) as f32) / cols as f32;
        let w = w.min(480.0);
        let rows = real.len().div_ceil(cols).min(2);
        for (i, d) in real.iter().take(cols * 2).enumerate() {
            let b = rect(r.x + (i % cols) as f32 * (w + 14.0), r.y + 81.0 + (i / cols) as f32 * 138.0, w, 125.0);
            let c = [t.blue, t.purple, t.ok, t.warn][i % 4];
            let h = ui.hit(id("drive", i), b);
            ui.card(b);
            ui.wash(id("drive", i), b, 16.0, &h);
            ui.icon("hard-drive", b.x + 20.0, b.y + 33.0, 23.0, c);
            ui.text(rect(b.x + 56.0, b.y + 16.0, b.w - 70.0, 34.0), &d.title(), t.head().size(16.5));
            ui.bar(rect(b.x + 20.0, b.y + 70.0, b.w - 40.0, 6.0), d.used(), if d.used() > 0.92 { t.bad } else { c });
            ui.text(rect(b.x + 20.0, b.y + 86.0, b.w - 40.0, 24.0), &format!("{} {} {}", text::size(d.free), cx.t("free of", "متاح من"), text::size(d.total)), t.small());
            if h.click {
                cx.act(Act::App("files", format!("{}\\", d.letter.trim_end_matches('\\'))));
            }
        }
        let y = r.y + 81.0 + rows as f32 * 138.0 + 6.0;
        ui.text(rect(r.x, y, r.w, 34.0), cx.t("About the drives", "عن الأقراص"), t.head().size(16.5));
        let info = self.more.disks.data.clone();
        let keys: Vec<u64> = (0..real.len() as u64).collect();
        let cols = [
            col(cx.t("Volume", "وحدة التخزين"), 1.8),
            col(cx.t("Model", "الطراز"), 2.2),
            col(cx.t("Type", "النوع"), 1.1),
            col(cx.t("Temperature", "الحرارة"), 1.0),
            col(cx.t("File system", "نظام الملفات"), 1.0),
        ];
        self.t[8].sort = None;
        self.t[8].show(ui, id("disks", 0), rect(r.x, y + 38.0, r.w, r.b() - y - 90.0), 48.0, &cols, &keys, |ui, i, c, b| {
            let d = real[i];
            let k = info.iter().find(|x| x.0 == d.letter).map(|x| x.1.clone()).unwrap_or_default();
            let dash = |s: String| if s.is_empty() { "—".to_string() } else { s };
            let kind = match d.kind {
                DriveKind::Network => cx.t("Network", "شبكة").into(),
                DriveKind::Disc => cx.t("Disc", "قرص ضوئي").into(),
                _ => dash(k.kind.clone()),
            };
            let s = [d.title(), dash(k.model.clone()), kind, k.temp.map_or("—".into(), |t| format!("{t} °C")), d.system.clone()][c].clone();
            ui.text(b, &s, t.body());
        });
        ui.text(
            rect(r.x, r.b() - 42.0, r.w, 24.0),
            cx.t("A dash means that the drive does not tell it without administrator rights.", "الشرطة تعني أن القرص لا يخبر بذلك دون صلاحيات المسؤول."),
            t.small(),
        );
    }
    fn space(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let title = self.page_name(cx);
        if self.more.drive.is_empty() {
            self.more.drive = cx.drives.first().map_or("C:".into(), |d| d.letter.clone());
        }
        let Some(d) = cx.drives.iter().find(|d| d.letter == self.more.drive).cloned() else {
            Tasks::head(ui, r, title, &[]);
            return;
        };
        let dt = d.title();
        if Tasks::head(ui, r, title, &[("hard-drive", &dt, Btn::Glass)]).is_some() {
            let v = cx.drives.iter().enumerate().map(|(i, d)| Item::new("hard-drive", d.title(), Act::Tell(40 + i as u32))).collect();
            let at = cx.px(ui, r.r() - 200.0, r.y + 62.0);
            cx.act(Act::Menu(v, at));
        }
        let root = format!("{}\\", d.letter.trim_end_matches('\\'));
        let c = rect(r.x, r.y + 81.0, (r.w * 0.44).min(433.0), (r.h - 110.0).min(416.0));
        ui.card(c);
        let colors = [t.blue, t.purple, t.ok, t.warn, t.bad, t.blue.mix(t.ok, 0.5), t.text2];
        let parts: Vec<Part> = self.more.scan.as_ref().map(|s| s.parts.lock().unwrap_or_else(|e| e.into_inner()).clone()).unwrap_or_default();
        let at_root = self.more.scan.as_ref().is_none_or(|s| s.path == root);
        let known: u64 = parts.iter().map(|p| p.bytes).sum();
        let whole = if at_root { d.total } else { known }.max(1) as f32;
        let (cx0, cy0, rad) = (c.cx(), c.y + (c.h - 50.0) / 2.0 + 6.0, ((c.h - 110.0) / 2.0).min(c.w / 2.0 - 40.0));
        let ring = |ui: &mut Ui, a: f32, b: f32, k: C| {
            let x = if ui.rtl { ui.w - cx0 } else { cx0 };
            ui.g.ring(x, cy0, rad, rad - 29.0, a, b, k);
        };
        ring(ui, 0.0, 1.0, t.text.a(0.12));
        let mut from = 0.0;
        if parts.is_empty() {
            ring(ui, 0.0, d.used(), t.blue);
        }
        for (i, p) in parts.iter().enumerate() {
            let to = from + p.bytes as f32 / whole;
            if to - from > 0.002 {
                ring(ui, from, to, colors[i.min(6)]);
            }
            from = to;
        }
        let (big, small) = if at_root {
            (text::size(d.total - d.free), format!("{} {}", cx.t("used of", "مستخدم من"), text::size(d.total)))
        } else {
            (text::size(known), cx.t("in this folder", "في هذا المجلد").into())
        };
        ui.text(rect(c.x, cy0 - 27.0, c.w, 34.0), &big, Style::new(28.0, t.text).weight(550).center().tab());
        ui.text(rect(c.x, cy0 + 8.0, c.w, 24.0), &small, t.small().center());
        ui.text(rect(c.x + 40.0, c.b() - 50.0, c.w, 26.0), &d.title(), t.small());
        ui.text(rect(c.x, c.b() - 50.0, c.w - 40.0, 26.0), &format!("{} {}", text::size(d.free), cx.t("free", "متاح")), t.strong().size(13.5).end());
        let q = rect(c.r() + 35.0, c.y, r.r() - c.r() - 35.0, r.b() - c.y - 40.0);
        match &self.more.scan {
            None => {
                ui.text(
                    rect(q.x, q.y + 16.0, q.w, 60.0),
                    cx.t(
                        "Dusk can measure what is in every folder of this drive. Nothing is changed, and nothing is ever deleted from here.",
                        "يمكن لـ Dusk قياس محتوى كل مجلد في هذا القرص. لا يُغيَّر شيء ولا يُحذف شيء من هنا أبدًا.",
                    ),
                    t.body().color(t.text2).wrap(),
                );
                let s = cx.t("Measure folders", "قياس المجلدات");
                let w = ui.button_width("chart-pie", s);
                if ui.button(id("scan", 0), rect(q.x, q.y + 86.0, w, 34.0), "chart-pie", s, Btn::Primary) {
                    self.more.scan = Some(Scan::new(&root));
                    ui.again();
                }
            }
            Some(s) => {
                let (busy, path, secs) = (s.busy(), s.path.clone(), s.began.elapsed().as_secs());
                let mut go_to = None;
                if path != root && ui.icon_button(id("back", 0), rect(q.x - 6.0, q.y - 4.0, 34.0, 34.0), ui.dir("arrow-right", "arrow-left"), 16.0, "") {
                    go_to = names::parent(&path);
                }
                let x = q.x + if path == root { 0.0 } else { 34.0 };
                ui.text(rect(x, q.y - 4.0, q.w - 110.0, 34.0), &path, t.strong());
                if busy {
                    ui.spinner(q.r() - 20.0, q.y + 13.0, 18.0);
                    ui.text(rect(q.x, q.y - 4.0, q.w - 40.0, 34.0), &text::duration(secs), t.small().end().tab());
                }
                let view = rect(q.x - 8.0, q.y + 36.0, q.w + 16.0, q.h - 40.0);
                let sc = ui.scroll(id("parts", 0), view, parts.len() as f32 * 52.0);
                ui.clip(view);
                for (i, p) in parts.iter().enumerate() {
                    let b = rect(q.x, view.y + i as f32 * 52.0 - sc, q.w, 52.0);
                    if !ui.visible(b) {
                        continue;
                    }
                    let n = id("part", i);
                    let h = ui.hit(n, b);
                    ui.wash(n, b.inset(-6.0, 1.0), 10.0, &h);
                    ui.circle(b.x + 6.0, b.cy(), 4.0, colors[i.min(6)]);
                    ui.text(rect(b.x + 23.0, b.y, b.w - 150.0, b.h), &p.name, t.strong());
                    ui.text(rect(b.x, b.y, b.w - 28.0, b.h), &text::size(p.bytes), t.strong().end().tab());
                    if p.dir {
                        ui.icon(ui.dir("chevron-left", "chevron-right"), b.r() - 16.0, b.cy(), 14.0, t.text);
                    }
                    ui.divider(b.x, b.b() - 1.0, b.w);
                    if h.click && p.dir {
                        go_to = Some(p.path.clone());
                    }
                    if h.right {
                        let at = cx.px(ui, ui.mouse().0, ui.mouse().1);
                        cx.act(Act::Menu(
                            vec![Item::new(
                                "folder-open",
                                cx.t("Show in File Explorer", "إظهار في المستكشف"),
                                Act::App("files", if p.dir { p.path.clone() } else { path.clone() }),
                            )],
                            at,
                        ));
                    }
                }
                ui.unclip();
                if let Some(p) = go_to {
                    self.more.scan = Some(Scan::new(&p));
                    ui.again();
                }
            }
        }
        ui.text(
            rect(r.x, r.b() - 30.0, r.w, 22.0),
            cx.t("Folders only administrators may read are not counted.", "لا تُحسب المجلدات التي لا يقرؤها إلا المسؤول."),
            t.small().size(12.0),
        );
    }
    fn bench(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let title = self.page_name(cx);
        let busy = self.more.bench.is_some();
        if Tasks::head(
            ui,
            r,
            title,
            &[("play", if busy { cx.t("Running…", "قيد التشغيل…") } else { cx.t("Run benchmark", "بدء القياس") }, if busy { Btn::Glass } else { Btn::Primary })],
        )
        .is_some()
            && !busy
        {
            let step = Arc::new(AtomicU32::new(0));
            let s = step.clone();
            self.more.bench = Some((step, cx.work.slot("tasks", move || bench::run(&s))));
        }
        if let Some((_, s)) = &self.more.bench
            && let Some(b) = taken(s)
        {
            self.more.last = Some((b, relative(cx.now, cx.now.day, cx.ar())));
            self.more.bench = None;
        }
        let c = rect(r.x, r.y + 81.0, r.w, 84.0);
        ui.card(c);
        ui.icon("gauge", c.x + 22.0, c.cy(), 34.0, t.blue);
        let steps = [cx.t("One core", "نواة واحدة"), cx.t("All cores", "كل الأنوية"), cx.t("Memory", "الذاكرة"), cx.t("Drive", "القرص")];
        let (a, b, chip) = match (&self.more.bench, &self.more.last) {
            (Some((s, _)), _) => (cx.t("Measuring", "جارٍ القياس").to_string(), steps[s.load(Relaxed).min(3) as usize].to_string(), None),
            (_, Some((b, at))) => (cx.t("Last benchmark", "آخر قياس").into(), format!("{at} · {:.0} s", b.took), Some(cx.t("Completed", "اكتمل"))),
            _ => (
                cx.t("Not measured yet", "لم يُقس بعد").into(),
                cx.t("Takes about ten seconds and keeps the whole PC busy.", "يستغرق نحو عشر ثوانٍ ويشغل الجهاز كله.").into(),
                None,
            ),
        };
        ui.text(rect(c.x + 74.0, c.y + 15.0, c.w, 30.0), &a, t.head().size(20.0));
        ui.text(rect(c.x + 74.0, c.y + 44.0, c.w, 24.0), &b, t.small());
        if busy {
            ui.spinner(c.r() - 46.0, c.cy(), 24.0);
        } else if let Some(s) = chip {
            let w = ui.measure(s, &Style::new(12.0, t.ok).weight(500)) + 17.0;
            ui.chip(c.r() - w - 20.0, c.cy(), s, t.ok);
        }
        let l = self.more.last.as_ref().map(|l| l.0.clone()).unwrap_or_default();
        let none = || "—".to_string();
        let sys = cx.drives.first().map_or("C:".into(), |d| d.title());
        let rows = [
            (
                "cpu",
                cx.t("CPU, one core", "المعالج، نواة واحدة"),
                cx.t("Dusk points: the same calculation, timed", "نقاط Dusk: عملية حسابية ثابتة بزمنها"),
                if l.single > 0.0 { format!("{} pts", text::thousands((l.single / 100.0) as u64)) } else { none() },
            ),
            (
                "cpu",
                cx.t("CPU, all cores", "المعالج، كل الأنوية"),
                cx.t("Dusk points", "نقاط Dusk"),
                if l.multi > 0.0 { format!("{} pts", text::thousands((l.multi / 100.0) as u64)) } else { none() },
            ),
            (
                "memory-stick",
                cx.t("Memory", "الذاكرة"),
                cx.t("Sequential read with one core", "قراءة متسلسلة بنواة واحدة"),
                if l.memory > 0.0 { format!("{:.1} GB/s", l.memory / 1e9) } else { none() },
            ),
            (
                "hard-drive",
                sys.as_str(),
                cx.t("Sequential read, past the cache of Windows", "قراءة متسلسلة دون ذاكرة ويندوز المؤقتة"),
                l.disk.map_or(none(), |d| format!("{} MB/s", text::thousands((d / 1e6) as u64))),
            ),
            (
                "clock",
                cx.t("Storage latency", "زمن وصول التخزين"),
                cx.t("4 KB from random places", "4 كيلوبايت من مواضع عشوائية"),
                l.wait.map_or(none(), |w| format!("{:.3} ms", w * 1000.0)),
            ),
        ];
        for (i, (icon, a, b, v)) in rows.into_iter().enumerate() {
            let q = line(ui, rect(r.x, r.y + 172.0 + i as f32 * 68.0, r.w, 68.0), icon, a, b);
            ui.text(q, &v, t.strong().end().tab());
        }
        ui.text(
            rect(r.x + 8.0, r.y + 524.0, r.w, 24.0),
            cx.t(
                "Good for comparing this PC with itself. Graphics are not measured. The drive test writes a file of 256 MB and removes it.",
                "مناسب لمقارنة الجهاز بنفسه. لا تُقاس الرسومات. يكتب اختبار القرص ملفًا بحجم 256 ميغابايت ثم يزيله.",
            ),
            t.small(),
        );
    }
    fn settings(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let title = self.page_name(cx);
        Tasks::head(ui, r, title, &[]);
        let ar = cx.ar();
        let first = PAGES.iter().find(|p| p.0 == cx.cfg.tasks.first).unwrap_or(&PAGES[0]);
        let speed = [(500, "Fast", "سريع"), (1000, "Normal", "عادي"), (2000, "Slow", "بطيء"), (5000, "Very slow", "بطيء جدًا")];
        let sp = speed.iter().find(|s| s.0 == cx.cfg.tasks.interval_ms).unwrap_or(&speed[1]);
        let mode = match cx.cfg.appearance.mode {
            dusk_core::config::Mode::System => cx.t("System", "النظام"),
            dusk_core::config::Mode::Light => cx.t("Light", "فاتح"),
            _ => cx.t("Dark", "داكن"),
        };
        let rows = [
            ("layout-dashboard", cx.t("Default view", "الصفحة الأولى"), cx.t("Open Task Manager on this page", "يفتح مدير المهام على هذه الصفحة")),
            ("timer", cx.t("Update speed", "سرعة التحديث"), cx.t("How often everything is measured", "عدد مرات القياس")),
            ("pin", cx.t("Always on top", "دائمًا في المقدمة"), cx.t("Keep this window above other apps", "يبقي هذه النافذة فوق غيرها")),
            ("panel-left", cx.t("Compact sidebar", "شريط جانبي مضغوط"), cx.t("Show navigation icons only", "إظهار الأيقونات فقط")),
            ("palette", cx.t("Appearance", "المظهر"), cx.t("Use desktop colors and contrast", "ألوان سطح المكتب وتباينه")),
            (
                "bell",
                cx.t("Resource alerts", "تنبيهات الموارد"),
                cx.t("Tell when the processor or memory stays above 90 %, while being measured", "تنبيه عند بقاء المعالج أو الذاكرة فوق 90% أثناء القياس"),
            ),
        ];
        for (i, (icon, a, b)) in rows.into_iter().enumerate() {
            let q = line(ui, rect(r.x, r.y + 76.0 + i as f32 * 68.0, r.w, 68.0), icon, a, b);
            let label = match i {
                0 => Some(if ar { first.3 } else { first.2 }),
                1 => Some(if ar { sp.2 } else { sp.1 }),
                4 => Some(mode),
                _ => None,
            };
            if let Some(s) = label {
                let w = ui.button_width("chevron-down", s);
                let b = rect(q.r() - w, q.cy() - 17.0, w, 34.0);
                if ui.button(id("set", i), b, "chevron-down", s, Btn::Glass) {
                    let m = match i {
                        0 => PAGES[..16]
                            .iter()
                            .enumerate()
                            .map(|(n, p)| Item::new(p.1, if ar { p.3 } else { p.2 }, Act::Tell(60 + n as u32)).checked(p.0 == first.0))
                            .collect(),
                        1 => speed
                            .iter()
                            .enumerate()
                            .map(|(n, p)| {
                                Item::new("timer", if ar { p.2 } else { p.1 }, Act::Tell(80 + n as u32)).hint(&format!("{} s", p.0 as f32 / 1000.0)).checked(p.0 == sp.0)
                            })
                            .collect(),
                        _ => [cx.t("System", "النظام"), cx.t("Dark", "داكن"), cx.t("Light", "فاتح")]
                            .iter()
                            .enumerate()
                            .map(|(n, s)| Item::new("palette", *s, Act::Tell(90 + n as u32)).checked(*s == mode))
                            .collect(),
                    };
                    let at = cx.px(ui, b.x, b.b() + 4.0);
                    cx.act(Act::Menu(m, at));
                }
                continue;
            }
            let v = match i {
                2 => &mut cx.cfg.tasks.on_top,
                3 => &mut cx.cfg.tasks.compact,
                _ => &mut cx.cfg.tasks.alerts,
            };
            if ui.toggle(id("sw", i), q.r(), q.cy(), v) {
                if i == 2 {
                    let (me, on) = (cx.me, cx.cfg.tasks.on_top);
                    cx.act(Act::Top(me, on));
                }
                cx.save();
                ui.again();
            }
        }
        let _ = t;
    }
}
