//! The Task Manager: its frame, and everything about what runs now. The other pages are in `tasks_more`.
use crate::chrome::{self, Chrome};
use crate::shell::{Act, Cx, Item, View};
use crate::table::{Table, answers, col, dialog};
use crate::tasks_more::{More, Scan};
use dusk_core::config::Pin;
use dusk_core::edit::Edit;
use dusk_core::{search, text};
use dusk_platform::processes::{self, Proc};
use dusk_platform::stats::Stats;
use dusk_ui::*;
use std::collections::HashMap;

pub const PAGES: [(&str, &str, &str, &str); 17] = [
    ("overview", "layout-dashboard", "Overview", "نظرة عامة"),
    ("processes", "list-tree", "Processes", "العمليات"),
    ("performance", "activity", "Performance", "الأداء"),
    ("history", "history", "App history", "سجل التطبيقات"),
    ("startup", "rocket", "Startup apps", "تطبيقات البدء"),
    ("users", "users", "Users", "المستخدمون"),
    ("details", "list", "Details", "التفاصيل"),
    ("services", "cog", "Services", "الخدمات"),
    ("system", "monitor", "System info", "معلومات النظام"),
    ("power", "zap", "Power & frequency", "الطاقة والتردد"),
    ("recorder", "radio", "Flight recorder", "مسجّل الأحداث"),
    ("connections", "network", "Connections", "الاتصالات"),
    ("apps", "blocks", "Installed apps", "التطبيقات المثبتة"),
    ("drives", "hard-drive", "Drives", "محركات الأقراص"),
    ("space", "chart-pie", "Disk space", "مساحة القرص"),
    ("bench", "gauge", "Benchmarks", "قياس الأداء"),
    ("settings", "settings", "Settings", "الإعدادات"),
];

/// Everything with the same program behind it.
#[derive(Clone, Debug, Default)]
pub struct Group {
    pub path: String,
    pub name: String,
    pub all: Vec<usize>,
    pub cpu: f32,
    pub mem: u64,
    pub disk: f64,
    pub gpu: f32,
    pub time: f64,
    pub efficiency: bool,
    pub window: bool,
}
pub enum Ask {
    Run(Edit, bool),
    /// Programs to be ended, with their name.
    End(Vec<Proc>, String),
    Service(String, dusk_platform::services::Do),
    Remove(dusk_platform::services::Program),
}
pub struct Tasks {
    chrome: Chrome,
    pub page: usize,
    find: Edit,
    pub ask: Option<Ask>,
    pub t: [Table; 9],
    open: std::collections::HashSet<String>,
    pub graph: usize,
    cores: bool,
    /// What a menu is about.
    picked: Vec<Proc>,
    pub more: More,
}
/// The busiest minute of these looks the same on every graph.
fn top_of(v: &[f32], least: f32) -> f32 {
    let m = v.iter().rev().take(60).fold(least, |a, b| a.max(*b));
    // To the next round number, so that the scale does not breathe.
    let p = 10f32.powf(m.log10().floor());
    [1.0, 2.0, 5.0, 10.0].iter().map(|k| k * p).find(|x| *x >= m).unwrap_or(m)
}
pub fn groups(v: &[Proc], s: &Stats) -> Vec<Group> {
    let mut m: HashMap<String, Group> = HashMap::new();
    for (i, p) in v.iter().enumerate() {
        let k = if p.path.is_empty() { p.exe.clone() } else { p.path.to_lowercase() };
        let g = m.entry(k).or_insert_with(|| Group { path: p.path.clone(), name: p.name.clone(), efficiency: true, ..Default::default() });
        g.all.push(i);
        g.cpu += p.cpu.unwrap_or(0.0);
        g.mem += p.mem;
        g.disk += p.disk;
        g.time += p.cpu_time;
        g.gpu += s.gpu_by.iter().filter(|x| x.0 == p.pid).map(|x| x.1).sum::<f32>();
        g.efficiency &= p.efficiency;
        g.window |= p.has_window;
    }
    m.into_values().collect()
}
pub fn hash(s: &str) -> u64 {
    id(s, 0)
}

