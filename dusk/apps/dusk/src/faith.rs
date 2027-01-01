//! Ramadan and the adhkar: what is said at imsak and for tarawih, and the card that counts along. It comes at its time and
//! goes when one is through; it never takes the keyboard by itself.
use crate::shell::{Act, Cx, PAD, View};
use dusk_core::dates::Day;
use dusk_core::faith::{self, Fast, Part, Place, What, Zikr};
use dusk_core::geom::PxRect;
use dusk_platform::{input, session};
use dusk_ui::ui::vk;
use dusk_ui::*;
use std::time::{Duration, Instant};

pub const SIZE: (f32, f32) = (372.0, 276.0);

#[derive(Default)]
pub struct State {
    /// Fajr of tomorrow: in the evening this is what counts.
    pub fajr: i32,
    /// Whether today and tomorrow are days of fasting, and for which day and settings that was found out.
    fasting: [bool; 2],
    asked: Option<(Day, i32, String)>,
    told: [Option<Day>; 2],
    /// The card that should be there.
    pub card: Option<Part>,
    by_hand: bool,
    /// "In half an hour": then it comes again, also if it was opened by hand.
    later: Option<(Instant, Part)>,
    at: Option<(Day, [Place; 2])>,
}
impl Cx {
    /// Iftar or the end of suhoor, if it is Ramadan and the town is known.
    pub fn fast(&self) -> Option<Fast> {
        let p = self.prayer.as_ref()?;
        faith::fast_at(self.now.sec, [p.at[0], self.faith.fajr], p.at[4], self.cfg.ramadan.imsak, self.faith.fasting)
    }
    /// The same, as far as the bar should count.
    pub fn fast_in_bar(&self) -> Option<Fast> {
        let near = match self.cfg.ramadan.bar.as_str() {
            "off" => return None,
            "near" => 3600,
            _ => i32::MAX,
        };
        // At night nobody needs to know for hours when suhoor ends.
        self.fast().filter(|f| f.what == What::Imsak || f.left < if f.what == What::Suhoor { near.min(3 * 3600) } else { near })
    }
    /// Called with the time, so that every view sees the same.
    pub fn refresh_fasting(&mut self) {
        let key = (self.now.day, self.cfg.prayer.hijri_shift, self.cfg.ramadan.mode.clone());
        if self.faith.asked.as_ref() != Some(&key) {
            let of = |add| match key.2.as_str() {
                "on" => true,
                "off" => false,
                _ => session::hijri(key.0.plus(key.1 as i64 + add)).m == 9,
            };
            self.faith.fasting = [of(0), of(1)];
            self.faith.asked = Some(key);
        }
    }
    fn places(&mut self) -> [Place; 2] {
        let day = self.now.day;
        match self.faith.at {
            Some((d, p)) if d == day => p,
            _ => {
                let p = faith::from_text(&std::fs::read_to_string(self.file.with_file_name("adhkar.txt")).unwrap_or_default(), day);
                self.faith.at = Some((day, p));
                p
            }
        }
    }
    fn keep_place(&mut self, part: Part, p: Place) {
        let mut all = self.places();
        all[part as usize - 1] = p;
        self.faith.at = Some((self.now.day, all));
        if !self.hands_off {
            crate::daily::write(self.file.with_file_name("adhkar.txt"), faith::to_text(self.now.day, &all));
        }
    }
    /// The one whose time it is, or that comes next.
    pub fn part_now(&self) -> Part {
        faith::nearest(self.now.sec / 60, self.sun().as_ref())
    }
}
pub fn name(p: Part, ar: bool) -> &'static str {
    match (p, ar) {
        (Part::Morning, false) => "Morning adhkar",
        (Part::Morning, true) => "أذكار الصباح",
        (Part::Evening, false) => "Evening adhkar",
        (Part::Evening, true) => "أذكار المساء",
    }
}
/// Asked for: also outside of its time, and from the beginning if it was done already.
pub fn open(cx: &mut Cx, part: Part) {
    if cx.places()[part as usize - 1].done {
        cx.keep_place(part, Place::default());
    }
    (cx.faith.by_hand, cx.faith.later, cx.faith.card) = (true, None, Some(part));
}
fn close(cx: &mut Cx) {
    (cx.faith.by_hand, cx.faith.card) = (false, None);
}

