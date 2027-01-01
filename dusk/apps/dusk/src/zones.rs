//! Zones: hold a key while a window is dragged and let it go over one of them. An editor of their own draws them.
use crate::chrome::{Chrome, mini};
use crate::shell::{Act, Cx, Item, View};
use dusk_core::edit::Edit;
use dusk_core::zones::{self, Layout, Zone};
use dusk_platform::screens::Screen;
use dusk_platform::{input, wins};
use dusk_ui::*;
use std::sync::{Arc, Mutex};

pub fn rects(cx: &Cx, s: &Screen) -> Vec<PxRect> {
    zones::all(cx.cfg.layout_for(&s.id, s.portrait()), s.work, cx.cfg.zones.margin, cx.cfg.zones.gap)
}
/// From the keyboard: the window in front goes to the zone beside the one it is nearest to, and on to the next screen.
pub fn step(cx: &mut Cx, way: &str) {
    let (dx, dy) = match way {
        "snap left" => (-1, 0),
        "snap right" => (1, 0),
        "snap up" => (0, -1),
        _ => (0, 1),
    };
    let w = wins::foreground();
    if !cx.wins.iter().any(|x| x.hwnd == w) {
        return;
    }
    let f = wins::frame(w);
    let all: Vec<PxRect> = cx.screens.clone().iter().flat_map(|s| rects(cx, s)).collect();
    let now = all.iter().enumerate().max_by_key(|(_, r)| r.overlap(&f)).map(|x| x.0);
    let snapped = now.is_some_and(|i| (all[i].x - f.x).abs() < 12 && (all[i].y - f.y).abs() < 12);
    if let Some(i) = now {
        wins::place(w, all[if snapped { zones::neighbour(&all, i, dx, dy).unwrap_or(i) } else { i }]);
    }
}

