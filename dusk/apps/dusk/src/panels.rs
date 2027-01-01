//! What opens below the bar: prayer times, languages, the profile, the control center, the calendar.
use crate::bar::volume_icon;
use crate::shell::{Act, Cx, PAD, View};
use dusk_core::dates::hijri_month;
use dusk_core::{prayer, text};
use dusk_platform::screens::Screen;
use dusk_platform::session::Power;
use dusk_ui::theme::radius;
use dusk_ui::ui::vk;
use dusk_ui::*;

pub enum At {
    /// In the middle of the screen, this far from its top.
    Middle(f32),
    /// Below the button that was clicked.
    Anchor,
}
pub fn make(name: &'static str, cx: &mut Cx, s: &Screen, k: f32) -> Option<(Box<dyn View>, (f32, f32), At)> {
    let (sw, sh) = (s.full.w as f32 / k, s.full.h as f32 / k);
    let fit = |w: f32, h: f32| (w.min(sw - 32.0), h.min(sh - 190.0));
    Some(match name {
        "start" => (Box::new(crate::start::Start::new(cx)), fit(715.0, 685.0), At::Middle(95.0)),
        "windows" => (Box::new(crate::switcher::Switcher::new(cx)), fit(1160.0, 698.0), At::Middle(88.0)),
        "displays" => (Box::new(crate::displays::Displays::new(cx)), fit(1172.0, 674.0), At::Middle(97.0)),
        "prayer" => {
            let fast = cx.fast().is_some();
            (Box::new(Prayers(fast)), (313.0, if cx.prayer.is_some() { 394.0 + if fast { 62.0 } else { 0.0 } } else { 168.0 }), At::Anchor)
        }
        "language" => (Box::new(Languages), (300.0, 128.0 + 46.0 * cx.layouts.len().clamp(1, 9) as f32), At::Anchor),
        "profile" => (Box::new(Profile), (296.0, 298.0), At::Anchor),
        "control" => {
            cx.fetch_bright();
            let more = if cx.track.is_some() { 82.0 } else { 0.0 } + if cx.daily.bright.is_some() { 42.0 } else { 0.0 };
            (Box::new(Control(cx.daily.bright.is_some())), (340.0, 338.0 + 58.0 + more), At::Anchor)
        }
        "timers" => (Box::new(crate::daily::Panel::new(cx)), crate::daily::SIZE, At::Anchor),
        "clips" => (Box::new(crate::clips::Panel::default()), crate::clips::SIZE, At::Anchor),
        "calendar" => (Box::new(Month(0)), (330.0, 344.0), At::Anchor),
        _ => return None,
    })
}
pub fn sheet(ui: &mut Ui, cx: &mut Cx, q: f32, g: Glass) -> Rect {
    let r = rect(PAD, PAD, ui.w - 2.0 * PAD, ui.h - 2.0 * PAD);
    ui.shadow(r, q, 14.0, 0.42);
    ui.glass(r, q, g);
    ui.touch(id("sheet", 0), r, false);
    if ui.inp.key(vk::ESC) {
        cx.act(Act::ClosePopups);
    }
    r
}
fn row(ui: &mut Ui, n: usize, r: Rect, icon: &str, label: &str, hint: &str, c: C) -> bool {
    let h = ui.hit(id("row", n), r);
    ui.wash(id("row", n), r, 10.0, &h);
    ui.icon(icon, r.x + 11.0, r.cy(), 17.0, c);
    ui.text(rect(r.x + 41.0, r.y, r.w - 50.0, r.h), label, Style::new(14.5, c));
    ui.text(rect(r.x, r.y, r.w - 12.0, r.h), hint, ui.t.small().end());
    h.click
}

