//! What happens by itself: timers, reminders, switching off later, short breaks for the eyes, who has the camera, what
//! starts with Windows from now on. And the notices that tell of it, which wait for an answer but never take the keyboard.
use crate::shell::{Act, Cx, PAD, View};
use dusk_core::clips::Clips;
use dusk_core::money::{self, Rates};
use dusk_core::orders::{self, Do, Order};
use dusk_core::remind::{self, List, Repeat, Sec};
use dusk_platform::session::Power;
use dusk_platform::uses::Use;
use dusk_platform::{brightness, input, media, net, services, session, util, wins};
use dusk_ui::ui::vk;
use dusk_ui::*;
use std::collections::{HashSet, VecDeque};
use std::path::PathBuf;
use std::time::{Duration, Instant};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Phase {
    Plain,
    Focus,
    Break,
}
#[derive(Clone, Copy, Debug)]
pub struct Timer {
    pub phase: Phase,
    pub total: f64,
    end: Instant,
    /// What is left while it is stopped for a moment.
    paused: Option<f64>,
}
impl Timer {
    fn new(sec: f64, phase: Phase) -> Timer {
        Timer { phase, total: sec, end: Instant::now() + Duration::from_secs_f64(sec), paused: None }
    }
    pub fn left(&self) -> f64 {
        self.paused.unwrap_or_else(|| self.end.saturating_duration_since(Instant::now()).as_secs_f64())
    }
}
#[derive(Default)]
pub struct Watch {
    from: Option<Instant>,
    before: f64,
    laps: Vec<f64>,
}
impl Watch {
    pub fn running(&self) -> bool {
        self.from.is_some()
    }
    pub fn sec(&self) -> f64 {
        self.before + self.from.map_or(0.0, |f| f.elapsed().as_secs_f64())
    }
}
/// "1:05:09", "04:30"
pub fn digits(sec: f64) -> String {
    let s = sec.ceil() as u64;
    if s >= 3600 { format!("{}:{:02}:{:02}", s / 3600, s / 60 % 60, s % 60) } else { format!("{:02}:{:02}", s / 60, s % 60) }
}

/// What the time in the bar makes room for.
#[derive(Clone, Debug, PartialEq)]
pub enum Isle {
    Volume(f32, bool),
    Mic(bool),
    Track(String),
    Lang(String),
}
#[derive(Clone, Debug)]
pub struct Notice {
    key: String,
    icon: &'static str,
    title: String,
    about: String,
    acts: Vec<(String, Act, Btn)>,
    /// How long it stays once it is seen.
    sec: Option<u64>,
    until: Option<Instant>,
}
impl Notice {
    pub fn title(&self) -> &str {
        &self.title
    }
    pub fn shown(&mut self) {
        if self.until.is_none() {
            self.until = self.sec.map(|s| Instant::now() + Duration::from_secs(s));
        }
    }
}
#[derive(Clone, Debug, PartialEq)]
pub enum Job {
    Order(Order),
    Timer(f64),
    TimerPause,
    TimerStop,
    Focus,
    WatchGo,
    WatchLap,
    WatchReset,
    Remind(Sec, Repeat, String),
    Done(u32),
    Later(u32, i64),
    Drop(u32),
    /// The notice was answered.
    Answered,
    StayOn,
    AskEnd(u32, String),
    End(u32, String),
    StartupOff(String, bool),
    Rates,
}
#[derive(Default)]
pub struct State {
    pub timer: Option<Timer>,
    pub watch: Watch,
    pub list: List,
    pub off: Option<(Sec, Power)>,
    off_told: bool,
    pub notices: VecDeque<Notice>,
    pub isle: Option<(Isle, Instant)>,
    pub clips: Clips,
    pub rates: Option<Rates>,
    asked_rates: Option<Instant>,
    pub fetching: bool,
    pub uses: Vec<Use>,
    pub bright: Option<f32>,
    /// What the clocks elsewhere show: id, and minutes ahead of here.
    pub cities: Vec<(String, i64)>,
    pub photos: Vec<String>,
    want_bright: Option<f32>,
    setting_bright: bool,
    known: Option<HashSet<String>>,
    eyes: u32,
}

