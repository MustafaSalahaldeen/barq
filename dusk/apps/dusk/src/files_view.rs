//! How File Explorer looks: the sidebar, the bars, the four views, the preview and the questions.
use crate::files::{Ask, Files, known_name, words};
use crate::shell::{Act, Cx, Item as Entry, taken};
use crate::start::file_icon;
use crate::table::{answers, dialog};
use dusk_core::config::{Pin, View as Look};
use dusk_core::dates::{from_filetime, month_name, relative};
use dusk_core::files::{self as core, Item, Kind, SortBy, kind};
use dusk_core::text;
use dusk_platform::files::{Answer, Ask as JobAsk, Trouble};
use dusk_platform::stats::DriveKind;
use dusk_ui::ui::vk;
use dusk_ui::*;

const SIGNS: [(&str, &str); 6] =
    [("Desktop", "monitor"), ("Downloads", "download"), ("Documents", "file-text"), ("Pictures", "image"), ("Music", "music"), ("Videos", "film")];
fn sign(n: &str) -> &'static str {
    SIGNS.iter().find(|s| s.0 == n).map_or("folder", |s| s.1)
}
pub fn type_name(cx: &Cx, i: &Item) -> String {
    let e = core::ext(&i.name);
    let s = match (kind(&i.name, i.dir), e.as_str()) {
        (Kind::Folder, _) => cx.t("Folder", "مجلد"),
        (Kind::Image, "jpg" | "jpeg") => cx.t("JPEG image", "صورة JPEG"),
        (Kind::Pdf, _) => cx.t("PDF document", "مستند PDF"),
        (Kind::Doc, "doc" | "docx") => cx.t("Word document", "مستند وورد"),
        (Kind::Doc, "ppt" | "pptx") => cx.t("Presentation", "عرض تقديمي"),
        (Kind::Sheet, _) => cx.t("Spreadsheet", "جدول بيانات"),
        (Kind::Text, _) => cx.t("Text document", "مستند نصي"),
        (Kind::Program, "lnk") => cx.t("Shortcut", "اختصار"),
        (Kind::Program, _) => cx.t("Program", "برنامج"),
        (_, "") => cx.t("File", "ملف"),
        (k, _) => {
            let w = match k {
                Kind::Image => cx.t("image", "صورة"),
                Kind::Video => cx.t("video", "فيديو"),
                Kind::Audio => cx.t("audio", "صوت"),
                Kind::Archive => cx.t("archive", "أرشيف"),
                _ => cx.t("file", "ملف"),
            };
            let e = e.to_uppercase();
            return if cx.ar() { format!("{w} {e}") } else { format!("{e} {w}") };
        }
    };
    s.into()
}
pub fn when(cx: &Cx, i: &Item) -> String {
    if i.modified == 0 { "—".into() } else { relative(from_filetime(i.modified), cx.now.day, cx.ar()) }
}
/// Where everything stands, so that a place has a thing and a thing a place.
struct Lay {
    x: f32,
    y: f32,
    cols: usize,
    w: f32,
    h: f32,
    /// Every place, where they do not follow from a rule.
    all: Option<Vec<Rect>>,
    height: f32,
}
impl Lay {
    fn even(r: Rect, n: usize, cols: usize, h: f32) -> Lay {
        Lay { x: r.x, y: r.y, cols, w: r.w / cols as f32, h, all: None, height: n.div_ceil(cols) as f32 * h }
    }
    fn at(&self, i: usize, scroll: f32) -> Rect {
        match &self.all {
            Some(v) => rect(v[i].x, v[i].y - scroll, v[i].w, v[i].h),
            None => rect(self.x + (i % self.cols) as f32 * self.w, self.y + (i / self.cols) as f32 * self.h - scroll, self.w, self.h),
        }
    }
    fn seen(&self, n: usize, view: Rect, scroll: f32) -> Vec<usize> {
        match &self.all {
            Some(v) => (0..v.len()).filter(|i| v[*i].b() - scroll > view.y && v[*i].y - scroll < view.b()).collect(),
            None => {
                let a = (scroll / self.h).max(0.0) as usize * self.cols;
                let b = (((scroll + view.h) / self.h).ceil() as usize * self.cols).min(n);
                (a.min(n)..b).collect()
            }
        }
    }
}

impl Files {
    pub fn place_name(&self, cx: &Cx, p: &str) -> String {
        match p {
            "home" => cx.t("Home", "الرئيسية").into(),
            "gallery" => cx.t("Gallery", "المعرض").into(),
            "pc" => cx.t("This PC", "هذا الجهاز").into(),
            "network" => cx.t("Network", "الشبكة").into(),
            "bin" => cx.t("Recycle Bin", "سلة المحذوفات").into(),
            p => {
                if let Some(k) = self.known.iter().find(|k| k.1.eq_ignore_ascii_case(p)) {
                    return known_name(cx, k.0).into();
                }
                if p.len() <= 3
                    && let Some(d) = cx.drives.iter().find(|d| p.starts_with(d.letter.trim_end_matches('\\')))
                {
                    return d.title();
                }
                p.trim_end_matches('\\').rsplit('\\').next().unwrap_or(p).into()
            }
        }
    }
    pub fn paint(&mut self, ui: &mut Ui, cx: &mut Cx) {
        self.collect(ui, cx);
        self.targets.clear();
        let narrow = cx.cfg.files.compact_sidebar || ui.w < 820.0;
        let sw = if narrow { 64.0 } else { 237.0 };
        let f = self.chrome.begin(ui, cx, sw);
        self.chrome.title(ui, "files", cx.t("File Explorer", "مستكشف الملفات"), narrow);
        self.sidebar(ui, cx, f.side, narrow);
        let m = f.main;
        self.top(ui, cx, m);
        let mut y = 64.0;
        ui.divider(m.x, y, m.w);
        if self.tabs.len() > 1 {
            self.strip(ui, cx, rect(m.x, y, m.w, 42.0));
            y += 42.0;
            ui.divider(m.x, y, m.w);
        }
        self.tools(ui, cx, rect(m.x, y, m.w, 58.0));
        y += 58.0;
        ui.divider(m.x, y, m.w);
        let foot = rect(m.x, ui.h - 43.0, m.w, 43.0);
        ui.divider(m.x, foot.y, m.w);
        let body = rect(m.x + 25.0, y, m.w - 51.0, foot.y - y);
        let i = self.tab;
        if self.tabs[i].b.is_some() {
            let w = (body.w - 28.0) / 2.0;
            self.side(ui, cx, rect(body.x, body.y, w, body.h), false);
            ui.vline(body.cx(), body.y + 14.0, body.h - 28.0);
            self.side(ui, cx, rect(body.x + w + 28.0, body.y, w, body.h), true);
        } else {
            let mut b = body;
            let one = match &self.pane().chosen()[..] {
                [i] => Some(i.clone()),
                _ => None,
            };
            let special = matches!(self.pane().place.as_str(), "pc" | "network");
            if cx.cfg.files.preview && body.w > 560.0 && !special && cx.cfg.files.view != Look::Columns {
                b.w -= 284.0;
                self.preview(ui, cx, rect(b.r() + 24.0, body.y + 20.0, 260.0, body.h - 40.0), one);
            }
            self.content(ui, cx, b, false);
        }
        self.foot(ui, cx, foot);
        self.ghost(ui, cx);
        self.questions(ui, cx);
        if ui.mem.focus.is_none_or(|f| ![id("find", 0), id("address", 0), id("rename", 0), id("ask", 0)].contains(&f)) && self.ask.is_none() && !self.asking() {
            self.keys(ui, cx);
        }
        self.chrome.end(ui, cx);
    }

