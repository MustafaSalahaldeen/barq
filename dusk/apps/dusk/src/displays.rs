//! The displays as they stand on the desk, with the windows on them, which can be dragged from one to another; and the
//! virtual desktops of Windows.
use crate::panels::sheet;
use crate::shell::{Act, Cx, Item, View};
use dusk_core::config::Pin;
use dusk_core::geom::fit_displays;
use dusk_platform::wins::{self, Desktop, Desktops, Thumb, Win};
use dusk_ui::*;
use std::time::Instant;

/// The large number on each display.
pub struct Number(pub usize, pub String, pub Instant);
impl View for Number {
    fn tick(&mut self, cx: &mut Cx) -> bool {
        if self.2.elapsed().as_secs() >= 2 {
            cx.act(Act::CloseNamed("identify"));
        }
        false
    }
    fn draw(&mut self, ui: &mut Ui, _: &mut Cx) {
        let r = rect(20.0, 20.0, ui.w - 40.0, ui.h - 40.0);
        ui.shadow(r, 28.0, 14.0, 0.5);
        ui.glass(r, 28.0, Glass::Float);
        ui.text(rect(r.x, r.y + 8.0, r.w, 120.0), &self.0.to_string(), Style::new(96.0, ui.t.text).weight(600).center());
        ui.text(rect(r.x, r.b() - 48.0, r.w, 30.0), &self.1, ui.t.head().center());
    }
}