fn file(cx: &Cx, name: &str) -> PathBuf {
    cx.file.with_file_name(name)
}
/// Beside and then swapped in, as the settings.
pub fn write(p: PathBuf, text: String) {
    let t = p.with_extension("tmp");
    if let Err(e) = std::fs::write(&t, text).and_then(|_| std::fs::rename(&t, &p)) {
        util::log(&format!("{} could not be written: {e}", p.display()));
    }
}
impl Cx {
    pub fn sec(&self) -> Sec {
        remind::sec_of(self.now)
    }
    /// The prayer times of today, for sentences like "after maghrib".
    pub fn sun(&self) -> Option<[i32; 6]> {
        self.prayer.as_ref().map(|p| p.at)
    }
    /// Something changed that is worth a glance. Not while the panel that shows it anyway is open.
    pub fn isle(&mut self, i: Isle) {
        let asked = !matches!(i, Isle::Track(_));
        if self.cfg.daily.island && (asked || !self.cfg.quiet) && !self.gaming && !self.open.contains(&"control") {
            self.daily.isle = Some((i, Instant::now()));
            self.redraw.insert("bar");
        }
    }
    /// A notice that no longer says what is true.
    pub fn forget(&mut self, key: &str) {
        self.daily.notices.retain(|x| x.key != key);
    }
    pub fn notice(&mut self, key: &str, icon: &'static str, title: &str, about: &str, sec: Option<u64>, acts: Vec<(&str, Act, Btn)>) {
        let n = Notice {
            key: key.into(),
            icon,
            title: title.into(),
            about: about.into(),
            acts: acts.into_iter().map(|(a, b, c)| (a.into(), b, c)).collect(),
            sec,
            until: None,
        };
        self.daily.notices.retain(|x| x.key != n.key);
        self.daily.notices.push_back(n);
    }
    fn keep_reminders(&mut self) {
        write(file(self, "reminders.txt"), self.daily.list.to_text());
        self.redraw.extend(["timers", "calendar"]);
    }
    pub fn load_daily(&mut self, barq: Option<PathBuf>) {
        let read = |p: PathBuf| std::fs::read_to_string(p).ok();
        if let Some(s) = read(file(self, "reminders.txt")) {
            self.daily.list = List::from_text(&s);
        } else if let Some(s) = barq.and_then(|b| read(b.join("reminders.txt"))) {
            self.daily.list = List::from_text(&s);
            self.keep_reminders();
        }
        self.load_rates();
        self.fetch_cities();
        self.fetch_photos();
        self.fetch_bright();
    }
    fn screens_now(&self) -> Vec<isize> {
        self.screens.iter().map(|s| s.handle).collect()
    }
    pub fn fetch_bright(&mut self) {
        let s = self.screens_now();
        self.work.run(
            move || brightness::get(&s),
            |v, cx, _| {
                if !cx.daily.setting_bright {
                    cx.daily.bright = v;
                    cx.redraw.insert("control");
                }
            },
        );
    }
    /// From the slider: displays are slow, so only the last wish counts.
    pub fn set_bright(&mut self, v: f32) {
        self.daily.bright = Some(v);
        if std::mem::replace(&mut self.daily.setting_bright, true) {
            self.daily.want_bright = Some(v);
            return;
        }
        let s = self.screens_now();
        self.work.run(
            move || brightness::set(&s, v),
            |_, cx, _| {
                cx.daily.setting_bright = false;
                if let Some(v) = cx.daily.want_bright.take() {
                    cx.set_bright(v);
                }
            },
        );
    }
    fn load_rates(&mut self) {
        let f = file(self, "rates.txt");
        self.daily.rates = if self.cfg.money.on { std::fs::read_to_string(f).ok().and_then(|s| Rates::from_file(&s, unix())) } else { None };
    }
    /// One table a day, and only if the currencies are switched on. Nothing that was typed goes out.
    pub fn fetch_rates(&mut self) {
        if !self.cfg.money.on {
            self.daily.rates = None;
            return;
        }
        if self.daily.rates.is_none() {
            self.load_rates();
        }
        let fresh = self.daily.rates.as_ref().is_some_and(|r| unix() - r.at < 24 * 3600);
        if fresh || self.daily.fetching || self.daily.asked_rates.is_some_and(|t| t.elapsed().as_secs() < 600) {
            return;
        }
        (self.daily.fetching, self.daily.asked_rates) = (true, Some(Instant::now()));
        self.work.run(
            || net::get(money::URL).and_then(|s| Rates::from_site(&s, unix())),
            |r, cx, _| {
                cx.daily.fetching = false;
                if let Some(r) = r.filter(|_| cx.cfg.money.on) {
                    write(file(cx, "rates.txt"), r.to_file());
                    cx.daily.rates = Some(r);
                }
                cx.redraw.extend(["start", "settings"]);
            },
        );
    }
    pub fn fetch_cities(&mut self) {
        let v = self.cfg.daily.cities.clone();
        self.work.run(
            move || v.into_iter().filter_map(|c| Some((c.clone(), session::clock_in(dusk_core::cities::by_id(&c)?.4)?.1))).collect::<Vec<_>>(),
            |v, cx, _| {
                if cx.daily.cities != v {
                    cx.daily.cities = v;
                    cx.redraw.insert("desk");
                }
            },
        );
    }
    pub fn fetch_photos(&mut self) {
        let d = self.cfg.daily.photos.clone();
        self.work.run(
            move || {
                let mut v: Vec<String> = std::fs::read_dir(&d)
                    .into_iter()
                    .flatten()
                    .flatten()
                    .map(|f| f.path().to_string_lossy().into_owned())
                    .filter(|p| dusk_core::files::kind(p.rsplit('\\').next().unwrap_or(p), false) == dusk_core::files::Kind::Image)
                    .take(2000)
                    .collect();
                v.sort();
                v
            },
            |v, cx, _| {
                cx.daily.photos = v;
                cx.redraw.insert("desk");
            },
        );
    }
    /// Somebody copied something.
    pub fn copied(&mut self) {
        if !self.cfg.clipboard.on {
            return;
        }
        self.work.run(dusk_platform::paste::copied, |s, cx, _| {
            let most = cx.cfg.clipboard.most;
            if s.is_some_and(|s| cx.daily.clips.add(s, most)) {
                cx.redraw.insert("clips");
            }
        });
    }
    pub fn look_for_newcomers(&mut self) {
        // While it is quiet nobody looks, so that it is told afterwards.
        if !self.cfg.daily.newcomers || self.cfg.quiet {
            return;
        }
        let f = file(self, "startup.txt");
        let known = self.daily.known.clone().or_else(|| std::fs::read_to_string(&f).ok().map(|s| s.lines().map(String::from).collect()));
        self.work.run(services::startups, move |v, cx, _| {
            let mark = |s: &services::Startup| format!("{} {}", s.machine as u8, s.name.to_lowercase());
            let mut seen = known.clone().unwrap_or_default();
            let ours = |s: &services::Startup| s.name == "Dusk";
            // The first time it only learns what is there.
            let new: Vec<_> = v.iter().filter(|s| known.is_some() && s.on && !ours(s) && !seen.contains(&mark(s))).cloned().collect();
            seen.extend(v.iter().map(mark));
            if known.as_ref() != Some(&seen) {
                let mut all: Vec<_> = seen.iter().cloned().collect();
                all.sort();
                write(f, all.join("\n"));
            }
            cx.daily.known = Some(seen);
            for s in new.into_iter().take(4) {
                let t = format!("{} {}", s.name, cx.t("now starts with Windows", "يبدأ الآن مع ويندوز"));
                let about = if s.machine {
                    cx.t("For everybody on this PC. Only an administrator can change it.", "لكل مستخدمي الجهاز. لا يغيّره إلا المسؤول.")
                } else {
                    cx.t("It has added itself to the programs that start alone.", "أضاف نفسه إلى البرامج التي تبدأ تلقائيًا.")
                }
                .to_string();
                let (leave, off, show) = (cx.t("Leave it", "اتركه").to_string(), cx.t("Switch it off", "تعطيله").to_string(), cx.t("Show", "إظهار").to_string());
                let b = if s.machine {
                    (show.as_str(), Act::App("tasks", "startup".into()), Btn::Primary)
                } else {
                    (off.as_str(), Act::Do(Job::StartupOff(s.name.clone(), false)), Btn::Primary)
                };
                cx.notice(&format!("new {}", s.name), "rocket", &t, &about, Some(60), vec![(&leave, Act::Do(Job::Answered), Btn::Glass), b]);
            }
        });
    }
}
fn unix() -> i64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs() as i64)
}