impl Tasks {
    pub fn new(arg: &str, cx: &mut Cx) -> Tasks {
        cx.work.want(cx.cfg.tasks.interval_ms, true);
        let mut t = Tasks {
            chrome: Chrome::default(),
            page: 0,
            find: Edit::default(),
            ask: None,
            t: [
                Table::by(2, true),
                Table::by(2, true),
                Table::by(1, true),
                Table::by(0, false),
                Table::by(4, true),
                Table::by(0, false),
                Table::by(0, false),
                Table::by(3, true),
                Table::default(),
            ],
            open: Default::default(),
            graph: 0,
            cores: false,
            picked: vec![],
            more: More::default(),
        };
        let first = cx.cfg.tasks.first.clone();
        t.go(if arg.is_empty() { &first } else { arg });
        t
    }
    fn go(&mut self, arg: &str) {
        let (p, more) = arg.split_once('/').unwrap_or((arg, ""));
        if let Some(i) = PAGES.iter().position(|x| x.0 == p) {
            self.page = i;
        }
        self.graph = ["cpu", "memory", "disk", "net", "gpu"].iter().position(|x| *x == more).unwrap_or(self.graph);
    }
    /// What is looked for, in the form `search` wants.
    pub fn wanted(&self) -> String {
        search::normal(self.find.text().trim())
    }
    pub fn fits(q: &str, s: &[&str]) -> bool {
        q.is_empty() || s.iter().any(|s| search::normal(s).contains(q))
    }
    fn end(&mut self, cx: &mut Cx, v: Vec<Proc>, name: String) {
        if v.iter().any(|p| p.critical) {
            cx.say(format!("{name}: {}", cx.t("Windows needs it. Ending it would stop the PC.", "ويندوز يحتاجها، وإنهاؤها يوقف الجهاز.")));
        } else if !v.is_empty() {
            self.ask = Some(Ask::End(v, name));
        }
    }
    fn efficiency(&mut self, cx: &mut Cx, v: &[Proc]) {
        let on = !v.iter().all(|p| p.efficiency);
        for p in v.iter().filter(|p| !p.critical) {
            if let Err(e) = processes::set_efficiency(p.pid, on) {
                cx.say(format!("{}: {e}", p.name));
                return;
            }
        }
    }
    fn menu(&mut self, ui: &Ui, cx: &mut Cx, v: Vec<Proc>) {
        let Some(p) = v.first().cloned() else { return };
        let at = cx.px(ui, ui.mouse().0, ui.mouse().1);
        let mut m = vec![
            Item::new("circle-stop", cx.t("End task", "إنهاء المهمة"), Act::Tell(1)).danger().off(p.critical),
            Item::new("list-tree", cx.t("End with everything it started", "إنهاء مع كل ما شغّلته"), Act::Tell(2)).danger().off(p.critical),
            Item::line(),
            Item::new("leaf", cx.t("Efficiency mode", "وضع الكفاءة"), Act::Tell(3)).checked(v.iter().all(|p| p.efficiency)).off(p.critical),
        ];
        if v.len() == 1 {
            for (i, (en, ar)) in PRIORITY.iter().enumerate() {
                m.push(
                    Item::new("", format!("{}: {}", cx.t("Priority", "الأولوية"), cx.t(en, ar)), Act::Tell(10 + i as u32))
                        .checked(processes::priority_name(p.priority) == *en)
                        .off(p.critical),
                );
            }
        }
        m.push(Item::line());
        m.push(Item::new("list", cx.t("Go to details", "الانتقال إلى التفاصيل"), Act::Tell(4)));
        if !p.path.is_empty() {
            m.push(Item::new("folder-open", cx.t("Show in folder", "إظهار في المجلد"), Act::App("files", dusk_core::files::parent(&p.path).unwrap_or_default())));
            m.push(Item::new("copy", cx.t("Copy path", "نسخ المسار"), Act::Copy(p.path.clone())));
        }
        m.push(Item::new(
            "globe",
            cx.t("Search online", "البحث على الإنترنت"),
            Act::Open(Pin { name: p.exe.clone(), target: format!("https://www.google.com/search?q={}", crate::start::escape(&p.exe)), args: String::new() }),
        ));
        self.picked = v;
        cx.act(Act::Menu(m, at));
    }
    /// The title of a page, and the buttons at the right, the last one outermost. Returns the one that was clicked.
    pub fn head(ui: &mut Ui, r: Rect, title: &str, buttons: &[(&str, &str, Btn)]) -> Option<usize> {
        let mut x = r.r();
        let mut hit = None;
        let wide: f32 = buttons.iter().map(|b| ui.button_width(b.0, b.1) + 12.0).sum();
        let tight = ui.measure(title, &ui.t.title()) + wide > r.w;
        for (i, (icon, label, kind)) in buttons.iter().enumerate().rev() {
            // Without room for all words, only the main button keeps its own.
            let short = tight && i + 1 < buttons.len();
            let b = if short { "" } else { *label };
            let w = if short { 38.0 } else { ui.button_width(icon, label) };
            let at = rect(x - w, r.y + 24.0, w, 34.0);
            if ui.button(id("head", i), at, icon, b, *kind) {
                hit = Some(i);
            }
            if short {
                let over = at.has(ui.mouse().0, ui.mouse().1);
                ui.tip(id("head", i), at, over, label);
            }
            x -= w + 12.0;
        }
        ui.text(rect(r.x, r.y + 18.0, (x - r.x).max(80.0), 46.0), title, ui.t.title());
        hit
    }
    pub fn loading(ui: &mut Ui, r: Rect) {
        ui.spinner(r.cx(), r.y + 150.0, 30.0);
    }