    // ------------------------------------------------------------------ left and top
    fn sidebar(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect, narrow: bool) {
        let t = ui.t.clone();
        let mut v: Vec<(String, &'static str, String)> = vec![("home".into(), "house", String::new()), ("gallery".into(), "images", String::new())];
        if let Some(c) = &self.cloud {
            v.push((c.clone(), "cloud", cx.t("Cloud drive", "التخزين السحابي").into()));
        }
        v.push(("".into(), "", cx.t("PINNED", "المثبتة").into()));
        v.extend(self.known.iter().map(|k| (k.1.clone(), sign(k.0), String::new())));
        v.extend(cx.cfg.files.pins.iter().map(|p| (p.clone(), "folder", String::new())));
        v.push(("".into(), "", cx.t("LOCATIONS", "المواقع").into()));
        v.extend([("pc".to_string(), "monitor", String::new()), ("network".into(), "network", String::new()), ("bin".into(), "trash-2", String::new())]);
        let (pitch, head) = (37.0, 41.0);
        let view = rect(r.x, 70.0, r.w, ui.h - 70.0 - 74.0);
        let all: f32 = v.iter().map(|i| if i.1.is_empty() { if narrow { 14.0 } else { head } } else { pitch }).sum();
        let sc = ui.scroll(id("side", 0), view, all);
        // The one that lies nearest above what is shown.
        let here = self.pane().place.to_lowercase();
        let on = v
            .iter()
            .enumerate()
            .filter(|(_, i)| !i.1.is_empty() && (i.0.eq_ignore_ascii_case(&here) || here.starts_with(&format!("{}\\", i.0.trim_end_matches('\\').to_lowercase()))))
            .max_by_key(|(_, i)| i.0.len())
            .map(|i| i.0);
        ui.clip(view);
        let mut y = view.y - sc;
        for (n, (to, icon, name)) in v.iter().enumerate() {
            if icon.is_empty() {
                if narrow {
                    ui.divider(r.x + 16.0, y + 7.0, r.w - 32.0);
                    y += 14.0;
                } else {
                    ui.text(rect(r.x + 31.0, y + 6.0, r.w - 40.0, 30.0), name, Style::new(11.5, t.text2).weight(600));
                    y += head;
                }
                continue;
            }
            let b = rect(r.x + 19.0 - if narrow { 6.0 } else { 0.0 }, y + 1.0, r.w - if narrow { 27.0 } else { 34.0 }, pitch - 1.0);
            let label = if name.is_empty() { self.place_name(cx, to) } else { name.clone() };
            let k = id("place", n);
            self.targets.push((b, to.clone()));
            if self.drag.is_some() && !matches!(to.as_str(), "home" | "gallery" | "pc" | "network") && b.has(ui.mouse().0, ui.mouse().1) {
                ui.stroke(b, 10.0, t.accent2, 1.4);
            }
            if ui.nav(k, b, icon, if narrow { "" } else { &label }, on == Some(n)) {
                self.go(cx, to);
                ui.again();
            }
            let h = ui.touch(k, b, false);
            if h.middle {
                self.new_tab(cx, to);
            }
            if h.right && (std::path::Path::new(to).is_dir() || to == "bin") {
                self.menu_side = Some(to.clone());
                let mut m = vec![Entry::new("plus", cx.t("Open in new tab", "فتح في تبويب جديد"), Act::Tell(71))];
                if cx.cfg.files.pins.contains(to) {
                    m.push(Entry::new("pin-off", cx.t("Remove from sidebar", "إزالة من الشريط"), Act::Tell(70)));
                }
                let at = cx.px(ui, ui.mouse().0, ui.mouse().1);
                cx.act(Act::Menu(m, at));
            }
            y += pitch;
        }
        ui.unclip();
        // ---- the drive that is used now
        let p = self.pane().place.clone();
        let d = cx.drives.iter().find(|d| p.to_lowercase().starts_with(&d.letter.trim_end_matches('\\').to_lowercase())).or(cx.drives.first()).cloned();
        if let Some(d) = d.filter(|d| d.total > 0) {
            let b = rect(r.x + 14.0, ui.h - 68.0, r.w - 28.0, 52.0);
            let h = ui.hit(id("drive", 0), b);
            ui.wash(id("drive", 0), b, 10.0, &h);
            let c = if d.used() > 0.92 { t.bad } else { t.blue };
            if narrow {
                ui.icon_in("hard-drive", b, 17.0, t.text);
            } else {
                ui.icon("hard-drive", r.x + 30.0, ui.h - 52.0, 17.0, t.text);
                ui.text(rect(r.x + 60.0, ui.h - 66.0, r.w - 120.0, 28.0), &d.title(), t.body());
                ui.text(rect(r.x + 60.0, ui.h - 66.0, r.w - 84.0, 28.0), &format!("{:.0}%", d.used() * 100.0), t.small().end());
                ui.bar(rect(r.x + 30.0, ui.h - 31.0, r.w - 54.0, 5.0), d.used(), c);
            }
            if h.click {
                self.go(cx, &format!("{}\\", d.letter.trim_end_matches('\\')));
                ui.again();
            }
        }
    }
    fn top(&mut self, ui: &mut Ui, cx: &mut Cx, m: Rect) {
        let t = ui.t.clone();
        let (y, h) = (15.0, 34.0);
        if ui.icon_button(id("side", 1), rect(m.x + 16.0, y, 34.0, h), "panel-left", 17.0, cx.t("Show only icons", "إظهار الأيقونات فقط")) {
            cx.cfg.files.compact_sidebar = !cx.cfg.files.compact_sidebar;
            cx.save();
            ui.again();
        }
        ui.vline(m.x + 60.0, 22.0, 20.0);
        let (b, f, u) = self.can();
        let searching = self.pane().searching();
        for (i, (icon, on)) in
            [(ui.dir("chevron-right", "chevron-left"), b || searching), (ui.dir("chevron-left", "chevron-right"), f), ("arrow-up", u)].into_iter().enumerate()
        {
            ui.fade = if on { 1.0 } else { 0.38 };
            if ui.icon_button(id("walk", i), rect(m.x + 68.0 + i as f32 * 30.0, y, 30.0, h), icon, 17.0, "") && on {
                if i == 2 {
                    self.up(cx)
                } else {
                    self.step(cx, i == 1)
                }
                ui.again();
            }
            ui.fade = 1.0;
        }
        ui.vline(m.x + 168.0, 22.0, 20.0);
        // ---- search
        let right = self.chrome.left - 21.0;
        ui.vline(right, 22.0, 20.0);
        let here = self.pane().place.clone();
        let name = self.place_name(cx, &here);
        let hint = format!("{} {name}", cx.t("Search", "بحث في"));
        let want = ui.measure(&hint, &t.body()) + 56.0;
        let writing = ui.mem.focus == Some(id("find", 0));
        let w = if writing || searching { 260.0 } else { want.min(240.0) }.min((right - m.x - 180.0) * 0.5).max(110.0);
        let w = ui.anim(id("findw", 0), w, dusk_core::anim::speed::MENU);
        let sr = rect(right - 17.0 - w, y, w, h);
        let mut e = std::mem::take(&mut self.pane().find);
        let did = ui.field(id("find", 0), sr, "search", &mut e, &hint);
        self.pane().find = e;
        if did.changed {
            self.pane().look(cx, false);
        }
        if did.focus && ui.inp.key(vk::ESC) {
            self.pane().find = Default::default();
            self.pane().look(cx, false);
            ui.mem.focus = None;
            ui.again();
        }
        if did.focus && (did.enter || ui.inp.key(vk::DOWN)) {
            ui.mem.focus = None;
            self.pane().pick(0, false, false);
            ui.again();
        }
        // ---- where we are
        let room = rect(m.x + 180.0, y, sr.x - m.x - 190.0, h);
        if let Some(mut e) = self.address.take() {
            let did = ui.field(id("address", 0), room, "folder", &mut e, cx.t("Type a folder", "اكتب مسار مجلد"));
            if did.enter {
                let p = dusk_core::text::expand(&e.text());
                self.go(cx, &p);
                ui.mem.focus = None;
                ui.again();
            } else if did.focus && !ui.inp.key(vk::ESC) {
                self.address = Some(e);
            } else {
                ui.mem.focus = None;
                ui.again();
            }
            return;
        }
        let p = self.pane().place.clone();
        let mut v: Vec<(String, String)> =
            if self.pane().real() { core::crumbs(&p).into_iter().map(|c| (self.place_name(cx, &c.1), c.1)).collect() } else { vec![(name, p.clone())] };
        // From a folder of the user on, what lies above is left away.
        let base = self.known.iter().map(|k| &k.1).chain(self.cloud.iter()).filter(|k| p.to_lowercase().starts_with(&k.to_lowercase())).max_by_key(|k| k.len());
        if let Some(i) = base.and_then(|b| v.iter().position(|c| c.1.eq_ignore_ascii_case(b))) {
            v.drain(..i);
        }
        if searching {
            v.push((cx.t("Search", "بحث").into(), String::new()));
        }
        let wide = |ui: &mut Ui, v: &[(String, String)]| v.iter().map(|c| ui.measure(&c.0, &t.strong()) + 36.0).sum::<f32>();
        let mut cut = false;
        while v.len() > 1 && wide(ui, &v) + 60.0 > room.w {
            v.remove(0);
            cut = true;
        }
        if ui.touch(id("way", 0), room, false).click {
            self.edit_address(ui);
        }
        let mut x = room.x;
        if cut {
            ui.text(rect(x, y, 20.0, h), "…", t.body());
            x += 22.0;
        }
        let n = v.len();
        for (i, (s, to)) in v.iter().enumerate() {
            let last = i + 1 == n;
            let st = if last { t.strong() } else { t.body().color(t.text2) };
            let w = ui.measure(s, &st).min(room.r() - x - 30.0);
            let b = rect(x - 2.0, y + 2.0, w + 18.0, h - 4.0);
            let k = id("crumb", i);
            let hit = ui.hit(k, b);
            ui.wash(k, b, 8.0, &hit);
            ui.text(rect(x + 7.0, y, w + 4.0, h), s, st);
            if !to.is_empty() {
                self.targets.push((b, to.clone()));
            }
            x += w + 18.0;
            ui.icon(if last { "chevron-down" } else { ui.dir("chevron-left", "chevron-right") }, x + 2.0, y + h / 2.0, 14.0, t.text2);
            x += 18.0;
            if hit.click {
                if last {
                    self.edit_address(ui)
                } else {
                    self.go(cx, to)
                }
                ui.again();
            }
        }
    }
    fn strip(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let n = self.tabs.len();
        let w = ((r.w - 70.0) / n as f32).min(210.0);
        let (mut to, mut close) = (None, None);
        for i in 0..n {
            let b = rect(r.x + 16.0 + i as f32 * w, r.y + 5.0, w - 6.0, r.h - 10.0);
            let p = self.tabs[i].pane().place.clone();
            let name = self.place_name(cx, &p);
            let k = id("tab", i);
            let h = ui.hit(k, b);
            if i == self.tab {
                ui.fill(b, 10.0, t.fill.fade(1.7));
                ui.stroke(b, 10.0, t.line, 1.0);
            }
            ui.wash(k, b, 10.0, &h);
            self.targets.push((b, p));
            ui.folder(rect(b.x + 10.0, b.cy() - 9.0, 18.0, 18.0), "");
            ui.text(rect(b.x + 36.0, b.y, b.w - 66.0, b.h), &name, if i == self.tab { t.strong() } else { t.body() });
            if ui.icon_button(id("untab", i), rect(b.r() - 29.0, b.y + 3.0, 26.0, 26.0), "x", 13.0, "") || h.middle {
                close = Some(i);
            } else if h.click {
                to = Some(i);
            }
        }
        if ui.icon_button(id("tab+", 0), rect(r.x + 16.0 + n as f32 * w, r.y + 5.0, 32.0, 32.0), "plus", 15.0, cx.t("New tab", "تبويب جديد")) {
            self.new_tab(cx, "home");
            ui.again();
        }
        if let Some(i) = to {
            self.tab = i;
            ui.again();
        }
        if let Some(i) = close {
            self.close_tab(cx, i);
            ui.again();
        }
    }
    fn tools(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let (y, h) = (r.y + 12.0, 34.0);
        let some = !self.pane().sel.is_empty();
        let mut x = r.x + 25.0;
        if self.pane().place == "bin" {
            for (i, (icon, s)) in [("undo-2", cx.t("Restore", "استعادة")), ("trash-2", cx.t("Empty bin", "إفراغ السلة"))].into_iter().enumerate() {
                let w = ui.button_width(icon, s);
                let on = if i == 0 { some } else { !self.pane().items.is_empty() };
                ui.fade = if on { 1.0 } else { 0.45 };
                if ui.button(id("bin", i), rect(x, y, w, h), icon, s, Btn::Glass) && on {
                    if i == 0 {
                        let v = self.pane().chosen();
                        self.restore(cx, v);
                    } else {
                        self.ask = Some(Ask::EmptyBin);
                    }
                }
                ui.fade = 1.0;
                x += w + 16.0;
            }
        } else {
            let real = self.pane().real();
            let s = cx.t("New", "جديد");
            let w = ui.button_width("plus", s);
            ui.fade = if real { 1.0 } else { 0.45 };
            if ui.button(id("new", 0), rect(x, y, w, h), "plus", s, Btn::Glass) && real {
                let at = cx.px(ui, x, y + h + 4.0);
                cx.act(Act::Menu(
                    vec![
                        Entry::new("folder-plus", cx.t("Folder", "مجلد"), Act::Tell(1)).hint("Ctrl+Shift+N"),
                        Entry::new("file-text", cx.t("Text document", "مستند نصي"), Act::Tell(2)),
                    ],
                    at,
                ));
            }
            ui.fade = 1.0;
            x += w + 24.0;
            ui.vline(x, y + 7.0, 20.0);
            x += 14.0;
            let paste = real && dusk_platform::input::has_files();
            let one = self.pane().sel.len() == 1;
            let v = [
                ("scissors", cx.t("Cut", "قص"), some, 10),
                ("copy", cx.t("Copy", "نسخ"), some, 11),
                ("clipboard", cx.t("Paste", "لصق"), paste, 3),
                ("pencil", cx.t("Rename", "إعادة التسمية"), one, 13),
                ("share", cx.t("Share", "مشاركة"), some, 31),
                ("trash-2", cx.t("Delete", "حذف"), some, 25),
            ];
            for (i, (icon, tip, on, code)) in v.into_iter().enumerate() {
                ui.fade = if on { 1.0 } else { 0.38 };
                if ui.icon_button(id("tool", i), rect(x, y, 34.0, h), icon, 17.0, tip) && on {
                    self.menu_for = self.pane().chosen();
                    crate::shell::View::tell(self, code, cx);
                    ui.again();
                }
                ui.fade = 1.0;
                x += 35.0;
            }
        }
        // ---- at the right
        let mut q = r.r() - 24.0;
        q -= 34.0;
        if ui.icon_button(id("dots", 0), rect(q, y, 34.0, h), "ellipsis", 17.0, cx.t("More", "المزيد")) {
            self.more_menu(ui, cx, q - 180.0, y + h + 4.0);
        }
        q -= 36.0;
        if x + 130.0 > q {
            return;
        }
        let k = rect(q, y, 34.0, h);
        if cx.cfg.files.preview {
            ui.fill(k, 10.0, t.accent.a(0.22));
        }
        if ui.icon_button(id("peek", 0), k, "panel-right", 17.0, cx.t("Preview", "معاينة")) {
            cx.cfg.files.preview = !cx.cfg.files.preview;
            cx.save();
            ui.again();
        }
        q -= 145.0;
        let looks = [Look::Details, Look::Grid, Look::Columns];
        let mut at = looks.iter().position(|l| *l == cx.cfg.files.view).unwrap_or(9);
        if ui.segments(id("look", 0), rect(q, y, 133.0, h), &["list", "grid-2x2", "columns-3"], true, &mut at)
            && let Some(l) = looks.get(at)
        {
            cx.cfg.files.view = *l;
            cx.save();
            ui.again();
        }
        let s = cx.t("Sort", "ترتيب");
        let w = ui.measure(s, &t.body()) + 52.0;
        if q - w - 32.0 > x {
            ui.vline(q - 20.0, y + 7.0, 20.0);
            let b = rect(q - 32.0 - w, y, w, h);
            let hit = ui.hit(id("sort", 0), b);
            ui.wash(id("sort", 0), b, 10.0, &hit);
            ui.icon("arrow-down-wide-narrow", b.x + 10.0, b.cy(), 17.0, t.text);
            ui.text(rect(b.x + 42.0, b.y, b.w, b.h), s, t.strong());
            if hit.click {
                self.sort_menu(ui, cx, b.x, b.b() + 4.0);
            }
        }
    }
    fn foot(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let (n, k) = (self.pane().items.len(), self.known.len());
        let drives = cx.drives.iter().filter(|d| d.total > 0).count();
        let p = self.pane();
        let v = p.chosen();
        let mut s = match p.place.as_str() {
            _ if p.bad.is_some() => cx.t("Unavailable", "غير متاح").into(),
            _ if p.searching() => format!("{n} {}", cx.t("results", "نتيجة")),
            "home" => format!("{k} {} · {n} {}", cx.t("folders", "مجلدات"), cx.t("recent files", "ملفات حديثة")),
            "pc" => format!("{drives} {} · {k} {}", cx.t("drives", "أقراص"), cx.t("folders", "مجلدات")),
            "network" => String::new(),
            "gallery" => format!("{n} {}", cx.t("photos and videos", "صورة وفيديو")),
            _ => format!("{} {}", text::thousands(n as u64), if n == 1 { cx.t("item", "عنصر") } else { cx.t("items", "عناصر") }),
        };
        if !v.is_empty() {
            s += &format!(" · {} {}", v.len(), cx.t("selected", "محدد"));
            let b: u64 = v.iter().map(|i| i.size).sum();
            if b > 0 {
                s += &format!(" · {}", text::size(b));
            }
        }
        ui.text(rect(r.x + 25.0, r.y, r.w * 0.6, r.h), &s, t.small());
        // ---- what is being copied while its window is hidden, otherwise what kind of place this is
        let run = (!self.show).then(|| self.runs.iter().map(|r| r.job.progress()).find(|p| !p.finished)).flatten();
        if let Some(p) = run {
            let b = rect(r.r() - 330.0, r.y + 6.0, 306.0, r.h - 12.0);
            let h = ui.hit(id("job", 0), b);
            ui.wash(id("job", 0), b, 9.0, &h);
            let k = if p.bytes > 0 { p.done as f32 / p.bytes as f32 } else { p.files_done as f32 / p.files.max(1) as f32 };
            ui.text(rect(b.x + 10.0, b.y, 130.0, b.h), &format!("{} {:.0}%", cx.t("Copying", "نسخ"), k * 100.0), t.small().tab());
            ui.bar(rect(b.x + 130.0, b.cy() - 2.5, 166.0, 5.0), k, t.blue);
            if h.click {
                self.show = true;
                ui.again();
            }
            return;
        }
        let here = self.pane().place.clone();
        let cloud = self.cloud.as_ref().is_some_and(|c| here.to_lowercase().starts_with(&c.to_lowercase()));
        let net = here.starts_with("\\\\") || cx.drives.iter().any(|d| d.kind == DriveKind::Network && here.starts_with(d.letter.trim_end_matches('\\')));
        let (icon, s) = if cloud {
            ("cloud", cx.t("Cloud drive", "تخزين سحابي"))
        } else if net || here == "network" {
            ("network", cx.t("Network", "الشبكة"))
        } else {
            ("hard-drive", cx.t("Local storage", "تخزين محلي"))
        };
        let w = ui.text(rect(r.x, r.y, r.w - 26.0, r.h), s, t.small().end());
        ui.icon(icon, r.r() - 26.0 - w - 26.0, r.cy(), 15.0, t.blue);
    }

    // ------------------------------------------------------------------ what is in a place
    /// One side of a split window.
    fn side(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect, right: bool) {
        let t = ui.t.clone();
        let i = self.tab;
        let on = self.tabs[i].right == right;
        let (inp, m) = (ui.inp.pressed || ui.inp.right, ui.mouse());
        if inp && r.has(m.0, m.1) && !on {
            self.tabs[i].right = right;
            ui.again();
        }
        let p = if right { self.tabs[i].b.as_ref().map_or(String::new(), |b| b.place.clone()) } else { self.tabs[i].a.place.clone() };
        let name = self.place_name(cx, &p);
        ui.folder(rect(r.x, r.y + 18.0, 28.0, 28.0), "");
        ui.text(rect(r.x + 40.0, r.y + 14.0, r.w - 90.0, 36.0), &name, t.head().size(17.0).color(if on { t.text } else { t.text2 }));
        if ui.icon_button(id("unsplit", right as usize), rect(r.r() - 34.0, r.y + 15.0, 34.0, 34.0), "x", 15.0, cx.t("Close this side", "إغلاق هذا الجانب"))
        {
            self.tabs[i].right = !right; // the other one stays
            self.split(cx, None);
            ui.again();
            return;
        }
        // The same code draws both: it always works on the pane that is called the active one.
        let was = self.tabs[i].right;
        self.tabs[i].right = right;
        self.content(ui, cx, rect(r.x, r.y + 44.0, r.w, r.h - 44.0), true);
        if self.tabs[i].b.is_some() {
            self.tabs[i].right = was;
        }
    }
    /// A sign, a few words and perhaps a way out, where there is nothing to list.
    fn nothing(ui: &mut Ui, r: Rect, icon: &str, c: C, head: &str, about: &str, button: &str) -> bool {
        let t = ui.t.clone();
        let y = (r.cy() - 130.0).max(r.y + 20.0);
        let b = rect(r.cx() - 38.0, y, 76.0, 76.0);
        ui.fill(b, 20.0, t.accent.a(0.16));
        ui.icon_in(icon, b, 38.0, c);
        ui.text(rect(r.x, y + 88.0, r.w, 34.0), head, t.head().size(20.0).center());
        ui.text(rect(r.x + 20.0, y + 124.0, r.w - 40.0, 26.0), about, t.body().color(t.text2).center());
        if button.is_empty() {
            return false;
        }
        let w = ui.button_width("", button);
        ui.button(id("way out", 0), rect(r.cx() - w / 2.0, y + 162.0, w, 34.0), "", button, Btn::Primary)
    }
    fn content(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect, half: bool) {
        let t = ui.t.clone();
        let (place, searching) = (self.pane().place.clone(), self.pane().searching());
        if self.pane().real() {
            self.targets.insert(0, (r, place.clone()));
        }
        if let Some(b) = self.pane().bad {
            let name = self.place_name(cx, &place);
            let (icon, head, about, out) = match b {
                Trouble::Denied => (
                    "lock",
                    cx.t("Access denied", "الوصول مرفوض"),
                    format!("{} {name}.", cx.t("Your account needs permission to open", "يحتاج حسابك إلى إذن لفتح")),
                    cx.t("Open in Windows Explorer", "فتح في مستكشف ويندوز"),
                ),
                Trouble::Offline => ("cloud-off", cx.t("Not connected", "غير متصل"), format!("{name}: {}", words(cx, b)), cx.t("Try again", "حاول مجددًا")),
                Trouble::Missing => (
                    "search-x",
                    cx.t("This folder is gone", "المجلد غير موجود"),
                    cx.t("It was moved, renamed or deleted.", "نُقل أو أُعيدت تسميته أو حُذف.").into(),
                    cx.t("Go to Home", "إلى الرئيسية"),
                ),
                b => ("triangle-alert", cx.t("This folder cannot be opened", "تعذّر فتح المجلد"), words(cx, b), cx.t("Try again", "حاول مجددًا")),
            };
            if Files::nothing(ui, r, icon, t.warn, head, &about, out) {
                match b {
                    Trouble::Denied => crate::shell::View::tell(self, 8, cx),
                    Trouble::Missing => self.go(cx, "home"),
                    _ => self.pane().load(cx),
                }
                ui.again();
            }
            return;
        }
        let mut r = rect(r.x, r.y, r.w, r.h - 6.0);
        if searching {
            self.filters(ui, cx, rect(r.x, r.y + 10.0, r.w, 50.0));
            r = rect(r.x, r.y + 48.0, r.w, r.h - 48.0);
        } else {
            match place.as_str() {
                "home" if !half => {
                    // In a low window the recent files keep their room; the sidebar has every folder anyway.
                    let most = ((r.h - 61.0 - 26.0 - 220.0) / 83.0).max(1.0) as usize;
                    let y = self.folders(ui, cx, r, cx.t("Pinned folders", "المجلدات المثبتة"), most);
                    ui.text(rect(r.x, y + 4.0, r.w, 36.0), cx.t("Recent", "الأخيرة"), t.head().size(17.0));
                    r = rect(r.x, y + 26.0, r.w, r.b() - y - 26.0);
                }
                "pc" => return self.this_pc(ui, cx, r),
                "network" => return self.network(ui, cx, r),
                _ => {}
            }
        }
        if self.pane().loading() {
            if self.pane().since.elapsed().as_millis() > 180 {
                ui.spinner(r.cx(), r.cy() - 30.0, 32.0);
            } else {
                ui.again();
            }
            return;
        }
        if self.pane().items.is_empty() {
            let q = self.pane().find.text();
            if searching && self.pane().looking() {
                ui.spinner(r.cx(), r.cy() - 30.0, 32.0);
            } else if searching {
                if Files::nothing(
                    ui,
                    r,
                    "search-x",
                    t.blue,
                    &format!("{} “{}”", cx.t("No matches for", "لا نتائج لـ"), q.trim()),
                    cx.t("Try another name, or search everywhere.", "جرّب اسمًا آخر أو ابحث في كل مكان."),
                    cx.t("Search This PC", "البحث في الجهاز"),
                ) {
                    (self.pane().only, self.pane().when) = (0, 0);
                    self.pane().look(cx, true);
                    ui.again();
                }
            } else {
                let (icon, a, b) = match place.as_str() {
                    "bin" => ("trash-2", cx.t("The Recycle Bin is empty", "سلة المحذوفات فارغة"), ""),
                    "gallery" => ("images", cx.t("No pictures yet", "لا صور بعد"), cx.t("What is in your folder Pictures appears here.", "يظهر هنا ما في مجلد الصور.")),
                    "home" => ("history", cx.t("Nothing recent", "لا شيء حديث"), ""),
                    _ => (
                        "folder-open",
                        cx.t("This folder is empty", "هذا المجلد فارغ"),
                        cx.t("Drop files here or create something new.", "أفلت الملفات هنا أو أنشئ شيئًا جديدًا."),
                    ),
                };
                self.background(ui, cx, r);
                let real = self.pane().real();
                if Files::nothing(ui, r, icon, t.blue, a, b, if real { cx.t("New folder", "مجلد جديد") } else { "" }) {
                    self.make(cx, true);
                }
            }
            return;
        }
        let look = if searching || place == "bin" || (place == "home" && cx.cfg.files.view == Look::Columns) { Look::Details } else { cx.cfg.files.view };
        match look {
            _ if place == "gallery" && !searching => self.gallery(ui, cx, r),
            Look::Details => self.details(ui, cx, r, half),
            Look::Columns if !half && r.w > 600.0 => self.columns(ui, cx, r),
            l => {
                let n = self.pane().items.len();
                let a = rect(r.x, r.y + 14.0, r.w, r.h - 14.0);
                let lay = if l == Look::Grid { Lay::even(a, n, ((a.w / 190.0) as usize).max(1), 204.0) } else { Lay::even(a, n, ((a.w / 300.0) as usize).max(1), 38.0) };
                self.cells(ui, cx, a, lay, if l == Look::Grid { Look::Grid } else { Look::List }, &[]);
            }
        }
    }
    fn filters(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let p = self.pane();
        let (only, when, q, busy, n) = (p.only, p.when, p.find.text(), p.looking(), p.items.len());
        let kinds = [cx.t("Everything", "الكل"), cx.t("Images", "الصور"), cx.t("Documents", "المستندات"), cx.t("Folders", "المجلدات")];
        let times = [cx.t("Any time", "أي وقت"), cx.t("Today", "اليوم"), cx.t("This week", "هذا الأسبوع"), cx.t("This month", "هذا الشهر")];
        let mut x = r.r();
        for (i, (icon, s, v)) in [("calendar", times[when], &times), ("sliders-horizontal", kinds[only], &kinds)].into_iter().enumerate() {
            let w = ui.button_width(icon, s);
            x -= w;
            if ui.button(id("filter", i), rect(x, r.y + 6.0, w, 34.0), icon, s, Btn::Glass) {
                let base = if i == 0 { 84 } else { 80 };
                let at = if i == 0 { when } else { only };
                let at2 = cx.px(ui, x, r.y + 44.0);
                cx.act(Act::Menu(v.iter().enumerate().map(|(k, s)| Entry::new(icon, *s, Act::Tell(base + k as u32)).checked(k == at)).collect(), at2));
            }
            x -= 12.0;
        }
        let w = ui.text(
            rect(r.x, r.y + 4.0, x - r.x - 40.0, 38.0),
            &format!("{} “{}”", if n >= 5000 { cx.t("The first 5,000 matches for", "أول 5000 نتيجة لـ") } else { cx.t("Matches for", "نتائج") }, q.trim()),
            t.head().size(17.0),
        );
        if busy {
            ui.spinner(r.x + w + 20.0, r.y + 23.0, 17.0);
        }
    }
    /// The folders of the user as cards. Returns where they end.
    fn folders(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect, title: &str, most: usize) -> f32 {
        let t = ui.t.clone();
        self.count(cx);
        ui.text(rect(r.x, r.y + 16.0, r.w, 36.0), title, t.head().size(17.0));
        let cols = ((r.w / 250.0) as usize).clamp(1, 3);
        let w = (r.w - 12.0 * (cols - 1) as f32) / cols as f32;
        let k = self.known.clone();
        let rows = k.len().div_ceil(cols).min(most);
        for (i, (n, p)) in k.iter().enumerate().take(rows * cols) {
            let b = rect(r.x + (i % cols) as f32 * (w + 12.0), r.y + 61.0 + (i / cols) as f32 * 83.0, w, 71.0);
            let c = id("card", i);
            let h = ui.hit(c, b);
            ui.card(b);
            ui.wash(c, b, 16.0, &h);
            if self.drag.is_some() && b.has(ui.mouse().0, ui.mouse().1) {
                ui.stroke(b, 16.0, t.accent2, 1.4);
            }
            ui.folder(rect(b.x + 14.0, b.y + 12.0, 48.0, 48.0), sign(n));
            ui.text(rect(b.x + 76.0, b.y + 14.0, b.w - 84.0, 24.0), known_name(cx, n), t.strong());
            let s = self.counts.get(p).map_or(String::new(), |c| format!("{} {}", text::thousands(*c), cx.t("items", "عناصر")));
            ui.text(rect(b.x + 76.0, b.y + 36.0, b.w - 84.0, 22.0), &s, t.small());
            self.targets.push((b, p.clone()));
            if h.click {
                self.go(cx, p);
                ui.again();
            }
            if h.middle {
                self.new_tab(cx, p);
            }
        }
        r.y + 61.0 + rows as f32 * 83.0
    }
    fn this_pc(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let v: Vec<_> = cx.drives.iter().cloned().collect();
        ui.text(rect(r.x, r.y + 16.0, r.w, 36.0), cx.t("Devices and drives", "الأجهزة والأقراص"), t.head().size(17.0));
        let cols = ((r.w / 250.0) as usize).clamp(1, 3);
        let w = (r.w - 12.0 * (cols - 1) as f32) / cols as f32;
        let rows = v.len().div_ceil(cols);
        let whole = 61.0 + rows as f32 * 146.0 + 61.0 + self.known.len().div_ceil(cols) as f32 * 83.0;
        let sc = ui.scroll(id("pc", 0), r, whole);
        ui.clip(r);
        for (i, d) in v.iter().enumerate() {
            let b = rect(r.x + (i % cols) as f32 * (w + 12.0), r.y + 61.0 + (i / cols) as f32 * 146.0 - sc, w, 134.0);
            let c = [t.blue, t.purple, t.ok, t.warn][i % 4];
            let k = id("volume", i);
            let h = ui.hit(k, b);
            ui.card(b);
            ui.wash(k, b, 16.0, &h);
            ui.icon(if d.kind == DriveKind::Network { "network" } else { "hard-drive" }, b.x + 21.0, b.y + 36.0, 25.0, c);
            ui.text(rect(b.x + 61.0, b.y + 18.0, b.w - 70.0, 36.0), &d.title(), t.head().size(17.0));
            let p = format!("{}\\", d.letter.trim_end_matches('\\'));
            if d.total > 0 {
                ui.bar(rect(b.x + 21.0, b.y + 76.0, b.w - 42.0, 6.0), d.used(), if d.used() > 0.92 { t.bad } else { c });
                ui.text(
                    rect(b.x + 21.0, b.y + 91.0, b.w - 42.0, 26.0),
                    &format!("{} {} {}", text::size(d.free), cx.t("free of", "متاح من"), text::size(d.total)),
                    t.small(),
                );
                self.targets.push((b, p.clone()));
            } else {
                ui.text(rect(b.x + 21.0, b.y + 80.0, b.w - 42.0, 26.0), cx.t("Empty", "فارغ"), t.small());
            }
            if h.click {
                self.go(cx, &p);
                ui.again();
            }
        }
        let y = r.y + 50.0 + rows as f32 * 146.0 - sc;
        self.folders(ui, cx, rect(r.x, y, r.w, r.h), cx.t("Folders", "المجلدات"), usize::MAX);
        ui.unclip();
    }
    fn network(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        ui.text(rect(r.x, r.y + 16.0, r.w, 36.0), cx.t("Network drives", "أقراص الشبكة"), t.head().size(17.0));
        let v: Vec<_> = cx.drives.iter().filter(|d| d.kind == DriveKind::Network).cloned().collect();
        let mut y = r.y + 61.0;
        for (i, d) in v.iter().enumerate() {
            let b = rect(r.x, y, r.w, 54.0);
            let h = ui.hit(id("share", i), b);
            ui.card(b);
            ui.wash(id("share", i), b, 16.0, &h);
            ui.icon("network", b.x + 18.0, b.cy(), 20.0, t.blue);
            ui.text(rect(b.x + 54.0, b.y, b.w - 70.0, b.h), &d.title(), t.strong());
            ui.text(rect(b.x, b.y, b.w - 20.0, b.h), &format!("{} {}", text::size(d.free), cx.t("free", "متاح")), t.small().end());
            if h.click {
                self.go(cx, &format!("{}\\", d.letter.trim_end_matches('\\')));
                ui.again();
            }
            y += 62.0;
        }
        if v.is_empty() {
            ui.text(rect(r.x, y, r.w, 26.0), cx.t("No drive of the network has a letter on this PC.", "لا يوجد قرص شبكة له حرف على هذا الجهاز."), t.body().color(t.text2));
            y += 40.0;
        }
        ui.text(
            rect(r.x, y + 4.0, r.w, 48.0),
            cx.t(
                "A shared folder opens when its address, such as \\\\server\\folder, is typed above. Other PCs can be looked for in Windows Explorer.",
                "يُفتح المجلد المشترك بكتابة عنوانه في الأعلى، مثل ‎\\\\server\\folder. ويمكن البحث عن الأجهزة الأخرى في مستكشف ويندوز.",
            ),
            t.small().wrap(),
        );
        let mut x = r.x;
        for (i, (icon, s)) in [
            ("pencil", cx.t("Type an address", "كتابة عنوان")),
            ("plus", cx.t("Connect a drive", "توصيل قرص")),
            ("external-link", cx.t("Look for PCs", "البحث عن أجهزة")),
        ]
        .into_iter()
        .enumerate()
        {
            let w = ui.button_width(icon, s);
            if ui.button(id("net", i), rect(x, y + 62.0, w, 34.0), icon, s, Btn::Glass) {
                match i {
                    0 => self.edit_address(ui),
                    1 => cx.act(Act::Open(Pin { name: "net".into(), target: "rundll32.exe".into(), args: "shell32.dll,SHHelpShortcuts_RunDLL Connect".into() })),
                    _ => crate::shell::View::tell(self, 8, cx),
                }
            }
            x += w + 12.0;
        }
    }
    /// What lies behind the things: a click chooses nothing, dragging chooses several, and a right click has its own menu.
    fn background(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let n = self.pane().number;
        let h = ui.touch(id("ground", n as usize), r, false);
        let m = ui.mouse();
        let p = self.pane();
        if h.right {
            p.sel.clear();
            self.menu(ui, cx);
        } else if h.down {
            ui.mem.focus = None;
            if ui.inp.pressed {
                if !ui.inp.ctrl {
                    p.sel.clear();
                }
                ui.again();
            }
            if h.drag.is_some() && p.band.is_none() {
                let d = h.drag.unwrap_or_default();
                p.band = Some(((m.0 - d.0, m.1 - d.1), p.sel.clone()));
            }
        } else if p.band.take().is_some() {
            ui.again();
        }
    }
    fn details(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect, half: bool) {
        let t = ui.t.clone();
        let (bin, home) = (self.pane().place == "bin", self.pane().place == "home" && !self.pane().searching());
        let status = self.pane().items.iter().take(4000).any(|i| i.cloud || i.readonly || i.hidden);
        // Title, share of the width, what it sorts by.
        let mut cols: Vec<(&str, f32, usize)> = if bin {
            vec![
                (cx.t("Name", "الاسم"), 2.6, 0),
                (cx.t("Original location", "الموقع الأصلي"), 2.2, 9),
                (cx.t("Date deleted", "تاريخ الحذف"), 1.9, 1),
                (cx.t("Size", "الحجم"), 0.9, 3),
            ]
        } else {
            vec![(cx.t("Name", "الاسم"), 3.05, 0), (cx.t("Modified", "التعديل"), 1.95, 1), (cx.t("Type", "النوع"), 1.65, 2), (cx.t("Size", "الحجم"), 0.95, 3)]
        };
        if half || r.w < 620.0 {
            cols.remove(if bin { 1 } else { 2 });
        }
        if status && !bin {
            cols.push((cx.t("Status", "الحالة"), 0.9, 9));
        }
        let head = rect(r.x, r.y + 20.0, r.w, 38.0);
        ui.fill(head, 10.0, t.fill.fade(0.8));
        let all: f32 = cols.iter().map(|c| c.1).sum();
        let mut x = r.x + 12.0;
        let mut xs = vec![];
        let by = [SortBy::Name, SortBy::Modified, SortBy::Type, SortBy::Size];
        for (i, c) in cols.iter().enumerate() {
            let w = (r.w - 24.0) * c.1 / all;
            let what = match c.2 {
                0 => 0,
                1 => 1,
                2 => 2,
                3 => 3,
                _ if bin => 4,
                _ => 5,
            };
            xs.push((x, w - 10.0, what));
            let b = rect(x, head.y, w - 10.0, head.h);
            let tw = ui.text(b, c.0, t.small());
            if let Some(s) = by.get(c.2).filter(|_| !home) {
                let on = cx.cfg.files.sort == *s;
                if on {
                    ui.icon(if cx.cfg.files.down { "arrow-down" } else { "arrow-up" }, b.x + tw + 4.0, b.cy(), 12.0, t.text2);
                }
                let k = id("col", i + self.pane().number as usize * 10);
                let b = rect(b.x - 8.0, b.y + 3.0, (tw + 32.0).min(b.w + 10.0), b.h - 6.0);
                let h = ui.hit(k, b);
                ui.wash(k, b, 8.0, &h);
                if h.click {
                    let f = &mut cx.cfg.files;
                    (f.down, f.sort) = (if on { !f.down } else { matches!(s, SortBy::Modified | SortBy::Size) }, *s);
                    cx.save();
                    self.arrange(cx);
                    ui.again();
                }
            }
            x += w;
        }
        let v = rect(r.x, head.b() + 2.0, r.w, r.b() - head.b() - 2.0);
        let lay = Lay::even(v, self.pane().items.len(), 1, 44.0);
        self.cells(ui, cx, v, lay, Look::Details, &xs);
    }
    fn gallery(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let cols = ((r.w / 205.0) as usize).max(2);
        let w = (r.w - 14.0 * (cols - 1) as f32) / cols as f32;
        let (mut all, mut heads): (Vec<Rect>, Vec<(f32, String)>) = (vec![], vec![]);
        let (mut y, mut c, mut month) = (r.y + 12.0, 0, (0, 0));
        for i in &self.pane().items {
            let d = from_filetime(i.modified).day;
            if month != (d.y, d.m) {
                if c > 0 {
                    y += w + 14.0;
                }
                (c, month) = (0, (d.y, d.m));
                heads.push((y, format!("{} {}", month_name(d.m, cx.ar(), false), d.y)));
                y += 46.0;
            }
            if c == cols {
                (c, y) = (0, y + w + 14.0);
            }
            all.push(rect(r.x + c as f32 * (w + 14.0), y, w, w));
            c += 1;
        }
        let height = y + w + 20.0 - r.y;
        let lay = Lay { x: r.x, y: r.y, cols, w, h: w, all: Some(all), height };
        let sc = ui.scroll(id("cells", self.pane().number as usize), r, height);
        ui.clip(r);
        for (y, s) in &heads {
            let b = rect(r.x, y - sc, r.w, 38.0);
            if ui.visible(b) {
                ui.text(b, s, t.head().size(18.0));
            }
        }
        ui.unclip();
        self.cells(ui, cx, r, lay, Look::Columns, &[]);
    }
    /// All views end here. `look` says how one thing is drawn; `Columns` stands for a picture without a name.
    fn cells(&mut self, ui: &mut Ui, cx: &mut Cx, view: Rect, lay: Lay, look: Look, cols: &[(f32, f32, usize)]) {
        let t = ui.t.clone();
        let num = self.pane().number;
        let s = id("cells", num as usize);
        let n = self.pane().items.len();
        self.background(ui, cx, view);
        let sc = ui.scroll(s, view, lay.height);
        // ---- the arrows
        let writing = ui.mem.focus.is_some_and(|f| [id("find", 0), id("address", 0), id("rename", 0), id("ask", 0)].contains(&f));
        let active = self.tabs[self.tab].pane().number == num;
        let mut see = self.show_at == Some(num);
        if !writing && active && self.ask.is_none() && !self.asking() && n > 0 {
            let c = lay.cols as i64;
            let page = ((view.h / lay.h) as i64).max(1) * c;
            let side = if lay.cols > 1 { 1 } else { 0 };
            let keys = [
                (vk::DOWN, c),
                (vk::UP, -c),
                (vk::RIGHT, if ui.rtl { -side } else { side }),
                (vk::LEFT, if ui.rtl { side } else { -side }),
                (vk::NEXT, page),
                (vk::PRIOR, -page),
                (vk::HOME, -1 << 40),
                (vk::END, 1 << 40),
            ];
            for (k, d) in keys {
                for shift in [false, true] {
                    if d != 0 && ui.inp.combo(k, false, shift, false) {
                        let p = self.pane();
                        let to = if p.sel.is_empty() { 0 } else { (p.at as i64 + d).clamp(0, n as i64 - 1) };
                        p.pick(to as usize, false, shift);
                        see = true;
                        ui.again();
                    }
                }
            }
        }
        if see {
            self.show_at = None;
            let b = lay.at(self.pane().at.min(n.saturating_sub(1)), 0.0);
            ui.scroll_into(s, view.h, b.y - view.y, b.b() - view.y);
        }
        // ---- several at once
        let band = self.pane().band.clone().map(|(a, old)| {
            let m = ui.mouse();
            (rect(a.0.min(m.0), a.1.min(m.1), (a.0 - m.0).abs(), (a.1 - m.1).abs()), old)
        });
        ui.clip(view);
        let (mut open, mut menu, mut took) = (None, false, None);
        for i in lay.seen(n, view, sc) {
            let item = self.pane().items[i].clone();
            let c = lay.at(i, sc);
            let c = if look == Look::Grid { c.inset(3.0, 3.0) } else { c };
            let k = id(&item.path, num as usize);
            let h = ui.touch(k, c, false);
            if let Some((b, old)) = &band {
                let on = b.x < c.r() && c.x < b.r() && b.y < c.b() && c.y < b.b();
                let p = self.pane();
                if on || old.contains(&item.path) {
                    p.sel.insert(item.path.clone())
                } else {
                    p.sel.remove(&item.path)
                };
            }
            let on = self.pane().sel.contains(&item.path);
            let q = if look == Look::Grid { 18.0 } else { 9.0 };
            if on {
                let g = c.inset(0.0, 0.5);
                let m = ui.m(g);
                ui.g.fill_gradient(m, q, t.accent.a(0.42), t.accent.a(0.28), false);
                ui.stroke(g, q, t.accent2.a(if look == Look::Columns { 1.0 } else { 0.32 }), if look == Look::Columns { 2.0 } else { 1.0 });
            }
            ui.wash(k, c, q, &h);
            let over = item.dir && self.drag.as_ref().is_some_and(|d| !d.contains(&item.path)) && c.has(ui.mouse().0, ui.mouse().1);
            if over {
                ui.stroke(c, q, t.accent2, 1.5);
            }
            if item.dir {
                self.targets.push((c.intersect(&view), item.path.clone()));
            }
            let fade = if item.hidden { 0.55 } else { 1.0 };
            ui.fade = fade;
            self.one(ui, cx, &item, c, look, cols, on);
            ui.fade = 1.0;
            // ---- the mouse
            let p = self.pane();
            if h.right {
                if !on {
                    p.pick(i, false, false);
                }
                ui.mem.focus = None;
                menu = true;
                ui.again();
            } else if h.double {
                open = Some(item.clone());
            } else if h.click {
                p.pick(i, ui.inp.ctrl, ui.inp.shift);
                ui.mem.focus = None;
                ui.again();
            } else if h.middle && item.dir {
                took = Some(item.path.clone());
            }
            if h.drag.is_some() && self.drag.is_none() && self.pane().place != "bin" && ui.inp.down {
                if !on {
                    self.pane().pick(i, false, false);
                }
                self.drag = Some(self.pane().chosen().into_iter().map(|i| i.path).collect());
            }
        }
        if let Some((b, _)) = band {
            ui.fill(b, 4.0, t.accent.a(0.16));
            ui.stroke(b, 4.0, t.accent2.a(0.8), 1.0);
            ui.again();
        }
        ui.unclip();
        if let Some(p) = took {
            self.new_tab(cx, &p);
        }
        if let Some(i) = open {
            self.open_item(cx, &i);
            ui.again();
        }
        if menu {
            self.menu(ui, cx);
        }
    }
    fn label(&mut self, ui: &mut Ui, cx: &mut Cx, i: &Item, r: Rect, st: Style) {
        if let Some((p, e)) = &mut self.rename
            && *p == i.path
        {
            let b = rect(r.x - 9.0, r.cy() - 15.0, r.w + 9.0, 30.0);
            ui.fill(b, 8.0, ui.t.glass(Glass::Content).0.a(0.95));
            ui.stroke(b, 8.0, ui.t.accent2, 1.4);
            let did = ui.edit(id("rename", 0), rect(b.x + 9.0, b.y, b.w - 14.0, b.h), e, "", Style { align: Align::Start, ..st });
            let esc = ui.inp.key(vk::ESC);
            if esc {
                self.rename = None;
            } else if did.enter || !did.focus {
                self.rename_end(cx);
            }
            if esc || did.enter {
                ui.mem.focus = None;
                ui.again();
            }
            return;
        }
        ui.text(r, &i.name, st);
    }
    #[allow(clippy::too_many_arguments)]
    fn one(&mut self, ui: &mut Ui, cx: &mut Cx, i: &Item, c: Rect, look: Look, cols: &[(f32, f32, usize)], on: bool) {
        let t = ui.t.clone();
        match look {
            Look::Details => {
                if !on {
                    ui.divider(c.x, c.b() - 1.0, c.w);
                }
                for (x, w, what) in cols {
                    let b = rect(*x, c.y, *w, c.h);
                    match what {
                        0 => {
                            picture(ui, cx, rect(b.x, b.cy() - 15.0, 30.0, 30.0), i);
                            self.label(ui, cx, i, rect(b.x + 41.0, b.y, b.w - 41.0, b.h), t.body());
                        }
                        1 => drop(ui.text(b, &when(cx, i), t.body())),
                        2 => drop(ui.text(b, &type_name(cx, i), t.body())),
                        3 => drop(ui.text(b, &if i.dir { String::new() } else { text::size(i.size) }, t.body().tab())),
                        4 => drop(ui.text(b, i.origin.as_deref().unwrap_or(""), t.body())),
                        _ => status(ui, cx, i, b),
                    }
                }
            }
            Look::List => {
                picture(ui, cx, rect(c.x + 8.0, c.cy() - 13.0, 26.0, 26.0), i);
                self.label(ui, cx, i, rect(c.x + 44.0, c.y, c.w - 54.0, c.h), t.body());
            }
            Look::Grid => {
                let s = (c.w - 50.0).clamp(60.0, 135.0);
                picture(ui, cx, rect(c.cx() - s / 2.0, c.y + 14.0, s, s), i);
                self.label(ui, cx, i, rect(c.x + 10.0, c.y + 18.0 + s, c.w - 20.0, 30.0), t.body().center());
            }
            Look::Columns => picture(ui, cx, if on { c.inset(4.0, 4.0) } else { c }, i),
        }
    }
    fn columns(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect) {
        let t = ui.t.clone();
        let p = self.pane().place.clone();
        let mut chain: Vec<String> = vec![];
        let mut d = p.clone();
        while let Some(u) = core::parent(&d) {
            chain.insert(0, u.clone());
            d = u;
            if chain.len() == 2 {
                break;
            }
        }
        let last = (r.w - 270.0) / (chain.len() as f32 * 0.85 + 1.0);
        let w = last * 0.85;
        let mut x = r.x;
        for (n, dir) in chain.iter().enumerate() {
            let next = chain.get(n + 1).unwrap_or(&p).clone();
            let name = self.place_name(cx, dir);
            ui.text(rect(x, r.y + 12.0, w - 14.0, 24.0), &name, t.small());
            let v = self.above(cx, dir);
            let view = rect(x, r.y + 38.0, w - 14.0, r.h - 40.0);
            let s = id(dir, 77);
            let sc = ui.scroll(s, view, v.len() as f32 * 43.0);
            ui.clip(view);
            for (i, f) in v.iter().enumerate() {
                let b = rect(x, view.y + i as f32 * 43.0 - sc, w - 14.0, 42.0);
                if !ui.visible(b) {
                    continue;
                }
                let k = id(&f.path, 78);
                let h = ui.hit(k, b);
                if f.path.eq_ignore_ascii_case(next.trim_end_matches('\\')) {
                    ui.fill(b, 9.0, t.accent.a(0.36));
                }
                ui.wash(k, b, 9.0, &h);
                ui.folder(rect(b.x + 11.0, b.cy() - 12.0, 24.0, 24.0), "");
                ui.text(rect(b.x + 47.0, b.y, b.w - 76.0, b.h), &f.name, t.body());
                ui.icon(ui.dir("chevron-left", "chevron-right"), b.r() - 24.0, b.cy(), 14.0, t.text2);
                self.targets.push((b.intersect(&view), f.path.clone()));
                if h.click {
                    self.go(cx, &f.path);
                    ui.again();
                }
            }
            ui.unclip();
            x += w;
        }
        let name = self.place_name(cx, &p);
        ui.text(rect(x, r.y + 12.0, last, 24.0), &name, t.small());
        let v = rect(x, r.y + 38.0, last - 14.0, r.h - 40.0);
        let lay = Lay::even(v, self.pane().items.len(), 1, 42.0);
        self.cells(ui, cx, v, lay, Look::List, &[]);
        let one = match &self.pane().chosen()[..] {
            [i] => Some(i.clone()),
            _ => None,
        };
        self.preview(ui, cx, rect(r.r() - 258.0, r.y + 20.0, 258.0, r.h - 30.0), one);
    }
    fn preview(&mut self, ui: &mut Ui, cx: &mut Cx, r: Rect, i: Option<Item>) {
        let t = ui.t.clone();
        ui.card(r);
        let Some(i) = i else {
            ui.icon_in("eye", rect(r.x, r.y, r.w, r.h - 50.0), 26.0, t.text3);
            ui.text(rect(r.x + 16.0, r.cy(), r.w - 32.0, 44.0), cx.t("Choose one file to see it here", "اختر ملفًا واحدًا لمعاينته"), t.small().center().wrap());
            return;
        };
        self.peek_at(cx, &i);
        let s = (r.w - 34.0).min(r.h - 240.0).max(60.0);
        let b = rect(r.cx() - s / 2.0, r.y + 17.0, s, s);
        if !self.peek.text.is_empty() {
            let b = rect(r.x + 17.0, r.y + 17.0, r.w - 34.0, s);
            ui.fill(b, 12.0, t.fill);
            ui.clip(b);
            ui.text(rect(b.x + 10.0, b.y + 8.0, b.w - 20.0, 2000.0), &self.peek.text, Style::new(11.5, t.text2).wrap());
            ui.unclip();
        } else if matches!(kind(&i.name, i.dir), Kind::Image | Kind::Video) {
            picture(ui, cx, b, &i);
        } else {
            picture(ui, cx, b.inset(s * 0.16, s * 0.16), &i);
        }
        let mut y = b.b() + 9.0;
        ui.text(rect(r.x + 17.0, y, r.w - 34.0, 28.0), &i.name, t.head().size(16.0));
        let about = if i.dir { type_name(cx, &i) } else { format!("{} · {}", type_name(cx, &i), text::size(i.size)) };
        ui.text(rect(r.x + 17.0, y + 28.0, r.w - 34.0, 22.0), &about, t.small());
        y += 62.0;
        ui.divider(r.x + 17.0, y, r.w - 34.0);
        y += 8.0;
        let mut v = vec![];
        if let Some((w, h)) = self.peek.dims {
            v.push((cx.t("Dimensions", "الأبعاد"), format!("{w} × {h}")));
        }
        v.push((cx.t("Modified", "التعديل"), when(cx, &i)));
        v.push((cx.t("Location", "الموقع"), core::parent(&i.path).map_or(String::new(), |p| self.place_name(cx, &p))));
        for (a, b) in v {
            if y + 78.0 > r.b() {
                break;
            }
            ui.text(rect(r.x + 17.0, y, r.w - 34.0, 28.0), a, t.small().size(13.5));
            ui.text(rect(r.x + 100.0, y, r.w - 117.0, 28.0), &b, t.body().end());
            y += 28.0;
        }
        if ui.button(id("open it", 0), rect(r.x + 17.0, r.b() - 50.0, r.w - 34.0, 34.0), "arrow-up-right", cx.t("Open", "فتح"), Btn::Glass) {
            self.open_item(cx, &i);
        }
    }
    /// What hangs on the mouse while files are dragged, and what happens when it is let go.
    fn ghost(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let Some(v) = self.drag.clone() else { return };
        let m = ui.mouse();
        if !rect(0.0, 0.0, ui.w, ui.h).has(m.0, m.1) && ui.inp.down {
            self.drag = None;
            return cx.act(Act::DragOut(v)); // from here on it belongs to Windows
        }
        let to = self
            .targets
            .iter()
            .rev()
            .find(|t| t.0.has(m.0, m.1) && !v.contains(&t.1) && !matches!(t.1.as_str(), "home" | "gallery" | "pc" | "network" | ""))
            .map(|t| t.1.clone());
        if !ui.inp.down {
            self.drag = None;
            ui.again();
            if let Some(to) = to {
                self.drop_on(cx, v, &to);
            }
            return;
        }
        ui.again();
        let t = ui.t.clone();
        let r = rect((m.0 + 12.0).min(ui.w - 262.0), (m.1 + 8.0).min(ui.h - 74.0), 250.0, 66.0);
        ui.shadow(r, 15.0, 12.0, 0.5);
        let (a, b) = t.glass(Glass::Float);
        ui.fill(r, 15.0, a.mix(b, 0.5).a(0.96));
        ui.stroke(r, 15.0, t.line.fade(1.8), 1.0);
        let name = v[0].rsplit('\\').next().unwrap_or("").to_string();
        let dir = self.pane().items.iter().any(|i| i.path == v[0] && i.dir);
        file_icon(ui, cx, rect(r.x + 9.0, r.y + 9.0, 48.0, 48.0), &v[0], 0, dir);
        let s = if v.len() > 1 { format!("{} {}", v.len(), cx.t("items", "عناصر")) } else { name };
        ui.text(rect(r.x + 68.0, r.y + 11.0, r.w - 78.0, 24.0), &s, t.strong());
        let how = match &to {
            None => cx.t("Drop on a folder, or outside", "أفلت على مجلد أو خارج النافذة").to_string(),
            Some(p) if p == "bin" => cx.t("Move to Recycle Bin", "نقل إلى السلة").into(),
            Some(p) => {
                let same = v.iter().all(|x| x.get(..2).map(str::to_lowercase) == p.get(..2).map(str::to_lowercase));
                let mv = if ui.inp.ctrl { false } else { ui.inp.shift || same };
                format!("{} {}", if mv { cx.t("Move to", "نقل إلى") } else { cx.t("Copy to", "نسخ إلى") }, self.place_name(cx, p))
            }
        };
        ui.text(rect(r.x + 68.0, r.y + 33.0, r.w - 78.0, 22.0), &how, t.small());
    }

    // ------------------------------------------------------------------ questions
    pub fn asking(&self) -> bool {
        self.runs.iter().any(|r| {
            let p = r.job.progress();
            p.ask.is_some() || p.full.is_some()
        }) || (self.show && self.runs.iter().any(|r| r.job.started.elapsed().as_millis() > 500))
    }
    fn questions(&mut self, ui: &mut Ui, cx: &mut Cx) {
        if !self.asking() {
            if !self.runs.is_empty() {
                ui.again();
            }
            return self.own_question(ui, cx);
        }
        let t = ui.t.clone();
        let cancel = cx.t("Cancel", "إلغاء").to_string();
        // The one that waits for an answer first.
        let i = self.runs.iter().position(|r| r.job.progress().ask.is_some()).unwrap_or(0);
        let (p, to, moving, paused, began) = {
            let j = &self.runs[i].job;
            (j.progress(), j.to.clone(), j.moving, j.paused(), j.started)
        };
        if let Some((free, need)) = p.full {
            let (r, x) = dialog(ui, 522.0, 232.0, "files", cx.t("More space needed", "المساحة غير كافية"));
            let name = self.place_name(cx, to.get(..3).unwrap_or(&to));
            ui.text(rect(r.x, r.y, r.w, 26.0), &format!("{} {} {} {name}.", cx.t("Free up", "أفرغ"), text::size(need.saturating_sub(free)), cx.t("on", "على")), t.body());
            ui.bar(rect(r.x, r.y + 38.0, r.w, 6.0), 1.0 - free as f32 / need.max(1) as f32 * 0.1, t.bad);
            ui.text(
                rect(r.x, r.y + 54.0, r.w, 24.0),
                &format!("{} {} · {} {}", text::size(free), cx.t("available", "متاح"), text::size(need), cx.t("required", "مطلوب")),
                t.small(),
            );
            let a = answers(ui, r, &[(&cancel, Btn::Glass), (cx.t("Choose another place", "اختيار مكان آخر"), Btn::Primary)]);
            if x || a.is_some() {
                let run = self.runs.remove(i);
                if a == Some(1) {
                    self.pick_folder(cx, run.from, moving);
                }
                ui.again();
            }
            return;
        }
        match p.ask {
            Some(JobAsk::Exists(a, b)) => {
                let (r, x) = dialog(ui, 522.0, 306.0, "files", cx.t("A file has the same name", "يوجد ملف بالاسم نفسه"));
                picture(ui, cx, rect(r.x, r.y, 72.0, 72.0), &a);
                ui.text(rect(r.x + 84.0, r.y + 4.0, r.w - 84.0, 28.0), &a.name, t.strong().size(16.0));
                for (n, (w, i)) in [(cx.t("Incoming", "القادم"), &a), (cx.t("Existing", "الموجود"), &b)].into_iter().enumerate() {
                    ui.text(
                        rect(r.x + 84.0, r.y + 31.0 + n as f32 * 19.0, r.w - 84.0, 20.0),
                        &format!("{w} · {} · {}", if i.dir { type_name(cx, i) } else { text::size(i.size) }, when(cx, i)),
                        t.small(),
                    );
                }
                ui.divider(r.x, r.y + 84.0, r.w);
                let b = rect(r.x - 8.0, r.y + 90.0, r.w + 16.0, 36.0);
                let h = ui.hit(id("both", 0), b);
                ui.wash(id("both", 0), b, 9.0, &h);
                ui.icon("copy", r.x + 2.0, b.cy(), 16.0, t.text);
                ui.text(rect(r.x + 30.0, b.y, r.w, b.h), cx.t("Keep both with different names", "الاحتفاظ بالاثنين باسمين مختلفين"), t.body());
                ui.text(rect(r.x + 2.0, r.y + 130.0, r.w, 32.0), cx.t("Do the same for the rest", "تطبيق ذلك على البقية"), t.body());
                ui.toggle(id("all", 0), r.r(), r.y + 146.0, &mut self.apply_all);
                let a = answers(ui, r, &[(&cancel, Btn::Plain), (cx.t("Skip", "تخطي"), Btn::Glass), (cx.t("Replace", "استبدال"), Btn::Primary)]);
                if h.click {
                    self.answer(Answer::KeepBoth);
                }
                match a {
                    Some(1) => self.answer(Answer::Skip),
                    Some(2) => self.answer(Answer::Replace),
                    _ if x || a == Some(0) => self.runs[i].job.cancel(),
                    _ => {}
                }
                ui.again();
            }
            Some(JobAsk::Failed(path, why)) => {
                let (r, x) = dialog(
                    ui,
                    522.0,
                    246.0,
                    "files",
                    if why == Trouble::InUse { cx.t("File in use", "الملف قيد الاستخدام") } else { cx.t("This did not work", "لم ينجح ذلك") },
                );
                file_icon(ui, cx, rect(r.x, r.y, 56.0, 56.0), &path, 0, false);
                ui.text(rect(r.x + 70.0, r.y + 4.0, r.w - 70.0, 26.0), path.rsplit('\\').next().unwrap_or(&path), t.strong().size(16.0));
                let s = if why == Trouble::InUse {
                    cx.t("Close it in the other program, then try again.", "أغلقه في البرنامج الآخر ثم حاول مجددًا.").to_string()
                } else {
                    words(cx, why)
                };
                ui.text(rect(r.x + 70.0, r.y + 30.0, r.w - 70.0, 22.0), &s, t.small());
                ui.text(rect(r.x + 2.0, r.y + 70.0, r.w, 32.0), cx.t("Skip everything that fails", "تخطي كل ما يفشل"), t.body());
                ui.toggle(id("all", 0), r.r(), r.y + 86.0, &mut self.apply_all);
                let a = answers(ui, r, &[(&cancel, Btn::Plain), (cx.t("Skip", "تخطي"), Btn::Glass), (cx.t("Try again", "حاول مجددًا"), Btn::Primary)]);
                match a {
                    Some(1) => self.answer(Answer::Skip),
                    Some(2) => self.answer(Answer::Replace),
                    _ if x || a == Some(0) => self.runs[i].job.cancel(),
                    _ => {}
                }
                ui.again();
            }
            None => {
                let k = if p.finished {
                    1.0
                } else if p.bytes > 0 {
                    (p.done as f32 / p.bytes as f32).min(1.0)
                } else {
                    p.files_done as f32 / p.files.max(1) as f32
                };
                let n = p.files.max(self.runs[i].from.len() as u32);
                let files = if n == 1 { cx.t("file", "ملف") } else { cx.t("files", "ملفات") };
                let title = if p.finished {
                    cx.t("Transfer complete", "اكتمل النقل").to_string()
                } else if paused {
                    cx.t("Transfer paused", "النقل متوقف مؤقتًا").into()
                } else {
                    format!("{} {} {files}", if moving { cx.t("Moving", "نقل") } else { cx.t("Copying", "نسخ") }, text::thousands(n as u64))
                };
                let (r, x) = dialog(ui, 522.0, 246.0, "files", &title);
                let c = if p.finished {
                    t.ok
                } else if paused {
                    t.warn
                } else {
                    t.blue
                };
                ui.text(rect(r.x, r.y, 200.0, 38.0), &format!("{:.0}%", k * 100.0), Style::new(27.0, t.text).weight(450).tab());
                let sec = began.elapsed().as_secs_f32();
                let left = if p.finished {
                    if p.skipped > 0 { format!("{} {}", p.skipped, cx.t("skipped", "تم تخطيها")) } else { cx.t("Done", "تم").into() }
                } else if paused {
                    cx.t("Paused", "متوقف").into()
                } else if k > 0.02 && sec > 1.5 {
                    let s = (sec / k * (1.0 - k)).ceil() as u64;
                    if s < 90 {
                        format!("{s} {}", cx.t("seconds left", "ثانية متبقية"))
                    } else {
                        format!("{} {}", s / 60 + 1, cx.t("minutes left", "دقيقة متبقية"))
                    }
                } else {
                    cx.t("Measuring…", "جارٍ القياس…").into()
                };
                ui.text(rect(r.x, r.y, r.w, 38.0), &left, t.small().size(13.5).end().tab());
                ui.bar(rect(r.x, r.y + 44.0, r.w, 6.0), k, c);
                let from = self.runs[i].from.first().and_then(|p| core::parent(p)).map_or(String::new(), |p| self.place_name(cx, &p));
                let w = ui.text(rect(r.x, r.y + 58.0, r.w * 0.33, 26.0), &from, t.body());
                ui.icon(ui.dir("arrow-left", "arrow-right"), r.x + w + 14.0, r.y + 71.0, 15.0, t.text);
                let name = self.place_name(cx, &to);
                ui.text(rect(r.x + w + 42.0, r.y + 58.0, r.w * 0.33, 26.0), &name, t.body());
                ui.text(
                    rect(r.x, r.y + 58.0, r.w, 26.0),
                    &if p.bytes > 0 { format!("{} / {}", text::size(p.done), text::size(p.bytes)) } else { String::new() },
                    t.small().end().tab(),
                );
                let now = if p.finished { String::new() } else { p.now };
                ui.text(rect(r.x, r.y + 84.0, r.w, 22.0), &now, t.small());
                if p.finished {
                    let a = answers(ui, r, &[(cx.t("Open folder", "فتح المجلد"), Btn::Glass), (cx.t("Done", "تم"), Btn::Primary)]);
                    if x || a.is_some() {
                        self.runs.remove(i);
                        if a == Some(0) {
                            self.go(cx, &to);
                        }
                        ui.again();
                    }
                } else {
                    let a = answers(ui, r, &[(&cancel, Btn::Glass), (if paused { cx.t("Resume", "استئناف") } else { cx.t("Pause", "إيقاف مؤقت") }, Btn::Primary)]);
                    match a {
                        Some(0) => self.runs[i].job.cancel(),
                        Some(_) => self.runs[i].job.pause(!paused),
                        None if x => self.show = false, // it goes on, seen in the line below
                        None => {}
                    }
                    if x || a.is_some() {
                        ui.again();
                    }
                }
            }
        }
    }
    fn own_question(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let t = ui.t.clone();
        let Some(mut ask) = self.ask.take() else { return };
        let cancel = cx.t("Cancel", "إلغاء").to_string();
        let mut keep = true;
        match &mut ask {
            Ask::Delete(v, forever) => {
                let bin = self.pane().place == "bin";
                let gone = *forever || bin;
                let (r, x) = dialog(
                    ui,
                    522.0,
                    226.0,
                    "files",
                    if gone { cx.t("Delete permanently?", "حذف نهائي؟") } else { cx.t("Move to Recycle Bin?", "نقل إلى سلة المحذوفات؟") },
                );
                picture(ui, cx, rect(r.x, r.y, 56.0, 56.0), &v[0]);
                let s = if v.len() == 1 { v[0].name.clone() } else { format!("{} {}", v.len(), cx.t("items", "عناصر")) };
                ui.text(rect(r.x + 70.0, r.y + 4.0, r.w - 70.0, 26.0), &s, t.strong().size(16.0));
                ui.text(
                    rect(r.x + 70.0, r.y + 30.0, r.w - 70.0, 22.0),
                    if gone {
                        cx.t("This cannot be undone.", "لا يمكن التراجع عن هذا.")
                    } else {
                        cx.t("You can restore it later.", "يمكنك استعادته لاحقًا.")
                    },
                    t.small(),
                );
                let a = answers(
                    ui,
                    r,
                    &[
                        (&cancel, Btn::Glass),
                        (if gone { cx.t("Delete", "حذف") } else { cx.t("Move to bin", "نقل إلى السلة") }, if gone { Btn::Danger } else { Btn::Primary }),
                    ],
                );
                if a == Some(1) {
                    self.delete_now(cx, v.clone(), *forever);
                }
                keep = !x && a.is_none();
            }
            Ask::EmptyBin => {
                let (r, x) = dialog(ui, 522.0, 196.0, "files", cx.t("Empty the Recycle Bin?", "إفراغ سلة المحذوفات؟"));
                let n = self.pane().items.len();
                ui.text(
                    rect(r.x, r.y, r.w, 26.0),
                    &format!(
                        "{} {}",
                        if n > 0 { text::thousands(n as u64) } else { String::new() },
                        cx.t("items will be deleted for good, on every drive.", "عناصر ستُحذف نهائيًا من كل الأقراص.")
                    ),
                    t.body(),
                );
                let a = answers(ui, r, &[(&cancel, Btn::Glass), (cx.t("Empty bin", "إفراغ السلة"), Btn::Danger)]);
                if a == Some(1) {
                    self.empty_bin(cx);
                }
                keep = !x && a.is_none();
            }
            Ask::Props(p) => {
                if let Some(s) = taken(&p.size_slot) {
                    p.size = Some(s);
                }
                if let Some(d) = taken(&p.dims) {
                    p.dim = d;
                }
                let one = p.count == 1;
                let (r, x) = dialog(ui, 522.0, if one && p.item.origin.is_none() { 372.0 } else { 334.0 }, "files", cx.t("Properties", "الخصائص"));
                picture(ui, cx, rect(r.x, r.y, 78.0, 78.0), &p.item);
                let name = if one { p.item.name.clone() } else { format!("{} {}", p.count, cx.t("items", "عناصر")) };
                let size = p.size.map_or(cx.t("Measuring…", "جارٍ القياس…").into(), |s| text::size(s.0));
                ui.text(rect(r.x + 92.0, r.y + 14.0, r.w - 92.0, 30.0), &name, t.head().size(20.0));
                ui.text(rect(r.x + 92.0, r.y + 43.0, r.w - 92.0, 22.0), &if one { format!("{} · {size}", type_name(cx, &p.item)) } else { size.clone() }, t.small());
                ui.divider(r.x, r.y + 88.0, r.w);
                let place = p.item.origin.clone().or_else(|| core::parent(&p.item.path)).unwrap_or_default();
                let mut v = vec![(cx.t("Location", "الموقع"), place)];
                if let Some((w, h)) = p.dim {
                    v.push((cx.t("Dimensions", "الأبعاد"), format!("{w} × {h} px")));
                } else if !one || p.item.dir {
                    v.push((cx.t("Contains", "المحتوى"), p.size.map_or("…".into(), |s| format!("{} {}", text::thousands(s.1), cx.t("files", "ملفات")))));
                }
                v.push((if p.item.origin.is_some() { cx.t("Date deleted", "تاريخ الحذف") } else { cx.t("Modified", "التعديل") }, when(cx, &p.item)));
                let mut y = r.y + 96.0;
                for (a, b) in v {
                    ui.text(rect(r.x, y, 120.0, 38.0), a, t.body().color(t.text2));
                    ui.text(rect(r.x + 120.0, y, r.w - 120.0, 38.0), &b, t.body().end());
                    y += 38.0;
                }
                if one && p.item.origin.is_none() && !p.item.dir {
                    ui.text(rect(r.x, y, 200.0, 38.0), cx.t("Read only", "للقراءة فقط"), t.body().color(t.text2));
                    if ui.toggle(id("ro", 0), r.r(), y + 19.0, &mut p.readonly) {
                        let (path, on) = (p.item.path.clone(), p.readonly);
                        cx.work.run(
                            move || dusk_platform::files::set_readonly(&path, on),
                            |r, cx, _| {
                                if let Err(e) = r {
                                    cx.say(words(cx, e));
                                }
                            },
                        );
                    }
                }
                let a = answers(ui, r, &[(cx.t("Windows properties", "خصائص ويندوز"), Btn::Glass), (cx.t("Done", "تم"), Btn::Primary)]);
                if a == Some(0) {
                    dusk_platform::apps::properties(cx.me, &p.item.path);
                }
                keep = !x && a.is_none();
            }
            Ask::Extract(zip, e) => {
                let (r, x) = dialog(ui, 522.0, 236.0, "files", cx.t("Extract archive", "استخراج الأرشيف"));
                ui.text(rect(r.x, r.y - 4.0, r.w, 26.0), cx.t("Into a new folder beside it, called", "إلى مجلد جديد بجانبه باسم"), t.body().color(t.text2));
                if ui.mem.focus.is_none() {
                    ui.focus(id("ask", 0));
                }
                let did = ui.field(id("ask", 0), rect(r.x, r.y + 30.0, r.w, 40.0), "folder", e, "");
                let a = answers(ui, r, &[(&cancel, Btn::Glass), (cx.t("Extract", "استخراج"), Btn::Primary)]);
                if a == Some(1) || did.enter {
                    self.extract(cx, zip.clone(), e.text().trim().to_string());
                    keep = false;
                }
                keep &= !x && a.is_none();
            }
            Ask::Share(v) => {
                let (r, x) = dialog(ui, 522.0, 272.0, "files", cx.t("Share", "مشاركة"));
                picture(ui, cx, rect(r.x, r.y, 60.0, 60.0), &v[0]);
                let s = if v.len() == 1 { v[0].name.clone() } else { format!("{} {}", v.len(), cx.t("files", "ملفات")) };
                ui.text(rect(r.x + 74.0, r.y + 7.0, r.w - 74.0, 26.0), &s, t.head().size(16.5));
                ui.text(rect(r.x + 74.0, r.y + 32.0, r.w - 74.0, 22.0), &text::size(v.iter().map(|i| i.size).sum()), t.small());
                ui.divider(r.x, r.y + 74.0, r.w);
                ui.icon("users", r.x + 2.0, r.y + 102.0, 17.0, t.text2);
                ui.text(
                    rect(r.x + 32.0, r.y + 82.0, r.w - 32.0, 44.0),
                    cx.t(
                        "Windows shows the people, devices and apps it can be sent to. Dusk sends nothing itself.",
                        "يعرض ويندوز الأشخاص والأجهزة والتطبيقات المتاحة. لا يرسل Dusk شيئًا بنفسه.",
                    ),
                    t.small().wrap(),
                );
                let a = answers(ui, r, &[(cx.t("Copy file", "نسخ الملف"), Btn::Glass), (cx.t("Share", "مشاركة"), Btn::Primary)]);
                match a {
                    Some(0) => drop(dusk_platform::input::set_clipboard_files(&v.iter().map(|i| i.path.clone()).collect::<Vec<_>>(), false)),
                    Some(_) => self.share(cx, v.clone()),
                    None => {}
                }
                keep = !x && a.is_none();
            }
            Ask::Pick { .. } => keep = self.picker(ui, cx, &mut ask),
        }
        if keep {
            self.ask = Some(ask);
        } else {
            ui.mem.focus = None;
            ui.again();
        }
    }
    fn picker(&mut self, ui: &mut Ui, cx: &mut Cx, a: &mut Ask) -> bool {
        let t = ui.t.clone();
        if let Ask::Pick { slot, dirs, .. } = a
            && let Some(s) = &*slot
            && let Some(r) = taken(s)
        {
            *slot = None;
            match r {
                Ok(v) => dirs.extend(v.into_iter().map(|i| (i.name, i.path))),
                Err(e) => cx.say(words(cx, e)),
            }
        }
        let Ask::Pick { from, moving, at, slot, dirs, sel } = a else { return false };
        let (r, x) = dialog(ui, 522.0, 470.0, "files", if *moving { cx.t("Move to folder", "نقل إلى مجلد") } else { cx.t("Copy to folder", "نسخ إلى مجلد") });
        let (mut into, mut y) = (None, r.y - 4.0);
        if !at.is_empty() {
            if ui.icon_button(id("back", 9), rect(r.x - 6.0, y, 34.0, 34.0), ui.dir("chevron-right", "chevron-left"), 16.0, "") {
                let root = self.known.iter().any(|k| k.1.eq_ignore_ascii_case(at));
                into = Some(if root { String::new() } else { core::parent(at).unwrap_or_default() });
            }
            let n = self.place_name(cx, at);
            ui.text(rect(r.x + 36.0, y, r.w - 40.0, 34.0), &n, t.strong());
            y += 40.0;
        }
        let view = rect(r.x - 6.0, y, r.w + 12.0, r.b() - 50.0 - y);
        let sc = ui.scroll(id("pick", 0), view, dirs.len() as f32 * 44.0);
        ui.clip(view);
        for (i, (n, p)) in dirs.iter().enumerate() {
            let b = rect(view.x, view.y + i as f32 * 44.0 - sc, view.w, 43.0);
            if !ui.visible(b) {
                continue;
            }
            let k = id("dir", i);
            let h = ui.hit(k, b);
            if sel.as_ref() == Some(p) {
                ui.fill(b, 10.0, t.accent.a(0.38));
            }
            ui.wash(k, b, 10.0, &h);
            ui.folder(rect(b.x + 12.0, b.cy() - 12.0, 24.0, 24.0), "");
            ui.text(rect(b.x + 48.0, b.y, b.w - 90.0, b.h), n, t.body());
            if ui.icon_button(id("enter", i), rect(b.r() - 36.0, b.y + 5.0, 32.0, 32.0), ui.dir("chevron-left", "chevron-right"), 15.0, "") || h.double {
                into = Some(p.clone());
            } else if h.click {
                *sel = Some(p.clone());
                ui.again();
            }
        }
        ui.unclip();
        if slot.is_some() {
            ui.spinner(view.cx(), view.cy(), 26.0);
        } else if dirs.is_empty() {
            ui.text(rect(view.x, view.y + 20.0, view.w, 30.0), cx.t("No folders in here", "لا مجلدات هنا"), t.small().center());
        }
        let answer = answers(
            ui,
            r,
            &[(cx.t("Cancel", "إلغاء"), Btn::Glass), (if *moving { cx.t("Move here", "نقل إلى هنا") } else { cx.t("Copy here", "نسخ إلى هنا") }, Btn::Primary)],
        );
        if answer == Some(1) {
            if let Some(to) = sel.clone() {
                self.transfer(cx, from.clone(), to, *moving);
                return false;
            }
            cx.say(cx.t("Choose a folder first", "اختر مجلدًا أولًا").to_string());
        }
        if let Some(to) = into {
            self.pick_go(cx, a, to);
            ui.again();
        }
        !x && answer != Some(0)
    }
}
fn picture(ui: &mut Ui, cx: &mut Cx, r: Rect, i: &Item) {
    // What lies in the cloud is not fetched only to show a small picture of it.
    let cloud = i.offline && matches!(kind(&i.name, i.dir), Kind::Image | Kind::Video);
    if cloud {
        return ui.tile(r, dusk_ui::theme::tile_of(kind(&i.name, i.dir)));
    }
    file_icon(ui, cx, r, &i.path, i.modified, i.dir);
}
fn status(ui: &mut Ui, cx: &Cx, i: &Item, r: Rect) {
    let t = ui.t.clone();
    let (icon, c, s) = match (i.cloud, i.offline) {
        (true, true) => ("cloud", t.blue, cx.t("Online only", "على السحابة")),
        (true, _) => ("circle-check", t.ok, cx.t("Available", "متاح")),
        _ if i.readonly => ("lock", t.text2, cx.t("Read only", "للقراءة")),
        _ if i.hidden => ("eye", t.text2, cx.t("Hidden", "مخفي")),
        _ => return,
    };
    ui.icon(icon, r.x, r.cy(), 15.0, c);
    if r.w > 90.0 {
        ui.text(rect(r.x + 26.0, r.y, r.w - 26.0, r.h), s, t.small());
    }
}