/// Once a second, also while a game fills the screen: then things are told afterwards.
pub fn second(cx: &mut Cx) {
    let now = cx.sec();
    if let Some(t) = cx.daily.timer {
        cx.redraw.extend(["bar", "timers"]);
        if t.left() <= 0.0 {
            timer_over(cx, t);
        }
    }
    if cx.daily.watch.from.is_some() {
        cx.redraw.extend(["bar", "timers"]);
    }
    while let Some(r) = cx.daily.list.due(now) {
        cx.keep_reminders();
        let when = remind::say(r.at, r.rep, now, cx.ar(), &cx.clock((r.at.rem_euclid(remind::DAY) / 60) as i32));
        let (a, b, c) = (cx.t("In an hour", "بعد ساعة").to_string(), cx.t("In 10 min", "بعد 10 د").to_string(), cx.t("Done", "تم").to_string());
        let acts =
            vec![(a.as_str(), Act::Do(Job::Later(r.id, 60)), Btn::Glass), (&b, Act::Do(Job::Later(r.id, 10)), Btn::Glass), (&c, Act::Do(Job::Done(r.id)), Btn::Primary)];
        cx.notice(&format!("remind {}", r.id), "bell", &r.text, &when, None, acts);
        ring(cx);
    }
    if let Some((at, p)) = cx.daily.off {
        cx.redraw.insert("bar");
        if now >= at {
            (cx.daily.off, cx.daily.off_told) = (None, false);
            cx.daily.notices.retain(|n| n.key != "off");
            // After a night asleep nobody wants it to go off again at once.
            if now - at < 120 {
                cx.act(Act::Power(p));
            }
        } else if at - now <= 60 && !cx.daily.off_told {
            cx.daily.off_told = true;
            let s = format!("{} · {}", power_name(cx, p), cx.t("in a minute", "بعد دقيقة"));
            let (stay, about) = (cx.t("Keep it on", "إبقاؤه يعمل").to_string(), cx.t("Save what is open.", "احفظ ما هو مفتوح.").to_string());
            cx.notice("off", "power", &s, &about, None, vec![(&stay, Act::Do(Job::StayOn), Btn::Primary)]);
            ring(cx);
        }
    }
    if cx.cfg.daily.eyes && !cx.gaming && !cx.cfg.quiet {
        // Somebody who is away rests the eyes already.
        cx.daily.eyes = if input::idle() > 120 { 0 } else { cx.daily.eyes + 1 };
        if cx.daily.eyes >= 20 * 60 {
            cx.daily.eyes = 0;
            let (a, b) = (
                cx.t("Look into the distance", "انظر إلى البعيد").to_string(),
                cx.t("20 seconds are enough for the eyes.", "عشرون ثانية تكفي لراحة العينين.").to_string(),
            );
            cx.notice("eyes", "eye", &a, &b, Some(20), vec![]);
        }
    }
    if cx.daily.isle.as_ref().is_some_and(|i| i.1.elapsed().as_millis() > 1700) {
        cx.daily.isle = None;
        cx.redraw.insert("bar");
    }
    if !cx.gaming {
        let now = Instant::now();
        cx.daily.notices.retain(|n| n.until.is_none_or(|u| u > now));
    }
}
pub fn ring(cx: &Cx) {
    if cx.cfg.daily.sound {
        cx.work.run(media::chime, |_, _, _| {});
    }
}
fn timer_over(cx: &mut Cx, t: Timer) {
    let (title, next) = match t.phase {
        Phase::Plain => (format!("{} · {}", cx.t("Time is up", "انتهى الوقت"), orders::span(t.total as i64, cx.ar())), None),
        Phase::Focus => (cx.t("Well done. Time for a break", "أحسنت. حان وقت الاستراحة").to_string(), Some((cx.cfg.daily.break_min, Phase::Break))),
        Phase::Break => (cx.t("The break is over", "انتهت الاستراحة").to_string(), None),
    };
    cx.daily.timer = next.map(|(m, p)| Timer::new(m as f64 * 60.0, p));
    let (ok, again) =
        (cx.t("All right", "حسنًا").to_string(), if t.phase == Phase::Break { cx.t("Focus again", "تركيز من جديد") } else { cx.t("Once more", "مرة أخرى") }.to_string());
    let mut acts = vec![(ok.as_str(), Act::Do(Job::Answered), Btn::Primary)];
    match t.phase {
        Phase::Plain => acts.insert(0, (&again, Act::Do(Job::Timer(t.total)), Btn::Glass)),
        Phase::Break => acts.insert(0, (&again, Act::Do(Job::Focus), Btn::Glass)),
        Phase::Focus => {}
    }
    let about = next.map_or(String::new(), |(m, _)| orders::span(m as i64 * 60, cx.ar()));
    cx.notice("timer", if t.phase == Phase::Focus { "coffee" } else { "timer" }, &title, &about, Some(120), acts);
    ring(cx);
}
fn power_name(cx: &Cx, p: Power) -> &'static str {
    let (en, ar) = match p {
        Power::ShutDown => ("The PC switches off", "سيُطفأ الجهاز"),
        Power::Restart => ("The PC restarts", "سيُعاد تشغيل الجهاز"),
        _ => ("The PC goes to sleep", "سينام الجهاز"),
    };
    if cx.ar() { ar } else { en }
}
/// "Switching off · 23 min", for the bar and the panel.
pub fn off_words(cx: &Cx) -> Option<String> {
    let (at, p) = cx.daily.off?;
    Some(format!("{} · {}", power_name(cx, p), orders::span(((at - cx.sec()).max(0) + 59) / 60 * 60, cx.ar())))
}