    // ------------------------------------------------------------------ what runs
    #[allow(clippy::too_many_arguments)]
    fn apps(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect, n: usize, only_windows: bool, row: f32, mine: Option<&str>) {
        let t = ui.t.clone();
        let (s, procs) = (cx.live.now.clone(), cx.live.procs.clone());
        let q = self.wanted();
        let mut v = groups(&procs, &s);
        if let Some(u) = mine {
            v.retain(|g| g.all.iter().any(|i| procs[*i].user.eq_ignore_ascii_case(u)));
        }
        v.retain(|g| {
            (!only_windows || g.window)
                && (Tasks::fits(&q, &[&g.name, &g.path]) || g.all.iter().any(|i| procs[*i].exe.to_lowercase().contains(&q) || procs[*i].pid.to_string() == q))
        });
        let tb = &self.t[n];
        let down = tb.down;
        v.sort_by(|a, b| {
            let o = match tb.sort {
                Some(2) => a.cpu.total_cmp(&b.cpu),
                Some(3) => a.mem.cmp(&b.mem),
                Some(4) => a.disk.total_cmp(&b.disk),
                Some(5) => a.gpu.total_cmp(&b.gpu),
                Some(1) => a.efficiency.cmp(&b.efficiency),
                _ => search::normal(&a.name).cmp(&search::normal(&b.name)),
            };
            (if down { o.reverse() } else { o }).then_with(|| b.mem.cmp(&a.mem)).then_with(|| a.path.cmp(&b.path))
        });
        // Open groups show what is in them.
        let mut rows: Vec<(usize, Option<usize>)> = vec![];
        for (i, g) in v.iter().enumerate() {
            rows.push((i, None));
            if self.open.contains(&g.path) && g.all.len() > 1 {
                let mut a = g.all.clone();
                a.sort_by_key(|i| std::cmp::Reverse(procs[*i].mem));
                rows.extend(a.into_iter().map(|p| (i, Some(p))));
            }
        }
        let keys: Vec<u64> = rows.iter().map(|(g, p)| p.map_or_else(|| hash(&format!("{}{}", v[*g].path, v[*g].name)), |p| procs[p].pid as u64)).collect();
        let cols = [
            col(cx.t("Name", "الاسم"), 3.0),
            col(cx.t("Status", "الحالة"), 1.25),
            col("CPU", 0.9),
            col(cx.t("Memory", "الذاكرة"), 1.15),
            col(cx.t("Disk", "القرص"), 1.15),
            col("GPU", 0.8),
        ];
        let (run, eff) = (cx.t("Running", "قيد التشغيل").to_string(), cx.t("Efficiency", "كفاءة").to_string());
        let mut toggle = None;
        let mut tb = std::mem::take(&mut self.t[n]);
        let did = tb.show(ui, id("apps", n), r, row, &cols, &keys, |ui, i, c, b| {
            let (g, p) = (&v[rows[i].0], rows[i].1.map(|p| &procs[p]));
            let (cpu, mem, disk, gpu) =
                p.map_or((g.cpu, g.mem, g.disk, g.gpu), |p| (p.cpu.unwrap_or(0.0), p.mem, p.disk, s.gpu_by.iter().filter(|x| x.0 == p.pid).map(|x| x.1).sum()));
            let num = t.body().tab();
            match c {
                0 => {
                    let x = b.x + if p.is_some() { 30.0 } else { 0.0 };
                    if p.is_none() {
                        let key = cx.icon(ui.g, &g.path);
                        ui.app_icon(rect(x, b.cy() - 12.0, 24.0, 24.0), &key, &g.name);
                    }
                    let name = match p {
                        Some(p) => format!("{} · {}", p.exe, p.pid),
                        None if g.all.len() > 1 => format!("{} ({})", g.name, g.all.len()),
                        None => g.name.clone(),
                    };
                    let w = ui.text(rect(x + 36.0, b.y, b.w - 66.0, b.h), &name, t.body());
                    if p.is_none() && g.all.len() > 1 {
                        let k = rect((x + 42.0 + w).min(b.r() - 26.0), b.cy() - 12.0, 24.0, 24.0);
                        let o = self.open.contains(&g.path);
                        if ui.icon_button(id(&g.path, 5), k, if o { "chevron-up" } else { "chevron-down" }, 13.0, "") {
                            toggle = Some(g.path.clone());
                        }
                    }
                }
                1 if p.map_or(g.efficiency, |p| p.efficiency) => drop(ui.chip(b.x, b.cy(), &eff, t.ok)),
                1 => drop(ui.text(b, &run, t.small().size(13.5))),
                2 => drop(ui.text(b, &format!("{cpu:.1}%"), num)),
                3 => drop(ui.text(b, &format!("{} MB", text::thousands(mem >> 20)), num)),
                4 => drop(ui.text(b, &text::rate(disk), num)),
                _ => drop(ui.text(b, &if s.gpu.is_some() { format!("{gpu:.0}%") } else { "—".into() }, num)),
            }
        });
        self.t[n] = tb;
        if let Some(p) = toggle {
            if !self.open.remove(&p) {
                self.open.insert(p);
            }
            ui.again();
        }
        let of = |i: usize| -> Vec<Proc> { rows[i].1.map_or_else(|| v[rows[i].0].all.iter().map(|p| procs[*p].clone()).collect(), |p| vec![procs[p].clone()]) };
        if let Some(i) = did.right {
            self.menu(ui, cx, of(i));
        }
        self.picked = keys.iter().position(|k| Some(*k) == self.t[n].sel).map(of).unwrap_or_default();
        if ui.inp.key(vk::DEL) && !self.picked.is_empty() {
            let (v, name) = (self.picked.clone(), self.picked[0].name.clone());
            self.end(cx, v, name);
        }
        if let Some(i) = did.double
            && v[rows[i].0].all.len() > 1
        {
            let p = v[rows[i].0].path.clone();
            if !self.open.remove(&p) {
                self.open.insert(p);
            }
            ui.again();
        }
    }
    fn overview(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        if Tasks::head(ui, r, cx.t(PAGES[0].2, PAGES[0].3), &[("plus", cx.t("Run new task", "تشغيل مهمة جديدة"), Btn::Glass)]).is_some() {
            self.ask = Some(Ask::Run(Edit::default(), false));
            ui.focus(id("run", 0));
        }
        let gap = 14.0;
        let w = (r.w - 4.0 * gap) / 5.0;
        for (i, g) in graphs(cx).into_iter().enumerate() {
            let b = rect(r.x + i as f32 * (w + gap), r.y + 81.0, w, 133.0);
            let n = id("stat", i);
            let h = ui.hit(n, b);
            ui.card(b);
            ui.wash(n, b, 16.0, &h);
            ui.icon(g.icon, b.x + 16.0, b.y + 24.0, 17.0, g.color);
            ui.text(rect(b.x + 45.0, b.y + 12.0, b.w - 50.0, 24.0), &g.name, t.body());
            ui.text(rect(b.x + 16.0, b.y + 39.0, b.w - 20.0, 36.0), &g.value, Style::new(25.0, t.text).weight(450).tab());
            ui.chart(rect(b.x + 16.0, b.y + 84.0, b.w - 32.0, 34.0), &g.data, 60, g.top, g.color, 1.4, 0.28);
            if h.click {
                (self.page, self.graph) = (2, i);
                ui.again();
            }
        }
        ui.text(rect(r.x, r.y + 230.0, 300.0, 36.0), cx.t("Active apps", "التطبيقات النشطة"), t.head().size(17.0));
        let s = cx.t("All processes", "كل العمليات");
        let w = ui.measure(s, &t.small()) + 34.0;
        let b = rect(r.r() - w, r.y + 232.0, w, 32.0);
        let h = ui.hit(id("more", 0), b);
        ui.wash(id("more", 0), b, 9.0, &h);
        ui.text(rect(b.x + 8.0, b.y, b.w, b.h), s, t.small());
        ui.icon("arrow-up-right", b.r() - 20.0, b.cy(), 14.0, t.blue);
        if h.click {
            self.page = 1;
            ui.again();
        }
        self.apps(ui, cx, rect(r.x, r.y + 270.0, r.w, r.h - 270.0 - 40.0), 0, true, 43.0, None);
        foot(ui, cx, r);
    }
    fn processes(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let b = [
            ("leaf", cx.t("Efficiency mode", "وضع الكفاءة"), Btn::Glass),
            ("circle-stop", cx.t("End task", "إنهاء المهمة"), Btn::Glass),
            ("plus", cx.t("Run new task", "تشغيل مهمة جديدة"), Btn::Glass),
        ];
        match Tasks::head(ui, r, cx.t(PAGES[1].2, PAGES[1].3), &b) {
            Some(2) => {
                self.ask = Some(Ask::Run(Edit::default(), false));
                ui.focus(id("run", 0));
            }
            Some(_) if self.picked.is_empty() => cx.say(cx.t("Choose a process first", "اختر عملية أولًا").to_string()),
            Some(0) => {
                let v = self.picked.clone();
                self.efficiency(cx, &v);
            }
            Some(_) => {
                let v = self.picked.clone();
                let n = v[0].name.clone();
                self.end(cx, v, n);
            }
            None => {}
        }
        if cx.live.procs.is_empty() {
            return Tasks::loading(ui, r);
        }
        self.apps(ui, cx, rect(r.x, r.y + 81.0, r.w, r.h - 81.0 - 40.0), 1, false, 43.0, None);
        foot(ui, cx, r);
    }
    fn details(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let b = [("circle-stop", cx.t("End task", "إنهاء المهمة"), Btn::Glass), ("plus", cx.t("Run new task", "تشغيل مهمة جديدة"), Btn::Glass)];
        match Tasks::head(ui, r, cx.t(PAGES[6].2, PAGES[6].3), &b) {
            Some(1) => {
                self.ask = Some(Ask::Run(Edit::default(), false));
                ui.focus(id("run", 0));
            }
            Some(_) if !self.picked.is_empty() => {
                let v = self.picked.clone();
                let n = v[0].name.clone();
                self.end(cx, v, n);
            }
            _ => {}
        }
        if cx.live.procs.is_empty() {
            return Tasks::loading(ui, r);
        }
        let q = self.wanted();
        let mut v: Vec<Proc> = cx.live.procs.iter().filter(|p| Tasks::fits(&q, &[&p.exe, &p.name, &p.user]) || p.pid.to_string() == q).cloned().collect();
        let (by, down) = (self.t[4].sort, self.t[4].down);
        v.sort_by(|a, b| {
            let o = match by {
                Some(1) => a.pid.cmp(&b.pid),
                Some(2) => a.user.cmp(&b.user),
                Some(3) => a.cpu.unwrap_or(0.0).total_cmp(&b.cpu.unwrap_or(0.0)),
                Some(4) => a.mem.cmp(&b.mem),
                Some(5) => a.threads.cmp(&b.threads),
                Some(6) => a.handles.cmp(&b.handles),
                Some(7) => a.priority.cmp(&b.priority),
                Some(8) => a.arch.cmp(b.arch),
                _ => a.exe.to_lowercase().cmp(&b.exe.to_lowercase()),
            };
            (if down { o.reverse() } else { o }).then_with(|| a.pid.cmp(&b.pid))
        });
        let keys: Vec<u64> = v.iter().map(|p| p.pid as u64).collect();
        let cols = [
            col(cx.t("Process", "العملية"), 2.5),
            col("PID", 0.8),
            col(cx.t("User", "المستخدم"), 1.3),
            col("CPU", 0.8),
            col(cx.t("Memory", "الذاكرة"), 1.1),
            col(cx.t("Threads", "الخيوط"), 0.85),
            col(cx.t("Handles", "المقابض"), 0.9),
            col(cx.t("Priority", "الأولوية"), 1.0),
            col(cx.t("Type", "النوع"), 0.7),
        ];
        let did = self.t[4].show(ui, id("details", 0), rect(r.x, r.y + 81.0, r.w, r.h - 81.0 - 40.0), 40.0, &cols, &keys, |ui, i, c, b| {
            let (p, num) = (&v[i], t.body().tab());
            match c {
                0 => {
                    let key = cx.icon(ui.g, &p.path);
                    ui.app_icon(rect(b.x, b.cy() - 11.0, 22.0, 22.0), &key, &p.name);
                    ui.text(rect(b.x + 34.0, b.y, b.w - 34.0, b.h), &p.exe, t.body());
                }
                1 => drop(ui.text(b, &p.pid.to_string(), num)),
                2 => drop(ui.text(b, if p.user.is_empty() { "—" } else { &p.user }, t.body())),
                3 => drop(ui.text(b, &p.cpu.map_or("—".into(), |c| format!("{c:.1}%")), num)),
                4 => drop(ui.text(b, &format!("{} MB", text::thousands(p.mem >> 20)), num)),
                5 => drop(ui.text(b, &p.threads.to_string(), num)),
                6 => drop(ui.text(b, &text::thousands(p.handles as u64), num)),
                7 => drop(ui.text(b, processes::priority_name(p.priority), t.body())),
                _ => drop(ui.text(b, p.arch, t.body())),
            }
        });
        self.picked = v.iter().filter(|p| Some(p.pid as u64) == self.t[4].sel).cloned().collect();
        if did.right.is_some() {
            let p = self.picked.clone();
            self.menu(ui, cx, p);
        }
        if ui.inp.key(vk::DEL) && !self.picked.is_empty() {
            let (p, n) = (self.picked.clone(), self.picked[0].exe.clone());
            self.end(cx, p, n);
        }
        foot(ui, cx, r);
    }
    fn history(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        Tasks::head(ui, r, cx.t(PAGES[3].2, PAGES[3].3), &[]);
        let s = cx.t(
            "Since each app was started. The 30 days that Windows keeps can only be read by administrators.",
            "منذ تشغيل كل تطبيق. سجل ويندوز لثلاثين يومًا لا يقرؤه إلا المسؤول.",
        );
        ui.text(rect(r.x, r.y + 62.0, r.w, 24.0), s, t.small());
        let procs = cx.live.procs.clone();
        if procs.is_empty() {
            return Tasks::loading(ui, r);
        }
        let q = self.wanted();
        let mut v = groups(&procs, &cx.live.now);
        v.retain(|g| !g.path.is_empty() && Tasks::fits(&q, &[&g.name]));
        let (by, down) = (self.t[2].sort, self.t[2].down);
        v.sort_by(|a, b| {
            let o = match by {
                Some(1) => a.time.total_cmp(&b.time),
                Some(2) => a.mem.cmp(&b.mem),
                Some(3) => a.all.len().cmp(&b.all.len()),
                _ => search::normal(&a.name).cmp(&search::normal(&b.name)),
            };
            (if down { o.reverse() } else { o }).then_with(|| a.path.cmp(&b.path))
        });
        let keys: Vec<u64> = v.iter().map(|g| hash(&g.path)).collect();
        let cols = [
            col(cx.t("Application", "التطبيق"), 3.0),
            col(cx.t("CPU time", "وقت المعالج"), 1.3),
            col(cx.t("Memory now", "الذاكرة الآن"), 1.3),
            col(cx.t("Processes", "العمليات"), 1.0),
        ];
        self.t[2].show(ui, id("hist", 0), rect(r.x, r.y + 96.0, r.w, r.h - 110.0), 45.0, &cols, &keys, |ui, i, c, b| {
            let (g, num) = (&v[i], t.body().tab());
            match c {
                0 => {
                    let key = cx.icon(ui.g, &g.path);
                    ui.app_icon(rect(b.x, b.cy() - 12.0, 24.0, 24.0), &key, &g.name);
                    ui.text(rect(b.x + 36.0, b.y, b.w - 36.0, b.h), &g.name, t.body());
                }
                1 => drop(ui.text(b, &text::duration(g.time as u64), num)),
                2 => drop(ui.text(b, &format!("{} MB", text::thousands(g.mem >> 20)), num)),
                _ => drop(ui.text(b, &g.all.len().to_string(), num)),
            }
        });
    }
    fn users(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        if Tasks::head(ui, r, cx.t(PAGES[5].2, PAGES[5].3), &[("user", cx.t("Manage account", "إدارة الحساب"), Btn::Glass)]).is_some() {
            cx.act(Act::Open(Pin { target: "ms-settings:yourinfo".into(), ..Default::default() }));
        }
        self.more.logins.get(cx, Some(15), dusk_platform::session::logins);
        let procs = cx.live.procs.clone();
        let mut y = r.y + 81.0;
        let list = self.more.logins.data.clone();
        for l in &list {
            let b = rect(r.x, y, r.w, 128.0);
            if b.b() > r.b() - 60.0 {
                break;
            }
            ui.card(b);
            let me = l.user.eq_ignore_ascii_case(&std::env::var("USERNAME").unwrap_or_default());
            let name = if me { cx.user.name.clone() } else { l.user.clone() };
            if me {
                ui.avatar(b.x + 18.0, b.y + 38.0, 44.0, &name);
            } else {
                ui.icon("user", b.x + 24.0, b.y + 38.0, 30.0, t.text2);
            }
            ui.text(rect(b.x + 76.0, b.y + 15.0, b.w, 26.0), &name, t.head().size(17.0));
            let s = format!(
                "{} · {}",
                if me { cx.user.account.clone() } else { l.station.clone() },
                if l.active { cx.t("Active", "نشط") } else { cx.t("Disconnected", "غير متصل") }
            );
            ui.text(rect(b.x + 76.0, b.y + 38.0, b.w, 22.0), &s, t.small());
            let mine: Vec<&Proc> = procs.iter().filter(|p| p.user.eq_ignore_ascii_case(&l.user)).collect();
            let gpu: f32 = cx.live.now.gpu_by.iter().filter(|g| mine.iter().any(|p| p.pid == g.0)).map(|g| g.1).sum();
            let v = [
                (cx.t("Processes", "العمليات"), mine.len().to_string()),
                ("CPU", format!("{:.1}%", mine.iter().filter_map(|p| p.cpu).sum::<f32>())),
                (cx.t("Memory", "الذاكرة"), text::size(mine.iter().map(|p| p.mem).sum())),
                ("GPU", if cx.live.now.gpu.is_some() { format!("{gpu:.0}%") } else { "—".into() }),
            ];
            facts(ui, rect(b.x + 18.0, b.y + 72.0, b.w - 30.0, 48.0), &v.map(|(a, b)| (a.to_string(), b)), 4);
            y += 140.0;
        }
        if list.is_empty() && self.more.logins.first() {
            return Tasks::loading(ui, r);
        }
        ui.text(rect(r.x, y + 2.0, r.w, 34.0), cx.t("Open applications", "التطبيقات المفتوحة"), t.head().size(17.0));
        let u = std::env::var("USERNAME").unwrap_or_default();
        self.apps(ui, cx, rect(r.x, y + 42.0, r.w, r.b() - y - 52.0), 0, true, 43.0, Some(&u));
    }

