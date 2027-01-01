//! Threads. The one that draws never waits: whatever reads a disk, the network or other programs runs here and sends
//! back what to do with the result.
use crate::daily::Isle;
use crate::shell::{Cx, Later, Slot};
use dusk_core::recorder::{Recorder, Sample};
use dusk_platform::hardware::Hardware;
use dusk_platform::processes::{Proc, Watch};
use dusk_platform::stats::{Meter, Stats};
use dusk_platform::{apps, files, hardware, input, media, net, stats, util::Com};
use dusk_ui::{Gfx, window};
use std::collections::VecDeque;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering::*};
use std::sync::mpsc::{Sender, channel};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

/// What the PC does now and did in the last minutes.
#[derive(Default)]
pub struct Live {
    pub hist: VecDeque<Stats>,
    pub now: Stats,
    pub procs: Vec<Proc>,
    pub hw: Option<Arc<Hardware>>,
    pub rec: Recorder,
    pub rec_from: Option<Instant>,
    /// Counts the readings.
    pub n: u64,
}
pub const HISTORY: usize = 300;
impl Live {
    pub fn series(&self, f: impl Fn(&Stats) -> f32) -> Vec<f32> {
        self.hist.iter().map(f).collect()
    }
}

/// Instead of a wish for the player: the volume was changed by somebody.
const HEARD: i32 = i32::MIN;
struct IconJob {
    key: String,
    target: String,
    size: i32,
    thumb: bool,
}
pub struct Worker {
    tx: Sender<Later>,
    host: isize,
    icons: Sender<IconJob>,
    media: Mutex<Option<Sender<i32>>>,
    clock: Instant,
    /// Milliseconds on `clock` until which somebody wants numbers.
    until: Arc<AtomicU64>,
    deep: Arc<AtomicU64>,
    every: Arc<AtomicU64>,
    running: Arc<AtomicBool>,
    slow: Arc<AtomicBool>,
}