pub fn run(cx: &mut Cx, j: Job) {
    let now = cx.sec();
    match j {
        Job::Order(o) => order(cx, o),
        Job::Timer(s) => {
            cx.daily.timer = Some(Timer::new(s, Phase::Plain));
            cx.daily.notices.retain(|n| n.key != "timer");
        }
        Job::TimerPause => {
            if let Some(t) = &mut cx.daily.timer {
                match t.paused.take() {
                    Some(s) => t.end = Instant::now() + Duration::from_secs_f64(s),
                    None => t.paused = Some(t.left()),
                }
            }
        }
        Job::TimerStop => cx.daily.timer = None,
        Job::Focus => {
            cx.daily.timer = Some(Timer::new(cx.cfg.daily.focus_min as f64 * 60.0, Phase::Focus));
            cx.daily.notices.retain(|n| n.key != "timer");
        }
        Job::WatchGo => {
            let w = &mut cx.daily.watch;
            w.before = w.sec();
            w.from = if w.from.is_some() { None } else { Some(Instant::now()) };
        }
        Job::WatchLap => {
            let s = cx.daily.watch.sec();
            cx.daily.watch.laps.push(s);
        }
        Job::WatchReset => cx.daily.watch = Watch::default(),
        Job::Remind(at, rep, text) => {
            let text = if text.is_empty() { cx.t("Reminder", "تذكير").to_string() } else { text };
            cx.daily.list.add(at, rep, &text);
            cx.keep_reminders();
            let s = remind::say(at, rep, now, cx.ar(), &cx.clock((at.rem_euclid(remind::DAY) / 60) as i32));
            cx.say(format!("{text} · {s}"));
        }
        Job::Done(id) => {
            cx.daily.list.done(id, now);
            cx.daily.notices.retain(|n| n.key != format!("remind {id}"));
            cx.keep_reminders();
        }
        Job::Later(id, min) => {
            cx.daily.list.later(id, now + min * 60);
            cx.daily.notices.retain(|n| n.key != format!("remind {id}"));
            cx.keep_reminders();
        }
        Job::Drop(id) => {
            cx.daily.list.drop(id);
            cx.daily.notices.retain(|n| n.key != format!("remind {id}"));
            cx.keep_reminders();
        }
        Job::Answered => {}
        Job::StayOn => {
            let was = cx.daily.off.take().is_some();
            cx.daily.off_told = false;
            cx.daily.notices.retain(|n| n.key != "off");
            cx.say(if was { cx.t("The PC stays on", "سيبقى الجهاز يعمل") } else { cx.t("Nothing was planned", "لم يكن هناك شيء مخطط") }.to_string());
        }
        Job::AskEnd(pid, name) => {
            let t = format!("{} {name}{}", cx.t("End", "إنهاء"), cx.t("?", "؟"));
            let (about, no, yes) = (
                cx.t("What was not saved there is lost.", "سيضيع ما لم يُحفظ فيه.").to_string(),
                cx.t("Cancel", "إلغاء").to_string(),
                cx.t("End task", "إنهاء المهمة").to_string(),
            );
            cx.notice("end", "octagon-x", &t, &about, Some(20), vec![(&no, Act::Do(Job::Answered), Btn::Glass), (&yes, Act::Do(Job::End(pid, name)), Btn::Danger)]);
        }
        Job::End(pid, name) => cx.work.run(
            move || {
                // Read anew: by now the number could belong to another program, and what Windows needs is refused.
                let all = dusk_platform::processes::Watch::default().read();
                let p = all.iter().find(|p| p.pid == pid);
                p.map_or(Ok(()), dusk_platform::processes::end).map(|_| name)
            },
            |r, cx, _| cx.say(r.map_or_else(|e| e, |n| format!("{n} · {}", cx.t("ended", "أُنهي")))),
        ),
        Job::StartupOff(name, machine) => cx.work.run(
            move || services::startups().iter().find(|s| s.name == name && s.machine == machine).map(|s| services::set_startup(s, false).map(|_| s.name.clone())),
            |r, cx, _| match r {
                Some(Ok(n)) => cx.say(format!("{n} · {}", cx.t("no longer starts with Windows", "لن يبدأ مع ويندوز بعد الآن"))),
                Some(Err(e)) => cx.say(e.message()),
                None => {}
            },
        ),
        Job::Rates => {
            if cx.daily.rates.as_ref().is_none_or(|r| unix() - r.at > 600) {
                cx.daily.asked_rates = None;
                let old = cx.daily.rates.take();
                cx.fetch_rates();
                cx.daily.rates = cx.daily.rates.take().or(old);
            }
        }
    }
    cx.redraw.extend(["bar", "timers", "notice"]);
}
fn order(cx: &mut Cx, o: Order) {
    let power = |d| match d {
        Do::Off => Some(Power::ShutDown),
        Do::Restart => Some(Power::Restart),
        Do::Sleep => Some(Power::Sleep),
        Do::SignOut => Some(Power::SignOut),
        Do::Lock => Some(Power::Lock),
        _ => None,
    };
    if let (Some(p), Some(at)) = (power(o.what), o.at) {
        (cx.daily.off, cx.daily.off_told) = (Some((at, p)), false);
        if let Some(s) = off_words(cx) {
            cx.say(s);
        }
        return;
    }
    let pc = o.n.map(|n| n as f32 / 100.0);
    match o.what {
        d if power(d).is_some() => cx.act(Act::Power(power(d).unwrap_or(Power::Lock))),
        Do::Stay => run(cx, Job::StayOn),
        Do::Mute | Do::Unmute => cx.act(Act::Mute(false, o.what == Do::Mute)),
        Do::Volume => cx.act(Act::Volume(pc.unwrap_or(0.5))),
        Do::Louder | Do::Quieter => {
            if let Some(v) = cx.volume {
                cx.act(Act::Volume((v.level + if o.what == Do::Louder { 0.1 } else { -0.1 }).clamp(0.0, 1.0)));
            }
        }
        Do::Light => bright(cx, move |_| pc.unwrap_or(0.5)),
        Do::Brighter => bright(cx, |v| v + 0.15),
        Do::Dimmer => bright(cx, |v| v - 0.15),
        Do::Timer => run(cx, Job::Timer(o.n.unwrap_or(600.0))),
        Do::TimerEnd | Do::FocusEnd => {
            let focus = cx.daily.timer.is_some_and(|t| t.phase != Phase::Plain);
            if focus == (o.what == Do::FocusEnd) {
                run(cx, Job::TimerStop);
            }
        }
        Do::Focus => run(cx, Job::Focus),
        Do::Night | Do::NightOff => crate::modes::by_hand(cx, o.what == Do::Night),
        Do::Quiet | Do::QuietOff => {
            cx.cfg.quiet = o.what == Do::Quiet;
            cx.redraw.insert("control");
            cx.save();
        }
        Do::ModeEnd => crate::modes::go(cx, ""),
        Do::Adhkar | Do::AdhkarMorning | Do::AdhkarEvening => crate::faith::open(cx, part(cx, o.what)),
        Do::Mode => {
            if let Some(m) = cx.cfg.modes.list.get(o.n.unwrap_or(0.0) as usize).map(|m| m.id.clone()) {
                crate::modes::toggle(cx, &m);
            }
        }
        Do::MicOff | Do::MicOn => cx.act(Act::Mute(true, o.what == Do::MicOff)),
        Do::Dark | Do::Bright => {
            let dark = o.what == Do::Dark;
            if let Err(e) = session::set_windows_dark(dark) {
                cx.say(e.message());
            }
            if cx.cfg.appearance.mode != dusk_core::config::Mode::System {
                cx.cfg.appearance.mode = if dark { dusk_core::config::Mode::Dark } else { dusk_core::config::Mode::Light };
            }
            cx.act(Act::Relook);
        }
        Do::Play | Do::Pause => {
            if cx.track.as_ref().is_some_and(|t| t.playing != (o.what == Do::Play)) {
                cx.act(Act::Media(0));
            }
        }
        Do::Next => cx.act(Act::Media(1)),
        Do::Previous => cx.act(Act::Media(-1)),
        Do::Shot => cx.work.run(
            || {
                std::thread::sleep(Duration::from_millis(350)); // until Start is gone from the picture
                input::screenshot()
            },
            |_, _, _| {},
        ),
        _ => {}
    }
}
fn part(cx: &Cx, d: Do) -> dusk_core::faith::Part {
    match d {
        Do::AdhkarMorning => dusk_core::faith::Part::Morning,
        Do::AdhkarEvening => dusk_core::faith::Part::Evening,
        _ => cx.part_now(),
    }
}
/// For all displays that can be asked.
pub fn bright(cx: &mut Cx, f: impl FnOnce(f32) -> f32 + Send + 'static) {
    let s = cx.screens_now();
    cx.work.run(
        move || {
            let v = f(brightness::get(&s)?).clamp(0.0, 1.0);
            brightness::set(&s, v).then_some(v)
        },
        |v, cx, _| {
            cx.daily.bright = v;
            if v.is_none() {
                cx.say(cx.t("No display here lets programs change its brightness", "لا تسمح أي شاشة هنا بتغيير سطوعها من البرامج").to_string());
            }
            cx.redraw.insert("control");
        },
    );
}
/// What an order is called, and a few words about it.
pub fn describe(cx: &Cx, o: &Order) -> (&'static str, String, String) {
    let ar = cx.ar();
    let n = o.n.unwrap_or(0.0);
    let (icon, en, a): (&'static str, &str, &str) = match o.what {
        Do::Off => ("power", "Switch the PC off", "إطفاء الجهاز"),
        Do::Restart => ("rotate-cw", "Restart the PC", "إعادة تشغيل الجهاز"),
        Do::SignOut => ("log-out", "Sign out of Windows", "تسجيل الخروج من ويندوز"),
        Do::Sleep => ("moon", "Put the PC to sleep", "وضع الجهاز في السكون"),
        Do::Lock => ("lock", "Lock the PC", "قفل الجهاز"),
        Do::Stay => ("circle-check", "Keep the PC on", "إبقاء الجهاز يعمل"),
        Do::Mute => ("volume-x", "Sound off", "كتم الصوت"),
        Do::Unmute => ("volume-2", "Sound on", "تشغيل الصوت"),
        Do::Volume => ("volume-2", "Volume", "الصوت"),
        Do::Louder => ("volume-2", "Louder", "رفع الصوت"),
        Do::Quieter => ("volume-1", "Quieter", "خفض الصوت"),
        Do::Light => ("sun", "Brightness", "السطوع"),
        Do::Brighter => ("sun", "Brighter", "رفع السطوع"),
        Do::Dimmer => ("sun-medium", "Less bright", "خفض السطوع"),
        Do::Timer => ("timer", "Timer", "مؤقت"),
        Do::TimerEnd => ("circle-stop", "Stop the timer", "إيقاف المؤقت"),
        Do::MicOff => ("mic-off", "Microphone off", "كتم الميكروفون"),
        Do::MicOn => ("mic", "Microphone on", "تشغيل الميكروفون"),
        Do::Dark => ("moon", "Windows dark", "ويندوز داكن"),
        Do::Bright => ("sun", "Windows light", "ويندوز فاتح"),
        Do::Focus => ("timer", "Start to focus", "بدء التركيز"),
        Do::FocusEnd => ("circle-stop", "Stop focusing", "إنهاء التركيز"),
        Do::Play => ("play", "Go on with the music", "متابعة الموسيقى"),
        Do::Pause => ("pause", "Pause the music", "إيقاف الموسيقى"),
        Do::Next => ("skip-forward", "Next song", "الأغنية التالية"),
        Do::Previous => ("skip-back", "Previous song", "الأغنية السابقة"),
        Do::Shot => ("camera", "Screenshot", "لقطة شاشة"),
        Do::Night => ("lamp", "Night light on", "تشغيل الضوء الليلي"),
        Do::NightOff => ("lamp", "Night light off", "إيقاف الضوء الليلي"),
        Do::Quiet => ("bell-off", "Do not disturb", "عدم الإزعاج"),
        Do::QuietOff => ("bell", "Hear from Dusk again", "إلغاء عدم الإزعاج"),
        Do::ModeEnd => ("undo-2", "Back to how it was", "العودة كما كان"),
        Do::Mode => ("layers", "Mode", "وضع"),
        Do::Adhkar | Do::AdhkarMorning | Do::AdhkarEvening => ("book-open", "", ""),
    };
    let mut name = if ar { a } else { en }.to_string();
    match o.what {
        Do::Volume | Do::Light => name += &format!(" {n:.0}%"),
        Do::Adhkar | Do::AdhkarMorning | Do::AdhkarEvening => name = crate::faith::name(part(cx, o.what), ar).into(),
        Do::Timer => name += &format!(": {}", orders::span(n as i64, ar)),
        _ => {}
    }
    if o.what == Do::Mode
        && let Some(m) = cx.cfg.modes.list.get(n as usize)
    {
        let (a, on) = (crate::modes::about(cx, m), cx.cfg.modes.now == m.id);
        name += &format!(": {}", dusk_core::modes::name(m, ar));
        let about = match a.as_str() {
            _ if on => cx.t("Is on · Enter: back to how it was", "مفعّل · Enter: العودة كما كان").into(),
            "" => cx.t("Enter: choose what it does", "Enter: اختيار ما يفعله").into(),
            _ => a,
        };
        return (crate::modes::ICONS.iter().find(|i| **i == m.icon).copied().unwrap_or("star"), name, about);
    }
    let about = match o.at {
        Some(at) => {
            let (s, c) = (orders::span(((at - cx.sec()).max(0) + 59) / 60 * 60, ar), cx.clock((at.rem_euclid(remind::DAY) / 60) as i32));
            if ar { format!("بعد {s}، الساعة {c}") } else { format!("In {s}, at {c}") }
        }
        None if o.what == Do::Stay => off_words(cx).unwrap_or_else(|| cx.t("Nothing was planned", "لم يكن هناك شيء مخطط").into()),
        None => cx.t("Enter does it", "Enter للتنفيذ").into(),
    };
    (icon, name, about)
}
/// These end everything that is open: asked once more.
pub fn needs_two(o: &Order) -> bool {
    o.at.is_none() && matches!(o.what, Do::Off | Do::Restart | Do::SignOut)
}