    // ------------------------------------------------------------------ graphs
    fn performance(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let many = self.graph == 0 && cx.live.now.cores.len() > 1;
        let mut b = vec![("arrow-up-right", cx.t("Open resource monitor", "فتح مراقب الموارد"), Btn::Glass)];
        if many {
            b.insert(0, ("layout-grid", if self.cores { cx.t("One graph", "رسم واحد") } else { cx.t("Every core", "كل الأنوية") }, Btn::Glass));
        }
        match Tasks::head(ui, r, cx.t(PAGES[2].2, PAGES[2].3), &b) {
            Some(0) if many => {
                self.cores = !self.cores;
                ui.again();
            }
            Some(_) => cx.act(Act::Open(Pin { name: "resmon".into(), target: "resmon.exe".into(), args: String::new() })),
            None => {}
        }
        let all = graphs(cx);
        let small = r.w < 760.0;
        let lw = if small { 150.0 } else { 205.0 };
        for (i, g) in all.iter().enumerate() {
            let b = rect(r.x, r.y + 81.0 + i as f32 * 96.0, lw, 85.0);
            let n = id("graph", i);
            let h = ui.hit(n, b);
            if self.graph == i {
                ui.fill(b, 15.0, t.accent.a(0.26));
                ui.stroke(b, 15.0, t.accent2.a(0.8), 1.3);
            } else {
                ui.card(b);
            }
            ui.wash(n, b, 15.0, &h);
            ui.text(rect(b.x + 15.0, b.y + 10.0, b.w, 26.0), &g.name, t.strong());
            ui.text(rect(b.x, b.y + 10.0, b.w - 15.0, 26.0), &g.value, t.small().size(13.5).end().tab());
            ui.chart(rect(b.x + 15.0, b.y + 40.0, b.w - 30.0, 32.0), &g.data, 60, g.top, g.color, 1.4, 0.25);
            if h.click {
                self.graph = i;
                ui.again();
            }
        }
        let g = &all[self.graph];
        let x = r.x + lw + 22.0;
        let info = (r.h - 81.0 - 372.0).clamp(118.0, 130.0);
        let b = rect(x, r.y + 81.0, r.r() - x, r.h - 81.0 - info - 16.0);
        ui.card(b);
        ui.text(rect(b.x + 19.0, b.y + 12.0, 240.0, 34.0), &g.name, t.head().size(18.0));
        ui.text(rect(b.x + 200.0, b.y + 12.0, b.w - 219.0, 34.0), &g.about, t.small().end());
        let p = rect(b.x + 19.0, b.y + 58.0, b.w - 38.0, b.h - 58.0 - 42.0);
        if self.cores && many {
            let n = cx.live.now.cores.len();
            let cols = (n as f32).sqrt().ceil().max(1.0) as usize;
            let rows = n.div_ceil(cols);
            let (w, h) = ((p.w + 8.0) / cols as f32, (p.h + 8.0) / rows as f32);
            for i in 0..n {
                let c = rect(p.x + (i % cols) as f32 * w, p.y + (i / cols) as f32 * h, w - 8.0, h - 8.0);
                ui.fill(c, 6.0, t.fill);
                let d: Vec<f32> = cx.live.hist.iter().rev().take(60).rev().map(|s| s.cores.get(i).copied().unwrap_or(0.0)).collect();
                ui.chart(c, &d, 60, 100.0, g.color, 1.2, 0.25);
            }
        } else {
            ui.grid(p, 10, 4);
            ui.chart(p, &g.data, 60, g.top, g.color, 2.0, 0.24);
            if let Some(d) = &g.second {
                ui.chart(p, d, 60, g.top, t.ok, 1.6, 0.0);
            }
            if let Some(s) = &g.scale {
                ui.text(rect(p.x, p.y - 22.0, p.w, 20.0), s, t.small().size(12.0).end());
            }
        }
        let sec = 60 * cx.cfg.tasks.interval_ms / 1000;
        ui.text(rect(p.x, p.b() + 6.0, 300.0, 24.0), &format!("{sec} {}", cx.t("seconds ago", "ثانية مضت")), t.small());
        ui.text(rect(p.x, p.b() + 6.0, p.w, 24.0), cx.t("Now", "الآن"), t.small().end());
        facts(ui, rect(x, b.b() + 14.0, b.w, info), &g.facts, 4);
    }
}
pub const PRIORITY: [(&str, &str); 5] = [("High", "عالية"), ("Above normal", "فوق العادية"), ("Normal", "عادية"), ("Below normal", "تحت العادية"), ("Low", "منخفضة")];

