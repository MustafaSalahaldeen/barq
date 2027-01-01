//! The dock: what is pinned, what runs, and the Recycle Bin. Icons grow towards the mouse and can be dragged into
//! another order.
use crate::shell::{Act, Cx, Item, View};
use dusk_core::anim::{magnify, speed};
use dusk_core::config::Pin;
use dusk_platform::screens::Screen;
use dusk_platform::wins::Win;
use dusk_ui::theme::radius;
use dusk_ui::*;

const H: f32 = 74.0;
const TOP: f32 = 66.0;
const LOW: f32 = 16.0;

pub fn place(s: &Screen, k: f32, cx: &Cx) -> PxRect {
    let n = entries(cx, s.handle).len() as f32;
    let i = cx.cfg.dock.icon;
    let room = (s.full.w as f32 / k - 24.0).max(200.0);
    let w = (n * (i * 1.33) + 3.0 * 22.0 + 60.0 + i * 3.0).min(room);
    let (w, h) = ((w * k).round() as i32, ((TOP + H * i / 45.0 + LOW) * k).round() as i32);
    // Above the taskbar of Windows, as long as that is there.
    PxRect::new(s.full.x + (s.full.w - w) / 2, s.work.b() - h, w, h)
}

#[derive(Clone)]
enum Entry {
    Start,
    Line,
    App(Option<usize>, Pin, Vec<Win>),
    Bin,
}
fn entries(cx: &Cx, screen: isize) -> Vec<Entry> {
    let same = |p: &Pin, w: &Win| {
        let file = |s: &str| s.rsplit(['\\', '/']).next().unwrap_or("").to_lowercase();
        p.target.eq_ignore_ascii_case(&w.path)
            || file(&w.path).ends_with(".exe") && file(&p.target) == file(&w.path)
            || cx.names.get(&w.path).is_some_and(|n| n.eq_ignore_ascii_case(&p.name) && !p.target.starts_with("dusk:"))
    };
    let mut left: Vec<Win> = cx.wins.iter().filter(|w| !cx.cfg.dock.all_screens || w.screen == screen).cloned().collect();
    let mut v = vec![Entry::Start, Entry::Line];
    for (i, p) in cx.cfg.pins.iter().enumerate() {
        let mine: Vec<Win> = left.iter().filter(|w| same(p, w)).cloned().collect();
        left.retain(|w| !mine.iter().any(|m| m.hwnd == w.hwnd));
        v.push(Entry::App(Some(i), p.clone(), mine));
    }
    if cx.cfg.dock.show_running {
        let mut more = vec![];
        while let Some(w) = left.first().cloned() {
            let all: Vec<Win> = left.iter().filter(|x| x.path == w.path && (!w.path.is_empty() || x.hwnd == w.hwnd)).cloned().collect();
            left.retain(|x| !all.iter().any(|m| m.hwnd == x.hwnd));
            let name = cx.names.get(&w.path).cloned().unwrap_or(w.title.clone());
            more.push(Entry::App(None, Pin { name, target: w.path.clone(), args: String::new() }, all));
        }
        more.sort_by_key(|e| if let Entry::App(_, p, _) = e { p.name.to_lowercase() } else { String::new() });
        if !more.is_empty() {
            v.push(Entry::Line);
            v.extend(more);
        }
    }
    v.extend([Entry::Line, Entry::Bin]);
    v
}

#[derive(Default)]
pub struct Dock {
    away: bool,
    /// The place in the pins that is being dragged, and how far.
    drag: Option<(usize, f32)>,
}

impl View for Dock {
    fn tell(&mut self, code: u32, _: &mut Cx) {
        self.away = code == 1;
    }
    fn dropped(&mut self, files: Vec<String>, cx: &mut Cx) {
        for f in files {
            let name = std::path::Path::new(&f).file_stem().unwrap_or_default().to_string_lossy().into_owned();
            cx.act(Act::Pin(Pin { name, target: f, args: String::new() }, true));
        }
    }
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        for w in cx.wins.clone() {
            cx.name_of(&w);
        }
        let v = entries(cx, cx.my_screen);
        let unit = cx.cfg.dock.icon;
        let k = unit / 45.0;
        let (pitch, h) = (unit * 1.33, H * k);
        let wide: f32 = v.iter().map(|e| if matches!(e, Entry::Line) { 18.0 * k } else { pitch }).sum::<f32>() + 30.0 * k - (pitch - unit);
        // More than fits: all a little smaller.
        let fit = ((ui.w - 24.0) / wide).min(1.0);
        let (pitch, unit, h, wide) = (pitch * fit, unit * fit, h * fit.max(0.75), wide * fit);
        let (mx, my) = ui.mouse();
        let open = cx.open.iter().any(|n| ["start", "menu", "windows"].contains(n));
        let near = ui.inp.inside && my > TOP - 20.0;
        let out = self.away && !near && !open;
        let slide = ui.anim(id("slide", 0), if out { h + LOW + 4.0 } else { 0.0 }, speed::WINDOW);
        // The very edge stays ours, so that the mouse can call the dock back. It is as good as invisible.
        ui.fill(rect((ui.w - wide) / 2.0, ui.h - 2.0, wide, 2.0), 0.0, C::hex(0).a(0.012));
        ui.hit(id("edge", 0), rect((ui.w - wide) / 2.0, ui.h - 3.0, wide, 3.0));
        if slide > h + LOW {
            return;
        }
        let y = TOP * 1.0 + slide + (H * k - h);
        let base = rect((ui.w - wide) / 2.0, y, wide, h);
        let over = near && !out && mx > base.x - 10.0 && mx < base.r() + 10.0;
        let amount = ui.anim(id("wave", 0), if over { 1.0 } else { 0.0 }, speed::DOCK);