#[derive(Default, Clone)]
pub struct Snap {
    rects: Vec<PxRect>,
    hot: Vec<usize>,
    work: PxRect,
    layouts: Vec<Layout>,
    at: String,
    name: String,
    icon: String,
    mouse: (i32, i32),
    numbers: bool,
}
#[derive(Default)]
pub struct Snapper {
    win: Option<isize>,
    screen: Option<isize>,
    pub shared: Arc<Mutex<Snap>>,
    changed: bool,
}
impl Snapper {
    pub fn dragging(&self) -> bool {
        self.win.is_some()
    }
    pub fn screen(&self) -> Option<isize> {
        self.screen
    }
    pub fn changed(&mut self) -> bool {
        std::mem::take(&mut self.changed)
    }
    pub fn event(&mut self, e: u32, w: isize, cx: &mut Cx) {
        if e == wins::event::DRAG_START && cx.cfg.zones.on && !cx.gaming {
            self.win = Some(w);
        } else if e == wins::event::DRAG_END && self.win.take().is_some() && self.screen.take().is_some() {
            let s = self.shared.lock().unwrap_or_else(|e| e.into_inner()).clone();
            if let Some(r) = zones::join(&s.hot.iter().map(|i| s.rects[*i]).collect::<Vec<_>>()) {
                // Once Windows has put it down itself.
                cx.work.run(move || std::thread::sleep(std::time::Duration::from_millis(30)), move |_, _, _| wins::place(w, r));
            }
        }
    }
    /// While something is dragged, some sixty times a second.
    pub fn follow(&mut self, cx: &mut Cx) {
        let Some(w) = self.win else { return };
        let on = input::down_named(&cx.cfg.zones.key) && input::down_mouse();
        let m = input::mouse();
        let Some(s) = cx.screens.iter().find(|s| s.full.has(m.0, m.1)).cloned().filter(|_| on) else {
            self.screen = None;
            return;
        };
        let first = self.screen != Some(s.handle);
        let mut g = self.shared.lock().unwrap_or_else(|e| e.into_inner());
        if first {
            self.screen = Some(s.handle);
            let x = cx.wins.iter().find(|x| x.hwnd == w).cloned().unwrap_or_default();
            *g = Snap {
                rects: rects(cx, &s),
                work: s.work,
                layouts: cx.cfg.zones.layouts.clone(),
                at: cx.cfg.layout_for(&s.id, s.portrait()).name.clone(),
                name: cx.name_of(&x),
                icon: if x.path.starts_with("dusk:") { format!("tile:{}", &x.path[5..]) } else { format!("i:{}", x.path) },
                numbers: cx.cfg.zones.numbers,
                ..Default::default()
            };
        }
        // Over one of the small pictures at the top: that layout is taken.
        let k = dusk_core::geom::auto_scale(s.full.w, s.full.h, s.dpi, cx.cfg.appearance.scale);
        let (x, y) = ((m.0 - s.work.x) as f32 / k, (m.1 - s.work.y) as f32 / k);
        let n = g.layouts.len().min(7);
        if let Some(i) = (0..n).find(|i| strip(s.work.w as f32 / k, n, *i).has(x, y))
            && g.layouts[i].name != g.at
        {
            g.at = g.layouts[i].name.clone();
            cx.cfg.zones.active.insert(s.id.clone(), g.at.clone());
            g.rects = rects(cx, &s);
            g.hot.clear();
            cx.save();
        }
        let hot = zones::under(&g.rects, m.0, m.1);
        let both = input::down_ctrl() && cx.cfg.zones.key != "ctrl";
        let new = match hot {
            Some(i) if both => {
                let mut v = g.hot.clone();
                if !v.contains(&i) {
                    v.push(i);
                }
                v
            }
            Some(i) => vec![i],
            None => vec![],
        };
        self.changed |= first || new != g.hot || g.mouse != m;
        (g.hot, g.mouse) = (new, m);
    }
}
fn strip(w: f32, n: usize, i: usize) -> Rect {
    let all = 150.0 + n as f32 * 72.0;
    rect((w - all) / 2.0 + 132.0 + i as f32 * 72.0, 26.0, 58.0, 34.0)
}
fn number(ui: &mut Ui, r: Rect, i: usize) {
    let q = (r.w.min(r.h) * 0.25).clamp(10.0, 26.0);
    ui.circle(r.cx(), r.cy(), q, C::hex(0x1B2A4A).a(0.82));
    let b = r.centered(q * 2.0, q * 2.0);
    ui.stroke(b, q, C::hex(0xFFFFFF).a(0.3), 1.0);
    ui.text(b, &(i + 1).to_string(), Style::new(q * 0.85, C::hex(0xFFFFFF)).weight(500).center());
}
fn zone(ui: &mut Ui, r: Rect, on: bool) {
    let q = 15.0f32.min(r.h / 4.0);
    ui.fill(r, q, if on { ui.t.accent.a(0.60) } else { C::hex(0xA9B9E8).a(0.13) });
    ui.stroke(r, q, if on { C::hex(0x9FD4FF) } else { C::hex(0xDCE6FF).a(0.42) }, 1.8);
}

/// Seen while a window is dragged over the screen.
pub struct Overlay(pub Arc<Mutex<Snap>>);
impl View for Overlay {
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let s = self.0.lock().unwrap_or_else(|e| e.into_inner()).clone();
        let k = cx.my_scale;
        let rtl = std::mem::replace(&mut ui.rtl, false); // zones are where they are
        let f = |r: &PxRect| rect((r.x - s.work.x) as f32 / k, (r.y - s.work.y) as f32 / k, r.w as f32 / k, r.h as f32 / k);
        for (i, r) in s.rects.iter().enumerate() {
            zone(ui, f(r), s.hot.contains(&i));
            if s.numbers {
                number(ui, f(r), i);
            }
        }
        let n = s.layouts.len().min(7);
        let all = 150.0 + n as f32 * 72.0;
        let p = rect((ui.w - all) / 2.0, 16.0, all, 54.0);
        ui.shadow(p, 17.0, 12.0, 0.45);
        ui.glass(p, 17.0, Glass::Panel);
        ui.icon("layout-panel-left", p.x + 18.0, p.cy(), 18.0, ui.t.blue);
        ui.text(rect(p.x + 46.0, p.y, 84.0, p.h), &s.at, ui.t.strong());
        for (i, l) in s.layouts.iter().take(n).enumerate() {
            mini(ui, 0, strip(ui.w, n, i), l, l.name == s.at, true);
        }
        let (x, y) = ((s.mouse.0 - s.work.x) as f32 / k, (s.mouse.1 - s.work.y) as f32 / k);
        let w = ui.measure(&s.name, &ui.t.body()) + 62.0;
        let c = rect((x + 10.0).min(ui.w - w - 8.0), (y + 24.0).min(ui.h - 50.0), w, 42.0);
        ui.shadow(c, 14.0, 10.0, 0.4);
        ui.glass(c, 14.0, Glass::Float);
        ui.app_icon(rect(c.x + 10.0, c.y + 9.0, 24.0, 24.0), &s.icon, &s.name);
        ui.text(rect(c.x + 46.0, c.y, w, c.h), &s.name, ui.t.body());
        ui.rtl = rtl;
    }
}