/// Text without colors, sizes and links. The clipboard holds only the words afterwards.
pub fn plain(cx: &mut Cx) {
    let Some(s) = input::clipboard() else { return cx.say(cx.t("No text was copied", "لا يوجد نص منسوخ").to_string()) };
    let w = wins::foreground();
    cx.work.run(move || dusk_platform::paste::into(w, &dusk_core::clips::plain(&s)), |_, _, _| {});
}
/// What was typed with the keyboard in the wrong language, and the keyboard afterwards in the right one.
pub fn twist(cx: &mut Cx) {
    use dusk_platform::paste::{Swap, swap};
    let (w, v) = (wins::foreground(), cx.layouts.clone());
    cx.work.run(
        move || {
            let to_arabic = std::cell::Cell::new(None);
            let r = swap(|s| {
                let (s, ar) = dusk_core::twist::turn(s)?;
                to_arabic.set(Some(ar));
                Some(s)
            });
            if let (Swap::Done, Some(ar)) = (r, to_arabic.get())
                && let Some(l) = v.iter().find(|l| l.id & 0x3ff == if ar { 1 } else { 9 })
            {
                input::set_layout(l.id, w);
            }
            r
        },
        |r, cx, _| {
            let (en, ar) = match r {
                Swap::Done => return,
                Swap::Nothing => ("Select the text first", "حدّد النص أولًا"),
                Swap::Full => ("The clipboard holds something that is no text and would be lost", "في الحافظة شيء غير نصي قد يضيع"),
                Swap::Console => ("Not in a console: Ctrl+C would stop what runs there", "ليس في موجه الأوامر: سيوقف Ctrl+C ما يعمل فيه"),
            };
            cx.say(cx.t(en, ar).to_string());
        },
    );
}