/// Small words above, larger ones below, in `cols` columns.
pub fn facts(ui: &mut Ui, r: Rect, v: &[(String, String)], cols: usize) {
    let t = ui.t.clone();
    let w = r.w / cols as f32;
    for (i, (a, b)) in v.iter().enumerate() {
        let (x, y) = (r.x + (i % cols) as f32 * w, r.y + (i / cols) as f32 * 55.0);
        ui.text(rect(x, y, w - 8.0, 22.0), a, t.small());
        ui.text(rect(x, y + 21.0, w - 8.0, 27.0), b, Style::new(17.0, t.text).weight(550).tab());
    }
}
fn foot(ui: &mut Ui, cx: &Cx, r: Rect) {
    let (s, t) = (&cx.live.now, ui.t.clone());
    let a = format!("{} {} · {} {}", s.processes, cx.t("processes", "عملية"), text::thousands(s.threads as u64), cx.t("threads", "خيط"));
    ui.text(rect(r.x, r.b() - 34.0, r.w, 24.0), &a, t.small());
    let s = if cx.live.n == 0 { cx.t("Measuring…", "جارٍ القياس…") } else { cx.t("Updated just now", "تم التحديث الآن") };
    ui.text(rect(r.x, r.b() - 34.0, r.w, 24.0), s, t.small().end());
}