        // Where everything stands at rest, and then pushed apart by the sizes the mouse gives.
        let mut x = base.x + 15.0 * k * fit;
        let rest: Vec<(f32, f32)> = v
            .iter()
            .map(|e| {
                let w = if matches!(e, Entry::Line) { 18.0 * k * fit } else { pitch };
                let c = x + if matches!(e, Entry::Line) { w / 2.0 - (pitch - unit) / 2.0 } else { unit / 2.0 };
                x += w;
                (c, w)
            })
            .collect();
        let grow: Vec<f32> = v
            .iter()
            .zip(&rest)
            .map(|(e, (c, _))| if matches!(e, Entry::Line) { 1.0 } else { 1.0 + (magnify((mx - c) / pitch, cx.cfg.dock.magnify, 2.4) - 1.0) * amount })
            .collect();
        let extra: f32 = grow.iter().map(|g| (g - 1.0) * unit).sum();
        let at: f32 = {
            // The icon below the mouse stays below it.
            let t = ((mx - base.x) / base.w).clamp(0.0, 1.0);
            -extra * t
        };
        let pane = rect(base.x + at * amount, base.y, base.w + extra, base.h);
        ui.shadow(pane, radius::DOCK * k, 12.0, 0.34);
        ui.glass(pane, radius::DOCK * k, Glass::Shell);
        if ui.hit(id("dock", 0), pane).right {
            let p = cx.px(ui, mx, pane.y);
            let m = crate::menu::desktop(cx);
            cx.act(Act::Menu(m, p));
        }
        let mut push = at * amount;
        let (mut tip, n) = (None, v.len());
        let foot = base.y + (base.h + unit) / 2.0 - 1.5 * k;
        for (i, e) in v.into_iter().enumerate() {
            let g = grow[i];
            let size = unit * g;
            let mut c = rest[i].0 + push + (g - 1.0) * unit / 2.0;
            push += (g - 1.0) * unit;
            if let Entry::Line = e {
                ui.vline(c, base.cy() - 18.0 * k, 36.0 * k);
                continue;
            }
            let key = match &e {
                Entry::App(_, p, _) => id(&p.target, 1),
                _ => id("dock", i + 1),
            };
            let cell = rect(c - pitch * g / 2.0, base.y, pitch * g, base.h);
            let hit = ui.hit(key, cell);
            let down = ui.anim(key ^ 1, if hit.down { 0.92 } else { 1.0 }, speed::PRESS);
            if let (Entry::App(Some(p), ..), Some((dx, _))) = (&e, hit.drag) {
                self.drag = Some((*p, dx));
                c += dx;
                ui.again();
            }
            let s = size * down;
            let r = rect(c - s / 2.0, foot - size + (size - s), s, s);
            let label = match e {
                Entry::Start => {
                    ui.tile(r, "start");
                    if cx.open.contains(&"start") {
                        ui.fill(rect(c - 8.0, base.b() - 11.0 * k, 16.0, 4.0), 2.0, ui.t.blue);
                    }
                    if hit.click {
                        cx.act(Act::Toggle("start"));
                    }
                    cx.t("Start", "ابدأ").to_string()
                }
                Entry::Bin => {
                    ui.tile(r, "bin");
                    if hit.click {
                        cx.act(Act::App("files", "bin:".into()));
                    }
                    cx.t("Recycle Bin", "سلة المحذوفات").to_string()
                }
                Entry::App(pinned, p, wins) => {
                    let pic = cx.icon(ui.g, &p.target);
                    ui.app_icon(r, &pic, &p.name);
                    let front = wins.iter().any(|w| w.hwnd == cx.front && !w.minimized);
                    let w = ui.anim(
                        key ^ 2,
                        if front {
                            16.0
                        } else if wins.is_empty() {
                            0.0
                        } else {
                            4.5
                        },
                        speed::MENU,
                    );
                    if w > 0.5 {
                        ui.fill(rect(c - w / 2.0, base.b() - 11.0 * k, w, 4.3), 2.2, if front { ui.t.blue } else { ui.t.text.a(0.92) });
                    }
                    let name = match &p.target {
                        t if t.starts_with("dusk:") => cx.name_of(&Win { path: t.clone(), ..Default::default() }),
                        _ => p.name.clone(),
                    };
                    if hit.dropped
                        && let (Some(from), Some((_, dx))) = (pinned, self.drag.take())
                    {
                        let to = (from as f32 + (dx / pitch).round()).clamp(0.0, cx.cfg.pins.len() as f32 - 1.0) as usize;
                        let moved = cx.cfg.pins.remove(from);
                        cx.cfg.pins.insert(to, moved);
                        cx.save();
                        ui.again();
                    }
                    if hit.click {
                        cx.act(match &wins[..] {
                            [] => Act::Open(p.clone()),
                            [w] if front => Act::Minimize(w.hwnd),
                            // The one after the one in front; several windows take turns.
                            w => Act::Activate(w.iter().position(|x| x.hwnd == cx.front).map_or(w[0].hwnd, |_| w[w.len() - 1].hwnd)),
                        });
                    }
                    if hit.middle {
                        cx.act(Act::Open(Pin { args: if p.target == "dusk:files" { "new".into() } else { p.args.clone() }, ..p.clone() }));
                    }
                    if hit.right {
                        let at = cx.px(ui, c - 20.0, base.y - 8.0);
                        let m = menu(cx, &p, pinned.is_some(), &wins);
                        cx.act(Act::Menu(m, at));
                    }
                    if wins.len() > 1 { format!("{name} · {}", wins.len()) } else { name }
                }
                Entry::Line => continue,
            };
            if hit.hover && !hit.down && !open && i < n {
                tip = Some((c, r.y, label));
            }
        }
        if let Some((c, y, s)) = tip {
            let st = Style::new(13.0, ui.t.text).weight(500);
            let w = ui.measure(&s, &st) + 24.0;
            let r = rect((c - w / 2.0).clamp(2.0, ui.w - w - 2.0), y - 40.0, w, 30.0);
            ui.glass(r, 10.0, Glass::Float);
            ui.text(r, &s, st.center());
        }
    }
}