/// Once a second.
pub fn second(cx: &mut Cx) {
    ramadan(cx);
    let (c, m) = (&cx.cfg.adhkar, cx.sun());
    let mut part = m.filter(|_| c.on).and_then(|m| faith::part_at(cx.now.sec / 60, &m, c.after_fajr, c.after_asr));
    if part.is_some_and(|p| !if p == Part::Morning { c.morning } else { c.evening }) || cx.faith.later.is_some() {
        part = None;
    }
    if let Some((t, p)) = cx.faith.later
        && t <= Instant::now()
        && !cx.cfg.quiet
        && !cx.gaming
    {
        return open(cx, p);
    }
    if cx.faith.by_hand {
        return;
    }
    match (cx.faith.card, part) {
        (Some(a), b) if Some(a) != b || cx.cfg.quiet => close(cx), // its time is over; what was counted stays
        (None, Some(p)) if !cx.cfg.quiet && !cx.gaming && !cx.places()[p as usize - 1].done => cx.faith.card = Some(p),
        _ => {}
    }
}
fn ramadan(cx: &mut Cx) {
    let f = cx.fast();
    if f.is_none_or(|f| f.what != What::Imsak) {
        cx.forget("imsak");
    }
    let Some(p) = cx.prayer.clone() else { return };
    let (day, min, isha) = (cx.now.day, cx.now.sec / 60, p.at[5] + cx.cfg.ramadan.tarawih);
    if let Some(f) = f {
        if f.left <= 600 {
            cx.redraw.extend(["bar", "prayer"]);
        }
        if f.what == What::Imsak && cx.cfg.ramadan.tell && cx.faith.told[0] != Some(day) {
            cx.faith.told[0] = Some(day);
            let (a, b) = (cx.t("Time for imsak", "حان وقت الإمساك").to_string(), format!("{} {}", cx.t("Fajr at", "الفجر"), cx.clock(f.at)));
            cx.notice("imsak", "moon-star", &a, &b, Some(60), vec![]);
            crate::daily::ring(cx);
        }
    }
    // The first tarawih is on the evening before the first day.
    if cx.cfg.ramadan.tarawih > 0 && cx.faith.fasting[1] && (isha..isha + 5).contains(&min) && cx.faith.told[1] != Some(day) {
        cx.faith.told[1] = Some(day);
        let (a, b) = (cx.t("Time for tarawih", "حان وقت التراويح").to_string(), cx.t("May it be accepted", "تقبّل الله").to_string());
        cx.notice("tarawih", "moon-star", &a, &b, Some(60), vec![]);
        crate::daily::ring(cx);
    }
}

/// A line with a bar, for the panel of the prayer times.
pub fn line(ui: &mut Ui, cx: &Cx, r: Rect, f: &Fast) {
    let t = ui.t.clone();
    ui.fill(r, 12.0, t.accent.a(0.16));
    ui.icon(icon(f), r.x + 13.0, r.y + 18.0, 16.0, t.accent2);
    ui.text(rect(r.x + 40.0, r.y + 4.0, r.w - 50.0, 28.0), &faith::words(f, cx.ar()), t.strong().tab());
    ui.text(rect(r.x, r.y + 4.0, r.w - 13.0, 28.0), &cx.clock(f.at), t.strong().color(t.accent2).end().tab());
    ui.bar(rect(r.x + 13.0, r.b() - 14.0, r.w - 26.0, 5.0), f.part, t.accent2);
}
pub fn icon(f: &Fast) -> &'static str {
    if f.what == What::Iftar { "sunset" } else { "moon-star" }
}

/// Where the card goes: to the place it was moved to if a display is still there, otherwise above the corner of the main one.
pub fn place(cx: &Cx, scale: impl Fn(&dusk_platform::screens::Screen) -> f32) -> (isize, PxRect) {
    let at = cx.cfg.adhkar.at;
    let there = at.and_then(|a| cx.screens.iter().find(|s| s.full.has(a[0], a[1])));
    let s = there.unwrap_or(cx.screen(0));
    let k = scale(s);
    let (w, h, p) = (((SIZE.0 + 2.0 * PAD) * k) as i32, ((SIZE.1 + 2.0 * PAD) * k) as i32, (PAD * k) as i32);
    let (x, y) = match at.filter(|_| there.is_some()) {
        Some(a) => (a[0] - w / 2, a[1] - h / 2),
        None => (s.work.r() - w, s.work.b() - h - (88.0 * k) as i32),
    };
    let x = x.clamp(s.work.x - p, (s.work.r() - w + p).max(s.work.x - p));
    (s.handle, PxRect::new(x, y.clamp(s.work.y - p, (s.work.b() - h + p).max(s.work.y - p)), w, h))
}

pub struct Card {
    part: Part,
    v: Vec<Zikr>,
    grab: Option<(i32, i32)>,
    over: Option<Instant>,
}
impl Card {
    pub fn new(part: Part) -> Card {
        Card { part, v: faith::adhkar(part), grab: None, over: None }
    }
}
impl View for Card {
    fn tick(&mut self, cx: &mut Cx) -> bool {
        if self.over.is_some_and(|t| t.elapsed() > Duration::from_millis(2200)) {
            close(cx);
        }
        false
    }
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        ui.rtl = true; // the words are Arabic in every language of Dusk
        let (r, t) = (rect(PAD, PAD, ui.w - 2.0 * PAD, ui.h - 2.0 * PAD), ui.t.clone());
        let mut at = cx.places()[self.part as usize - 1];
        let was = at;
        ui.shadow(r, 24.0, 14.0, 0.42);
        ui.glass(r, 24.0, Glass::Float);

