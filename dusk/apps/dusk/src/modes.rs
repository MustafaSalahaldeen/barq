//! Modes and the night light: one click changes sound, wallpaper, look and quiet and opens programs at their places;
//! another click brings it back. What can block runs on a thread of its own.
use crate::shell::{Act, Cx};
use dusk_core::config::{Mode, ModeApp, ModeSet, Spot};
use dusk_core::geom::PxRect;
use dusk_core::modes::{self, Bits};
use dusk_core::night;
use dusk_platform::screens::{self, Screen};
use dusk_platform::wins::{self, Win};
use dusk_platform::{apps, gamma, media};
use std::collections::HashMap;
use std::time::{Duration, Instant};

pub const ICONS: [&str; 12] = ["briefcase", "book-open", "gamepad-2", "house", "code", "music", "film", "palette", "user", "star", "moon", "coffee"];

/// A window that stood somewhere else before the mode came.
#[derive(Clone)]
struct Before {
    hwnd: isize,
    path: String,
    rect: PxRect,
    max: bool,
    min: bool,
}
#[derive(Default)]
pub struct State {
    busy: bool,
    moved: Vec<Before>,
    /// Places that wait for the window of a program that is just starting.
    waiting: Vec<(String, Spot)>,
    /// Windows that were there before, or have their place.
    known: Vec<isize>,
    seen: HashMap<isize, Instant>,
    until: Option<Instant>,
    /// The night light as somebody has just switched it, until the evening or the morning changes it anyway.
    hand: Option<bool>,
    hours: bool,
    trial: Option<Instant>,
    lit: f32,
    told: Option<Instant>,
    /// Whether any display obeys; not known before the first try.
    pub able: Option<bool>,
}

impl State {
    /// The hours count again, not the hand.
    pub fn free(&mut self) {
        self.hand = None;
    }
}
// ---------------------------------------------------------------- night light
/// From when to when, in minutes after midnight.
pub fn hours(cx: &Cx) -> (i32, i32) {
    let n = &cx.cfg.night;
    match cx.sun().filter(|_| n.sun) {
        Some(s) => (s[4], s[0]),
        None => (n.from, n.to),
    }
}
pub fn lit(cx: &Cx) -> bool {
    cx.modes.able != Some(false) && cx.modes.hand.unwrap_or(cx.cfg.night.on && by_hours(cx) > 0.0)
}
fn by_hours(cx: &Cx) -> f32 {
    let (a, b) = hours(cx);
    night::level(cx.now.sec as f32 / 60.0, a, b, cx.cfg.night.slow as f32)
}
/// For five seconds as it will be, to choose the strength by.
pub fn trial(cx: &mut Cx) {
    cx.modes.trial = Some(Instant::now());
    second(cx);
}
pub fn by_hand(cx: &mut Cx, on: bool) {
    cx.modes.hand = Some(on);
    cx.modes.able = None; // perhaps another display obeys by now
    cx.modes.trial = None;
    cx.redraw.extend(["control", "settings"]);
    second(cx);
}
fn night(cx: &mut Cx) {
    let h = by_hours(cx);
    if (h > 0.0) != std::mem::replace(&mut cx.modes.hours, h > 0.0) {
        cx.redraw.extend(["control", "settings"]);
        if cx.cfg.night.on {
            cx.modes.hand = None;
        }
    }
    let n = &cx.cfg.night;
    let trial = cx.modes.trial.is_some_and(|t| t.elapsed().as_secs() < 5);
    let game = cx.gaming && n.games;
    let want = match cx.modes.hand {
        _ if trial => n.warm,
        _ if game => 0.0,
        Some(on) => n.warm * on as u8 as f32,
        None if n.on => n.warm * h,
        None => 0.0,
    };
    let s = &cx.modes;
    let same = (want - s.lit).abs() < 0.004 && (want == 0.0) == (s.lit == 0.0);
    // Now and then once more: a new display, or somebody else has put the colors back.
    if cx.hands_off || same && (want == 0.0 || s.told.is_some_and(|t| t.elapsed().as_secs() < 30)) {
        return;
    }
    (cx.modes.lit, cx.modes.told) = (want, Some(Instant::now()));
    let all = cx.screens.clone();
    cx.work.run(
        move || gamma::to(want, game, &all),
        |n, cx, _| {
            let Some(n) = n else { return };
            if cx.modes.able != Some(n > 0) {
                cx.modes.able = Some(n > 0);
                cx.redraw.insert("settings");
                if n == 0 {
                    cx.say(cx.t("No display here lets programs warm its colors", "لا تسمح أي شاشة هنا بتدفئة ألوانها من البرامج").to_string());
                }
            }
        },
    );
}
/// Once a second, also during a game: it gets its real colors.
pub fn second(cx: &mut Cx) {
    night(cx);
    if !cx.gaming {
        arrivals(cx);
    }
}