// ---------------------------------------------------------------- notices
pub struct Card {
    n: Notice,
}
impl Card {
    pub fn new(n: Notice) -> Card {
        Card { n }
    }
    pub fn size(n: &Notice) -> (f32, f32) {
        (400.0, if n.acts.is_empty() { 74.0 } else { 120.0 })
    }
}
impl View for Card {
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let (r, t) = (rect(PAD, PAD, ui.w - 2.0 * PAD, ui.h - 2.0 * PAD), ui.t.clone());
        ui.shadow(r, 20.0, 14.0, 0.42);
        ui.glass(r, 20.0, Glass::Float);
        ui.touch(id("card", 0), r, false);
        ui.circle(r.x + 37.0, r.y + 37.0, 19.0, t.accent.a(0.28));
        ui.icon(self.n.icon, r.x + 28.0, r.y + 37.0, 18.0, t.accent2);
        let w = r.w - 112.0;
        if self.n.about.is_empty() {
            ui.text(rect(r.x + 68.0, r.y + 14.0, w, 46.0), &self.n.title, t.strong());
        } else {
            ui.text(rect(r.x + 68.0, r.y + 15.0, w, 23.0), &self.n.title, t.strong());
            ui.text(rect(r.x + 68.0, r.y + 38.0, w, 21.0), &self.n.about, t.small());
        }
        let mut answer = None;
        if ui.icon_button(id("x", 0), rect(r.r() - 42.0, r.y + 12.0, 30.0, 30.0), "x", 14.0, "") {
            answer = Some(Act::Do(Job::Answered));
        }
        let mut x = r.r() - 16.0;
        for (i, (s, a, k)) in self.n.acts.iter().enumerate().rev() {
            let w = ui.button_width("", s);
            x -= w;
            if ui.button(id("act", i), rect(x, r.b() - 48.0, w, 34.0), "", s, *k) {
                answer = Some(a.clone());
            }
            x -= 9.0;
        }
        if let Some(a) = answer {
            cx.daily.notices.retain(|n| n.key != self.n.key);
            cx.act(a);
        }
    }
}

