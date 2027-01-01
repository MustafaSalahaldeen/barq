//! Draws a screen into a PNG without showing anything, for comparing with the designs. Only built with `--features shots`.
//! `--shot out.png WxH [dpi=1.25] [ar] [light] [config=file.toml] [wait=ms] [open=panel] [app=name:arg] [do=steps]`
//! Steps, separated by `;`: `click x,y` `right x,y` `move x,y` `type words` `key code` `copy text` `volume 0.5` `wait ms`, in units of the design.
use crate::shell::Shell;
use dusk_core::config::{Config, Mode};
use dusk_core::geom::PxRect;
use dusk_platform::{apps, screens::Screen};
use dusk_ui::ui::Key;
use dusk_ui::window::{self, Ev, Kind};
use std::path::Path;
use std::time::{Duration, Instant};

pub fn run(a: &[String]) {
    let get = |k: &str| a.iter().find_map(|x| x.strip_prefix(k)).map(str::to_string);
    let (w, h) = a.get(1).and_then(|s| s.split_once('x')).and_then(|(w, h)| Some((w.parse().ok()?, h.parse().ok()?))).unwrap_or((1600, 900));
    let mut cfg = get("config=").and_then(|f| std::fs::read_to_string(f).ok()).and_then(|s| Config::from_toml(&s)).unwrap_or_default();
    cfg.general.arabic |= a.iter().any(|x| x == "ar");
    if a.iter().any(|x| x == "light") {
        cfg.appearance.mode = Mode::Light;
    }
    let dpi = get("dpi=").and_then(|s| s.parse().ok()).unwrap_or(1.0);
    let s = |i: isize, full: PxRect, primary| Screen {
        handle: i,
        id: format!("shot{i}"),
        device: format!("DISPLAY{i}"),
        name: "Display".into(),
        full,
        work: PxRect::new(full.x, full.y + 64, full.w, full.h - 64),
        dpi,
        hz: 60,
        primary,
    };
    let mut list = vec![s(1, PxRect::new(0, 0, w, h), true)];
    if a.iter().any(|x| x == "three") {
        list.insert(0, s(2, PxRect::new(-1080, -240, 1080, 1920), false));
        list.push(s(3, PxRect::new(w, -240, 1080, 1920), false));
    }
    let mut sh = match Shell::new(Some((cfg, list))) {
        Ok(s) => s,
        Err(e) => return println!("{e}"),
    };
    sh.cx.user = dusk_platform::session::user();
    sh.cx.layouts = dusk_platform::input::layouts();
    sh.cx.layout = sh.cx.layouts.first().cloned().unwrap_or_default();
    sh.cx.work.begin();
    sh.cx.load_daily(None);
    sh.cx.anchor = get("anchor=").and_then(|s| s.parse().ok()).unwrap_or(w * 9 / 10);
    sh.cx.my_screen = 1;
    sh.build();
    settle(&mut sh, 900);
    for x in a {
        if let Some(n) = x.strip_prefix("open=") {
            let n: &'static str = Box::leak(n.to_string().into_boxed_str());
            sh.toggle(n);
        }
        if let Some(n) = x.strip_prefix("app=") {
            let (n, arg) = n.split_once(':').unwrap_or((n, ""));
            sh.app(Box::leak(n.to_string().into_boxed_str()), arg);
        }
    }
    settle(&mut sh, get("wait=").and_then(|s| s.parse().ok()).unwrap_or(500));
    for step in get("do=").unwrap_or_default().split(';') {
        let (c, arg) = step.trim().split_once(' ').unwrap_or((step.trim(), ""));
        let at = || arg.split_once(',').and_then(|(x, y)| Some((x.trim().parse::<f32>().ok()?, y.trim().parse::<f32>().ok()?))).unwrap_or((0.0, 0.0));
        let k = sh.surfs.first().map_or(1.0, |s| s.scale);
        let send = |sh: &mut Shell, v: &[fn(i32, i32) -> Ev]| {
            let p = ((at().0 * k) as i32, (at().1 * k) as i32);
            let kind = |k| [Kind::App, Kind::Popup].iter().position(|x| *x == k).unwrap_or(0);
            let mut best: Option<usize> = None;
            for (i, s) in sh.surfs.iter().enumerate() {
                let r = s.win.rect;
                if r.has(p.0, p.1)
                    && (s.win.kind != Kind::Shell && s.win.kind != Kind::Desk || best.is_none())
                    && best.is_none_or(|b| kind(sh.surfs[b].win.kind) <= kind(s.win.kind))
                {
                    best = Some(i);
                }
            }
            if let Some(i) = best {
                let r = sh.surfs[i].win.rect;
                for e in v {
                    sh.event(i, e(p.0 - r.x, p.1 - r.y));
                }
            }
        };
        match c {
            "click" => send(&mut sh, &[Ev::Move, Ev::Down, Ev::Up]),
            "double" => send(&mut sh, &[Ev::Move, Ev::Down, Ev::Up, Ev::Double]),
            "down" => send(&mut sh, &[Ev::Move, Ev::Down]),
            "up" => send(&mut sh, &[Ev::Move, Ev::Up]),
            "move" => send(&mut sh, &[Ev::Move]),
            "right" => send(&mut sh, &[Ev::Move, Ev::Right]),
            "wheel" => {
                let i = sh.surfs.len() - 1;
                sh.event(i, Ev::Wheel(0.0, arg.parse().unwrap_or(-1.0)));
            }
            "type" => {
                let i = sh.surfs.len() - 1;
                arg.chars().for_each(|c| sh.event(i, Ev::Char(c)));
            }
            "key" => {
                let i = sh.surfs.len() - 1;
                let ctrl = arg.starts_with('^');
                sh.event(i, Ev::Key(Key { vk: arg.trim_start_matches('^').parse().unwrap_or(0), ctrl, ..Default::default() }));
            }
            "copy" => drop(sh.cx.daily.clips.add(arg.replace('|', "\n"), 25)),
            "volume" => sh.cx.isle(crate::daily::Isle::Volume(arg.parse().unwrap_or(0.5), false)),
            "wait" => settle(&mut sh, arg.parse().unwrap_or(300)),
            _ => continue,
        }
        settle(&mut sh, 350);
    }
    // ---- everything on top of each other
    let (x0, y0) = if get("crop=").is_some() {
        (0, 0)
    } else {
        (sh.cx.screens.iter().map(|s| s.full.x).min().unwrap_or(0), sh.cx.screens.iter().map(|s| s.full.y).min().unwrap_or(0))
    };
    let (x1, y1) = (sh.cx.screens.iter().map(|s| s.full.r()).max().unwrap_or(w), sh.cx.screens.iter().map(|s| s.full.b()).max().unwrap_or(h));
    let (tw, th) = ((x1 - x0) as usize, (y1 - y0) as usize);
    let mut out = vec![0xFF000000u32; tw * th];
    for s in &sh.cx.screens {
        let p = dusk_core::scene::dusk(s.full.w as usize, s.full.h as usize);
        for y in 0..s.full.h as usize {
            let at = ((s.full.y - y0) as usize + y) * tw + (s.full.x - x0) as usize;
            out[at..at + s.full.w as usize].copy_from_slice(&p[y * s.full.w as usize..][..s.full.w as usize]);
        }
    }
    for kind in [Kind::Desk, Kind::App, Kind::Shell, Kind::Popup, Kind::Overlay] {
        for s in sh.surfs.iter().filter(|s| s.win.kind == kind) {
            let (r, p) = (s.win.rect, s.win.pixels());
            for y in 0..r.h {
                for x in 0..r.w {
                    let (tx, ty) = (r.x + x - x0, r.y + y - y0);
                    if tx < 0 || ty < 0 || tx >= tw as i32 || ty >= th as i32 {
                        continue;
                    }
                    let (c, d) = (p[(y * r.w + x) as usize], &mut out[ty as usize * tw + tx as usize]);
                    let a = 255 - (c >> 24);
                    let f = |n: u32| (((c >> n) & 255) + (((*d >> n) & 255) * a + 127) / 255).min(255) << n;
                    *d = 0xFF000000 | f(16) | f(8) | f(0);
                }
            }
        }
    }
    let i = apps::Image { w: tw as u32, h: th as u32, px: out };
    match apps::save_png(Path::new(&a[0]), &i) {
        Ok(()) => println!("{}", a[0]),
        Err(e) => println!("{e}"),
    }
}
fn settle(s: &mut Shell, ms: u64) {
    let t = Instant::now();
    loop {
        s.pump();
        s.cx.refresh_time();
        crate::daily::second(&mut s.cx);
        crate::faith::second(&mut s.cx);
        let busy = s.frame();
        window::wait(false);
        if (t.elapsed() > Duration::from_millis(ms) && !busy) || t.elapsed() > Duration::from_millis(ms + 3000) {
            return;
        }
        std::thread::sleep(Duration::from_millis(8));
    }
}