/// Changes layouts by splitting, joining and moving the lines between zones.
pub struct Editor {
    chrome: Chrome,
    screen: String,
    at: usize,
    name: Edit,
    picked: Option<usize>,
    line: Option<(f32, bool)>,
    dirty: bool,
}
impl Editor {
    pub fn new(cx: &Cx, s: &Screen) -> Editor {
        let n = cx.cfg.layout_for(&s.id, s.portrait()).name.clone();
        let at = cx.cfg.zones.layouts.iter().position(|l| l.name == n).unwrap_or(0);
        Editor { chrome: Chrome::default(), screen: s.id.clone(), at, name: Edit::new(&n), picked: None, line: None, dirty: false }
    }
    fn choose(&mut self, cx: &mut Cx, i: usize) {
        self.at = i;
        self.name = Edit::new(&cx.cfg.zones.layouts[i].name);
        self.picked = None;
        cx.cfg.zones.active.insert(self.screen.clone(), cx.cfg.zones.layouts[i].name.clone());
        self.dirty = true;
    }
}
impl View for Editor {
    fn may_close(&mut self, cx: &mut Cx) -> bool {
        if self.dirty {
            cx.save();
        }
        true
    }
    fn tell(&mut self, code: u32, cx: &mut Cx) {
        if let Some(s) = cx.screens.get(code as usize).cloned() {
            *self = Editor { chrome: std::mem::take(&mut self.chrome), dirty: self.dirty, ..Editor::new(cx, &s) };
        }
    }
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let t = ui.t.clone();
        let f = self.chrome.begin(ui, cx, 237.0);
        self.chrome.title(ui, "zones", cx.t("Zones", "المناطق"), false);
        ui.text(rect(27.0, 78.0, 180.0, 20.0), cx.t("LAYOUTS", "التخطيطات"), Style::new(11.5, t.text2).weight(500));
        let v = cx.cfg.zones.layouts.clone();
        for (i, l) in v.iter().enumerate() {
            let r = rect(14.0, 102.0 + i as f32 * 52.0, 208.0, 51.0);
            if r.b() > ui.h - 60.0 {
                break;
            }
            let h = ui.hit(id("lay", i), r);
            if i == self.at {
                ui.fill(r, 12.0, t.accent.a(0.40));
            }
            ui.wash(id("lay", i), r, 12.0, &h);
            mini(ui, 0, rect(r.x + 11.0, r.y + 11.0, 48.0, 29.0), l, i == self.at, true);
            ui.text(rect(r.x + 72.0, r.y, 130.0, r.h), &l.name, t.body());
            if h.click {
                self.choose(cx, i);
                ui.again();
            }
        }
        if ui.button(id("new", 0), rect(14.0, ui.h - 52.0, 208.0, 34.0), "plus", cx.t("New layout", "تخطيط جديد"), Btn::Glass) {
            let base = cx.t("My layout", "تخطيطي").to_string();
            let name = dusk_core::files::free_name(&base, |n| v.iter().any(|l| l.name == n));
            cx.cfg.zones.layouts.push(Layout { name, zones: vec![Zone { x: 0.0, y: 0.0, w: 1.0, h: 1.0 }] });
            self.choose(cx, v.len());
            ui.again();
        }
        let m = f.main.inset(25.0, 0.0);
        ui.text(rect(m.x, 15.0, 300.0, 34.0), cx.t("Edit layout", "تحرير التخطيط"), t.head().size(17.0));
        ui.divider(f.main.x, 64.0, f.main.w);
        let at = self.at.min(v.len() - 1);
        let l = v[at].clone();
        let n = ui.edit(id("name", 0), rect(m.x, 82.0, 300.0, 38.0), &mut self.name, "", t.head().size(21.0));
        if n.changed {
            let s = self.name.text().trim().to_string();
            if !s.is_empty() && !v.iter().enumerate().any(|(i, x)| i != at && x.name == s) {
                cx.cfg.zones.active.values_mut().filter(|a| **a == l.name).for_each(|a| *a = s.clone());
                cx.cfg.zones.layouts[at].name = s;
                self.dirty = true;
            }
        }
        let s = cx.screens.iter().find(|s| s.id == self.screen).unwrap_or(&cx.screens[0]).clone();
        let save = cx.t("Save layout", "حفظ التخطيط").to_string();
        let w = ui.button_width("check", &save);
        if ui.button(id("save", 0), rect(m.r() - w, 84.0, w, 34.0), "check", &save, Btn::Primary) {
            self.dirty = false;
            cx.save();
            cx.say(cx.t("Layout saved", "حُفظ التخطيط").to_string());
        }
        let label = format!("{} · {}", cx.screens.iter().position(|x| x.id == s.id).unwrap_or(0) + 1, cx.screen_name(&s));
        let w2 = ui.button_width("monitor", &label);
        let b = rect(m.r() - w - 12.0 - w2, 84.0, w2, 34.0);
        if ui.button(id("scr", 0), b, "monitor", &label, Btn::Glass) {
            let items = cx
                .screens
                .clone()
                .iter()
                .enumerate()
                .map(|(i, x)| Item::new("monitor", format!("{} · {}", i + 1, cx.screen_name(x)), Act::Tell(i as u32)).checked(x.id == s.id))
                .collect();
            let p = cx.px(ui, b.x, b.b() + 4.0);
            cx.act(Act::Menu(items, p));
        }