// ---------------------------------------------------------------- the panel
pub struct Panel {
    tab: usize,
    min: f32,
    q: Edit,
}
use dusk_core::edit::Edit;
impl Panel {
    pub fn new(cx: &Cx) -> Panel {
        let tab = match &cx.daily.timer {
            Some(t) if t.phase != Phase::Plain => 1,
            Some(_) => 0,
            None if cx.daily.watch.from.is_some() => 2,
            None => 3,
        };
        Panel { tab, min: 10.0, q: Edit::default() }
    }
}
pub const SIZE: (f32, f32) = (396.0, 420.0);
impl View for Panel {
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let t = ui.t.clone();
        let r = crate::panels::sheet(ui, cx, dusk_ui::theme::radius::PANEL, Glass::Panel);
        let c = r.inset(18.0, 0.0);
        let tabs = [cx.t("Timer", "مؤقت"), cx.t("Focus", "تركيز"), cx.t("Stopwatch", "إيقاف"), cx.t("Reminders", "تذكيرات")];
        ui.segments(id("tab", 0), rect(c.x, r.y + 16.0, c.w, 38.0), &tabs, false, &mut self.tab);
        let b = rect(c.x, r.y + 66.0, c.w, r.b() - r.y - 82.0);
        match self.tab {
            0 | 1 => self.timer(ui, cx, b, &t),
            2 => watch(ui, cx, b, &t),
            _ => self.reminders(ui, cx, b, &t),
        }
    }
}
fn big(ui: &mut Ui, r: Rect, s: &str) {
    let st = Style::new(64.0, ui.t.text).weight(420).tab().center();
    ui.text(rect(r.x, r.y + 34.0, r.w, 84.0), s, st);
}
/// Buttons side by side in the middle.
fn middle(ui: &mut Ui, r: Rect, y: f32, v: &[(&str, &str, Btn)]) -> Option<usize> {
    let w: Vec<f32> = v.iter().map(|b| ui.button_width(b.0, b.1)).collect();
    let mut x = r.cx() - (w.iter().sum::<f32>() + 10.0 * (v.len() as f32 - 1.0)) / 2.0;
    let mut hit = None;
    for (i, b) in v.iter().enumerate() {
        if ui.button(id("mid", i), rect(x, y, w[i], 38.0), b.0, b.1, b.2) {
            hit = Some(i);
        }
        x += w[i] + 10.0;
    }
    hit
}
impl Panel {
    fn timer(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect, t: &Theme) {
        let focus = self.tab == 1;
        if let Some(k) = cx.daily.timer.filter(|k| (k.phase != Phase::Plain) == focus) {
            let what = match k.phase {
                Phase::Plain => orders::span(k.total as i64, cx.ar()),
                Phase::Focus => cx.t("Focus", "تركيز").into(),
                Phase::Break => cx.t("Break", "استراحة").into(),
            };
            ui.text(rect(r.x, r.y + 14.0, r.w, 24.0), &what, t.small().center());
            big(ui, r, &digits(k.left()));
            ui.bar(rect(r.x + 30.0, r.y + 132.0, r.w - 60.0, 6.0), (1.0 - k.left() / k.total.max(1.0)) as f32, if k.phase == Phase::Break { t.ok } else { t.accent2 });
            let go = if k.paused.is_some() { ("play", cx.t("Continue", "متابعة")) } else { ("pause", cx.t("Pause", "إيقاف مؤقت")) };
            match middle(ui, r, r.y + 168.0, &[(go.0, go.1, Btn::Primary), ("circle-stop", cx.t("Stop", "إنهاء"), Btn::Glass)]) {
                Some(0) => cx.act(Act::Do(Job::TimerPause)),
                Some(_) => cx.act(Act::Do(Job::TimerStop)),
                None => {}
            }
            return;
        }
        if focus {
            let (a, b) = (cx.cfg.daily.focus_min, cx.cfg.daily.break_min);
            big(ui, r, &digits(a as f64 * 60.0));
            let s = if cx.ar() {
                format!("ثم استراحة {}", orders::span(b as i64 * 60, true))
            } else {
                format!("Then a break of {}", orders::span(b as i64 * 60, false))
            };
            ui.text(rect(r.x, r.y + 124.0, r.w, 24.0), &s, t.small().center());
            match middle(ui, r, r.y + 168.0, &[("play", cx.t("Start to focus", "بدء التركيز"), Btn::Primary), ("settings-2", cx.t("Lengths", "المدد"), Btn::Glass)])
            {
                Some(0) => cx.act(Act::Do(Job::Focus)),
                Some(_) => cx.act(Act::App("settings", "daily".into())),
                None => {}
            }
            return;
        }
        big(ui, r, &digits(self.min as f64 * 60.0));
        let step = |m: f32, up: bool| {
            let s = if m < 5.0 || (m == 5.0 && !up) { 1.0 } else { 5.0 };
            (m + if up { s } else { -s }).clamp(1.0, 720.0)
        };
        for (i, icon) in ["minus", "plus"].into_iter().enumerate() {
            if ui.icon_button(id("step", i), rect(if i == 0 { r.x + 4.0 } else { r.r() - 44.0 }, r.y + 58.0, 40.0, 40.0), icon, 19.0, "") {
                self.min = step(self.min, i == 1);
                ui.again();
            }
        }
        if ui.inp.wheel.1 != 0.0 {
            self.min = step(self.min, ui.inp.wheel.1 > 0.0);
            ui.again();
        }
        let w = (r.w - 4.0 * 8.0) / 5.0;
        for (i, m) in [3.0, 5.0, 15.0, 30.0, 60.0].into_iter().enumerate() {
            if ui.button(id("min", i), rect(r.x + i as f32 * (w + 8.0), r.y + 128.0, w, 34.0), "", &format!("{m:.0} {}", cx.t("min", "د")), Btn::Glass) {
                self.min = m;
                ui.again();
            }
        }
        if middle(ui, r, r.y + 184.0, &[("play", cx.t("Start", "ابدأ"), Btn::Primary)]).is_some() {
            cx.act(Act::Do(Job::Timer(self.min as f64 * 60.0)));
        }
        let tip = cx.t("Start understands it as well: “timer 10 minutes”.", "يفهمه حقل البحث أيضًا: «مؤقت 10 دقائق».");
        ui.text(rect(r.x, r.b() - 40.0, r.w, 24.0), tip, t.small().center());
    }
    fn reminders(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect, t: &Theme) {
        let e = ui.field(id("new", 0), rect(r.x, r.y, r.w, 38.0), "bell", &mut self.q, cx.t("Tomorrow at 5 meeting", "غدا الساعة 5 اجتماع"));
        let s = self.q.text().trim().to_string();
        let now = cx.sec();
        let clock = |cx: &Cx, at: Sec| cx.clock((at.rem_euclid(remind::DAY) / 60) as i32);
        let mut y = r.y + 46.0;
        if !s.is_empty() {
            // Both "remind me in an hour to call" and "in an hour call".
            let sun = cx.sun();
            let mut w = remind::read(&s, now, sun.as_ref());
            if !w.asked {
                w = remind::read(&format!("remind me {s}"), now, sun.as_ref());
            }
            let (c, say) = if w.ok {
                (
                    t.accent2,
                    format!("{} · {}", if w.text.is_empty() { cx.t("Reminder", "تذكير") } else { &w.text }, remind::say(w.at, w.rep, now, cx.ar(), &clock(cx, w.at))),
                )
            } else if w.no_town {
                (t.warn, cx.t("For that Dusk needs to know your town", "لهذا يحتاج Dusk إلى معرفة مدينتك").into())
            } else if w.past {
                (t.warn, cx.t("That is over already", "هذا الوقت مضى").into())
            } else {
                (t.text2, cx.t("When? “in an hour”, “friday at 8”, “after maghrib”", "متى؟ «بعد ساعة»، «الجمعة الساعة 8»، «بعد المغرب»").into())
            };
            ui.text(rect(r.x + 4.0, y, r.w - 8.0, 24.0), &say, t.small().color(c));
            y += 30.0;
            if e.enter && w.ok {
                cx.act(Act::Do(Job::Remind(w.at, w.rep, w.text)));
                self.q = Edit::default();
                ui.again();
            }
        }
        if ui.mem.focus.is_none() && s.is_empty() && !ui.inp.key(vk::TAB) {
            ui.focus(id("new", 0));
        }
        let list = cx.daily.list.0.clone();
        let view = rect(r.x - 6.0, y, r.w + 12.0, r.b() - y);
        if list.is_empty() {
            ui.icon_in("bell-off", rect(r.x, y + 50.0, r.w, 44.0), 30.0, t.text3);
            ui.text(rect(r.x, y + 100.0, r.w, 24.0), cx.t("Nothing to remember", "لا شيء للتذكّر"), t.small().center());
            return;
        }
        let sc = ui.scroll(id("list", 0), view, list.len() as f32 * 54.0);
        ui.clip(view);
        for (i, k) in list.iter().enumerate() {
            let b = rect(r.x, view.y + i as f32 * 54.0 - sc, r.w, 50.0);
            if !ui.visible(b) {
                continue;
            }
            ui.card(b);
            if ui.icon_button(id("ok", k.id as usize), rect(b.x + 6.0, b.y + 8.0, 34.0, 34.0), "circle", 17.0, cx.t("Done", "تم")) {
                cx.act(Act::Do(Job::Done(k.id)));
            }
            let late = k.due <= now;
            ui.text(rect(b.x + 46.0, b.y + 5.0, b.w - 90.0, 22.0), &k.text, t.body());
            let when = remind::say(k.due, k.rep, now, cx.ar(), &clock(cx, k.due));
            ui.text(rect(b.x + 46.0, b.y + 25.0, b.w - 90.0, 20.0), &when, t.small().color(if late { t.warn } else { t.text2 }));
            if ui.icon_button(id("del", k.id as usize), rect(b.r() - 40.0, b.y + 8.0, 34.0, 34.0), "trash-2", 15.0, cx.t("Delete", "حذف")) {
                cx.act(Act::Do(Job::Drop(k.id)));
            }
        }
        ui.unclip();
    }
}
fn watch(ui: &mut Ui, cx: &mut Cx, r: Rect, t: &Theme) {
    let (on, s) = (cx.daily.watch.from.is_some(), cx.daily.watch.sec());
    let fine = |s: f64| format!("{}.{:02}", digits(s.floor()), (s.fract() * 100.0) as u32);
    // The hundredths are only worth something once it stands still.
    big(ui, r, &if on || s == 0.0 { digits(s.floor()) } else { fine(s) });
    let go = if on { ("pause", cx.t("Stop", "إيقاف")) } else { ("play", cx.t("Start", "ابدأ")) };
    let other = if on { ("list", cx.t("Lap", "لفة")) } else { ("undo-2", cx.t("Reset", "تصفير")) };
    let mut v = vec![(go.0, go.1, Btn::Primary)];
    if s > 0.0 {
        v.push((other.0, other.1, Btn::Glass));
    }
    match middle(ui, r, r.y + 134.0, &v) {
        Some(0) => cx.act(Act::Do(Job::WatchGo)),
        Some(_) => cx.act(Act::Do(if on { Job::WatchLap } else { Job::WatchReset })),
        None => {}
    }
    let laps = cx.daily.watch.laps.clone();
    for (row, (i, l)) in laps.iter().enumerate().rev().take(4).enumerate() {
        let y = r.y + 190.0 + row as f32 * 32.0;
        let before = if i == 0 { 0.0 } else { laps[i - 1] };
        ui.text(rect(r.x + 20.0, y, 60.0, 28.0), &format!("{}", i + 1), t.small());
        ui.text(rect(r.x, y, r.w, 28.0), &fine(l - before), t.body().center().tab());
        ui.text(rect(r.x, y, r.w - 20.0, 28.0), &fine(*l), t.small().end().tab());
    }
}

