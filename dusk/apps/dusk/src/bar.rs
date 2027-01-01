//! The bar at the top: which program is in front, the next prayer, the time, and the way into the panels.
use crate::daily::{Isle, Phase, digits};
use crate::shell::{Act, Cx, View};
use dusk_core::dates::{hijri_month, month_name, weekday_name};
use dusk_core::prayer;
use dusk_platform::screens::Screen;
use dusk_ui::theme::radius;
use dusk_ui::*;

const H: f32 = 46.0;
const M: f32 = 10.0;

pub fn place(s: &Screen, k: f32) -> PxRect {
    let f = |v: f32| (v * k).round() as i32;
    PxRect::new(s.full.x + f(16.0 - M), s.full.y + f(12.0 - M), s.full.w - f(2.0 * (16.0 - M)), f(H + 2.0 * M + 4.0))
}

#[derive(Default)]
pub struct Bar;

fn net_icon(cx: &Cx) -> (&'static str, String) {
    match &cx.net {
        Some(a) => (if a.wireless { "wifi" } else { "network" }, format!("{} · {}", a.name, a.device)),
        None => ("wifi-off", cx.t("No connection", "لا يوجد اتصال").into()),
    }
}
pub fn volume_icon(v: Option<dusk_platform::media::Volume>) -> &'static str {
    match v {
        Some(v) if v.mute || v.level < 0.005 => "volume-x",
        Some(v) if v.level < 0.5 => "volume-1",
        Some(_) => "volume-2",
        None => "volume-x",
    }
}

impl View for Bar {
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let ar = cx.ar();
        let r = rect(M, M, ui.w - 2.0 * M, H);
        ui.shadow(r, radius::BAR, 7.0, 0.30);
        ui.glass(r, radius::BAR, Glass::Shell);
        if ui.hit(id("bar", 0), r).right {
            let at = (ui.mouse().0, r.b());
            let at = cx.px(ui, at.0, at.1);
            let v = crate::menu::desktop(cx);
            cx.act(Act::Menu(v, at));
        }
        let (cy, t) = (r.cy(), ui.t.clone());
        let bold = Style::new(14.0, t.text).weight(550);
        let c = cx.cfg.bar.clone();
        let wide = ui.w > 900.0;