        // ---- the screen, small
        let room = rect(m.x, 138.0, m.w, ui.h - 138.0 - 108.0);
        let k = (room.w / s.work.w as f32).min(room.h / s.work.h as f32);
        let c = room.centered(s.work.w as f32 * k, s.work.h as f32 * k);
        let rtl = std::mem::replace(&mut ui.rtl, false);
        let c = if rtl { rect(ui.w - c.r(), c.y, c.w, c.h) } else { c };
        ui.fill(c, 16.0, t.fill);
        ui.image(&format!("wall:{}", s.id), c, 16.0);
        let z = zones::all(&l, PxRect::new(0, 0, s.work.w, s.work.h), cx.cfg.zones.margin, cx.cfg.zones.gap);
        for (i, r) in z.iter().enumerate() {
            let r = rect(c.x + r.x as f32 * k, c.y + r.y as f32 * k, r.w as f32 * k, r.h as f32 * k);
            let h = ui.hit(id("zone", i), r);
            zone(ui, r, self.picked == Some(i));
            ui.wash(id("zone", i), r, 15.0, &h);
            if cx.cfg.zones.numbers {
                number(ui, r, i);
            }
            if h.click {
                self.picked = if self.picked == Some(i) { None } else { Some(i) };
                ui.again();
            }
        }
        // Lines between zones can be taken.
        let mut lines: Vec<(f32, bool, f32, f32)> = vec![];
        for q in &l.zones {
            for (v, across, a, b) in [(q.x + q.w, false, q.y, q.y + q.h), (q.y + q.h, true, q.x, q.x + q.w)] {
                if v < 0.99 {
                    match lines.iter_mut().find(|l| (l.0 - v).abs() < 0.004 && l.1 == across) {
                        Some(l) => (l.2, l.3) = (l.2.min(a), l.3.max(b)),
                        None => lines.push((v, across, a, b)),
                    }
                }
            }
        }
        for (i, (v, across, a, b)) in lines.into_iter().enumerate() {
            let r = if across {
                rect(c.x + a * c.w + 12.0, c.y + v * c.h - 6.0, (b - a) * c.w - 24.0, 12.0)
            } else {
                rect(c.x + v * c.w - 6.0, c.y + a * c.h + 12.0, 12.0, (b - a) * c.h - 24.0)
            };
            let h = ui.hit(id("line", i), r);
            let g = ui.glow(id("line", i), h.hover || h.down, r);
            let grip = if across { r.centered(40.0, 4.0) } else { r.centered(4.0, 40.0) };
            ui.fill(grip, 2.0, t.accent2.a(0.35 + 0.65 * g));
            if h.down {
                let from = self.line.filter(|l| l.1 == across).map_or(v, |l| l.0);
                let to = if across { (ui.inp.mouse.1 - c.y) / c.h } else { (ui.inp.mouse.0 - c.x) / c.w };
                let to = (to * 200.0).round() / 200.0;
                self.line = Some((cx.cfg.zones.layouts[at].drag(from, to, across), across));
                self.dirty = true;
                ui.again();
            } else if h.dropped || h.click {
                self.line = None;
            }
        }
        ui.rtl = rtl;