impl Worker {
    pub fn new(tx: Sender<Later>, host: isize) -> Worker {
        let (icons, rx) = channel::<IconJob>();
        let rx = Arc::new(Mutex::new(rx));
        for _ in 0..2 {
            let (rx, tx) = (rx.clone(), tx.clone());
            std::thread::spawn(move || {
                let mut com = None;
                loop {
                    let Ok(j) = rx.lock().unwrap_or_else(|e| e.into_inner()).recv() else { return };
                    com.get_or_insert_with(Com::start);
                    if let Some(i) = apps::icon(&j.target, j.size, j.thumb).or_else(|| j.thumb.then(|| apps::picture(&j.target, j.size as u32, j.size as u32)).flatten())
                    {
                        let f: Later = Box::new(move |cx, g| {
                            g.put_image(&j.key, &i);
                            cx.asked.remove(&j.key);
                            cx.redraw.insert("all");
                        });
                        if tx.send(f).is_err() {
                            return;
                        }
                        window::wake(host);
                    }
                }
            });
        }
        Worker {
            tx,
            host,
            icons,
            media: Mutex::new(None),
            clock: Instant::now(),
            until: Default::default(),
            deep: Default::default(),
            every: Arc::new(AtomicU64::new(1000)),
            running: Default::default(),
            slow: Default::default(),
        }
    }
    /// `work` on a thread of its own, `then` back here.
    pub fn run<T: Send + 'static>(&self, work: impl FnOnce() -> T + Send + 'static, then: impl FnOnce(T, &mut Cx, &mut Gfx) + Send + 'static) {
        let (tx, host) = (self.tx.clone(), self.host);
        std::thread::spawn(move || {
            let _com = Com::start();
            let r = work();
            let _ = tx.send(Box::new(move |cx, g| then(r, cx, g)));
            window::wake(host);
        });
    }
    /// The result goes into the returned place, and the windows called `name` are drawn again.
    pub fn slot<T: Send + 'static>(&self, name: &'static str, work: impl FnOnce() -> T + Send + 'static) -> Slot<T> {
        let s: Slot<T> = Default::default();
        let o = s.clone();
        self.run(work, move |r, cx, _| {
            *o.lock().unwrap_or_else(|e| e.into_inner()) = Some(r);
            cx.redraw.insert(name);
        });
        s
    }
    /// A way to have windows drawn again from any thread.
    pub fn nudge(&self, name: &'static str) -> impl Fn() + Send + Sync + 'static {
        let (tx, host) = (Mutex::new(self.tx.clone()), self.host);
        move || {
            let _ = tx.lock().unwrap_or_else(|e| e.into_inner()).send(Box::new(move |cx, _| {
                cx.redraw.insert(name);
            }));
            window::wake(host);
        }
    }
    pub fn icon(&self, key: String, target: String, size: i32, thumb: bool) {
        let _ = self.icons.send(IconJob { key, target, size, thumb });
    }
    pub fn media(&self, what: i32) {
        if let Some(m) = &*self.media.lock().unwrap_or_else(|e| e.into_inner()) {
            let _ = m.send(what);
        }
    }
    /// Something fills the screen: everything that can wait does.
    pub fn slow(&self, on: bool) {
        self.slow.store(on, Relaxed);
    }

    /// Volume, network, battery, music, the weather. These change seldom, so a look now and then is enough.
    pub fn begin(&self) {
        let (tx, host, slow) = (self.tx.clone(), self.host, self.slow.clone());
        let (mtx, mrx) = channel::<i32>();
        let heard = mtx.clone();
        *self.media.lock().unwrap_or_else(|e| e.into_inner()) = Some(mtx);
        std::thread::spawn(move || {
            let _com = Com::start();
            let player = media::Player::new();
            let (mut last, mut cover, mut n) = (None, String::new(), 0u32);
            let mut _ear = None;
            loop {
                // Made anew now and then: another device may have become the chosen one.
                if n.is_multiple_of(10) {
                    let tell = Mutex::new(heard.clone());
                    _ear = media::Ear::new(move || {
                        let _ = tell.lock().unwrap_or_else(|e| e.into_inner()).send(HEARD);
                    });
                }
                let now = (media::volume(), media::microphone(), net::adapter(), dusk_platform::session::battery(), player.as_ref().and_then(|p| p.now()));
                let uses = dusk_platform::uses::now();
                let title = now.4.as_ref().map(|t| format!("{}{}", t.title, t.artist)).unwrap_or_default();
                let picture = if title != cover {
                    cover = title;
                    Some(player.as_ref().and_then(|p| p.cover()).and_then(|b| {
                        let f = std::env::temp_dir().join("dusk-cover.img");
                        std::fs::write(&f, b).ok()?;
                        let i = apps::picture(&f.to_string_lossy(), 128, 128);
                        let _ = std::fs::remove_file(f);
                        i
                    }))
                } else {
                    None
                };
                if last.as_ref() != Some(&(now.clone(), uses.clone())) || picture.is_some() {
                    last = Some((now.clone(), uses.clone()));
                    let f: Later = Box::new(move |cx, g| {
                        cx.sounds(now.0, now.1);
                        if let (Some(a), Some(b)) = (&cx.track, &now.4)
                            && a.title != b.title
                            && b.playing
                        {
                            cx.isle(Isle::Track(if b.artist.is_empty() { b.title.clone() } else { format!("{} — {}", b.title, b.artist) }));
                        }
                        (cx.net, cx.battery, cx.track, cx.daily.uses) = (now.2, now.3, now.4, uses);
                        match picture {
                            Some(Some(i)) => g.put_image("cover", &i),
                            Some(None) => g.forget_image("cover"),
                            None => {}
                        }
                        cx.redraw.extend(["bar", "control", "desk"]);
                    });
                    if tx.send(f).is_err() {
                        return;
                    }
                    window::wake(host);
                }
                if n.is_multiple_of(600) {
                    let _ = tx.send(Box::new(|cx, _| cx.fetch_weather()));
                    let _ = tx.send(Box::new(|cx, _| cx.fetch_apps()));
                    let _ = tx.send(Box::new(|cx, _| cx.fetch_rates()));
                    let _ = tx.send(Box::new(|cx, _| cx.fetch_cities()));
                    window::wake(host);
                }
                if n.is_multiple_of(100) {
                    let _ = tx.send(Box::new(|cx, _| cx.look_for_newcomers()));
                    window::wake(host);
                }
                n += 1;
                let until = Instant::now() + Duration::from_secs(if slow.load(Relaxed) { 15 } else { 3 });
                while let Ok(d) = mrx.recv_timeout(until.saturating_duration_since(Instant::now())) {
                    if d == HEARD {
                        // Many at once while somebody turns the wheel.
                        std::thread::sleep(Duration::from_millis(25));
                        let next = std::iter::from_fn(|| mrx.try_recv().ok()).find(|d| *d != HEARD);
                        let (v, m) = (media::volume(), media::microphone());
                        if let Some((l, _)) = &mut last {
                            (l.0, l.1) = (v, m);
                        }
                        let _ = tx.send(Box::new(move |cx, _| cx.sounds(v, m)));
                        window::wake(host);
                        if let (Some(d), Some(p)) = (next, &player) {
                            p.go(d);
                        }
                        continue;
                    }
                    if let Some(p) = &player {
                        p.go(d);
                        std::thread::sleep(Duration::from_millis(250));
                    }
                    break;
                }
            }
        });
    }

    /// Numbers are only measured while somebody looks: every view that shows them says so each time it is drawn.
    pub fn want(&self, every_ms: u32, processes: bool) {
        let now = self.clock.elapsed().as_millis() as u64;
        self.every.store(every_ms as u64, Relaxed);
        self.until.store(now + 4000 + every_ms as u64, Relaxed);
        if processes {
            self.deep.store(now + 4000 + every_ms as u64, Relaxed);
        }
        if self.running.swap(true, SeqCst) {
            return;
        }
        let (tx, host, clock, until, deep, every, running) =
            (self.tx.clone(), self.host, self.clock, self.until.clone(), self.deep.clone(), self.every.clone(), self.running.clone());
        std::thread::spawn(move || {
            let _com = Com::start();
            let hw = Arc::new(hardware::read());
            let _ = tx.send(Box::new(move |cx, _| cx.live.hw = Some(hw)));
            let mut meter = Meter::new(true);
            let mut watch = Watch::default();
            std::thread::sleep(Duration::from_millis(250));
            loop {
                let t = clock.elapsed().as_millis() as u64;
                if t > until.load(Relaxed) {
                    running.store(false, SeqCst);
                    return;
                }
                let s = meter.read();
                let p = (t < deep.load(Relaxed)).then(|| watch.read());
                let f: Later = Box::new(move |cx, _| cx.measured(s, p));
                if tx.send(f).is_err() {
                    return;
                }
                window::wake(host);
                let spent = clock.elapsed().as_millis() as u64 - t;
                std::thread::sleep(Duration::from_millis(every.load(Relaxed).saturating_sub(spent).max(60)));
            }
        });
    }
}