        // The middle first, so that both sides know where they have to end.
        let n = cx.now;
        let clock = if c.seconds { format!("{}:{:02}", cx.clock(n.sec / 60), n.sec % 60) } else { cx.clock(n.sec / 60) };
        let day = format!("{}{} {} {}", weekday_name(n.day.weekday(), ar, !ar), if ar { "،" } else { "," }, n.day.d, month_name(n.day.m, ar, !ar));
        let hij = format!("{} {}", cx.hijri.d, hijri_month(cx.hijri.m, ar));
        let (b2, s2) = (bold.tab(), Style::new(14.0, t.text).weight(450));
        let (w1, w2, w3) = (ui.measure(&clock, &b2), ui.measure(&day, &s2), ui.measure(&hij, &s2));
        let isle = cx.daily.isle.as_ref().map(|i| i.0.clone());
        let words = match &isle {
            Some(Isle::Volume(v, mute)) => {
                if *mute {
                    cx.t("Sound off", "الصوت مكتوم").into()
                } else {
                    format!("{:.0}%", v * 100.0)
                }
            }
            Some(Isle::Mic(mute)) => {
                if *mute { cx.t("Microphone off", "الميكروفون مكتوم") } else { cx.t("Microphone on", "الميكروفون يعمل") }.into()
            }
            Some(Isle::Track(s)) | Some(Isle::Lang(s)) => s.clone(),
            None => String::new(),
        };
        let all = if isle.is_some() {
            ui.measure(&words, &s2).min(300.0) + 34.0 + if matches!(isle, Some(Isle::Volume(_, false))) { 124.0 } else { 0.0 }
        } else if wide {
            w1 + 31.0 + w2 + 24.0 + w3
        } else {
            w1 + 24.0 + w2
        };
        let all = ui.anim(id("isle", 0), all, dusk_core::anim::speed::MENU);
        let x = (ui.w - all) / 2.0;
        let mid = rect(x - 14.0, r.y + 6.0, all + 28.0, H - 12.0);
        let h = ui.hit(id("clock", 0), mid);
        ui.wash(id("clock", 0), mid, 11.0, &h);
        if let Some(i) = &isle {
            ui.fill(mid, 17.0, t.press);
            ui.clip(mid);
            let icon = match i {
                Isle::Volume(v, mute) => volume_icon(Some(dusk_platform::media::Volume { level: *v, mute: *mute })),
                Isle::Mic(mute) => {
                    if *mute {
                        "mic-off"
                    } else {
                        "mic"
                    }
                }
                Isle::Track(_) => "music",
                Isle::Lang(_) => "languages",
            };
            ui.icon(icon, x + 1.0, cy, 17.0, t.blue);
            let mut x = x + 30.0;
            if let Isle::Volume(v, false) = i {
                let v = ui.anim(id("isle", 1), *v, dusk_core::anim::speed::HOVER);
                ui.bar(rect(x, cy - 3.0, 110.0, 6.0), v, t.accent2);
                x += 124.0;
            }
            ui.text(rect(x, r.y, (mid.r() - 8.0 - x).max(0.0), H), &words, s2.tab());
            ui.unclip();
        } else {
            ui.text(rect(x, r.y, w1 + 4.0, H), &clock, b2);
            ui.vline(x + w1 + 15.0, cy - 10.0, 20.0);
            ui.text(rect(x + w1 + 31.0, r.y, w2 + 4.0, H), &day, s2);
        }
        if wide && isle.is_none() {
            ui.circle(x + w1 + 31.0 + w2 + 12.0, cy, 1.4, t.text2);
            ui.text(rect(x + w1 + 31.0 + w2 + 24.0, r.y, w3 + 4.0, H), &hij, s2);
        }
        if h.click {
            cx.anchor = cx.px(ui, mid.cx(), 0.0).0;
            cx.act(Act::Toggle("calendar"));
        }