/// Two dots in a corner of a display. The mouse resting there for a moment does something.
pub struct Corner(pub usize, Option<Instant>, bool);
impl Corner {
    pub fn new(i: usize) -> Corner {
        Corner(i, None, false)
    }
}
pub const CORNERS: [(&str, &str, &str); 9] = [
    ("", "Nothing", "لا شيء"),
    ("start", "Start", "ابدأ"),
    ("windows", "All windows", "كل النوافذ"),
    ("displays", "Displays", "الشاشات"),
    ("desktop", "Show the desktop", "إظهار سطح المكتب"),
    ("control", "Control center", "مركز التحكم"),
    ("clips", "Clipboard", "الحافظة"),
    ("timers", "Timers and reminders", "المؤقتات والتذكيرات"),
    ("lock", "Lock", "قفل"),
];
impl View for Corner {
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let r = rect(0.0, 0.0, ui.w, ui.h);
        ui.fill(r, 0.0, C::hex(0).a(0.012)); // without any color the mouse would fall through
        ui.touch(id("corner", 0), r, false);
        if !ui.inp.inside {
            (self.1, self.2) = (None, false);
            return;
        }
        if self.2 {
            return;
        }
        // Passing by does not count, and neither does dragging something past it.
        if self.1.get_or_insert_with(Instant::now).elapsed().as_millis() < 180 {
            return ui.again();
        }
        self.2 = true;
        if input::down_mouse() {
            return;
        }
        let k = cx.cfg.daily.corners[self.0].clone();
        cx.anchor = cx.my_rect.x;
        match k.as_str() {
            "desktop" => input::show_desktop(),
            "lock" => cx.act(Act::Power(Power::Lock)),
            k => {
                if let Some(c) = CORNERS.iter().find(|c| !c.0.is_empty() && c.0 == k) {
                    cx.act(Act::Toggle(c.0));
                }
            }
        }
    }
}