fn menu(cx: &mut Cx, p: &Pin, pinned: bool, wins: &[Win]) -> Vec<Item> {
    let mut v = vec![];
    for w in wins.iter().take(8) {
        v.push(Item::new("app-window", w.title.clone(), Act::Activate(w.hwnd)).checked(w.hwnd == cx.front));
    }
    if !wins.is_empty() {
        v.push(Item::line());
    }
    let own = p.target.starts_with("dusk:");
    if p.target == "dusk:files" {
        v.push(Item::new("plus", cx.t("New window", "نافذة جديدة"), Act::App("files", "new".into())));
    } else if !own || wins.is_empty() {
        v.push(Item::new("play", cx.t("Open", "فتح"), Act::Open(p.clone())));
    }
    if !own {
        v.push(Item::new("shield-check", cx.t("Run as administrator", "تشغيل كمسؤول"), Act::RunAsAdmin(p.target.clone())));
        if p.target.contains(":\\") && !p.target.starts_with("shell:") {
            v.push(Item::new("folder-open", cx.t("Show in folder", "إظهار في المجلد"), Act::App("files", dusk_core::files::parent(&p.target).unwrap_or_default())));
        }
    }
    v.push(if pinned {
        Item::new("pin-off", cx.t("Unpin from dock", "إلغاء التثبيت"), Act::Pin(p.clone(), false))
    } else {
        Item::new("pin", cx.t("Keep in dock", "تثبيت في الشريط"), Act::Pin(p.clone(), true))
    });
    if let [w, ..] = wins {
        v.push(Item::line());
        v.push(Item::new("minus", cx.t("Minimize", "تصغير"), Act::Minimize(w.hwnd)));
        v.push(Item::new("x", cx.t("Close window", "إغلاق النافذة"), Act::CloseWin(w.hwnd)).danger());
        if !own && w.pid != 0 {
            let name = cx.name_of(w);
            v.push(Item::new("octagon-x", cx.t("End task", "إنهاء المهمة"), Act::Do(crate::daily::Job::AskEnd(w.pid, name))).danger());
        }
    }
    v
}
