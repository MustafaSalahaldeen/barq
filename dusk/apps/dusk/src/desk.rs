//! Cards on the desktop. Each is a window of its own below all others, so an empty desktop costs nothing.
use crate::shell::{Act, Cx, Item, View};
use dusk_core::config::{Note, Widget};
use dusk_core::dates::{hijri_month, month_name, weekday_name};
use dusk_core::edit::Edit;
use dusk_core::{prayer, text, weather};
use dusk_platform::screens::Screen;
use dusk_ui::theme::radius;
use dusk_ui::ui::vk;
use dusk_ui::*;

const P: f32 = 12.0;
pub const KINDS: [(&str, &str, &str); 9] = [
    ("clock", "Clock and weather", "الساعة والطقس"),
    ("prayer", "Next prayer", "الصلاة القادمة"),
    ("notes", "Notes", "ملاحظات"),
    ("system", "System", "النظام"),
    ("media", "Now playing", "يُشغَّل الآن"),
    ("calendar", "Calendar", "التقويم"),
    ("weather", "Forecast", "توقعات الطقس"),
    ("cities", "World clocks", "ساعات العالم"),
    ("photo", "Photos", "الصور"),
];

pub fn place(w: &Widget, s: &Screen, k: f32, size: (f32, f32)) -> PxRect {
    let (ww, hh) = (((size.0 + 2.0 * P) * k) as i32, ((size.1 + 2.0 * P) * k) as i32);
    let p = P * k;
    let x = if w.right { s.work.r() as f32 - w.x * k - ww as f32 + p } else { s.work.x as f32 + w.x * k - p };
    // Measured from below the bar, whether or not it has room of its own.
    let top = s.work.y.max(s.full.y + (58.0 * k) as i32);
    let y = (top as f32 + w.y * k - p).min((s.work.b() - hh) as f32);
    PxRect::new(x.max((s.work.x - p as i32) as f32) as i32, y as i32, ww, hh)
}

