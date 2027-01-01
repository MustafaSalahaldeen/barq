//! The frame of Dusk's own windows: the lighter side, the title that can be dragged, and the three buttons. Resting
//! on the middle one shows the layouts a window can be snapped into.
use crate::shell::{Act, Cx, Item};
use dusk_core::zones::Layout;
use dusk_ui::theme::radius;
use dusk_ui::ui::{Id, vk};
use dusk_ui::*;
use std::time::Instant;

#[derive(Default)]
pub struct Chrome {
    since: Option<Instant>,
    open: bool,
    /// Where the buttons begin; what stands beside them ends before.
    pub left: f32,
}
pub struct Frame {
    pub side: Rect,
    pub main: Rect,
}
pub const TOP: f32 = 64.0;

/// Small picture of a layout. Returns the zone that was clicked and whether the mouse is on it.
pub fn mini(ui: &mut Ui, base: Id, r: Rect, l: &Layout, on: bool, single: bool) -> (Option<usize>, bool) {
    let (mut c, mut over) = (None, false);
    for (i, z) in l.zones.iter().enumerate() {
        let b = rect(r.x + z.x * r.w, r.y + z.y * r.h, z.w * r.w, z.h * r.h).inset(1.6, 1.6);
        let h = if single { Resp::default() } else { ui.touch(base.wrapping_add(i as u64), b, false) };
        let first = on && i == 0;
        let q = (b.w.min(b.h) * 0.2).clamp(2.5, 7.0);
        ui.fill(
            b,
            q,
            if h.hover {
                ui.t.accent.a(0.8)
            } else if first {
                ui.t.accent.a(0.62)
            } else {
                ui.t.text.a(0.10)
            },
        );
        ui.stroke(b, q, if first || h.hover { ui.t.accent2 } else { ui.t.text.a(0.28) }, 1.0);
        over |= h.hover;
        if h.click {
            c = Some(i);
        }
    }
    (c, over)
}