pub struct Displays {
    tab: usize,
    picked: Option<String>,
    thumbs: Vec<Thumb>,
    desks: Option<Desktops>,
    list: (Vec<Desktop>, usize),
}
impl Displays {
    pub fn new(_: &Cx) -> Displays {
        Displays { tab: 0, picked: None, thumbs: vec![], desks: Desktops::new(), list: wins::desktops() }
    }
}
impl View for Displays {
    fn tick(&mut self, _: &mut Cx) -> bool {
        let l = wins::desktops();
        let new = l != self.list;
        self.list = l;
        new
    }
    fn tell(&mut self, code: u32, cx: &mut Cx) {
        if let Some(s) = cx.screens.get(code as usize).cloned() {
            let all = cx.screens.clone();
            if !dusk_platform::screens::set_primary(&all, &s) {
                cx.say(cx.t("Windows refused to change the main display", "رفض ويندوز تغيير الشاشة الرئيسية").to_string());
            }
        }
    }
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let t = ui.t.clone();
        let r = sheet(ui, cx, 24.0, Glass::Panel);
        let c = r.inset(38.0, 0.0);
        let names = [cx.t("Displays", "الشاشات"), cx.t("Desktops", "أسطح المكتب")];
        ui.text(rect(c.x, r.y + 24.0, 300.0, 46.0), names[self.tab], t.title());
        let old = self.tab;
        ui.segments(id("tab", 0), rect(c.x + 200.0, r.y + 29.0, 220.0, 36.0), &names, false, &mut self.tab);
        if old != self.tab {
            self.thumbs.clear();
        }
        if self.tab == 1 {
            return self.desktops(ui, cx, r, c);
        }
        let mut x = c.r();
        if r.w > 800.0 {
            for (i, (icon, label, a)) in [
                ("settings-2", cx.t("Display settings", "إعدادات العرض"), Act::Open(Pin { target: "ms-settings:display".into(), ..Default::default() })),
                ("monitor", cx.t("Identify", "تعريف"), Act::Identify),
            ]
            .into_iter()
            .enumerate()
            {
                let w = ui.button_width(icon, label);
                if ui.button(id("top", i), rect(x - w, r.y + 30.0, w, 34.0), icon, label, Btn::Glass) {
                    cx.act(a);
                }
                x -= w + 12.0;
            }
        }
        // ---- as they stand
        let area = rect(c.x + 22.0, r.y + 96.0, c.w - 44.0, r.h - 96.0 - 162.0);
        let s = cx.screens.clone();
        let rtl = std::mem::replace(&mut ui.rtl, false); // left is left, in every language
        let full: Vec<PxRect> = s.iter().map(|s| s.full).collect();
        let places = fit_displays(&full, if rtl { rect(ui.w - area.r(), area.y, area.w, area.h) } else { area }, 22.0);
        let k = places[0].w.max(1.0) / full[0].w.max(1) as f32;
        let mut target = None;
        let (mx, my) = ui.inp.mouse;
        let mut moving: Option<(Win, Rect)> = None;
        for (i, (m, b)) in s.iter().zip(&places).enumerate() {
            let on = self.picked.as_ref().map_or(m.primary, |p| *p == m.id);
            let h = ui.hit(id("d", i), *b);
            ui.fill(*b, 18.0, if t.dark { C::hex(0x111D36).a(0.92) } else { t.fill });
            let pic = b.inset(8.0, 8.0);
            ui.image(&format!("wall:{}", m.id), pic, 11.0);
            ui.fill(pic, 11.0, C::hex(0x0B1428).a(0.25));
            if b.has(mx, my) {
                target = Some(i);
            }
            if h.click {
                self.picked = Some(m.id.clone());
                ui.again();
            }
            if h.right && !m.primary {
                let at = cx.px(ui, mx, my);
                cx.act(Act::Menu(vec![Item::new("star", cx.t("Make this the main display", "اجعلها الشاشة الرئيسية"), Act::Tell(i as u32))], at));
            }
            // The one in front is drawn last.
            for w in cx.wins.clone().iter().rev().filter(|w| w.screen == m.handle && !w.minimized) {
                let q = rect(
                    pic.x + (w.rect.x - m.full.x) as f32 * k * pic.w / b.w,
                    pic.y + (w.rect.y - m.full.y) as f32 * k * pic.h / b.h,
                    w.rect.w as f32 * k * pic.w / b.w,
                    w.rect.h as f32 * k * pic.h / b.h,
                )
                .intersect(&pic);
                if q.w < 6.0 || q.h < 6.0 {
                    continue;
                }
                let n = id("dw", w.hwnd as usize);
                let g = ui.hit(n, q);
                if let Some((dx, dy)) = g.drag {
                    moving = Some((w.clone(), rect(q.x + dx, q.y + dy, q.w, q.h)));
                    self.thumbs.retain(|t| t.source != w.hwnd);
                    ui.again();
                    continue;
                }
                ui.fill(q, 6.0, if t.dark { C::hex(0x1B2A4A) } else { C::hex(0xFFFFFF) });
                let key = cx.icon(ui.g, &w.path);
                if moving.is_some() || !self.thumb(ui, cx, w, q) {
                    let s = q.w.min(q.h).min(40.0) * 0.7;
                    ui.app_icon(q.centered(s, s), &key, &w.title);
                }
                ui.stroke(q, 6.0, if g.hover { t.accent2 } else { t.text.a(0.25) }, 1.0);
                ui.tip(n, q, g.hover, &w.title);
                if g.dropped
                    && let Some(to) = s.iter().zip(&places).find(|(_, p)| p.has(mx, my)).map(|x| x.0)
                    && to.handle != w.screen
                {
                    cx.act(Act::MoveTo(w.hwnd, to.handle));
                }
                if g.click {
                    cx.act(Act::Activate(w.hwnd));
                }
            }
            ui.stroke(*b, 18.0, if on { t.accent2 } else { t.text.a(0.22) }, if on { 3.0 } else { 1.5 });
            // ---- its name
            let name = format!("{} · {}", i + 1, cx.screen_name(m));
            let st = t.strong();
            let w = ui.measure(&name, &st);
            let chip = cx.t("Primary", "الأساسية").to_string();
            let extra = if m.primary { ui.measure(&chip, &Style::new(12.0, t.text)) + 29.0 } else { 0.0 };
            let x = b.cx() - (w + extra) / 2.0;
            ui.text(rect(x, b.b() + 8.0, w + 4.0, 26.0), &name, st);
            if m.primary {
                ui.chip(x + w + 12.0, b.b() + 21.0, &chip, t.accent2);
            }
            let info = format!(
                "{} × {}{}{}",
                m.full.w,
                m.full.h,
                if m.hz > 1 { format!(" · {} Hz", m.hz) } else { String::new() },
                if m.portrait() { cx.t(" · Portrait", " · طولية") } else { "" }
            );
            ui.text(rect(b.cx() - 150.0, b.b() + 34.0, 300.0, 26.0), &info, t.small().center());
        }
        if let Some((w, q)) = moving {
            if let Some(i) = target {
                ui.stroke(places[i], 18.0, t.ok, 3.0);
            }
            let key = cx.icon(ui.g, &w.path);
            ui.shadow(q, 8.0, 12.0, 0.5);
            ui.fill(q, 8.0, t.accent.a(0.75));
            ui.stroke(q, 8.0, t.accent2, 1.5);
            ui.app_icon(q.centered(34.0, 34.0), &key, &w.title);
        }
        ui.rtl = rtl;
        ui.divider(r.x + 34.0, r.b() - 94.0, r.w - 68.0);
        ui.icon("app-window", c.x - 4.0, r.b() - 58.0, 18.0, t.blue);
        ui.text(
            rect(c.x + 26.0, r.b() - 74.0, c.w - 220.0, 32.0),
            cx.t("Drag a window to move it between displays.", "اسحب نافذة لنقلها بين الشاشات."),
            t.body().color(t.text2),
        );
        let s = cx.t("Arrange displays", "ترتيب الشاشات");
        let w = ui.button_width("layout-panel-left", s);
        if ui.button(id("arrange", 0), rect(c.r() - w + 4.0, r.b() - 75.0, w, 34.0), "layout-panel-left", s, Btn::Glass) {
            cx.act(Act::Open(Pin { target: "ms-settings:display".into(), ..Default::default() }));
        }
        self.thumbs.retain(|t| cx.wins.iter().any(|w| w.hwnd == t.source && !w.minimized));
    }
}
impl Displays {
    fn thumb(&mut self, ui: &mut Ui, cx: &Cx, w: &Win, r: Rect) -> bool {
        let i = match self.thumbs.iter().position(|t| t.source == w.hwnd) {
            Some(i) => i,
            None => {
                let Some(t) = Thumb::new(cx.me, w.hwnd) else { return false };
                self.thumbs.push(t);
                self.thumbs.len() - 1
            }
        };
        let (b, s) = (ui.m(r).inset(1.0, 1.0), cx.my_scale);
        self.thumbs[i].place(PxRect::new((b.x * s) as i32, (b.y * s) as i32, (b.w * s) as i32, (b.h * s) as i32), 1.0);
        true
    }
    fn desktops(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect, c: Rect) {
        use dusk_platform::wins::desktop;
        let t = ui.t.clone();
        let (v, now) = self.list.clone();
        let s = cx.t("New desktop", "سطح مكتب جديد");
        let w = ui.button_width("plus", s);
        if ui.button(id("newd", 0), rect(c.r() - w, r.y + 30.0, w, 34.0), "plus", s, Btn::Primary) {
            cx.act(Act::ClosePopups);
            desktop::new();
        }
        let n = v.len();
        let w = ((c.w - 24.0 * 2.0) / 3.0).min(360.0);
        let h = w * 0.6;
        let view = rect(c.x - 6.0, r.y + 92.0, c.w + 12.0, r.h - 92.0 - 80.0);
        let sc = ui.scroll(id("sd", 0), view, n.div_ceil(3) as f32 * (h + 100.0));
        ui.clip(view);
        let wall = cx.screens.iter().find(|s| s.primary).map(|s| format!("wall:{}", s.id)).unwrap_or_default();
        let own: Vec<(Win, Option<u128>)> = cx.wins.iter().map(|w| (w.clone(), self.desks.as_ref().and_then(|d| d.of(w.hwnd)))).collect();
        for (i, d) in v.iter().enumerate() {
            let b = rect(c.x + (i % 3) as f32 * (w + 24.0), view.y + 4.0 + (i / 3) as f32 * (h + 100.0) - sc, w, h);
            let m = ui.hit(id("desk", i), b);
            ui.fill(b, 18.0, t.fill);
            ui.image(&wall, b, 18.0);
            ui.wash(id("desk", i), b, 18.0, &m);
            ui.stroke(b, 18.0, if i == now { t.accent2 } else { t.text.a(0.22) }, if i == now { 2.5 } else { 1.5 });
            let name = if d.name.is_empty() { format!("{} {}", cx.t("Desktop", "سطح المكتب"), i + 1) } else { d.name.clone() };
            ui.text(rect(b.x, b.b() + 10.0, b.w, 32.0), &name, t.head());
            if i == now {
                ui.text(rect(b.x, b.b() + 10.0, b.w - 2.0, 32.0), cx.t("Current", "الحالي"), t.small().end());
                let mut x = b.x;
                let mut seen: Vec<String> = vec![];
                for (w, o) in &own {
                    if seen.len() < 8 && !seen.contains(&w.path) && (o.is_none() || *o == Some(d.id) || n == 1) {
                        seen.push(w.path.clone());
                        let key = cx.icon(ui.g, &w.path);
                        ui.app_icon(rect(x, b.b() + 50.0, 27.0, 27.0), &key, &w.title);
                        x += 38.0;
                    }
                }
            }
            if m.click && i != now {
                cx.act(Act::ClosePopups);
                desktop::go(i as i32 - now as i32);
            }
        }
        ui.unclip();
        ui.divider(c.x, r.b() - 70.0, c.w);
        let mut x = c.x;
        for k in ["Ctrl", "Win", "← →"] {
            let w = ui.measure(k, &Style::new(12.5, t.text)) + 15.0;
            ui.keycap(x + w, r.b() - 41.0, k);
            x += w + 12.0;
        }
        ui.text(rect(x, r.b() - 56.0, 240.0, 30.0), cx.t("Switch desktop", "تبديل سطح المكتب"), t.small());
        ui.text(
            rect(c.x, r.b() - 56.0, c.w, 30.0),
            &format!("{n} {}", if n == 1 { cx.t("desktop", "سطح مكتب") } else { cx.t("desktops", "أسطح مكتب") }),
            t.small().end(),
        );
    }
}