        // ---- what runs by itself, and who listens or looks
        let mut end = mid.r() + 4.0;
        let runs = match (&cx.daily.timer, crate::daily::off_words(cx)) {
            (_, Some(s)) => Some(("power", t.bad, s)),
            (Some(k), _) => Some((if k.phase == Phase::Break { "coffee" } else { "timer" }, if k.phase == Phase::Plain { t.warn } else { t.ok }, digits(k.left()))),
            _ if cx.daily.watch.running() => Some(("timer", t.blue, digits(cx.daily.watch.sec().floor()))),
            _ => None,
        };
        if let Some((icon, c, s)) = runs {
            let w = ui.measure(&s, &b2) + 42.0;
            let b = rect(end, r.y + 7.0, w, H - 14.0);
            let h = ui.hit(id("timer", 0), b);
            ui.fill(b, 11.0, c.a(0.16));
            ui.wash(id("timer", 0), b, 11.0, &h);
            ui.icon(icon, b.x + 9.0, cy, 15.0, c);
            ui.text(rect(b.x + 30.0, r.y, w - 30.0, H), &s, b2);
            if h.click {
                cx.anchor = cx.px(ui, b.cx(), 0.0).0;
                cx.act(Act::Toggle("timers"));
            }
            end = b.r() + 6.0;
        }
        let mut counted = false;
        if let Some(f) = cx.fast_in_bar() {
            // In words if there is room, otherwise only the time; the buttons at the end come first.
            let room = r.r() - 14.0 - 37.0 * c.right.len() as f32 - end - 44.0;
            let (long, short) = (dusk_core::faith::words(&f, ar), dusk_core::faith::left(f.left, ar));
            let s = [long.clone(), short].into_iter().map(|s| (ui.measure(&s, &b2), s)).find(|s| s.0 <= room);
            if let Some((w, s)) = s {
                let b = rect(end, r.y + 7.0, w + 42.0, H - 14.0);
                let h = ui.hit(id("fast", 0), b);
                ui.fill(b, 11.0, t.accent.a(0.18));
                ui.wash(id("fast", 0), b, 11.0, &h);
                ui.icon(crate::faith::icon(&f), b.x + 9.0, cy, 15.0, t.accent2);
                ui.text(rect(b.x + 30.0, r.y, w + 4.0, H), &s, b2);
                ui.tip(id("fast", 0), b, h.hover, &format!("{long} · {}", cx.clock(f.at)));
                if h.click {
                    cx.anchor = cx.px(ui, b.cx(), 0.0).0;
                    cx.act(Act::Toggle("prayer"));
                }
                end = b.r() + 6.0;
                counted = true;
            }
        }
        if cx.cfg.daily.uses {
            for (i, camera) in [true, false].into_iter().enumerate() {
                let who: Vec<String> = cx.daily.uses.iter().filter(|u| u.camera == camera).map(|u| u.who.clone()).collect();
                if who.is_empty() {
                    continue;
                }
                let mut names: Vec<String> = who
                    .iter()
                    .map(|w| {
                        if w.contains('\\') {
                            cx.names.entry(w.clone()).or_insert_with(|| dusk_platform::apps::program_name(w)).clone()
                        } else {
                            w.split('_').next().unwrap_or(w).to_string()
                        }
                    })
                    .collect();
                names.dedup();
                let b = rect(end, r.y + 8.0, 30.0, H - 16.0);
                let h = ui.touch(id("uses", i), b, false);
                let c = if camera { t.ok } else { t.warn };
                ui.fill(b, 10.0, c.a(0.18));
                ui.icon_in(if camera { "camera" } else { "mic" }, b, 15.0, c);
                let what =
                    if camera { cx.t("Uses the camera", "يستخدم الكاميرا") } else { cx.t("Uses the microphone", "يستخدم الميكروفون") };
                ui.tip(id("uses", i), b, h.hover, &format!("{what}: {}", names.join(", ")));
                end = b.r() + 5.0;
            }
        }