// ---------------------------------------------------------------- modes
pub fn set<'a>(cx: &'a Cx, id: &str) -> Option<&'a ModeSet> {
    cx.cfg.modes.list.iter().find(|m| m.id == id)
}
pub fn about(cx: &Cx, m: &ModeSet) -> String {
    let mut v: Vec<String> = vec![];
    match &m.apps[..] {
        [] => {}
        [a] => v.push(a.name.clone()),
        a if cx.ar() => v.push(format!("{} برامج", a.len())),
        a => v.push(format!("{} programs", a.len())),
    }
    if !m.wall.is_empty() {
        v.push(cx.t("wallpaper", "خلفية").into());
    }
    if m.volume >= 0 {
        v.push(format!("{} {}%", cx.t("volume", "الصوت"), m.volume));
    }
    match m.look.as_str() {
        "dark" => v.push(cx.t("dark", "داكن").into()),
        "light" => v.push(cx.t("light", "فاتح").into()),
        _ => {}
    }
    if m.quiet {
        v.push(cx.t("quiet", "هدوء").into());
    }
    v.join(" · ")
}
/// The same one again: back to how it was. One for which nothing is chosen yet opens its settings.
pub fn toggle(cx: &mut Cx, id: &str) {
    let Some(m) = set(cx, id) else { return };
    if cx.cfg.modes.now == id {
        go(cx, "");
    } else if about(cx, m).is_empty() {
        cx.act(Act::App("settings", format!("modes:{id}")));
    } else {
        go(cx, id);
    }
}
fn look_name(m: Mode) -> &'static str {
    match m {
        Mode::Dark => "dark",
        Mode::Light => "light",
        Mode::System => "system",
    }
}
type Found = (Option<(String, f32)>, Option<Vec<(String, String)>>);