pub struct Graph {
    pub name: String,
    icon: &'static str,
    pub value: String,
    pub color: C,
    pub data: Vec<f32>,
    second: Option<Vec<f32>>,
    pub top: f32,
    scale: Option<String>,
    about: String,
    facts: Vec<(String, String)>,
}
/// Everything that is measured, ready to be shown. What the PC does not tell is a dash, never a guess.
pub fn graphs(cx: &Cx) -> Vec<Graph> {
    let (s, l, t) = (&cx.live.now, &cx.live, &cx.th);
    let hw = l.hw.clone().unwrap_or_default();
    let pct = |v: Option<f32>| v.map_or("—".to_string(), |v| format!("{v:.0}%"));
    let none = || "—".to_string();
    let f = |a: &str, b: String| (a.to_string(), b);
    let mem = 100.0 * s.mem_used as f32 / s.mem_total.max(1) as f32;
    let up = dusk_platform::session::uptime();
    let net = cx.net.clone();
    let down = l.series(|s| s.down as f32);
    let sent = l.series(|s| s.up as f32);
    let top = top_of(&down, 12_500.0).max(top_of(&sent, 12_500.0));
    let gpu = hw.gpus.first().cloned();
    let nv = s.nv;
    vec![
        Graph {
            name: "CPU".into(),
            icon: "cpu",
            value: format!("{:.0}%", s.cpu),
            color: t.blue,
            data: l.series(|s| s.cpu),
            second: None,
            top: 100.0,
            scale: None,
            about: hw.cpu.clone(),
            facts: vec![
                f(cx.t("Utilization", "الاستخدام"), format!("{:.0}%", s.cpu)),
                f(cx.t("Speed", "السرعة"), s.mhz.map_or(none(), |m| format!("{:.2} GHz", m / 1000.0))),
                f(cx.t("Cores", "الأنوية"), hw.cores.to_string()),
                f(cx.t("Logical processors", "المعالجات المنطقية"), hw.logical.to_string()),
                f(cx.t("Processes", "العمليات"), text::thousands(s.processes as u64)),
                f(cx.t("Threads", "الخيوط"), text::thousands(s.threads as u64)),
                f(cx.t("Handles", "المقابض"), text::thousands(s.handles as u64)),
                f(cx.t("Up time", "مدة التشغيل"), text::duration(up)),
            ],
        },
        Graph {
            name: cx.t("Memory", "الذاكرة").into(),
            icon: "memory-stick",
            value: text::size(s.mem_used),
            color: t.purple,
            data: l.series(|s| 100.0 * s.mem_used as f32 / s.mem_total.max(1) as f32),
            second: None,
            top: 100.0,
            scale: None,
            about: format!("{} {}", text::size(hw.memory.max(s.mem_total)), hw.mem_kind),
            facts: vec![
                f(cx.t("In use", "مستخدم"), format!("{} ({mem:.0}%)", text::size(s.mem_used))),
                f(cx.t("Available", "متاح"), text::size(s.mem_total.saturating_sub(s.mem_used))),
                f(cx.t("Speed", "السرعة"), if hw.mem_speed > 0 { format!("{} MT/s", hw.mem_speed) } else { none() }),
                f(cx.t("Slots used", "الفتحات المستخدمة"), if hw.slots > 0 { format!("{} {} {}", hw.modules.len(), cx.t("of", "من"), hw.slots) } else { none() }),
                f(cx.t("Cached", "مخزن مؤقتًا"), text::size(s.cached)),
                f(cx.t("Committed", "الملتزم به"), format!("{} / {}", text::size(s.commit), text::size(s.commit_limit))),
                f(cx.t("Paged pool", "المجمع المصفّح"), text::size(s.paged)),
                f(cx.t("Non-paged pool", "المجمع غير المصفّح"), text::size(s.nonpaged)),
            ],
        },
        Graph {
            name: cx.t("Disks", "الأقراص").into(),
            icon: "hard-drive",
            value: pct(s.disk),
            color: t.ok,
            data: if s.disk.is_some() { l.series(|s| s.disk.unwrap_or(0.0)) } else { vec![] },
            second: None,
            top: 100.0,
            scale: None,
            about: cx.t("All drives together", "كل الأقراص معًا").into(),
            facts: vec![
                f(cx.t("Active time", "وقت النشاط"), pct(s.disk)),
                f(cx.t("Response time", "زمن الاستجابة"), s.disk_wait.map_or(none(), |w| format!("{:.1} ms", w * 1000.0))),
                f(cx.t("Read speed", "سرعة القراءة"), text::rate(s.disk_read)),
                f(cx.t("Write speed", "سرعة الكتابة"), text::rate(s.disk_write)),
                f(cx.t("Capacity", "السعة"), text::size(cx.drives.iter().filter(|d| d.kind == dusk_platform::stats::DriveKind::Fixed).map(|d| d.total).sum())),
                f(cx.t("Free", "المتاح"), text::size(cx.drives.iter().filter(|d| d.kind == dusk_platform::stats::DriveKind::Fixed).map(|d| d.free).sum())),
            ],
        },
        Graph {
            name: net.as_ref().map_or(cx.t("Network", "الشبكة").into(), |n| if n.wireless { "Wi-Fi".into() } else { "Ethernet".into() }),
            icon: "network",
            value: text::bits(s.down),
            color: t.warn,
            data: down,
            second: Some(sent),
            top,
            scale: Some(text::bits(top as f64)),
            about: net.as_ref().map(|n| n.device.clone()).unwrap_or_default(),
            facts: vec![
                f(cx.t("Receive", "استقبال"), text::bits(s.down)),
                f(cx.t("Send (green)", "إرسال (أخضر)"), text::bits(s.up)),
                f(cx.t("Link speed", "سرعة الارتباط"), net.as_ref().map_or(none(), |n| text::bits(n.bits as f64 / 8.0))),
                f(cx.t("Adapter", "المحوّل"), net.as_ref().map_or(none(), |n| n.name.clone())),
                f(cx.t("Status", "الحالة"), if net.is_some() { cx.t("Connected", "متصل").into() } else { cx.t("Not connected", "غير متصل").into() }),
            ],
        },
        Graph {
            name: "GPU".into(),
            icon: "gpu",
            value: pct(s.gpu),
            color: t.bad.mix(t.warn, 0.25),
            data: if s.gpu.is_some() { l.series(|s| s.gpu.unwrap_or(0.0)) } else { vec![] },
            second: None,
            top: 100.0,
            scale: None,
            about: gpu.as_ref().map(|g| g.name.clone()).unwrap_or_default(),
            facts: vec![
                f(cx.t("Utilization", "الاستخدام"), pct(s.gpu)),
                f(
                    cx.t("Dedicated memory", "الذاكرة المخصصة"),
                    s.gpu_mem.map_or(none(), |m| format!("{} / {}", text::size(m), text::size(gpu.as_ref().map_or(0, |g| g.memory)))),
                ),
                f(cx.t("Temperature", "الحرارة"), nv.and_then(|n| n.temp).map_or(none(), |t| format!("{t} °C"))),
                f(cx.t("Power (GPU only)", "الطاقة (البطاقة فقط)"), nv.and_then(|n| n.watt).map_or(none(), |w| format!("{w:.0} W"))),
                f(cx.t("Copy", "نسخ"), if s.gpu.is_some() { format!("{:.0}%", s.gpu_copy) } else { none() }),
                f(cx.t("Video encode", "ترميز الفيديو"), if s.gpu.is_some() { format!("{:.0}%", s.gpu_encode) } else { none() }),
                f(cx.t("Video decode", "فك ترميز الفيديو"), if s.gpu.is_some() { format!("{:.0}%", s.gpu_decode) } else { none() }),
                f(cx.t("Clock", "التردد"), nv.and_then(|n| n.mhz).map_or(none(), |m| format!("{m} MHz"))),
            ],
        },
    ]
}