        // ---- where one is
        let mut x = r.x + 8.0;
        let logo = rect(x, r.y + 5.0, 44.0, H - 10.0);
        let h = ui.hit(id("logo", 0), logo);
        ui.wash(id("logo", 0), logo, 11.0, &h);
        ui.icon("layers", logo.cx() - 12.0, cy, 24.0, t.blue);
        ui.tip(id("logo", 0), logo, h.hover, cx.t("Start", "ابدأ"));
        if h.click {
            cx.act(Act::Toggle("start"));
        }
        if h.right {
            let at = cx.px(ui, logo.x, r.b() + 4.0);
            let v = crate::menu::desktop(cx);
            cx.act(Act::Menu(v, at));
        }
        x = logo.r() + 7.0;
        let left = mid.x - 12.0;
        for k in &c.left {
            match k.as_str() {
                "app" => {
                    let name = front(cx);
                    let w = ui.measure(&name, &bold).min((left - x - 8.0).max(0.0)).min(260.0);
                    ui.text(rect(x, r.y, w + 2.0, H), &name, bold);
                    x += w + 22.0;
                }
                "prayer" => {
                    let Some(p) = cx.prayer.clone() else { continue };
                    // Where the countdown had no room, this says what Maghrib is today.
                    let iftar = !counted && p.next == 4 && cx.fast_in_bar().is_some();
                    let name = format!("{} {}", if iftar { cx.t("Iftar", "الإفطار") } else { prayer::NAMES[ar as usize][p.next] }, cx.clock(p.next_at));
                    let rest = format!("{} {}", cx.t("in", "بعد"), prayer::left_text(p.left, ar));
                    let soft = Style::new(14.0, t.text2);
                    let (a, b) = (ui.measure(&name, &bold), ui.measure(&rest, &soft));
                    let full = x + 50.0 + a + 10.0 + b + 36.0 < left;
                    if x + 50.0 + a > left {
                        continue;
                    }
                    ui.vline(x, cy - 10.0, 20.0);
                    let q = rect(x + 12.0, r.y + 6.0, 38.0 + a + if full { b + 42.0 } else { 6.0 }, H - 12.0);
                    let h = ui.hit(id("pray", 0), q);
                    ui.wash(id("pray", 0), q, 11.0, &h);
                    ui.icon("moon-star", x + 22.0, cy, 16.0, t.warn);
                    ui.text(rect(x + 47.0, r.y, a + 4.0, H), &name, bold);
                    if full {
                        ui.text(rect(x + 57.0 + a, r.y, b + 4.0, H), &rest, soft);
                        ui.icon("chevron-down", x + 57.0 + a + b + 11.0, cy, 13.0, t.text);
                    }
                    if h.click {
                        cx.anchor = cx.px(ui, q.cx(), 0.0).0;
                        cx.act(Act::Toggle("prayer"));
                    }
                    x = q.r() + 14.0;
                }
                "media" => {
                    let Some(k) = cx.track.clone() else { continue };
                    let s = if k.artist.is_empty() { k.title.clone() } else { format!("{} — {}", k.title, k.artist) };
                    let st = Style::new(13.5, t.text2);
                    let w = ui.measure(&s, &st).min(220.0);
                    // The next prayer is worth more than a title when there is not enough room for both.
                    if x + w + 330.0 > left {
                        continue;
                    }
                    ui.vline(x, cy - 10.0, 20.0);
                    let b = rect(x + 10.0, r.y + 8.0, 30.0, H - 16.0);
                    if ui.icon_button(id("play", 0), b, if k.playing { "pause" } else { "play" }, 14.0, cx.t("Play or pause", "تشغيل أو إيقاف")) {
                        cx.act(Act::Media(0));
                    }
                    ui.text(rect(x + 44.0, r.y, w, H), &s, st);
                    x += 44.0 + w + 16.0;
                }
                "numbers" => {
                    cx.work.want(2000, false);
                    let m = &cx.live.now;
                    let s = format!("CPU {:.0}%  ·  {} {:.0}%", m.cpu, cx.t("Memory", "الذاكرة"), 100.0 * m.mem_used as f32 / m.mem_total.max(1) as f32);
                    let st = Style::new(13.0, t.text2).tab();
                    let w = ui.measure(&s, &st);
                    if x + w + 20.0 < left {
                        ui.text(rect(x + 8.0, r.y, w + 4.0, H), &s, st);
                        x += w + 24.0;
                    }
                }
                _ => {}
            }
        }

