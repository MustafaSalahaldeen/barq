//! All open windows at once, with live pictures that Windows paints itself.
use crate::panels::sheet;
use crate::shell::{Act, Cx, Item, View};
use dusk_core::edit::Edit;
use dusk_core::search::{normal, score};
use dusk_platform::wins::{self, Thumb, Win};
use dusk_ui::ui::vk;
use dusk_ui::*;

pub struct Switcher {
    at: usize,
    this: usize,
    find: Option<Edit>,
    thumbs: Vec<Thumb>,
}
impl Switcher {
    pub fn new(cx: &Cx) -> Switcher {
        Switcher { at: (cx.wins.len() > 1) as usize, this: 0, find: None, thumbs: vec![] }
    }
}
impl View for Switcher {
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let t = ui.t.clone();
        let r = sheet(ui, cx, 24.0, Glass::Panel);
        let c = r.inset(31.0, 0.0);
        let mut v: Vec<(Win, String)> = vec![];
        for w in cx.wins.clone() {
            if self.this == 0 || w.screen == cx.my_screen {
                let n = cx.name_of(&w);
                v.push((w, n));
            }
        }
        // ---- head
        ui.text(rect(c.x + 3.0, r.y + 30.0, 260.0, 46.0), cx.t("Windows", "النوافذ"), t.title());
        let s = rect(r.r() - 62.0, r.y + 35.0, 34.0, 34.0);
        if ui.icon_button(id("find", 0), s, "search", 19.0, cx.t("Search", "بحث"))
            || ui.inp.combo(0x46, true, false, false)
            || (self.find.is_none() && !ui.inp.chars.trim().is_empty())
        {
            self.find = if self.find.is_some() { None } else { Some(Edit::default()) };
            ui.focus(id("q", 0));
            ui.again();
        }
        let seg = [cx.t("All displays", "كل الشاشات"), cx.t("This display", "هذه الشاشة")];
        let wide = r.w > 700.0;
        if let Some(e) = &mut self.find {
            let f = rect(s.x - 268.0, r.y + 32.0, 256.0, 40.0);
            if ui.field(id("q", 0), f, "search", e, cx.t("Search windows", "ابحث في النوافذ")).changed {
                self.at = 0;
            }
            let q = normal(e.text().trim());
            if !q.is_empty() {
                v.retain(|(w, n)| score(&normal(&w.title), &q) > 0 || score(&normal(n), &q) > 0);
            }
        } else if wide && ui.segments(id("seg", 0), rect(s.x - 274.0, r.y + 29.0, 256.0, 46.0), &seg, false, &mut self.this) {
            self.at = 0;
        }
        let n = v.len();
        // ---- keys
        let cols = if r.w > 1000.0 {
            3
        } else if r.w > 640.0 {
            2
        } else {
            1
        };
        if n > 0 {
            self.at = self.at.min(n - 1);
            for (k, d) in [(vk::RIGHT, if ui.rtl { n - 1 } else { 1 }), (vk::LEFT, if ui.rtl { 1 } else { n - 1 }), (vk::DOWN, cols % n), (vk::UP, n - cols % n)] {
                if ui.inp.key(k) {
                    self.at = (self.at + d) % n;
                }
            }
            if ui.inp.key(vk::ENTER) {
                cx.act(Act::Activate(v[self.at].0.hwnd));
            }
            if ui.inp.key(vk::DEL) {
                cx.act(Act::CloseWin(v[self.at].0.hwnd));
            }
        }
        // ---- cards
        let gap = 19.0;
        let view = rect(r.x + 20.0, r.y + 96.0, r.w - 40.0, r.h - 96.0 - 66.0);
        let w = (c.w - gap * (cols - 1) as f32) / cols as f32;
        let h = 251.0;
        let content = n.div_ceil(cols) as f32 * (h + gap);
        let sc = ui.scroll(id("sc", 0), view, content);
        let row = (self.at / cols) as f32 * (h + gap);
        if !ui.inp.keys.is_empty() || ui.mem.keyboard {
            ui.scroll_into(id("sc", 0), view.h, row, row + h);
        }
        self.thumbs.retain(|t| v.iter().any(|(w, _)| w.hwnd == t.source));
        ui.clip(view);
        for (i, (x, name)) in v.iter().enumerate() {
            let b = rect(c.x + (i % cols) as f32 * (w + gap), view.y + 2.0 + (i / cols) as f32 * (h + gap) - sc, w, h);
            let pic = rect(b.x + 10.0, b.y + 10.0, b.w - 20.0, b.h - 59.0);
            let on = self.at == i;
            if !ui.visible(b) {
                self.thumbs.retain(|t| t.source != x.hwnd);
                continue;
            }
            let m = ui.hit(id("w", x.hwnd as usize), b);
            if on {
                let q = ui.m(b);
                ui.g.fill_gradient(q, 18.0, t.accent.a(0.50), t.accent.a(0.38), false);
                ui.stroke(b, 18.0, t.accent2, 2.2);
            } else {
                ui.fill(b, 18.0, if t.dark { C::hex(0x0F1A31).a(0.62) } else { t.fill });
                ui.stroke(b, 18.0, t.line, 1.0);
                ui.wash(id("w", x.hwnd as usize), b, 18.0, &m);
            }
            ui.fill(pic, 11.0, if t.dark { C::hex(0x15223D).a(0.9) } else { t.fill });
            let key = cx.icon(ui.g, &x.path);
            let full = pic.y >= view.y && pic.b() <= view.b();
            if !self.thumb(ui, cx, x, pic.inset(4.0, 4.0), full) {
                ui.app_icon(pic.centered(56.0, 56.0), &key, name);
            }
            ui.app_icon(rect(b.x + 16.0, b.b() - 38.0, 26.0, 26.0), &key, name);
            let place = cx.screen_name(&cx.screen(x.screen).clone());
            let pw = ui.measure(&place, &t.small());
            ui.text(rect(b.x + 53.0, b.b() - 43.0, b.w - 53.0 - pw - 30.0, 36.0), &x.title, t.strong());
            ui.text(rect(b.x, b.b() - 43.0, b.w - 16.0, 36.0), &place, t.small().end());
            if m.hover {
                let q = rect(b.r() - 42.0, b.y + 8.0, 34.0, 30.0);
                let k = ui.hit(id("x", x.hwnd as usize), q);
                ui.fill(q, 10.0, if k.hover { C::hex(0xE5384F) } else { C::hex(0x16233F).a(0.9) });
                ui.icon_in("x", q, 15.0, C::hex(0xFFFFFF));
                if k.click {
                    cx.act(Act::CloseWin(x.hwnd));
                    cx.wins.retain(|w| w.hwnd != x.hwnd);
                }
            }
            if m.click {
                cx.act(Act::Activate(x.hwnd));
            }
            if m.middle {
                cx.act(Act::CloseWin(x.hwnd));
            }
            if m.right {
                let at = cx.px(ui, ui.mouse().0, ui.mouse().1);
                let l = menu(cx, x);
                cx.act(Act::Menu(l, at));
            }
        }
        ui.unclip();
        if n == 0 {
            ui.icon_in("app-window", view.centered(40.0, 120.0), 36.0, t.text2);
            ui.text(rect(view.x, view.cy() + 26.0, view.w, 30.0), cx.t("No windows are open", "لا توجد نوافذ مفتوحة"), t.small().center());
        }
        // ---- foot
        let y = r.b() - 46.0;
        let mut x = c.x;
        if wide {
            for (k, s) in [("← →", cx.t("Choose", "اختيار")), ("Enter", cx.t("Switch", "انتقال")), ("Del", cx.t("Close", "إغلاق")), ("Esc", cx.t("Cancel", "إلغاء"))]
            {
                let kw = ui.measure(k, &Style::new(12.5, t.text)) + 15.0;
                ui.keycap(x + kw, y, k);
                let sw = ui.text(rect(x + kw + 10.0, y - 14.0, 120.0, 28.0), s, t.small());
                x += kw + sw + 24.0;
            }
        }
        ui.text(
            rect(c.x, y - 14.0, c.w, 28.0),
            &if n == 1 { cx.t("1 window", "نافذة واحدة").to_string() } else { format!("{n} {}", cx.t("windows", "نوافذ")) },
            t.small().end(),
        );
    }
    fn tick(&mut self, _: &mut Cx) -> bool {
        false
    }
}
impl Switcher {
    /// Windows paints over our window, so a picture that is scrolled half away is not shown at all.
    fn thumb(&mut self, ui: &mut Ui, cx: &Cx, w: &Win, r: Rect, show: bool) -> bool {
        if w.minimized {
            return false;
        }
        let i = match self.thumbs.iter().position(|t| t.source == w.hwnd) {
            Some(i) => i,
            None => {
                let Some(t) = Thumb::new(cx.me, w.hwnd) else { return false };
                self.thumbs.push(t);
                self.thumbs.len() - 1
            }
        };
        let (sw, sh) = self.thumbs[i].size();
        if sw < 2 || sh < 2 {
            return false;
        }
        let k = (r.w / sw as f32).min(r.h / sh as f32);
        let b = ui.m(r.centered(sw as f32 * k, sh as f32 * k));
        let s = cx.my_scale;
        self.thumbs[i].place(PxRect::new((b.x * s) as i32, (b.y * s) as i32, (b.w * s) as i32, (b.h * s) as i32), if show { 1.0 } else { 0.0 });
        true
    }
}
pub fn menu(cx: &Cx, x: &Win) -> Vec<Item> {
    let h = x.hwnd;
    let mut v = vec![
        Item::new("arrow-up-right", cx.t("Switch to", "انتقال إليها"), Act::Activate(h)),
        if x.minimized {
            Item::new("maximize", cx.t("Restore", "استعادة"), Act::Activate(h))
        } else {
            Item::new("minus", cx.t("Minimize", "تصغير"), Act::Minimize(h))
        },
        Item::new(
            if x.maximized { "copy" } else { "square" },
            if x.maximized { cx.t("Restore size", "استعادة الحجم") } else { cx.t("Maximize", "تكبير") },
            Act::Maximize(h, !x.maximized),
        ),
        Item::new("pin", cx.t("Always on top", "دائمًا في المقدمة"), Act::Top(h, !x.top)).checked(x.top),
    ];
    if cx.cfg.zones.on && wins::resizable(h) {
        v.push(Item::line());
        for i in 0..rects_len(cx, x).min(5) {
            v.push(Item::new("layout-panel-left", format!("{} {}", cx.t("Zone", "منطقة"), i + 1), Act::Snap(h, i)));
        }
    }
    if cx.screens.len() > 1 {
        v.push(Item::line());
        for s in cx.screens.iter().filter(|s| s.handle != x.screen) {
            v.push(Item::new("monitor", format!("{} {}", cx.t("Move to", "نقل إلى"), cx.screen_name(s)), Act::MoveTo(h, s.handle)));
        }
    }
    v.push(Item::line());
    v.push(Item::new("x", cx.t("Close window", "إغلاق النافذة"), Act::CloseWin(h)).danger());
    v
}
fn rects_len(cx: &Cx, x: &Win) -> usize {
    crate::zones::rects(cx, cx.screen(x.screen)).len()
}