/// With room for how long it is until iftar.
struct Prayers(bool);
impl View for Prayers {
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let (ar, t) = (cx.ar(), ui.t.clone());
        let r = sheet(ui, cx, radius::PANEL, Glass::Panel);
        let c = r.inset(18.0, 0.0);
        let Some(p) = cx.prayer.clone() else {
            ui.text(rect(c.x, r.y + 16.0, c.w, 30.0), cx.t("Prayer times", "أوقات الصلاة"), t.head());
            ui.text(
                rect(c.x, r.y + 52.0, c.w, 48.0),
                cx.t("Dusk needs to know your town. It is kept only on this PC.", "يحتاج Dusk إلى معرفة مدينتك. تُحفظ على هذا الجهاز فقط."),
                t.small().wrap(),
            );
            if ui.button(id("town", 0), rect(c.x, r.b() - 52.0, 160.0, 36.0), "globe", cx.t("Choose town", "اختيار المدينة"), Btn::Primary) {
                cx.act(Act::App("settings", "prayer".into()));
                cx.act(Act::ClosePopups);
            }
            return;
        };
        let town = cx.place().map(|p| p.name.clone()).unwrap_or_default();
        ui.text(rect(c.x, r.y + 13.0, c.w, 30.0), &town, t.head());
        ui.text(rect(c.x, r.y + 38.0, c.w, 22.0), &format!("{} {} {}", cx.hijri.d, hijri_month(cx.hijri.m, ar), cx.hijri.y), t.small());
        let mut top = r.y + 70.0;
        if self.0 {
            if let Some(f) = cx.fast() {
                crate::faith::line(ui, cx, rect(r.x + 10.0, top, r.w - 20.0, 52.0), &f);
            }
            top += 62.0;
        }
        for i in 0..6 {
            let q = rect(r.x + 10.0, top + i as f32 * 40.0, r.w - 20.0, 38.0);
            let on = i == p.next;
            if on {
                ui.fill(q, 11.0, t.warn.a(0.15));
                ui.stroke(q, 11.0, t.warn.a(0.35), 1.0);
            }
            let gone = p.at[i] * 60 <= cx.now.sec && !on;
            let col = if on {
                t.warn
            } else if gone {
                t.text3
            } else {
                t.text
            };
            ui.icon(prayer::ICONS[i], q.x + 12.0, q.cy(), 17.0, if on { t.warn } else { t.text2 });
            ui.text(rect(q.x + 42.0, q.y, 120.0, q.h), prayer::NAMES[ar as usize][i], Style::new(14.5, col).weight(if on { 600 } else { 400 }));
            if on {
                ui.text(rect(q.x + 110.0, q.y, 110.0, q.h), &prayer::left_text(p.left, ar), Style::new(12.5, t.warn).center().tab());
            }
            ui.text(rect(q.x, q.y, q.w - 14.0, q.h), &cx.clock(p.at[i]), Style::new(14.5, col).weight(if on { 600 } else { 450 }).end().tab());
        }
        ui.divider(c.x, r.b() - 78.0, c.w);
        let part = cx.part_now();
        if row(ui, 21, rect(r.x + 8.0, r.b() - 74.0, r.w - 16.0, 34.0), "book-open", crate::faith::name(part, ar), "", t.text2) {
            crate::faith::open(cx, part);
            cx.act(Act::ClosePopups);
        }
        if row(ui, 20, rect(r.x + 8.0, r.b() - 40.0, r.w - 16.0, 34.0), "settings-2", cx.t("Prayer settings", "إعدادات الصلاة"), "", t.text2) {
            cx.act(Act::App("settings", "prayer".into()));
            cx.act(Act::ClosePopups);
        }
    }
}
struct Languages;
impl View for Languages {
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let t = ui.t.clone();
        let r = sheet(ui, cx, radius::PANEL, Glass::Panel);
        ui.text(rect(r.x + 18.0, r.y + 12.0, r.w, 34.0), cx.t("Input language", "لغة الإدخال"), t.head());
        let x = ui.keycap(r.r() - 16.0, r.y + 29.0, "Space");
        ui.keycap(x, r.y + 29.0, "Win");
        let v = cx.layouts.clone();
        for (i, l) in v.iter().take(9).enumerate() {
            let q = rect(r.x + 10.0, r.y + 58.0 + i as f32 * 46.0, r.w - 20.0, 43.0);
            let on = l.id == cx.layout.id || (cx.layout.id == 0 && i == 0);
            if on {
                ui.fill(q, 12.0, t.accent.a(0.40));
                ui.stroke(q, 12.0, t.accent2.a(0.45), 1.0);
            }
            let h = ui.hit(id("l", i), q);
            ui.wash(id("l", i), q, 12.0, &h);
            ui.text(rect(q.x + 14.0, q.y, 36.0, q.h), &l.short, t.strong());
            ui.text(rect(q.x + 54.0, q.y, q.w - 90.0, q.h), &l.name, t.body());
            if on {
                ui.icon("check", q.r() - 30.0, q.cy(), 16.0, t.text);
            }
            if h.click {
                cx.layout = l.clone();
                cx.act(Act::Layout(l.id));
                cx.act(Act::ClosePopups);
            }
        }
        ui.divider(r.x + 16.0, r.b() - 50.0, r.w - 32.0);
        if row(ui, 30, rect(r.x + 8.0, r.b() - 44.0, r.w - 16.0, 36.0), "settings-2", cx.t("Language settings", "إعدادات اللغة"), "", t.text) {
            cx.act(Act::Open(dusk_core::config::Pin { target: "ms-settings:regionlanguage".into(), ..Default::default() }));
        }
    }
}
struct Profile;
impl View for Profile {
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let t = ui.t.clone();
        let r = sheet(ui, cx, radius::PANEL, Glass::Panel);
        let u = cx.user.clone();
        ui.avatar(r.x + 21.0, r.y + 45.0, 48.0, &u.name);
        ui.text(rect(r.x + 82.0, r.y + 20.0, r.w - 96.0, 30.0), &u.name, t.head().size(17.0));
        ui.text(rect(r.x + 82.0, r.y + 46.0, r.w - 96.0, 22.0), &u.account, t.small());
        ui.divider(r.x + 12.0, r.y + 87.0, r.w - 24.0);
        let go = |s: &str| Act::Open(dusk_core::config::Pin { target: s.into(), ..Default::default() });
        let rows = [
            ("user", cx.t("Manage profile", "إدارة الملف الشخصي"), "", go("ms-settings:yourinfo")),
            ("palette", cx.t("Personalization", "التخصيص"), "", Act::App("settings", "appearance".into())),
            ("users", cx.t("Switch account", "تبديل الحساب"), "", Act::Power(Power::SwitchUser)),
            ("lock", cx.t("Lock", "قفل"), "Win L", Act::Power(Power::Lock)),
            ("log-out", cx.t("Sign out", "تسجيل الخروج"), "", Act::Power(Power::SignOut)),
        ];
        let mut hit = None;
        for (i, (icon, label, hint, a)) in rows.into_iter().enumerate() {
            let y = r.y + 97.0 + i as f32 * 35.0 + if i > 2 { 17.0 } else { 0.0 };
            if row(ui, i, rect(r.x + 10.0, y, r.w - 20.0, 35.0), icon, label, hint, t.text) {
                hit = Some(a);
            }
        }
        ui.divider(r.x + 12.0, r.y + 210.0, r.w - 24.0);
        if let Some(a) = hit {
            cx.act(a);
            cx.act(Act::ClosePopups);
        }
    }
}
/// Whether there is room for the brightness.
struct Control(bool);
impl View for Control {
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        cx.work.want(1000, false);
        let t = ui.t.clone();
        let r = sheet(ui, cx, radius::PANEL, Glass::Panel);
        let c = r.inset(16.0, 0.0);
        let go = |s: &str| Act::Open(dusk_core::config::Pin { target: s.into(), ..Default::default() });
        // ---- eight switches
        let net = cx.net.clone();
        let dark = ui.t.dark;
        let mic = cx.mic;
        let cells: [(&str, String, bool, Option<Act>); 8] = [
            (
                if net.as_ref().is_some_and(|n| n.wireless) { "wifi" } else { "network" },
                net.as_ref().map_or(cx.t("Offline", "غير متصل").into(), |n| n.name.clone()),
                net.is_some(),
                Some(go("ms-settings:network")),
            ),
            ("bluetooth", "Bluetooth".into(), false, Some(go("ms-settings:bluetooth"))),
            (
                if mic.is_some_and(|m| m.mute) { "mic-off" } else { "mic" },
                cx.t("Mic", "الميكروفون").into(),
                mic.is_some_and(|m| !m.mute),
                mic.map(|m| Act::Mute(true, !m.mute)),
            ),
            ("moon", cx.t("Dark", "داكن").into(), dark, None),
            ("layout-panel-left", cx.t("Zones", "المناطق").into(), cx.cfg.zones.on, None),
            ("languages", if cx.ar() { "English".into() } else { "العربية".into() }, false, None),
            ("lamp", cx.t("Night light", "ضوء ليلي").into(), crate::modes::lit(cx), None),
            (if cx.cfg.quiet { "bell-off" } else { "bell" }, cx.t("Quiet", "هدوء").into(), cx.cfg.quiet, None),
        ];
        let w = (c.w - 24.0) / 4.0;
        for (i, (icon, label, on, a)) in cells.into_iter().enumerate() {
            let b = rect(c.x + (i % 4) as f32 * (w + 8.0), r.y + 16.0 + (i / 4) as f32 * 72.0, w, 64.0);
            let h = ui.hit(id("cell", i), b);
            ui.fill(b, 13.0, if on { t.accent.a(0.62) } else { t.fill.fade(1.3) });
            ui.stroke(b, 13.0, t.line, 1.0);
            ui.wash(id("cell", i), b, 13.0, &h);
            ui.icon(icon, b.cx() - 9.0, b.y + 23.0, 18.0, t.text);
            ui.text(rect(b.x + 4.0, b.y + 36.0, b.w - 8.0, 22.0), &label, Style::new(12.0, t.text).center());
            if !h.click {
                continue;
            }
            match (i, a) {
                (_, Some(a)) => cx.act(a),
                (3, _) => {
                    cx.cfg.appearance.mode = if dark { dusk_core::config::Mode::Light } else { dusk_core::config::Mode::Dark };
                    cx.act(Act::Relook);
                }
                (4, _) => {
                    cx.cfg.zones.on = !cx.cfg.zones.on;
                    cx.save();
                    ui.again();
                }
                (5, _) => {
                    cx.cfg.general.arabic = !cx.cfg.general.arabic;
                    cx.act(Act::Relook);
                }
                (6, _) => {
                    let on = crate::modes::lit(cx);
                    crate::modes::by_hand(cx, !on);
                }
                (7, _) => {
                    cx.cfg.quiet = !cx.cfg.quiet;
                    cx.save();
                    ui.again();
                }
                _ => {}
            }
        }
        // ---- modes: a click on the one that is on brings everything back
        let list: Vec<_> = cx.cfg.modes.list.iter().map(|m| (m.id.clone(), m.icon.clone(), dusk_core::modes::name(m, cx.ar()), crate::modes::about(cx, m))).collect();
        let n = list.len() as f32 + 1.0;
        let w = (c.w - 46.0 - (n - 1.0) * 6.0) / (n - 1.0).max(1.0);
        for (i, (who, icon, name, about)) in list.into_iter().enumerate() {
            let b = rect(c.x + i as f32 * (w + 6.0), r.y + 164.0, w, 46.0);
            let on = cx.cfg.modes.now == who;
            let h = ui.hit(id("mode", i), b);
            ui.fill(b, 13.0, if on { t.accent.a(0.62) } else { t.fill.fade(1.3) });
            ui.stroke(b, 13.0, t.line, 1.0);
            ui.wash(id("mode", i), b, 13.0, &h);
            if w > 64.0 {
                ui.icon(&icon, b.x + 11.0, b.cy(), 17.0, t.text);
                ui.text(rect(b.x + 34.0, b.y, b.w - 40.0, b.h), &name, Style::new(12.5, t.text));
            } else {
                ui.icon_in(&icon, b, 17.0, t.text);
            }
            let tip = if on {
                cx.t("Click: back to how it was", "انقر: العودة كما كان").to_string()
            } else if about.is_empty() {
                cx.t("Choose what it does", "اختر ما يفعله").to_string()
            } else {
                format!("{name}: {about}")
            };
            ui.tip(id("mode", i), b, h.hover, &tip);
            if h.click {
                crate::modes::toggle(cx, &who);
                ui.again();
            }
        }
        if ui.icon_button(id("modes", 0), rect(c.r() - 38.0, r.y + 168.0, 38.0, 38.0), "settings-2", 17.0, cx.t("Modes and night light", "الأوضاع والضوء الليلي"))
        {
            cx.act(Act::App("settings", "modes".into()));
        }
        // ---- sound
        let mut y = r.y + 226.0;
        match cx.volume {
            Some(v) => {
                if ui.icon_button(id("mute", 0), rect(c.x - 4.0, y, 34.0, 34.0), volume_icon(cx.volume), 18.0, cx.t("Mute", "كتم")) {
                    cx.act(Act::Mute(false, !v.mute));
                }
                let mut l = if v.mute { 0.0 } else { v.level };
                if ui.slider(id("vol", 0), rect(c.x + 42.0, y, c.w - 90.0, 34.0), &mut l) {
                    cx.act(Act::Volume(l));
                    ui.again();
                }
                ui.text(rect(c.r() - 44.0, y, 44.0, 34.0), &format!("{:.0}%", l * 100.0), t.small().end().tab());
            }
            None => drop(ui.text(rect(c.x, y, c.w, 34.0), cx.t("No sound device", "لا يوجد جهاز صوت"), t.small())),
        }
        if self.0 {
            y += 42.0;
            let mut v = cx.daily.bright.unwrap_or(0.5);
            ui.icon("sun", c.x + 4.0, y + 17.0, 18.0, t.text);
            if ui.slider(id("bright", 0), rect(c.x + 42.0, y, c.w - 90.0, 34.0), &mut v) {
                cx.set_bright(v);
                ui.again();
            }
            ui.text(rect(c.r() - 44.0, y, 44.0, 34.0), &format!("{:.0}%", v * 100.0), t.small().end().tab());
        }
        y += 46.0;
        // ---- what plays
        if let Some(k) = cx.track.clone() {
            let b = rect(c.x, y, c.w, 70.0);
            ui.card(b);
            let pic = rect(b.x + 9.0, b.y + 9.0, 52.0, 52.0);
            if !ui.image("cover", pic, 10.0) {
                ui.tile(pic, "audio");
            }
            ui.text(rect(pic.r() + 11.0, b.y + 12.0, b.w - 190.0, 22.0), &k.title, t.strong().size(13.5));
            ui.text(rect(pic.r() + 11.0, b.y + 35.0, b.w - 190.0, 20.0), &k.artist, t.small().size(12.5));
            for (i, (n, d)) in [("skip-back", -1), (if k.playing { "pause" } else { "play" }, 0), ("skip-forward", 1)].into_iter().enumerate() {
                if ui.icon_button(id("m", i), rect(b.r() - 108.0 + i as f32 * 34.0, b.y + 19.0, 32.0, 32.0), n, 16.0, "") {
                    cx.act(Act::Media(d));
                }
            }
            y += 82.0;
        }
        // ---- the PC in three numbers
        ui.divider(c.x, y, c.w);
        let s = cx.live.now.clone();
        let mem = 100.0 * s.mem_used as f32 / s.mem_total.max(1) as f32;
        for (i, (n, v, c0)) in [
            ("CPU", format!("{:.0}%", s.cpu), t.blue),
            (cx.t("Memory", "الذاكرة"), format!("{mem:.0}%"), t.purple),
            ("GPU", s.gpu.map_or("—".into(), |g| format!("{g:.0}%")), t.bad),
        ]
        .into_iter()
        .enumerate()
        {
            let b = rect(c.x + i as f32 * c.w / 3.0, y + 8.0, c.w / 3.0, 46.0);
            ui.text(rect(b.x, b.y, b.w, 24.0), &v, Style::new(17.0, c0).weight(550).center().tab());
            ui.text(rect(b.x, b.y + 23.0, b.w, 20.0), n, Style::new(12.0, t.text2).center());
        }
        y += 60.0;
        let (b, p) = (cx.battery.clone(), c.w - 92.0);
        if let Some(b) = b {
            ui.icon(if b.charging { "battery-charging" } else { "battery" }, c.x, y + 17.0, 18.0, t.ok);
            ui.text(rect(c.x + 26.0, y, p, 34.0), &format!("{}%", b.percent), t.small().tab());
        } else {
            ui.text(rect(c.x, y, p, 34.0), &format!("↓ {}   ↑ {}", text::bits(s.down), text::bits(s.up)), t.small().tab());
        }
        if ui.icon_button(id("tasks", 0), rect(c.r() - 74.0, y, 34.0, 34.0), "activity", 17.0, cx.t("Task Manager", "مدير المهام")) {
            cx.act(Act::App("tasks", String::new()));
        }
        if ui.icon_button(id("set", 0), rect(c.r() - 36.0, y, 34.0, 34.0), "settings", 17.0, cx.t("Settings", "الإعدادات")) {
            cx.act(Act::App("settings", String::new()));
        }
    }
}
struct Month(i32);
impl View for Month {
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let r = sheet(ui, cx, radius::PANEL, Glass::Panel);
        crate::desk::calendar(ui, cx, rect(r.x + 18.0, r.y + 14.0, r.w - 36.0, 284.0), self.0);
        let (a, b) = (ui.dir("chevron-right", "chevron-left"), ui.dir("chevron-left", "chevron-right"));
        if ui.icon_button(id("prev", 0), rect(r.r() - 88.0, r.y + 12.0, 32.0, 32.0), a, 16.0, "") || ui.inp.wheel.1 > 0.0 {
            self.0 -= 1;
            ui.again();
        }
        if ui.icon_button(id("next", 0), rect(r.r() - 50.0, r.y + 12.0, 32.0, 32.0), b, 16.0, "") || ui.inp.wheel.1 < 0.0 {
            self.0 += 1;
            ui.again();
        }
        let ar = cx.ar();
        ui.divider(r.x + 16.0, r.b() - 42.0, r.w - 32.0);
        ui.text(rect(r.x + 18.0, r.b() - 40.0, r.w, 36.0), &format!("{} {} {}", cx.hijri.d, hijri_month(cx.hijri.m, ar), cx.hijri.y), ui.t.small());
        if ui.icon_button(id("timers", 0), rect(r.r() - 48.0, r.b() - 38.0, 32.0, 32.0), "alarm-clock", 16.0, cx.t("Timers and reminders", "المؤقتات والتذكيرات"))
        {
            cx.act(Act::Toggle("timers"));
        }
        if self.0 != 0 && ui.button(id("today", 0), rect(r.r() - 128.0, r.b() - 36.0, 74.0, 28.0), "", cx.t("Today", "اليوم"), Btn::Plain) {
            self.0 = 0;
            ui.again();
        }
    }
}