        // ---- the way into the panels, from the outside to the inside
        let mut x = r.r() - 12.0;
        let right = end + 4.0;
        for (i, k) in c.right.iter().enumerate().rev() {
            if x < right + 40.0 {
                break;
            }
            let mut button = |ui: &mut Ui, cx: &mut Cx, icon: &str, tip: &str, panel: &'static str| {
                let b = rect(x - 35.0, r.y + 6.0, 34.0, H - 12.0);
                let n = id("right", i);
                let h = ui.hit(n, b);
                if cx.open.contains(&panel) {
                    ui.fill(b, 11.0, t.press);
                }
                ui.wash(n, b, 11.0, &h);
                ui.icon_in(icon, b, 17.0, t.text);
                ui.tip(n, b, h.hover, tip);
                if h.click {
                    cx.anchor = cx.px(ui, b.cx(), 0.0).0;
                    cx.act(Act::Toggle(panel));
                }
                x -= 35.0;
                h
            };
            match k.as_str() {
                "|" => {
                    x -= 14.0;
                    ui.vline(x, cy - 10.0, 20.0);
                    x -= 14.0;
                }
                "profile" => {
                    let b = rect(x - 33.0, cy - 16.5, 33.0, 33.0);
                    let h = ui.hit(id("me", 0), b);
                    let name = cx.user.name.clone();
                    ui.avatar(b.x + 1.5, cy, 30.0, &name);
                    ui.ring(b, 17.0, h.focus);
                    ui.tip(id("me", 0), b, h.hover, &name);
                    if h.click {
                        cx.anchor = cx.px(ui, b.cx(), 0.0).0;
                        cx.act(Act::Toggle("profile"));
                    }
                    x -= 43.0;
                }
                "language" => {
                    let s = if cx.layout.short.is_empty() { "—".to_string() } else { cx.layout.short.clone() };
                    let w = ui.measure(&s, &bold) + 36.0;
                    let b = rect(x - w, r.y + 6.0, w, H - 12.0);
                    let h = ui.hit(id("lang", 0), b);
                    ui.wash(id("lang", 0), b, 11.0, &h);
                    ui.text(rect(b.x + 8.0, r.y, w, H), &s, bold);
                    ui.icon("chevron-down", b.r() - 20.0, cy, 12.0, t.text);
                    let tip = cx.layout.name.clone();
                    ui.tip(id("lang", 0), b, h.hover, &tip);
                    if h.click {
                        cx.anchor = cx.px(ui, b.cx(), 0.0).0;
                        cx.act(Act::Toggle("language"));
                    }
                    x -= w + 4.0;
                }
                "network" => {
                    let (i, s) = net_icon(cx);
                    button(ui, cx, i, &s, "control");
                }
                "volume" => {
                    let s = cx.volume.map_or(cx.t("No sound device", "لا يوجد جهاز صوت").to_string(), |v| format!("{:.0}%", v.level * 100.0));
                    let h = button(ui, cx, volume_icon(cx.volume), &s, "control");
                    if h.hover
                        && ui.inp.wheel.1 != 0.0
                        && let Some(v) = cx.volume
                    {
                        cx.act(Act::Volume((v.level + ui.inp.wheel.1.signum() * 0.02).clamp(0.0, 1.0)));
                        ui.again();
                    }
                    if h.middle
                        && let Some(v) = cx.volume
                    {
                        cx.act(Act::Mute(false, !v.mute));
                    }
                }
                "battery" => {
                    if let Some(b) = cx.battery.clone() {
                        button(ui, cx, if b.charging { "battery-charging" } else { "battery" }, &format!("{}%", b.percent), "control");
                    }
                }
                "clips" => drop(button(ui, cx, "clipboard-list", cx.t("Clipboard", "الحافظة"), "clips")),
                "timers" => drop(button(ui, cx, "alarm-clock", cx.t("Timers and reminders", "المؤقتات والتذكيرات"), "timers")),
                "search" => drop(button(ui, cx, "search", cx.t("Search", "بحث"), "start")),
                "displays" => drop(button(ui, cx, "monitor-cog", cx.t("Displays", "الشاشات"), "displays")),
                "windows" => drop(button(ui, cx, "app-window", cx.t("Windows", "النوافذ"), "windows")),
                "control" => drop(button(ui, cx, "sliders-horizontal", cx.t("Control center", "مركز التحكم"), "control")),
                _ => {}
            }
        }
    }
}
/// The name of what is in front.
fn front(cx: &mut Cx) -> String {
    for (n, en, ar) in [("start", "Start", "ابدأ"), ("windows", "Windows", "النوافذ"), ("displays", "Displays", "الشاشات"), ("desktops", "Desktops", "أسطح المكتب")]
    {
        if cx.open.contains(&n) {
            return cx.t(en, ar).into();
        }
    }
    let f = cx.front;
    match cx.wins.iter().find(|w| w.hwnd == f).cloned() {
        Some(w) => cx.name_of(&w),
        None => cx.t("Desktop", "سطح المكتب").into(),
    }
}
