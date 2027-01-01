//! One menu for everything, and the short messages above the dock.
use crate::shell::{Act, Cx, Item, PAD, View};
use dusk_ui::theme::radius;
use dusk_ui::ui::vk;
use dusk_ui::*;

pub struct Menu {
    items: Vec<Item>,
    pub size: (f32, f32),
    at: Option<usize>,
}
const ROW: f32 = 36.0;
/// What is longer can be scrolled.
const MOST: f32 = 600.0;
impl Menu {
    pub fn new(items: Vec<Item>, g: &mut Gfx) -> Menu {
        let st = Style::new(14.0, C::default());
        let w = items.iter().map(|i| g.measure(&i.label, &st, 1e4).0 + if i.hint.is_empty() { 0.0 } else { g.measure(&i.hint, &st, 1e4).0 + 26.0 }).fold(150.0, f32::max);
        let h: f32 = items.iter().map(|i| if i.act.is_none() { 11.0 } else { ROW }).sum();
        Menu { items, size: ((w + 78.0).min(440.0), (h + 16.0).min(MOST)), at: None }
    }
}
impl View for Menu {
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let r = rect(PAD, PAD, ui.w - 2.0 * PAD, ui.h - 2.0 * PAD);
        ui.shadow(r, radius::MENU, 14.0, 0.45);
        ui.glass(r, radius::MENU, Glass::Float);
        let real: Vec<usize> = (0..self.items.len()).filter(|i| self.items[*i].act.is_some() && !self.items[*i].off).collect();
        let n = real.len();
        let here = self.at.and_then(|a| real.iter().position(|i| *i == a));
        if n > 0 && ui.inp.key(vk::DOWN) {
            self.at = Some(real[here.map_or(0, |p| (p + 1) % n)]);
        }
        if n > 0 && ui.inp.key(vk::UP) {
            self.at = Some(real[here.map_or(n - 1, |p| (p + n - 1) % n)]);
        }
        let enter = ui.inp.key(vk::ENTER);
        let all: f32 = self.items.iter().map(|i| if i.act.is_none() { 11.0 } else { ROW }).sum();
        let view = rect(r.x, r.y + 8.0, r.w, r.h - 16.0);
        let long = all > view.h + 0.5;
        let mut y = view.y;
        if long {
            y -= ui.scroll(id("items", 0), view, all);
            if let Some(a) = self.at.filter(|_| ui.inp.key(vk::DOWN) || ui.inp.key(vk::UP)) {
                let top: f32 = self.items[..a].iter().map(|i| if i.act.is_none() { 11.0 } else { ROW }).sum();
                ui.scroll_into(id("items", 0), view.h, top, top + ROW);
            }
            ui.clip(view);
        }
        for (i, m) in self.items.iter().enumerate() {
            let Some(act) = &m.act else {
                ui.divider(r.x + 12.0, y + 5.0, r.w - 24.0);
                y += 11.0;
                continue;
            };
            let row = rect(r.x + 6.0, y, r.w - 12.0, ROW);
            let h = ui.touch(id("item", i), row, false);
            if h.hover {
                self.at = Some(i);
            }
            ui.fade = if m.off { 0.42 } else { 1.0 };
            if self.at == Some(i) && !m.off {
                ui.fill(row, 10.0, if m.danger { ui.t.bad.a(0.18) } else { ui.t.accent.a(0.34) });
            }
            let c = if m.danger { ui.t.bad } else { ui.t.text };
            ui.icon(if m.checked && m.icon.is_empty() { "check" } else { m.icon }, row.x + 12.0, row.cy(), 16.0, c);
            let st = Style::new(14.0, c);
            ui.text(rect(row.x + 40.0, y, row.w - 52.0, ROW), &m.label, st);
            if !m.hint.is_empty() {
                ui.text(rect(row.x + 40.0, y, row.w - 52.0, ROW), &m.hint, Style::new(13.0, ui.t.text2).end());
            } else if m.checked && !m.icon.is_empty() {
                ui.icon("check", row.r() - 26.0, row.cy(), 14.0, ui.t.accent2);
            }
            ui.fade = 1.0;
            if (h.click || (enter && self.at == Some(i))) && !m.off {
                cx.act(act.clone());
                cx.act(Act::CloseNamed("menu"));
            }
            y += ROW;
        }
        if long {
            ui.unclip();
        }
        if ui.inp.key(vk::ESC) {
            cx.act(Act::CloseNamed("menu"));
        }
    }
}
/// For the desktop itself: a right click on the bar or the dock.
pub fn desktop(cx: &Cx) -> Vec<Item> {
    let t = |a, b| cx.t(a, b).to_string();
    vec![
        Item::new("activity", t("Task Manager", "مدير المهام"), Act::App("tasks", String::new())),
        Item::new("folder", t("File Explorer", "مستكشف الملفات"), Act::App("files", String::new())),
        Item::new("app-window", t("Windows", "النوافذ"), Act::Toggle("windows")).hint(&cx.cfg.keys.windows),
        Item::new("monitor", t("Displays", "الشاشات"), Act::Toggle("displays")).hint(&cx.cfg.keys.displays),
        Item::new("layout-panel-left", t("Edit zones", "تحرير المناطق"), Act::ZoneEditor),
        Item::line(),
        Item::new("monitor", t("Bring lost windows back", "إعادة النوافذ الضائعة"), Act::RecoverWindows),
        Item::new("settings", t("Settings", "الإعدادات"), Act::App("settings", String::new())),
        Item::new("rotate-cw", t("Restart Dusk", "إعادة تشغيل Dusk"), Act::Restart),
        Item::new("power", t("Quit Dusk", "إنهاء Dusk"), Act::Quit),
    ]
}

pub struct Toast {
    text: String,
    pub w: f32,
}
impl Toast {
    pub fn new(s: &str, g: &mut Gfx, t: &Theme) -> Toast {
        let w = g.measure(s, &Style::new(14.0, t.text), 1e4).0 + 64.0;
        Toast { text: s.into(), w: w.min(900.0) }
    }
}
impl View for Toast {
    fn draw(&mut self, ui: &mut Ui, _: &mut Cx) {
        let r = rect(PAD, PAD, ui.w - 2.0 * PAD, ui.h - 2.0 * PAD);
        ui.shadow(r, 16.0, 12.0, 0.4);
        ui.glass(r, 16.0, Glass::Float);
        ui.icon("info", r.x + 17.0, r.cy(), 17.0, ui.t.blue);
        ui.text(rect(r.x + 44.0, r.y, r.w - 56.0, r.h), &self.text, Style::new(14.0, ui.t.text));
    }
}