/// An empty name: back to how it was.
pub fn go(cx: &mut Cx, id: &str) {
    if id.is_empty() && cx.cfg.modes.now.is_empty() && cx.cfg.modes.was.is_empty() {
        return cx.say(cx.t("No mode is on", "لا يوجد وضع مفعّل").to_string());
    }
    if cx.hands_off {
        cx.cfg.modes.now = id.into();
        cx.redraw.extend(["control", "settings"]);
        return;
    }
    if std::mem::replace(&mut cx.modes.busy, true) {
        return;
    }
    let (id, all) = (id.to_string(), cx.screens.clone());
    cx.work.run(move || -> Found { (media::speakers(), screens::wallpapers(&all)) }, move |f, cx, _| change(cx, &id, f));
}
fn change(cx: &mut Cx, id: &str, (sound, walls): Found) {
    cx.modes.busy = false;
    let m = set(cx, id).cloned().unwrap_or_default();
    let here: Vec<String> = cx.screens.iter().map(|s| s.id.clone()).collect();
    let no_file = !m.wall.is_empty() && !std::path::Path::new(&m.wall).is_file();
    let no_wall = !m.wall.is_empty() && walls.is_none() && !cx.cfg.modes.was.keys().any(|k| k.starts_with("wall:"));
    let mut want = modes::wants(&m, sound.as_ref().map(|s| s.0.as_str()), &here);
    if no_file || no_wall {
        want.retain(|k, _| !k.starts_with("wall:"));
    }
    let before = cx.cfg.modes.clone();
    let now = |k: &str| match k {
        "quiet" => Some((cx.cfg.quiet as u8).to_string()),
        "look" => Some(look_name(cx.cfg.appearance.mode).into()),
        _ if k.starts_with("vol:") => sound.as_ref().map(|s| format!("{:.2}", s.1)),
        _ => walls.as_ref()?.iter().find(|w| k.strip_prefix("wall:") == Some(&w.0)).map(|w| w.1.clone()),
    };
    let mut was: Bits = cx.cfg.modes.was.clone();
    let mut todo = modes::plan(&want, &mut was, now);
    // A display that is not there now gets its picture back once it is.
    let gone: Vec<String> = todo.keys().filter(|k| k.strip_prefix("wall:").is_some_and(|s| !here.iter().any(|h| h == s))).cloned().collect();
    for k in gone {
        if let Some(v) = todo.remove(&k) {
            was.insert(k, v);
        }
    }
    // First written down, then changed.
    (cx.cfg.modes.was, cx.cfg.modes.now) = (was, m.id.clone());
    let (quiet, look) = (cx.cfg.quiet, cx.cfg.appearance.mode);
    if let Some(v) = todo.remove("quiet") {
        cx.cfg.quiet = v == "1";
    }
    let new_look = todo.remove("look");
    if let Some(v) = &new_look {
        cx.cfg.appearance.mode = match v.as_str() {
            "light" => Mode::Light,
            "system" => Mode::System,
            _ => Mode::Dark,
        };
    }
    if let Err(e) = cx.cfg.save(&cx.file) {
        (cx.cfg.modes, cx.cfg.quiet, cx.cfg.appearance.mode) = (before, quiet, look);
        return cx.say(e);
    }
    if new_look.is_some() {
        cx.act(Act::Relook);
    }
    if !todo.is_empty() {
        cx.work.run(
            move || {
                todo.iter()
                    .filter(|(k, v)| match k.split_once(':') {
                        Some(("vol", d)) => media::set_volume_of(d, v.parse().unwrap_or(0.5)).is_err(),
                        Some(("wall", s)) => screens::set_wallpaper_of(s, v).is_err(),
                        _ => false,
                    })
                    .count()
            },
            |bad, cx, _| {
                if bad > 0 {
                    cx.say(cx.t("Windows did not take all of it", "لم يقبل ويندوز كل التغييرات").to_string());
                }
            },
        );
    }
    programs(cx, &m);
    let text = if id.is_empty() {
        cx.t("Back to how it was. Your programs stay open.", "عاد كل شيء كما كان. تبقى برامجك مفتوحة.").to_string()
    } else if no_file {
        format!("{} · {}", modes::name(&m, cx.ar()), cx.t("its picture is not there any more", "صورته لم تعد موجودة"))
    } else if no_wall {
        // Nobody could bring a slideshow or Spotlight back.
        format!("{} · {}", modes::name(&m, cx.ar()), cx.t("the wallpaper stays: Windows is not set to one picture", "بقيت الخلفية: ويندوز ليس مضبوطًا على صورة واحدة"))
    } else {
        format!("{} · {}", modes::name(&m, cx.ar()), about(cx, &m))
    };
    cx.say(text);
    cx.redraw.extend(["control", "settings", "bar"]);
}
fn same(a: &str, b: &str) -> bool {
    !a.is_empty() && a.eq_ignore_ascii_case(b)
}
/// Opens what is missing and puts everything where it belongs. What only the mode before had moved goes back.
fn programs(cx: &mut Cx, m: &ModeSet) {
    let place = cx.cfg.modes.place;
    let was = std::mem::take(&mut cx.modes.moved);
    let mut to: Vec<(isize, PxRect, bool, bool)> = vec![];
    let (mut start, mut waiting) = (vec![], vec![]);
    for a in &m.apps {
        let open: Vec<&Win> = cx.wins.iter().filter(|w| same(&w.path, &a.path)).collect();
        if open.is_empty() {
            start.push(a.clone());
            waiting.extend(a.spots.iter().filter(|_| place).map(|s| (a.path.clone(), s.clone())));
        }
        for (w, s) in open.into_iter().zip(&a.spots).filter(|_| place) {
            let old = was.iter().find(|b| b.hwnd == w.hwnd).cloned();
            cx.modes.moved.push(old.unwrap_or(Before { hwnd: w.hwnd, path: w.path.clone(), rect: w.rect, max: w.maximized, min: w.minimized }));
            to.push((w.hwnd, spot(cx, s), s.max, false));
        }
    }
    for b in was {
        if !cx.modes.moved.iter().any(|x| x.hwnd == b.hwnd) && cx.wins.iter().any(|w| w.hwnd == b.hwnd && same(&w.path, &b.path)) {
            to.push((b.hwnd, b.rect, b.max, b.min));
        }
    }
    cx.modes.known = cx.wins.iter().map(|w| w.hwnd).collect();
    cx.modes.until = (!waiting.is_empty()).then(|| Instant::now() + Duration::from_secs(90));
    cx.modes.waiting = waiting;
    cx.modes.seen.clear();
    put(cx, to);
    if !start.is_empty() {
        cx.work.run(
            move || {
                let mut bad = vec![];
                for a in start {
                    let t = if a.target.is_empty() { &a.path } else { &a.target };
                    if !apps::open_with(t, &a.args, "") {
                        bad.push(a.name);
                    }
                    std::thread::sleep(Duration::from_millis(450)); // not all at once
                }
                bad
            },
            |bad, cx, _| {
                if !bad.is_empty() {
                    cx.say(format!("{}: {}", cx.t("It could not be opened", "تعذّر الفتح"), bad.join(", ")));
                }
            },
        );
    }
}
fn spot(cx: &Cx, s: &Spot) -> PxRect {
    let on: &Screen = cx.screens.iter().find(|x| x.id == s.display).unwrap_or(cx.screen(0));
    modes::unshare(s.at, on.work)
}
/// Another program may answer slowly, so this is no work for the thread that draws.
fn put(cx: &Cx, v: Vec<(isize, PxRect, bool, bool)>) {
    if v.is_empty() {
        return;
    }
    cx.work.run(
        move || {
            for (w, r, max, min) in v {
                if r.x > -30000 {
                    wins::place(w, r);
                }
                if max {
                    wins::maximize(w, true);
                }
                if min {
                    wins::minimize(w);
                }
            }
        },
        |_, _, _| {},
    );
}
/// Windows of programs that were just started. A first small one ("loading") has a moment to give way to the real one,
/// a longer one if it has a fixed size, as such pictures have.
fn arrivals(cx: &mut Cx) {
    let Some(until) = cx.modes.until else { return };
    if Instant::now() > until || cx.modes.waiting.is_empty() {
        (cx.modes.until, cx.modes.waiting) = (None, vec![]);
        return;
    }
    let mut to = vec![];
    for w in cx.wins.clone() {
        let s = &mut cx.modes;
        if s.known.contains(&w.hwnd) || w.minimized {
            continue;
        }
        let Some(i) = s.waiting.iter().position(|(p, _)| same(p, &w.path)) else { continue };
        if s.seen.entry(w.hwnd).or_insert_with(Instant::now).elapsed().as_millis() < if wins::resizable(w.hwnd) { 1500 } else { 4000 } {
            continue;
        }
        let (_, at) = s.waiting.remove(i);
        s.known.push(w.hwnd);
        to.push((w.hwnd, spot(cx, &at), at.max, false));
    }
    put(cx, to);
}
/// What is open now, with its places, for the settings of a mode.
pub fn open_now(cx: &mut Cx) -> Vec<ModeApp> {
    let mut v: Vec<ModeApp> = vec![];
    for w in cx.wins.clone() {
        if w.path.is_empty() || w.path.starts_with("dusk:") {
            continue;
        }
        let s = cx.screen(w.screen);
        let spot = Spot { display: s.id.clone(), at: modes::share(w.rect, s.work), max: w.maximized };
        let spot = (!w.minimized).then_some(spot);
        if let Some(a) = v.iter_mut().find(|a| same(&a.path, &w.path)) {
            a.spots.extend(spot);
            continue;
        }
        let name = cx.name_of(&w);
        let mut target = String::new();
        if w.path.to_lowercase().contains(r"\windowsapps\") {
            // Apps from the Store do not start from their file.
            match cx.apps.iter().find(|a| a.name.eq_ignore_ascii_case(&name) || a.name.eq_ignore_ascii_case(&w.title)) {
                Some(a) => target = a.target.clone(),
                None => continue,
            }
        }
        v.push(ModeApp { name, path: w.path, target, args: String::new(), spots: spot.into_iter().collect() });
    }
    v
}
/// The displays have changed: what was left over for one of them may be possible now.
pub fn displays(cx: &mut Cx) {
    let left = cx.cfg.modes.now.is_empty() && cx.cfg.modes.was.keys().any(|k| cx.screens.iter().any(|s| k.strip_prefix("wall:") == Some(&s.id)));
    if left && !cx.hands_off {
        go(cx, "");
    }
}