pub struct Desk {
    i: usize,
    kind: String,
    edit: Option<(usize, Edit)>,
    from: Option<(f32, f32)>,
}
impl Desk {
    pub fn new(i: usize, w: &Widget) -> Desk {
        Desk { i, kind: w.kind.clone(), edit: None, from: None }
    }
    pub fn size(&self, cx: &Cx) -> (f32, f32) {
        let h = match self.kind.as_str() {
            "clock" => 145.0,
            "prayer" => 155.0,
            "notes" => 70.0 + 31.5 * (cx.cfg.notes.len().clamp(2, 9) as f32 + 1.0),
            "system" => 190.0,
            "media" => 110.0,
            "calendar" => 288.0,
            "cities" => 66.0 + 37.0 * cx.cfg.daily.cities.len().clamp(1, 8) as f32,
            "photo" => 218.0,
            _ => 170.0,
        };
        (325.0, h)
    }
}
impl View for Desk {
    fn tick(&mut self, cx: &mut Cx) -> bool {
        if self.kind == "system" {
            cx.work.want(2000, false);
        }
        false
    }
    /// 1 remove, 2 lock, 10.. another one, 100.. a note goes.
    fn tell(&mut self, code: u32, cx: &mut Cx) {
        match code {
            1 if self.i < cx.cfg.widgets.len() => drop(cx.cfg.widgets.remove(self.i)),
            2 => cx.cfg.widgets.iter_mut().skip(self.i).take(1).for_each(|w| w.locked = !w.locked),
            10..100 => {
                if let Some(k) = KINDS.get(code as usize - 10) {
                    add(cx, k.0);
                }
            }
            100.. if (code as usize - 100) < cx.cfg.notes.len() => drop(cx.cfg.notes.remove(code as usize - 100)),
            _ => {}
        }
        cx.act(Act::Relook);
    }
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let r = rect(P, P, ui.w - 2.0 * P, ui.h - 2.0 * P);
        ui.shadow(r, radius::WIDGET, 8.0, 0.28);
        ui.glass(r, radius::WIDGET, Glass::Widget);
        let b = ui.touch(id("card", 0), r, false);
        if b.right {
            let at = cx.px(ui, ui.mouse().0, ui.mouse().1);
            let m = self.menu(cx);
            cx.act(Act::Menu(m, at));
        }
        let locked = cx.cfg.widgets.get(self.i).is_none_or(|w| w.locked);
        if let (Some(d), false) = (b.drag, locked) {
            self.from = Some(d);
            ui.stroke(r.inset(2.0, 2.0), 20.0, ui.t.accent2, 2.0);
        }
        if b.dropped
            && let Some((dx, dy)) = self.from.take()
        {
            let s = cx.screen(cx.my_screen).clone();
            let k = cx.my_scale;
            let (x, y) = (cx.my_rect.x + ((if ui.rtl { -dx } else { dx }) * k) as i32 + (P * k) as i32, cx.my_rect.y + (dy * k) as i32 + (P * k) as i32);
            let (w, top) = ((r.w * k) as i32, s.work.y.max(s.full.y + (58.0 * k) as i32));
            if let Some(g) = cx.cfg.widgets.get_mut(self.i) {
                // It keeps its distance to the side it is nearer to. Steps of 8 make neat rows.
                g.right = x + w / 2 > s.work.x + s.work.w / 2;
                let step = |v: i32| ((v as f32 / k / 8.0).round() * 8.0).max(0.0);
                g.x = step(if g.right { s.work.r() - x - w } else { x - s.work.x });
                g.y = step(y - top);
            }
            cx.act(Act::Relook);
        }
        let c = r.inset(23.0, 0.0);
        match self.kind.as_str() {
            "clock" => clock(ui, cx, c),
            "prayer" => pray(ui, cx, c),
            "notes" => self.notes(ui, cx, c),
            "system" => system(ui, cx, c),
            "media" => media(ui, cx, c),
            "calendar" => calendar(ui, cx, rect(c.x, c.y + 16.0, c.w, c.h - 24.0), 0),
            "cities" => cities(ui, cx, c),
            "photo" => photo(ui, cx, r),
            _ => forecast(ui, cx, c),
        }
    }
}
fn cities(ui: &mut Ui, cx: &mut Cx, r: Rect) {
    let t = ui.t.clone();
    ui.icon("globe", r.x, r.y + 31.0, 19.0, t.blue);
    ui.text(rect(r.x + 31.0, r.y + 14.0, 200.0, 34.0), cx.t("World clocks", "ساعات العالم"), t.head());
    if cx.cfg.daily.cities.is_empty() && ui.button(id("city", 0), rect(r.x, r.y + 54.0, 160.0, 34.0), "plus", cx.t("Choose cities", "اختيار المدن"), Btn::Glass)
    {
        cx.act(Act::App("settings", "daily".into()));
    }
    for (i, (k, ahead)) in cx.daily.cities.iter().take(8).enumerate() {
        let Some(c) = dusk_core::cities::by_id(k) else { continue };
        let y = r.y + 54.0 + i as f32 * 37.0;
        let m = (cx.now.sec / 60) as i64 + ahead;
        let day = match m.div_euclid(1440) {
            0 => String::new(),
            d if d > 0 => format!(" · {}", cx.t("tomorrow", "غدًا")),
            _ => format!(" · {}", cx.t("yesterday", "أمس")),
        };
        let night = !(6 * 60..18 * 60).contains(&m.rem_euclid(1440));
        ui.icon(if night { "moon" } else { "sun" }, r.x, y + 16.0, 15.0, if night { t.purple } else { t.warn });
        ui.text(rect(r.x + 31.0, y - 2.0, 150.0, 20.0), cx.t(c.1, c.2), t.body());
        ui.text(rect(r.x + 31.0, y + 15.0, 170.0, 17.0), &(dusk_core::cities::ahead(*ahead, cx.ar()) + &day), t.small().size(11.5));
        ui.text(rect(r.x, y, r.w, 32.0), &cx.clock(m.rem_euclid(1440) as i32), Style::new(18.0, t.text).weight(500).end().tab());
    }
}
/// One after the other from a folder, each for ten minutes.
fn photo(ui: &mut Ui, cx: &mut Cx, r: Rect) {
    let t = ui.t.clone();
    let n = cx.daily.photos.len();
    if n == 0 {
        ui.icon_in("image", rect(r.x, r.y + 48.0, r.w, 40.0), 30.0, t.text2);
        let s = cx.t("Choose a folder", "اختيار مجلد");
        let w = ui.button_width("folder-open", s);
        if ui.button(id("folder", 0), rect(r.cx() - w / 2.0, r.y + 108.0, w, 34.0), "folder-open", s, Btn::Glass) {
            cx.act(Act::App("settings", "daily".into()));
        }
        return;
    }
    let at = (cx.now.day.d as usize * 144 + cx.now.sec as usize / 600) % n;
    let p = cx.daily.photos[at].clone();
    let key = cx.thumb(ui.g, &p, 0, 512);
    if !ui.image(&key, r, radius::WIDGET) {
        ui.icon_in("image", r, 30.0, t.text3);
    }
    if ui.touch(id("open", 0), r, false).double {
        cx.act(Act::Open(dusk_core::config::Pin { name: String::new(), target: p, args: String::new() }));
    }
}
pub fn add(cx: &mut Cx, kind: &str) {
    let y = cx.cfg.widgets.iter().filter(|w| w.display.is_empty() && w.right && w.x < 300.0).map(|w| w.y + 172.0).fold(50.0, f32::max);
    let (x, y) = if y > 560.0 { (388.0, 50.0) } else { (44.0, y) };
    cx.cfg.widgets.push(Widget { kind: kind.into(), x, y, ..Default::default() });
}
impl Desk {
    fn menu(&self, cx: &Cx) -> Vec<Item> {
        let locked = cx.cfg.widgets.get(self.i).is_some_and(|w| w.locked);
        let mut v: Vec<Item> = KINDS
            .iter()
            .enumerate()
            .filter(|(_, k)| !cx.cfg.widgets.iter().any(|w| w.kind == k.0))
            .map(|(i, k)| Item::new("plus", cx.t(k.1, k.2), Act::Tell(10 + i as u32)))
            .collect();
        if !v.is_empty() {
            v.push(Item::line());
        }
        v.push(Item::new("lock", cx.t("Keep in place", "تثبيت المكان"), Act::Tell(2)).checked(locked));
        v.push(Item::new("settings", cx.t("Settings", "الإعدادات"), Act::App("settings", "desktop".into())));
        v.push(Item::new("trash-2", cx.t("Remove this card", "إزالة البطاقة"), Act::Tell(1)).danger());
        v
    }
    fn notes(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        ui.icon("notebook-pen", r.x, r.y + 31.0, 19.0, ui.t.warn);
        ui.text(rect(r.x + 31.0, r.y + 14.0, 180.0, 34.0), cx.t("Notes", "ملاحظات"), ui.t.head());
        if ui.icon_button(id("add", 0), rect(r.r() - 26.0, r.y + 15.0, 32.0, 32.0), "plus", 18.0, cx.t("New note", "ملاحظة جديدة")) {
            cx.cfg.notes.push(Note::default());
            self.edit = Some((cx.cfg.notes.len() - 1, Edit::default()));
            ui.focus(id("line", 0));
            dusk_platform::wins::activate(cx.me);
            cx.act(Act::Relook);
        }
        ui.divider(r.x, r.y + 50.0, r.w);
        let mut y = r.y + 59.0;
        if cx.cfg.notes.is_empty() {
            ui.text(rect(r.x, y, r.w, 30.0), cx.t("Nothing to remember", "لا شيء للتذكّر"), ui.t.small());
            return;
        }
        let mut done = false;
        for i in 0..cx.cfg.notes.len().min(9) {
            let n = cx.cfg.notes[i].clone();
            let row = rect(r.x - 8.0, y, r.w + 16.0, 31.0);
            let c = ui.hit(id("check", i), rect(r.x - 6.0, y, 30.0, 31.0));
            ui.icon(if n.done { "circle-check" } else { "circle" }, r.x, row.cy(), 17.0, if n.done { ui.t.ok } else { ui.t.text });
            if c.click {
                cx.cfg.notes[i].done = !n.done;
                done = true;
            }
            let line = rect(r.x + 29.0, y, r.w - 29.0, 31.0);
            if let Some((e, t)) = self.edit.as_mut().filter(|(e, _)| *e == i).map(|x| (x.0, &mut x.1)) {
                let f = ui.edit(id("line", 0), line, t, cx.t("Write something", "اكتب شيئًا"), ui.t.body());
                if f.enter || !f.focus || ui.inp.key(vk::ESC) {
                    cx.cfg.notes[e].text = t.text().trim().to_string();
                    self.edit = None;
                    done = true;
                }
            } else {
                let h = ui.hit(id("note", i), line);
                ui.text(line, &n.text, if n.done { ui.t.body().color(ui.t.text2) } else { ui.t.body() });
                if h.click {
                    self.edit = Some((i, Edit::new(&n.text)));
                    ui.focus(id("line", 0));
                    dusk_platform::wins::activate(cx.me);
                }
                if h.right {
                    let at = cx.px(ui, ui.mouse().0, ui.mouse().1);
                    cx.act(Act::Menu(vec![Item::new("trash-2", cx.t("Delete note", "حذف الملاحظة"), Act::Tell(100 + i as u32)).danger()], at));
                }
            }
            y += 31.5;
        }
        if done {
            // A note without words is none.
            let keep = self.edit.as_ref().map(|e| e.0);
            let mut i = 0;
            cx.cfg.notes.retain(|n| {
                i += 1;
                !n.text.is_empty() || keep == Some(i - 1)
            });
            cx.save();
            ui.again();
        }
    }
}
fn clock(ui: &mut Ui, cx: &mut Cx, r: Rect) {
    let ar = cx.ar();
    let (n, t) = (cx.now, ui.t.clone());
    let day = format!("{}{} {} {}", weekday_name(n.day.weekday(), ar, false), if ar { "،" } else { "," }, n.day.d, month_name(n.day.m, ar, false));
    ui.text(rect(r.x, r.y + 17.0, r.w, 22.0), &day, t.small());
    let s = cx.clock(n.sec / 60);
    let (s, half) = s.split_once(' ').unwrap_or((s.as_str(), ""));
    let st = Style::new(61.0, t.text).weight(450).tab();
    let w = ui.text(rect(r.x - 2.0, r.y + 33.0, 210.0, 80.0), s, st);
    ui.text(rect(r.x + w + 6.0, r.y + 76.0, 40.0, 22.0), half, t.small());
    ui.text(rect(r.x, r.y + 105.0, r.w, 22.0), &format!("{} {} {}", cx.hijri.d, hijri_month(cx.hijri.m, ar), cx.hijri.y), t.small());
    let side = rect(r.r() - 74.0, r.y, 76.0, r.h);
    match (&cx.weather, cx.place()) {
        (Some(w), Some(p)) => {
            ui.icon(weather::icon(w.code, w.is_day), side.cx() - 15.0, r.y + 50.0, 30.0, t.warn);
            ui.text(rect(side.x, r.y + 69.0, side.w, 26.0), &format!("{:.0}°", w.temp), Style::new(17.0, t.text).weight(550).center().tab());
            ui.text(rect(side.x, r.y + 92.0, side.w, 22.0), &p.name, t.small().center());
        }
        _ => {
            let h = ui.hit(id("sky", 0), rect(side.x, r.y + 30.0, side.w, 84.0));
            ui.wash(id("sky", 0), rect(side.x, r.y + 30.0, side.w, 84.0), 12.0, &h);
            ui.icon("cloud-off", side.cx() - 12.0, r.y + 56.0, 24.0, t.text2);
            ui.text(rect(side.x, r.y + 78.0, side.w, 22.0), if cx.cfg.weather.on { cx.t("No data", "لا بيانات") } else { cx.t("Weather", "الطقس") }, t.small().center());
            if h.click {
                cx.act(Act::App("settings", "prayer".into()));
            }
        }
    }
}
fn pray(ui: &mut Ui, cx: &mut Cx, r: Rect) {
    let (ar, t) = (cx.ar(), ui.t.clone());
    ui.icon("sunset", r.x, r.y + 32.0, 20.0, t.warn);
    use dusk_core::faith::What;
    let head = match cx.fast() {
        Some(f) if f.what == What::Iftar && cx.prayer.as_ref().is_some_and(|p| p.next == 4) => cx.t("Iftar", "الإفطار").to_string(),
        Some(f) if f.what == What::Suhoor && cx.prayer.as_ref().is_some_and(|p| p.next == 0) => format!("{} {}", cx.t("Imsak", "الإمساك"), cx.clock(f.at)),
        _ => cx.t("Next prayer", "الصلاة القادمة").to_string(),
    };
    ui.text(rect(r.x + 32.0, r.y + 20.0, 160.0, 24.0), &head, t.body());
    let Some(p) = cx.prayer.clone() else {
        ui.text(rect(r.x, r.y + 54.0, r.w, 40.0), cx.t("Choose your town to see the prayer times.", "اختر مدينتك لعرض أوقات الصلاة."), t.small().wrap());
        if ui.button(id("town", 0), rect(r.x, r.y + 102.0, 150.0, 34.0), "globe", cx.t("Choose town", "اختيار المدينة"), Btn::Glass) {
            cx.act(Act::App("settings", "prayer".into()));
        }
        return;
    };
    let names = prayer::NAMES[ar as usize];
    ui.text(rect(r.x, r.y + 20.0, r.w, 24.0), &prayer::left_text(p.left, ar), t.small().end().tab());
    let big = Style::new(28.0, t.text).weight(500);
    ui.text(rect(r.x, r.y + 53.0, r.w, 40.0), names[p.next], big);
    ui.text(rect(r.x, r.y + 53.0, r.w, 40.0), &cx.clock(p.next_at), big.end().tab());
    ui.bar(rect(r.x, r.y + 103.0, r.w, 6.0), p.progress, t.warn);
    ui.text(rect(r.x, r.y + 115.0, r.w, 22.0), &format!("{} {}", names[p.before], cx.clock(p.before_at)), t.small().tab());
    ui.text(rect(r.x, r.y + 115.0, r.w, 22.0), &format!("{} {}", names[p.next], cx.clock(p.next_at)), t.small().end().tab());
}
fn system(ui: &mut Ui, cx: &mut Cx, r: Rect) {
    cx.work.want(2000, false);
    let (t, s) = (ui.t.clone(), cx.live.now.clone());
    ui.icon("activity", r.x, r.y + 31.0, 19.0, t.ok);
    ui.text(rect(r.x + 31.0, r.y + 14.0, 200.0, 34.0), cx.t("System", "النظام"), t.head());
    let mem = s.mem_used as f32 / s.mem_total.max(1) as f32;
    let rows = [
        ("CPU", s.cpu / 100.0, format!("{:.0}%", s.cpu), t.blue),
        (cx.t("Memory", "الذاكرة"), mem, text::size(s.mem_used), t.purple),
        ("GPU", s.gpu.unwrap_or(0.0) / 100.0, s.gpu.map_or("—".into(), |g| format!("{g:.0}%")), t.bad),
    ];
    for (i, (n, v, w, c)) in rows.into_iter().enumerate() {
        let y = r.y + 54.0 + i as f32 * 41.0;
        ui.text(rect(r.x, y, r.w, 22.0), n, t.small());
        ui.text(rect(r.x, y, r.w, 22.0), &w, t.small().color(t.text).end().tab());
        let v = ui.anim(id("v", i), v, 6.0);
        ui.bar(rect(r.x, y + 24.0, r.w, 5.0), v, c);
    }
}
fn media(ui: &mut Ui, cx: &mut Cx, r: Rect) {
    let t = ui.t.clone();
    let Some(k) = cx.track.clone() else {
        ui.icon("music", r.x, r.cy(), 22.0, t.text2);
        ui.text(rect(r.x + 36.0, r.y, r.w, r.h), cx.t("Nothing is playing", "لا شيء قيد التشغيل"), t.small());
        return;
    };
    let pic = rect(r.x - 4.0, r.y + 20.0, 70.0, 70.0);
    if !ui.image("cover", pic, 12.0) {
        ui.tile(pic, "audio");
    }
    let x = pic.r() + 14.0;
    ui.text(rect(x, r.y + 17.0, r.r() - x, 24.0), &k.title, t.strong());
    ui.text(rect(x, r.y + 38.0, r.r() - x, 20.0), &k.artist, t.small());
    for (i, (n, d)) in [("skip-back", -1), (if k.playing { "pause" } else { "play" }, 0), ("skip-forward", 1)].into_iter().enumerate() {
        if ui.icon_button(id("m", i), rect(x - 6.0 + i as f32 * 38.0, r.y + 62.0, 34.0, 32.0), n, 17.0, "") {
            cx.act(Act::Media(d));
        }
    }
}
/// A month, `off` months from this one. Starts on Sunday, as in Jordan.
pub fn calendar(ui: &mut Ui, cx: &mut Cx, r: Rect, off: i32) {
    let (ar, t, now) = (cx.ar(), ui.t.clone(), cx.now.day);
    let m0 = now.y * 12 + now.m - 1 + off;
    let first = dusk_core::dates::Day::new(m0.div_euclid(12), m0.rem_euclid(12) + 1, 1);
    ui.text(rect(r.x, r.y, r.w, 28.0), &format!("{} {}", month_name(first.m, ar, false), first.y), t.strong());
    let w = r.w / 7.0;
    let lead = first.weekday() as i64;
    let rows = ((lead + first.month_length() as i64 + 6) / 7) as f32;
    let h = ((r.h - 60.0) / rows).min(36.0);
    for i in 0..7 {
        let s: String = weekday_name(i, ar, true).chars().take(if ar { 7 } else { 2 }).collect();
        ui.text(rect(r.x + i as f32 * w, r.y + 32.0, w, 22.0), &s, Style::new(if ar { 10.0 } else { 12.0 }, t.text3).center());
    }
    for d in 0..first.month_length() as i64 {
        let day = first.plus(d);
        let (c, q) = ((lead + d) % 7, (lead + d) / 7);
        let b = rect(r.x + c as f32 * w, r.y + 56.0 + q as f32 * h, w, h);
        if day == now {
            ui.circle(b.cx(), b.cy(), h.min(w) / 2.0 - 1.0, t.accent);
        }
        if cx.daily.list.on(day) {
            ui.circle(b.cx(), b.b() - 3.5, 2.0, if day == now { t.on_accent } else { t.warn });
        }
        ui.text(
            b,
            &day.d.to_string(),
            Style::new(
                13.0,
                if day == now {
                    t.on_accent
                } else if c == 5 || c == 6 {
                    t.text2
                } else {
                    t.text
                },
            )
            .center()
            .tab(),
        );
    }
}
fn forecast(ui: &mut Ui, cx: &mut Cx, r: Rect) {
    let (ar, t) = (cx.ar(), ui.t.clone());
    let Some(w) = cx.weather.clone() else {
        ui.icon("cloud-off", r.x, r.y + 32.0, 20.0, t.text2);
        ui.text(rect(r.x + 32.0, r.y + 20.0, r.w, 24.0), cx.t("Weather is switched off", "الطقس غير مفعّل"), t.body());
        if ui.button(id("on", 0), rect(r.x, r.y + 102.0, 150.0, 34.0), "settings", cx.t("Settings", "الإعدادات"), Btn::Glass) {
            cx.act(Act::App("settings", "prayer".into()));
        }
        return;
    };
    ui.icon(weather::icon(w.code, w.is_day), r.x, r.y + 38.0, 28.0, t.warn);
    ui.text(rect(r.x + 40.0, r.y + 18.0, 90.0, 40.0), &format!("{:.0}°", w.temp), Style::new(28.0, t.text).weight(500).tab());
    ui.text(rect(r.x + 110.0, r.y + 20.0, r.w - 110.0, 20.0), weather::words(w.code, ar), t.small().end());
    let feels = format!("{} {:.0}° · {:.0}%", cx.t("Feels", "يشعر كـ"), w.feels, w.humidity);
    ui.text(rect(r.x + 110.0, r.y + 39.0, r.w - 110.0, 20.0), &feels, t.small().end());
    ui.divider(r.x, r.y + 70.0, r.w);
    let n = w.days.len().clamp(1, 5);
    let q = r.w / n as f32;
    for (i, d) in w.days.iter().take(n).enumerate() {
        let x = r.x + i as f32 * q;
        let wd = cx.now.day.plus(i as i64).weekday();
        ui.text(rect(x, r.y + 78.0, q, 20.0), weekday_name(wd, ar, true), Style::new(12.0, t.text2).center());
        ui.icon(weather::icon(d.code, true), x + q / 2.0 - 10.0, r.y + 110.0, 20.0, t.blue);
        ui.text(rect(x, r.y + 126.0, q, 20.0), &format!("{:.0}° {:.0}°", d.hi, d.lo), Style::new(12.0, t.text).center().tab());
    }
}