impl Cx {
    /// Of the speakers and the microphone, whoever changed them.
    fn sounds(&mut self, v: Option<media::Volume>, m: Option<media::Volume>) {
        let pc = |v: &media::Volume| ((v.level * 100.0).round(), v.mute);
        if let (Some(a), Some(b)) = (&self.volume, &v)
            && pc(a) != pc(b)
        {
            self.isle(Isle::Volume(b.level, b.mute));
        }
        if let (Some(a), Some(b)) = (&self.mic, &m)
            && a.mute != b.mute
        {
            self.isle(Isle::Mic(b.mute));
        }
        if (self.volume, self.mic) != (v, m) {
            (self.volume, self.mic) = (v, m);
            self.redraw.extend(["bar", "control"]);
        }
    }
    fn measured(&mut self, s: Stats, p: Option<Vec<Proc>>) {
        let l = &mut self.live;
        if l.hist.len() >= HISTORY {
            l.hist.pop_front();
        }
        l.now = s.clone();
        l.n += 1;
        if let Some(p) = p {
            l.procs = p;
        }
        if let (true, Some(t)) = (l.rec.running, l.rec_from) {
            let n = l.procs.iter().max_by(|a, b| a.cpu.unwrap_or(0.0).total_cmp(&b.cpu.unwrap_or(0.0))).map(|p| p.name.clone()).unwrap_or_default();
            let at = Sample {
                at: t.elapsed().as_secs_f32(),
                cpu: s.cpu,
                mem: 100.0 * s.mem_used as f32 / s.mem_total.max(1) as f32,
                gpu: s.gpu,
                disk: s.disk,
                down: s.down,
                up: s.up,
                gpu_temp: s.nv.and_then(|n| n.temp).map(|t| t as f32),
                gpu_watt: s.nv.and_then(|n| n.watt),
            };
            l.rec.push(at, dusk_core::text::duration(self.now.sec as u64), &n);
        }
        l.hist.push_back(s);
        // Long enough to be no accident, and told once in ten minutes.
        let high = |f: &dyn Fn(&Stats) -> f32| l.hist.len() >= 30 && l.hist.iter().rev().take(30).all(|s| f(s) > 90.0);
        let what = if high(&|s| s.cpu) {
            Some(("The processor has been busy for a while", "المعالج مشغول منذ مدة"))
        } else if high(&|s| 100.0 * s.mem_used as f32 / s.mem_total.max(1) as f32) {
            Some(("Almost all memory is in use", "الذاكرة ممتلئة تقريبًا"))
        } else {
            None
        };
        if let Some((en, ar)) = what
            && self.cfg.tasks.alerts
            && !self.cfg.quiet
            && self.alerted.is_none_or(|t| t.elapsed().as_secs() > 600)
        {
            self.alerted = Some(Instant::now());
            self.say(self.t(en, ar).to_string());
        }
        self.redraw.extend(["tasks", "control", "desk"]);
    }
    pub fn fetch_weather(&mut self) {
        let Some(p) = self.place().cloned().filter(|_| self.cfg.weather.on) else {
            self.weather = None;
            return;
        };
        let u = dusk_core::weather::url(&p, self.cfg.weather.fahrenheit);
        self.work.run(
            move || net::get(&u).and_then(|s| dusk_core::weather::parse(&s)),
            |w, cx, _| {
                if w.is_some() {
                    cx.weather = w;
                    cx.redraw.extend(["desk", "bar"]);
                }
            },
        );
    }
    pub fn fetch_apps(&mut self) {
        self.work.run(
            || (apps::installed(), apps::recent(12), stats::drives(), input::layouts()),
            |(a, r, d, l), cx, _| {
                (cx.apps, cx.recent, cx.drives, cx.layouts) = (Arc::new(a), Arc::new(r), Arc::new(d), l);
                cx.redraw.extend(["start", "files", "settings"]);
            },
        );
    }
    pub fn fetch_recent(&mut self) {
        self.work.run(
            || (apps::recent(12), files::bin_count()),
            |(r, _), cx, _| {
                cx.recent = Arc::new(r);
                cx.redraw.extend(["start", "files"]);
            },
        );
    }
}