use dusk_ui::ui::vk;
impl View for Tasks {
    fn open(&mut self, arg: &str, _: &mut Cx) {
        if !arg.is_empty() {
            self.go(arg);
        }
    }
    fn tick(&mut self, cx: &mut Cx) -> bool {
        if cx.live.rec.running && !cx.live.rec.paused {
            cx.work.want(1000, true); // goes on while the window is minimized
        }
        self.more.scan.as_ref().is_some_and(Scan::busy) || self.more.bench_runs()
    }
    fn may_close(&mut self, cx: &mut Cx) -> bool {
        self.more.stop();
        cx.live.rec.running = false;
        true
    }
    fn tell(&mut self, code: u32, cx: &mut Cx) {
        let v = self.picked.clone();
        match code {
            1 if !v.is_empty() => {
                let n = v[0].name.clone();
                self.end(cx, v, n);
            }
            2 if !v.is_empty() => {
                let all = &cx.live.procs;
                let ids: Vec<u32> = v.iter().flat_map(|p| processes::tree(all, p.pid)).collect();
                let tree: Vec<Proc> = all.iter().filter(|p| ids.contains(&p.pid)).cloned().collect();
                let n = v[0].name.clone();
                self.end(cx, tree, n);
            }
            3 => self.efficiency(cx, &v),
            4 => {
                self.page = 6;
                self.t[4].sel = v.first().map(|p| p.pid as u64);
            }
            10..15 => {
                if let Some(p) = v.first()
                    && let Err(e) = processes::set_priority(p.pid, processes::CLASSES[code as usize - 10])
                {
                    cx.say(e);
                }
            }
            _ => self.more.tell(code, cx, &mut self.ask),
        }
    }
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        cx.work.want(cx.cfg.tasks.interval_ms, true);
        let t = ui.t.clone();
        let narrow = cx.cfg.tasks.compact || ui.w < 820.0;
        let sw = if narrow { 64.0 } else { 237.0 };
        let f = self.chrome.begin(ui, cx, sw);
        self.chrome.title(ui, "tasks", cx.t("Task Manager", "مدير المهام"), narrow);
        let ar = cx.ar();
        let name = |i: usize| (PAGES[i].1, if ar { PAGES[i].3 } else { PAGES[i].2 });
        let mut items: Vec<Option<(&'static str, &str)>> = (0..8).map(|i| Some(name(i))).collect();
        items.push(None);
        items.extend((8..16).map(|i| Some(name(i))));
        items.push(None);
        items.push(Some(name(16)));
        // A low window makes the rows a little lower instead of hiding some.
        let pitch = ((ui.h - 58.0 - 34.0 - 12.0) / 17.0).clamp(22.0, 34.5);
        if let Some(i) = chrome::side(ui, f.side, 58.0, &items, self.page, pitch, narrow) {
            self.page = i;
            self.picked.clear();
            ui.again();
        }
        // ---- the top: what is looked for
        let m = f.main;
        if ui.icon_button(id("side", 0), rect(m.x + 16.0, 15.0, 36.0, 34.0), "panel-left", 17.0, cx.t("Show only icons", "إظهار الأيقونات فقط")) {
            cx.cfg.tasks.compact = !cx.cfg.tasks.compact;
            cx.save();
            ui.again();
        }
        ui.vline(m.x + 60.0, 22.0, 20.0);
        ui.icon("search", m.x + 78.0, 32.0, 16.0, t.text);
        if ui.inp.combo(0x46, true, false, false) {
            ui.focus(id("find", 0));
        }
        ui.edit(
            id("find", 0),
            rect(m.x + 106.0, 14.0, (self.chrome.left - m.x - 130.0).clamp(60.0, 420.0), 36.0),
            &mut self.find,
            cx.t("Search processes, apps or PIDs", "ابحث عن العمليات أو التطبيقات أو PID"),
            t.body(),
        );
        ui.divider(m.x, 64.0, m.w);
        let r = rect(m.x + 27.0, 64.0, m.w - 54.0, ui.h - 64.0);
        match self.page {
            0 => self.overview(ui, cx, r),
            1 => self.processes(ui, cx, r),
            2 => self.performance(ui, cx, r),
            3 => self.history(ui, cx, r),
            5 => self.users(ui, cx, r),
            6 => self.details(ui, cx, r),
            _ => self.others(ui, cx, r),
        }
        self.question(ui, cx);
        self.chrome.end(ui, cx);
    }
}
impl Tasks {
    fn question(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let t = ui.t.clone();
        let mut done = false;
        let cancel = cx.t("Cancel", "إلغاء").to_string();
        match &mut self.ask {
            None => return,
            Some(Ask::Run(e, admin)) => {
                let (r, x) = dialog(ui, 522.0, 236.0, "tasks", cx.t("Run new task", "تشغيل مهمة جديدة"));
                let f =
                    ui.field(id("run", 0), rect(r.x, r.y, r.w, 40.0), "terminal", e, cx.t("Program, folder, document or address", "برنامج أو مجلد أو مستند أو عنوان"));
                ui.text(rect(r.x, r.y + 54.0, r.w - 60.0, 30.0), cx.t("With administrator rights", "بصلاحيات المسؤول"), t.body());
                ui.toggle(id("adm", 0), r.r(), r.y + 69.0, admin);
                let a = answers(ui, r, &[(&cancel, Btn::Glass), (cx.t("Run", "تشغيل"), Btn::Primary)]);
                if a == Some(1) || f.enter {
                    let (s, verb) = (e.text().trim().to_string(), if *admin { "runas" } else { "" });
                    if !s.is_empty() {
                        let bad = cx.t("It could not be started", "تعذّر التشغيل").to_string();
                        cx.work.run(
                            move || {
                                // "name with arguments" or "C:\path with spaces\a.exe" -x
                                let (p, a) = match s.strip_prefix('"').and_then(|r| r.split_once('"')) {
                                    Some((p, a)) => (p.to_string(), a.trim().to_string()),
                                    None if std::path::Path::new(&s).exists() => (s.clone(), String::new()),
                                    None => s.split_once(' ').map_or((s.clone(), String::new()), |(p, a)| (p.to_string(), a.to_string())),
                                };
                                (dusk_platform::apps::open_with(&p, &a, verb), p)
                            },
                            move |(ok, p), cx, _| {
                                if !ok {
                                    cx.say(format!("{bad}: {p}"));
                                }
                            },
                        );
                        done = true;
                    }
                }
                done |= x || a == Some(0);
            }
            Some(Ask::End(v, name)) => {
                let (r, x) = dialog(ui, 522.0, 226.0, "tasks", cx.t("End this task?", "إنهاء هذه المهمة؟"));
                let key = cx.icon(ui.g, &v[0].path);
                ui.app_icon(rect(r.x, r.y + 2.0, 48.0, 48.0), &key, name);
                let s = if v.len() > 1 { format!("{name} · {} {}", v.len(), cx.t("processes", "عمليات")) } else { name.clone() };
                ui.text(rect(r.x + 64.0, r.y, r.w - 64.0, 26.0), &s, t.strong());
                ui.text(
                    rect(r.x + 64.0, r.y + 25.0, r.w - 64.0, 40.0),
                    cx.t("What has not been saved in it will be lost.", "سيضيع كل ما لم يُحفظ فيها."),
                    t.small().wrap(),
                );
                let a = answers(ui, r, &[(&cancel, Btn::Glass), (cx.t("End task", "إنهاء المهمة"), Btn::Danger)]);
                if a == Some(1) {
                    let mut wrong = None;
                    for p in v.iter() {
                        if let Err(e) = processes::end(p) {
                            wrong = Some(format!("{}: {e}", p.exe));
                        }
                    }
                    if let Some(w) = wrong {
                        cx.say(w);
                    }
                }
                done = x || a.is_some();
            }
            Some(Ask::Service(name, what)) => {
                use dusk_platform::services::{self, Do};
                let (r, x) = dialog(ui, 522.0, 216.0, "settings", cx.t("Change this service?", "تغيير هذه الخدمة؟"));
                let verb = match what {
                    Do::Start => cx.t("Start", "تشغيل"),
                    Do::Stop => cx.t("Stop", "إيقاف"),
                    Do::Restart => cx.t("Restart", "إعادة تشغيل"),
                };
                ui.text(rect(r.x, r.y, r.w, 26.0), name, t.strong());
                ui.text(
                    rect(r.x, r.y + 26.0, r.w, 44.0),
                    cx.t(
                        "Other parts of Windows may depend on it. Windows will ask for administrator rights.",
                        "قد تعتمد عليها أجزاء أخرى من ويندوز. سيطلب ويندوز صلاحيات المسؤول.",
                    ),
                    t.small().wrap(),
                );
                let a = answers(ui, r, &[(&cancel, Btn::Glass), (verb, Btn::Primary)]);
                if a == Some(1) {
                    let (n, w) = (name.clone(), *what);
                    cx.work.run(
                        move || {
                            let ok = services::control(&n, w).is_ok() || services::control_elevated(&n, w);
                            std::thread::sleep(std::time::Duration::from_millis(900));
                            (ok, n)
                        },
                        |(ok, n), cx, _| {
                            if !ok {
                                cx.say(format!("{n}: {}", cx.t("it was not changed", "لم تتغير")));
                            }
                            cx.redraw.insert("tasks");
                        },
                    );
                    self.more.services.again();
                }
                done = x || a.is_some();
            }
            Some(Ask::Remove(p)) => {
                let (r, x) = dialog(ui, 522.0, 216.0, "program", cx.t("Uninstall this app?", "إزالة هذا التطبيق؟"));
                ui.text(rect(r.x, r.y, r.w, 26.0), &p.name, t.strong());
                ui.text(
                    rect(r.x, r.y + 26.0, r.w, 44.0),
                    cx.t("Its own uninstaller will be started and asks for everything else.", "سيُشغَّل برنامج الإزالة الخاص به ويتولى بقية الأسئلة."),
                    t.small().wrap(),
                );
                let a = answers(ui, r, &[(&cancel, Btn::Glass), (cx.t("Uninstall", "إزالة"), Btn::Danger)]);
                if a == Some(1) {
                    let u = p.uninstall.clone();
                    cx.work.run(
                        move || dusk_platform::services::run_command(&u),
                        |ok, cx, _| {
                            if !ok {
                                cx.say(cx.t("The uninstaller could not be started", "تعذّر تشغيل برنامج الإزالة").to_string())
                            }
                        },
                    );
                    self.more.programs.again();
                }
                done = x || a.is_some();
            }
        }
        if done {
            self.ask = None;
            ui.mem.focus = None;
            ui.again();
        }
    }
}
