//! What was copied lately, to choose from. Kept in memory only; what password managers mark is never taken.
use crate::panels::sheet;
use crate::shell::{Act, Cx, View};
use dusk_core::clips::short;
use dusk_ui::theme::radius;
use dusk_ui::ui::vk;
use dusk_ui::*;

pub const SIZE: (f32, f32) = (420.0, 500.0);
const ROW: f32 = 54.0;
#[derive(Default)]
pub struct Panel {
    at: usize,
}
impl View for Panel {
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let t = ui.t.clone();
        let r = sheet(ui, cx, radius::PANEL, Glass::Panel);
        ui.text(rect(r.x + 20.0, r.y + 14.0, r.w, 34.0), cx.t("Clipboard", "الحافظة"), t.head());
        if ui.icon_button(id("set", 0), rect(r.r() - 48.0, r.y + 14.0, 34.0, 34.0), "settings-2", 16.0, cx.t("Settings", "الإعدادات")) {
            cx.act(Act::App("settings", "daily".into()));
        }
        let v = cx.daily.clips.0.clone();
        if !v.is_empty()
            && ui.icon_button(id("clear", 0), rect(r.r() - 86.0, r.y + 14.0, 34.0, 34.0), "trash-2", 16.0, cx.t("Clear all but the pinned", "مسح الكل عدا المثبت"))
        {
            cx.daily.clips.clear();
            ui.again();
        }
        let foot = if cx.cfg.clipboard.on {
            cx.t("In memory only, gone when Dusk ends.", "في الذاكرة فقط، وتختفي بإغلاق Dusk.")
        } else {
            cx.t("Switched off in the settings.", "معطلة من الإعدادات.")
        };
        ui.divider(r.x + 16.0, r.b() - 40.0, r.w - 32.0);
        ui.text(rect(r.x + 20.0, r.b() - 38.0, r.w - 40.0, 34.0), foot, t.small());
        let view = rect(r.x + 10.0, r.y + 56.0, r.w - 20.0, r.h - 100.0);
        if v.is_empty() {
            ui.icon_in("clipboard", rect(r.x, r.cy() - 50.0, r.w, 44.0), 32.0, t.text3);
            ui.text(rect(r.x, r.cy() + 4.0, r.w, 24.0), cx.t("What you copy appears here", "ما تنسخه يظهر هنا"), t.small().center());
            return;
        }
        self.at = self.at.min(v.len() - 1);
        if ui.inp.key(vk::DOWN) {
            self.at = (self.at + 1) % v.len();
        }
        if ui.inp.key(vk::UP) {
            self.at = (self.at + v.len() - 1) % v.len();
        }
        let mut take = ui.inp.key(vk::ENTER).then_some(self.at);
        let drop = ui.inp.key(vk::DEL).then_some(self.at);
        let sc = ui.scroll(id("list", 0), view, v.len() as f32 * ROW);
        ui.scroll_into(id("list", 0), view.h, self.at as f32 * ROW, self.at as f32 * ROW + ROW);
        ui.clip(view);
        for (i, c) in v.iter().enumerate() {
            let b = rect(view.x, view.y + i as f32 * ROW - sc, view.w, ROW - 4.0);
            if !ui.visible(b) {
                continue;
            }
            let n = id("clip", i);
            let h = ui.hit(n, b);
            if i == self.at {
                ui.fill(b, 12.0, t.accent.a(0.30));
            }
            ui.wash(n, b, 12.0, &h);
            let lines = c.text.trim().lines().count();
            let about =
                if lines > 1 { format!("{lines} {}", cx.t("lines", "أسطر")) } else { format!("{} {}", c.text.chars().count(), cx.t("letters", "حرفًا")) };
            ui.text(rect(b.x + 13.0, b.y + 5.0, b.w - 95.0, 22.0), &short(&c.text), t.body());
            ui.text(rect(b.x + 13.0, b.y + 26.0, b.w - 95.0, 19.0), &about, t.small().size(12.0));
            // Buttons lie above the line, so a click on them is not a click on it.
            if ui.icon_button(
                id("pin", i),
                rect(b.r() - 76.0, b.y + 8.0, 34.0, 34.0),
                if c.pinned { "pin-off" } else { "pin" },
                15.0,
                if c.pinned { cx.t("Unpin", "إلغاء التثبيت") } else { cx.t("Keep", "تثبيت") },
            ) {
                cx.daily.clips.0[i].pinned = !c.pinned;
                ui.again();
            } else if ui.icon_button(id("del", i), rect(b.r() - 42.0, b.y + 8.0, 34.0, 34.0), "x", 15.0, cx.t("Remove", "إزالة")) {
                cx.daily.clips.0.remove(i);
                ui.unclip();
                return ui.again();
            } else if h.click {
                take = Some(i);
            }
        }
        ui.unclip();
        if let Some(i) = drop {
            cx.daily.clips.0.remove(i);
            ui.again();
        }
        if let Some(c) = take.and_then(|i| v.get(i)) {
            cx.act(Act::Paste(c.text.clone()));
        }
    }
}