impl Chrome {
    /// First in every frame. `side`: how wide the side is; zero for none.
    pub fn begin(&mut self, ui: &mut Ui, cx: &mut Cx, side: f32) -> Frame {
        let q = if cx.my_max { 0.0 } else { radius::WINDOW };
        let (w, h) = (ui.w, ui.h);
        ui.pane(rect(side, 0.0, w - side, h), if side > 0.0 { [0.0, q, q, 0.0] } else { [q; 4] }, Glass::Content);
        if side > 0.0 {
            ui.pane(rect(0.0, 0.0, side, h), [q, 0.0, 0.0, q], Glass::Nav);
            ui.vline(side - 1.0, 0.0, h);
        }
        ui.rim(rect(0.0, 0.0, w, h), q);
        let bar = ui.m(rect(0.0, 0.0, w, TOP));
        ui.mem.drag.push(bar);
        self.left = w - 145.0;
        // Alt+F4 is for Windows; these are for everybody who knows them from elsewhere.
        if ui.inp.combo(0x57, true, false, false) {
            cx.act(Act::CloseMe);
        }
        Frame { side: rect(0.0, 0.0, side, h), main: rect(side, 0.0, w - side, h) }
    }
    /// The side's head: an icon and the name of the window.
    pub fn title(&self, ui: &mut Ui, tile: &str, name: &str, narrow: bool) {
        ui.tile(rect(if narrow { 17.0 } else { 23.0 }, 17.0, 30.0, 30.0), tile);
        if !narrow {
            ui.text(rect(65.0, 15.0, 160.0, 34.0), name, ui.t.head());
        }
    }
    /// Last in every frame: the flyout has to lie above everything.
    pub fn end(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let (w, t) = (ui.w, ui.t.clone());
        let pill = rect(w - 145.0, 16.0, 120.0, 33.0);
        ui.fill(pill, 12.0, t.fill.fade(0.9));
        let b = |i: usize| rect(pill.x + i as f32 * 40.0, pill.y, 40.0, pill.h);
        let mut hover = false;
        for (i, (icon, tip)) in
            [("minus", cx.t("Minimize", "تصغير")), (if cx.my_max { "copy" } else { "square" }, ""), ("x", cx.t("Close", "إغلاق"))].into_iter().enumerate()
        {
            let (r, n) = (b(i), id("caption", i));
            let h = ui.hit(n, r);
            let k = ui.glow(n, h.hover, r);
            let red = i == 2;
            ui.fill(
                r,
                12.0,
                if red {
                    C::hex(0xE5384F).a(if h.down { 0.75 } else { k })
                } else if h.down {
                    t.press
                } else {
                    t.hover.fade(k * 1.6)
                },
            );
            ui.icon_in(icon, r, if i == 1 { 13.5 } else { 16.0 }, if red && h.hover { C::hex(0xFFFFFF) } else { t.text });
            ui.ring(r, 12.0, h.focus);
            ui.tip(n, r, h.hover, tip);
            if h.click {
                cx.act([Act::MinimizeMe, Act::MaximizeMe, Act::CloseMe][i].clone());
            }
            if i == 1 {
                hover = h.hover && !h.down;
                if h.right {
                    self.open = true;
                }
                if h.click {
                    (self.open, self.since, hover) = (false, None, false);
                }
            }
        }
        // ---- snapping
        if hover && !self.open {
            let s = *self.since.get_or_insert_with(Instant::now);
            if s.elapsed().as_millis() > 420 {
                self.open = true;
            }
            ui.again();
        }
        if !hover && !self.open {
            self.since = None;
        }
        let show = ui.anim_from(id("snapfly", 0), 0.0, if self.open { 1.0 } else { 0.0 }, dusk_core::anim::speed::MENU);
        if show < 0.02 {
            return;
        }
        let v: Vec<Layout> = cx.cfg.zones.layouts.iter().take(6).cloned().collect();
        let rows = v.len().div_ceil(3) as f32;
        let p = rect(w - 354.0, 60.0 - (1.0 - show) * 8.0, 330.0, 70.0 + rows * 63.0 + 84.0);
        ui.modal();
        let all = ui.touch(id("away", 0), rect(0.0, 0.0, w, ui.h), false);
        ui.fade = show;
        ui.shadow(p, 18.0, 16.0, 0.5 * show);
        let (c, d) = t.glass(Glass::Float);
        ui.fill(p, 18.0, c.mix(d, 0.5).a(0.97));
        ui.stroke(p, 18.0, t.line.fade(1.8), 1.0);
        let on = ui.touch(id("fly", 0), p, false);
        let m = ui.mouse();
        if (all.click && !on.click) || ui.inp.key(vk::ESC) {
            self.open = false;
        }
        if !p.inset(-14.0, -24.0).has(m.0, m.1) && !b(1).inset(-6.0, -12.0).has(m.0, m.1) {
            self.open = false;
        }
        ui.text(rect(p.x + 22.0, p.y + 14.0, 200.0, 30.0), cx.t("Snap window", "محاذاة النافذة"), t.strong());
        ui.keycap(p.r() - 20.0, p.y + 29.0, &format!("{} ←→", cx.cfg.keys.snap));
        let active = cx.cfg.layout_for(&cx.screen(cx.my_screen).id.clone(), cx.screen(cx.my_screen).portrait()).name.clone();
        for (i, l) in v.iter().enumerate() {
            let r = rect(p.x + 20.0 + (i % 3) as f32 * 100.0, p.y + 56.0 + (i / 3) as f32 * 63.0, 88.0, 52.0);
            if let (Some(z), _) = mini(ui, id("mini", i * 32), r, l, l.name == active, false) {
                let s = cx.screen(cx.my_screen).clone();
                let to = dusk_core::zones::all(l, s.work, cx.cfg.zones.margin, cx.cfg.zones.gap);
                let me = cx.me;
                if let Some(r) = to.get(z).copied() {
                    dusk_platform::wins::place(me, r);
                }
                self.open = false;
            }
        }
        let y = p.y + 60.0 + rows * 63.0;
        ui.divider(p.x + 20.0, y, p.w - 40.0);
        let many = cx.screens.len() > 1;
        for (i, (icon, label)) in [("monitor", cx.t("Move to display", "نقل إلى شاشة")), ("pin", cx.t("Always on top", "دائمًا في المقدمة"))].into_iter().enumerate()
        {
            let r = rect(p.x + 12.0, y + 7.0 + i as f32 * 35.0, p.w - 24.0, 34.0);
            let n = id("flyrow", i);
            let h = ui.hit(n, r);
            ui.fade = show * if i == 0 && !many { 0.4 } else { 1.0 };
            ui.wash(n, r, 10.0, &h);
            ui.icon(icon, r.x + 12.0, r.cy(), 16.0, t.text);
            ui.text(rect(r.x + 42.0, r.y, r.w, r.h), label, t.body());
            ui.fade = show;
            if h.click {
                self.open = false;
                let me = cx.me;
                if i == 1 {
                    let top = cx.wins.iter().any(|w| w.hwnd == me && w.top);
                    cx.act(Act::Top(me, !top));
                } else if many {
                    let v = cx
                        .screens
                        .clone()
                        .iter()
                        .filter(|s| s.handle != cx.my_screen)
                        .map(|s| Item::new("monitor", cx.screen_name(s), Act::MoveTo(me, s.handle)))
                        .collect();
                    let at = cx.px(ui, r.x, r.b());
                    cx.act(Act::Menu(v, at));
                }
            }
        }
        ui.fade = 1.0;
    }
}
/// A list on the left: icon, words; `None` is a line. Returns what was clicked.
pub fn side(ui: &mut Ui, r: Rect, y: f32, items: &[Option<(&'static str, &str)>], at: usize, pitch: f32, narrow: bool) -> Option<usize> {
    let (mut y, mut n, mut hit) = (y, 0, None);
    for i in items {
        match i {
            None => {
                ui.divider(r.x + 13.0, y + 8.0, r.w - 27.0);
                y += 17.0;
            }
            Some((icon, label)) => {
                let b = rect(r.x + 13.0, y, r.w - 27.0, pitch - 1.0);
                if ui.nav(id("nav", n), b, icon, if narrow { "" } else { label }, at == n) {
                    hit = Some(n);
                }
                n += 1;
                y += pitch;
            }
        }
    }
    hit
}