        // ---- all of it is the button, and it can be dragged
        let h = ui.hit(id("card", 0), r);
        if ui.inp.pressed && h.hover {
            let m = input::mouse();
            self.grab = Some((m.0 - cx.my_rect.x, m.1 - cx.my_rect.y));
        }
        if let (Some(_), Some(g)) = (h.drag, self.grab) {
            let m = input::mouse();
            cx.act(Act::MoveMe(m.0 - g.0, m.1 - g.1));
        }
        if h.dropped {
            self.grab = None;
            cx.act(Act::Moved);
        }
        if h.click {
            at.step(&self.v);
        }
        if ui.inp.key(vk::ESC) {
            return close(cx);
        }
        ui.ring(r, 24.0, h.focus);

        ui.text(rect(r.x + 22.0, r.y + 13.0, 170.0, 26.0), name(self.part, true), t.strong().color(t.accent2));
        if ui.icon_button(id("x", 0), rect(r.r() - 44.0, r.y + 11.0, 30.0, 30.0), "x", 14.0, cx.t("Not today", "ليس اليوم")) {
            cx.keep_place(self.part, Place { done: true, ..at });
            return close(cx);
        }
        if ui.icon_button(id("later", 0), rect(r.r() - 78.0, r.y + 11.0, 30.0, 30.0), "alarm-clock", 15.0, cx.t("In half an hour", "بعد نصف ساعة")) {
            cx.faith.later = Some((Instant::now() + Duration::from_secs(1800), self.part));
            return close(cx);
        }
        let Some(z) = self.v.get(at.i).copied() else { return };
        if !at.done {
            let b = r.b() - 46.0;
            if ui.icon_button(id("back", 0), rect(r.r() - 90.0, b - 17.0, 34.0, 34.0), "chevron-right", 16.0, cx.t("The one before", "السابق")) {
                at.go(-1, &self.v);
            }
            if ui.icon_button(id("next", 0), rect(r.r() - 52.0, b - 17.0, 34.0, 34.0), "chevron-left", 16.0, cx.t("The next one", "التالي")) {
                at.go(1, &self.v);
            }
        }
        if at != was {
            cx.keep_place(self.part, at);
            if at.done {
                self.over = Some(Instant::now());
            }
            ui.again();
        }
        if at.done {
            ui.icon_in("circle-check", rect(r.x, r.y + 84.0, r.w, 48.0), 44.0, t.ok);
            ui.text(rect(r.x, r.y + 148.0, r.w, 36.0), "تقبّل الله", Style::new(22.0, t.text).weight(600).center());
            return;
        }
        ui.text(rect(r.r() - 190.0, r.y + 13.0, 104.0, 26.0), &format!("{} من {}", at.i + 1, self.v.len()), t.small().end().tab());
        let size = match z.text.chars().count() {
            151.. => 16.0,
            61.. => 18.5,
            _ => 23.0,
        };
        let s = Style::new(size, t.text).weight(550).center().wrap();
        let (w, top, room) = (r.w - 48.0, r.y + 48.0, 138.0);
        let tall = ui.height(z.text, &s, w);
        let y = top + ((room - tall) / 2.0).max(0.0);
        if z.read {
            ui.text(rect(r.x, y - 26.0, r.w, 24.0), "اقرأ", t.small().center());
        }
        ui.text(rect(r.x + 24.0, y, w, room), z.text, s);

        // ---- how often still, and how far
        let c = (r.cx(), r.b() - 46.0);
        let v = ui.anim(id("n", at.i), at.n as f32 / z.n as f32, dusk_core::anim::speed::HOVER);
        ui.g.arc(c.0, c.1, 24.0, 0.0, 1.0, t.text.a(0.13), 4.5);
        if v > 0.002 {
            ui.g.arc(c.0, c.1, 24.0, 0.0, v, t.accent2, 4.5);
        }
        let q = rect(c.0 - 24.0, c.1 - 17.0, 48.0, 34.0);
        if z.n == 1 {
            ui.icon_in("check", q, 19.0, t.text);
        } else {
            ui.text(q, &(z.n - at.n).to_string(), Style::new(if z.n > 99 { 15.0 } else { 18.0 }, t.text).weight(650).center().tab());
        }
        let often = match z.n {
            1 => "مرة واحدة".to_string(),
            n if n > 10 => format!("{n} مرة"),
            n => format!("{n} مرات"),
        };
        ui.text(rect(r.x + 22.0, c.1 - 13.0, 100.0, 26.0), &often, t.small());
        let w = (r.w - 48.0) / self.v.len() as f32;
        for i in 0..self.v.len() {
            let c = if i < at.i { t.accent2 } else { t.text.a(if i == at.i { 0.45 } else { 0.13 }) };
            ui.fill(rect(r.x + 24.0 + i as f32 * w, r.b() - 11.0, w - 3.0, 3.0), 1.5, c);
        }
    }
}