        // ---- what can be done with the chosen zone
        let y = ui.h - 90.0;
        let mut x = m.x;
        let pick = self.picked.filter(|p| *p < l.zones.len());
        ui.fade = if pick.is_some() { 1.0 } else { 0.4 };
        let acts = [("columns-3", cx.t("Split side by side", "تقسيم أفقي")), ("list", cx.t("Split on top", "تقسيم عمودي")), ("square", cx.t("Join", "دمج"))];
        for (i, (icon, label)) in acts.into_iter().enumerate() {
            let w = ui.button_width(icon, label);
            if ui.button(id("do", i), rect(x, y, w, 34.0), icon, label, Btn::Glass)
                && let Some(p) = pick
            {
                let q = l.zones[p];
                let e = &mut cx.cfg.zones.layouts[at];
                match i {
                    0 => drop(e.split(p, q.x + q.w / 2.0, false)),
                    1 => drop(e.split(p, q.y + q.h / 2.0, true)),
                    _ => {
                        if !(0..l.zones.len()).any(|o| o != p && e.merge(p, o)) {
                            cx.say(cx.t("Only neighbours of the same size can be joined", "يمكن دمج المناطق المتجاورة المتساوية فقط").to_string());
                        }
                        self.picked = None;
                    }
                }
                self.dirty = true;
                ui.again();
            }
            x += w + 8.0;
        }
        ui.fade = 1.0;
        if v.len() > 1 && ui.icon_button(id("del", 0), rect(x + 2.0, y, 34.0, 34.0), "trash-2", 16.0, cx.t("Delete this layout", "حذف هذا التخطيط")) {
            cx.cfg.zones.layouts.remove(at);
            self.choose(cx, at.min(v.len() - 2));
            ui.again();
        }
        let y = y + 44.0;
        let mut x = m.x;
        for i in 0..2 {
            let label = [cx.t("Zone spacing", "المسافة بين المناطق"), cx.t("Outer margin", "الهامش الخارجي")][i];
            let w = ui.text(rect(x, y, 220.0, 34.0), label, t.body());
            let val = if i == 0 { &mut cx.cfg.zones.gap } else { &mut cx.cfg.zones.margin };
            let b = rect(x + w + 14.0, y, 118.0, 34.0);
            ui.fill(b, 10.0, t.fill);
            ui.stroke(b, 10.0, t.line, 1.0);
            let old = *val;
            if ui.icon_button(id("less", i), rect(b.x, b.y, 32.0, 34.0), "minus", 13.0, "") {
                *val = (*val - 2).max(0);
            }
            if ui.icon_button(id("more", i), rect(b.r() - 32.0, b.y, 32.0, 34.0), "plus", 13.0, "") {
                *val = (*val + 2).min(80);
            }
            ui.text(b, &format!("{val} px"), t.body().center().tab());
            if old != *val {
                self.dirty = true;
                ui.again();
            }
            x = b.r() + 26.0;
        }
        let s = cx.t("Numbers", "الأرقام").to_string();
        let w = ui.measure(&s, &t.body());
        ui.text(rect(m.r() - w, y, w + 2.0, 34.0), &s, t.body());
        if ui.toggle(id("num", 0), m.r() - w - 12.0, y + 17.0, &mut cx.cfg.zones.numbers) {
            self.dirty = true;
            ui.again();
        }
        self.chrome.end(ui, cx);
    }
}
