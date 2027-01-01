//! Buttons, fields, switches and the other parts every view is made of.
use crate::gfx::*;
use crate::theme::{radius, tile};
use crate::ui::*;
use dusk_core::anim::speed;
use dusk_core::edit::{Edit, Go};
use dusk_core::geom::{Rect, rect};
use dusk_platform::input::{clipboard, set_clipboard};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Btn {
    /// Only seen when the mouse is there.
    Plain,
    Glass,
    Primary,
    Danger,
}
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Field {
    pub changed: bool,
    pub enter: bool,
    pub focus: bool,
}

impl Ui<'_> {
    pub fn ring(&mut self, r: Rect, q: f32, f: bool) {
        if f && self.mem.keyboard {
            self.stroke(r.inset(-2.0, -2.0), q + 2.0, self.t.accent2, 2.0);
        }
    }
    /// The soft light below the mouse.
    pub fn wash(&mut self, i: Id, r: Rect, q: f32, h: &Resp) {
        let k = self.glow(i, h.hover, r);
        let c = if h.down { self.t.press } else { self.t.hover.fade(k) };
        self.fill(r, q, c);
        self.ring(r, q, h.focus);
    }
    pub fn button(&mut self, i: Id, r: Rect, icon: &str, label: &str, kind: Btn) -> bool {
        let h = self.hit(i, r);
        let k = self.glow(i, h.hover, r);
        let q = radius::BUTTON;
        let fg = match kind {
            Btn::Primary | Btn::Danger => {
                let b = if kind == Btn::Primary { self.t.accent } else { self.t.bad };
                let b = b.mix(C::hex(if self.t.dark { 0xFFFFFF } else { 0 }), if h.down { 0.0 } else { 0.12 * k });
                let (r2, a, c) = (self.m(r), b.fade(self.fade), b.mix(C::hex(0x0B2E6B), 0.16).fade(self.fade));
                self.g.fill_gradient(r2, q, a, c, false);
                self.stroke(r, q, C::hex(0xFFFFFF).a(0.22), 1.0);
                self.t.on_accent
            }
            _ => {
                if kind == Btn::Glass {
                    self.fill(r, q, self.t.fill);
                    self.stroke(r, q, self.t.line.fade(1.3), 1.0);
                }
                self.fill(r, q, if h.down { self.t.press } else { self.t.hover.fade(k) });
                self.t.text
            }
        };
        self.ring(r, q, h.focus);
        let st = Style::new(14.0, fg).weight(500);
        let w = self.measure(label, &st);
        let (ic, gap) = if icon.is_empty() { (0.0, 0.0) } else { (16.0, if label.is_empty() { 0.0 } else { 8.0 }) };
        let x = r.x + ((r.w - w - ic - gap) / 2.0).max(6.0);
        if !icon.is_empty() {
            self.icon(icon, x, r.cy(), ic, fg);
        }
        self.text(rect(x + ic + gap, r.y, (r.r() - x - ic - gap - 4.0).max(0.0), r.h), label, st);
        h.click && self.fade > 0.9
    }
    pub fn button_width(&mut self, icon: &str, label: &str) -> f32 {
        self.measure(label, &Style::new(14.0, self.t.text).weight(500)) + if icon.is_empty() { 32.0 } else { 54.0 }
    }
    pub fn icon_button(&mut self, i: Id, r: Rect, icon: &str, size: f32, tip: &str) -> bool {
        let h = self.hit(i, r);
        self.wash(i, r, radius::CONTROL, &h);
        self.icon_in(icon, r, size, self.t.text);
        self.tip(i, r, h.hover, tip);
        h.click && self.fade > 0.9
    }
    pub fn divider(&mut self, x: f32, y: f32, w: f32) {
        self.fill(rect(x, y, w, 1.0), 0.0, self.t.line);
    }
    pub fn vline(&mut self, x: f32, y: f32, h: f32) {
        self.fill(rect(x, y, 1.0, h), 0.0, self.t.line.fade(1.5));
    }
    pub fn card(&mut self, r: Rect) {
        self.fill(r, radius::CARD, self.t.fill);
        self.stroke(r, radius::CARD, self.t.line, 1.0);
    }
    pub fn keycap(&mut self, right: f32, cy: f32, s: &str) -> f32 {
        let st = Style::new(12.5, self.t.text).center();
        let w = self.measure(s, &st) + 15.0;
        let r = rect(right - w, cy - 11.0, w, 22.0);
        self.fill(r, 6.0, self.t.fill);
        self.stroke(r, 6.0, self.t.line.fade(2.0), 1.0);
        self.text(r, s, st);
        right - w - 7.0
    }
    /// A word on a soft ground of its colour. Returns its width.
    pub fn chip(&mut self, x: f32, cy: f32, s: &str, c: C) -> f32 {
        let st = Style::new(12.0, c).weight(500).center();
        let w = self.measure(s, &st) + 17.0;
        let r = rect(x, cy - 11.0, w, 22.0);
        self.fill(r, 7.0, c.a(0.14));
        self.text(r, s, st);
        w
    }
    pub fn bar(&mut self, r: Rect, v: f32, c: C) {
        self.fill(r, r.h / 2.0, self.t.text.a(0.13));
        let w = (r.w * v.clamp(0.0, 1.0)).max(if v > 0.0 { r.h } else { 0.0 });
        self.fill(rect(r.x, r.y, w, r.h), r.h / 2.0, c);
    }
    pub fn toggle(&mut self, i: Id, right: f32, cy: f32, on: &mut bool) -> bool {
        let r = rect(right - 42.0, cy - 12.0, 42.0, 24.0);
        let h = self.hit(i, r);
        if h.click {
            *on = !*on;
        }
        let k = self.glow(i ^ 7, *on, r);
        let off = self.t.text.a(0.16 + if h.hover { 0.06 } else { 0.0 });
        self.fill(r, 12.0, off.mix(self.t.accent, k));
        self.stroke(r, 12.0, self.t.line.fade(1.0 - k), 1.0);
        self.circle(r.x + 12.0 + 18.0 * k, cy, 8.5, C::hex(0xFFFFFF));
        self.ring(r, 12.0, h.focus);
        h.click
    }
    /// From 0 to 1. True while it is changed.
    pub fn slider(&mut self, i: Id, r: Rect, v: &mut f32) -> bool {
        let h = self.hit(i, rect(r.x - 8.0, r.cy() - 14.0, r.w + 16.0, 28.0));
        let old = *v;
        if h.down {
            *v = ((self.mouse().0 - r.x) / r.w).clamp(0.0, 1.0);
        }
        if h.focus && self.mem.keyboard {
            if self.inp.key(vk::LEFT) {
                *v = (*v - 0.05).max(0.0);
            }
            if self.inp.key(vk::RIGHT) {
                *v = (*v + 0.05).min(1.0);
            }
        }
        let t = rect(r.x, r.cy() - 2.5, r.w, 5.0);
        self.bar(t, *v, self.t.accent2);
        let k = self.glow(i, h.hover || h.down, rect(r.x - 10.0, r.cy() - 12.0, r.w + 20.0, 24.0));
        self.circle(r.x + r.w * *v, r.cy(), 7.5 + 1.5 * k, C::hex(0xFFFFFF));
        self.ring(rect(r.x - 6.0, r.cy() - 11.0, r.w + 12.0, 22.0), 9.0, h.focus);
        *v != old
    }
    /// One of several; the chosen ground slides. Words or icons.
    pub fn segments(&mut self, i: Id, r: Rect, items: &[&str], icons: bool, at: &mut usize) -> bool {
        self.fill(r, radius::BUTTON, self.t.fill);
        self.stroke(r, radius::BUTTON, self.t.line, 1.0);
        let w = (r.w - 6.0) / items.len() as f32;
        let x = self.anim(i, *at as f32, speed::MENU);
        let s = rect(r.x + 3.0 + x * w, r.y + 3.0, w, r.h - 6.0);
        self.fill(s, 8.5, self.t.accent2.a(0.22));
        self.stroke(s, 8.5, self.t.accent2.a(0.22), 1.0);
        let mut did = false;
        for (n, t) in items.iter().enumerate() {
            let c = rect(r.x + 3.0 + n as f32 * w, r.y + 3.0, w, r.h - 6.0);
            let h = self.hit(i.wrapping_add(n as u64 + 1), c);
            if h.click && *at != n {
                *at = n;
                did = true;
                self.again();
            }
            let col = if *at == n || h.hover { self.t.text } else { self.t.text2 };
            if icons {
                self.icon_in(t, c, 16.0, col)
            } else {
                drop(self.text(c, t, Style::new(13.5, col).weight(500).center()))
            }
            self.ring(c, 8.5, h.focus);
        }
        did
    }
    /// A row in the side of a window.
    pub fn nav(&mut self, i: Id, r: Rect, icon: &str, label: &str, on: bool) -> bool {
        let h = self.hit(i, r);
        if on {
            let (m, a) = (self.m(r), self.t.accent);
            self.g.fill_gradient(m, radius::BUTTON, a.a(0.42), a.a(0.30), false);
            self.stroke(r, radius::BUTTON, self.t.accent2.a(0.38), 1.0);
        }
        self.wash(i, r, radius::BUTTON, &h);
        if label.is_empty() {
            self.icon_in(icon, r, 17.0, self.t.text);
        } else {
            self.icon(icon, r.x + 13.0, r.cy(), 17.0, if on { self.t.accent2 } else { self.t.text.a(0.88) });
            self.text(rect(r.x + 41.0, r.y, r.w - 46.0, r.h), label, self.t.body());
        }
        h.click
    }
    /// A drawn icon of Dusk, or the letters of a program without one.
    pub fn tile(&mut self, r: Rect, name: &str) {
        if name == "folder" {
            return self.folder(r, "");
        }
        let Some((a, b, icon)) = tile(name) else { return };
        let q = r.w * 0.235;
        let (m, f) = (self.m(r), self.fade);
        self.g.fill_gradient(m, q, C::hex(a).fade(f), C::hex(b).fade(f), false);
        self.g.stroke_gradient(m, q, C::hex(0xFFFFFF).a(0.38 * f), C::hex(0xFFFFFF).a(0.06 * f), (r.w / 45.0).clamp(0.7, 1.2));
        let w = C::hex(0xFFFFFF);
        match name {
            "start" if r.w >= 20.0 => {
                let (s, g) = (r.w * 0.27, r.w * 0.06);
                for (x, y) in [(0, 0), (1, 0), (0, 1), (1, 1)] {
                    self.fill(rect(r.cx() - s - g / 2.0 + x as f32 * (s + g), r.cy() - s - g / 2.0 + y as f32 * (s + g), s, s), s * 0.2, w);
                }
            }
            // A drawer with something blue in it.
            "files" => {
                let d = rect(r.x + r.w * 0.07, r.y + r.h * 0.40, r.w * 0.86, r.h * 0.50);
                let m = self.m(d);
                self.g.fill_gradient(m, r.w * 0.12, C::hex(0x7DD0FF).fade(f), C::hex(0x2487E8).fade(f), false);
                self.fill(rect(r.cx() - r.w * 0.22, r.y + r.h * 0.50, r.w * 0.44, r.h * 0.11), r.w * 0.05, C::hex(0x0E4C93));
            }
            _ => self.icon_in(icon, r, r.w * 0.54, w),
        }
    }
    /// A yellow folder, with a sign on it if it is a special one.
    pub fn folder(&mut self, r: Rect, sign: &str) {
        let f = self.fade;
        let b = rect(r.x + r.w * 0.04, r.y + r.h * 0.13, r.w * 0.92, r.h * 0.74);
        let q = r.w * 0.085;
        let tab = self.m(rect(b.x, b.y, b.w * 0.46, b.h * 0.4));
        self.g.fill_gradient(tab, q, C::hex(0xF7B947).fade(f), C::hex(0xEFA734).fade(f), false);
        let back = self.m(rect(b.x, b.y + b.h * 0.12, b.w, b.h * 0.6));
        self.g.fill_gradient(back, q, C::hex(0xF3B040).fade(f), C::hex(0xEDA432).fade(f), false);
        let front = self.m(rect(b.x, b.y + b.h * 0.22, b.w, b.h * 0.78));
        self.g.fill_gradient(front, q, C::hex(0xFFDD84).fade(f), C::hex(0xF8BE52).fade(f), false);
        self.g.stroke_gradient(front, q, C::hex(0xFFFFFF).a(0.55 * f), C::hex(0xFFFFFF).a(0.02), (r.w / 45.0).clamp(0.7, 1.4));
        if !sign.is_empty() && r.w > 26.0 {
            let s = r.w * 0.36;
            self.icon(sign, b.cx() + b.w * 0.20 - s / 2.0, b.y + b.h * 0.66, s, C::hex(0xA56A10));
        }
    }
    /// The picture under `key` if it has arrived, otherwise a drawn icon.
    pub fn app_icon(&mut self, r: Rect, key: &str, name: &str) {
        if let Some(t) = key.strip_prefix("tile:") {
            return self.tile(r, t);
        }
        if !self.image(key, r, r.w * 0.1) {
            let q = r.w * 0.235;
            self.fill(r, q, self.t.fill.fade(2.0));
            let first: String = name.chars().next().map(|c| c.to_uppercase().collect()).unwrap_or_default();
            self.text(r, &first, Style::new(r.w * 0.44, self.t.text2).weight(600).center());
        }
    }
    pub fn avatar(&mut self, x: f32, cy: f32, size: f32, name: &str) {
        let r = rect(x, cy - size / 2.0, size, size);
        if !self.image("user", r, size / 2.0) {
            let m = self.m(r);
            self.g.fill_gradient(m, size / 2.0, self.t.accent, self.t.purple, true);
            let first: String = name.chars().next().map(|c| c.to_uppercase().collect()).unwrap_or_default();
            self.text(r, &first, Style::new(size * 0.45, C::hex(0xFFFFFF)).weight(600).center());
        }
        self.stroke(r, size / 2.0, self.t.text.a(0.35), 1.0);
    }

    // ------------------------------------------------------------------ writing
    /// A line that can be edited, without a frame around it.
    pub fn edit(&mut self, i: Id, r: Rect, e: &mut Edit, hint: &str, st: Style) -> Field {
        let h = self.hit(i, r);
        let mut o = Field { focus: self.mem.focus == Some(i), ..Default::default() };
        let t = e.text();
        let right = if t.is_empty() { self.rtl } else { dusk_core::text::is_rtl(&t) };
        let full = self.measure(&t, &st) + 2.0;
        let m = self.m(r);
        let cx = self.g.caret_x(&t, &st, e.caret);
        // Long text moves so that the caret is always seen.
        let shift = if full <= m.w { if right { m.w - full } else { 0.0 } } else { -(cx - m.w * 0.7).clamp(0.0, full - m.w) };
        if h.down {
            let at = self.g.letter_at(&t, &st, self.inp.mouse.0 - m.x - shift);
            if self.inp.pressed {
                self.mem.focus = Some(i);
                o.focus = true;
                if !self.inp.shift {
                    e.anchor = at;
                }
            }
            e.caret = at;
            self.again();
        }
        if h.double {
            e.select_all();
        }
        if o.focus {
            let keys = std::mem::take(&mut self.inp.keys);
            for k in keys {
                let before = e.text();
                match (k.vk, k.ctrl) {
                    (vk::BACK, c) => e.erase(true, c),
                    (vk::DEL, c) => e.erase(false, c),
                    (vk::LEFT, c) => e.go(if c { Go::WordLeft } else { Go::Left }, k.shift),
                    (vk::RIGHT, c) => e.go(if c { Go::WordRight } else { Go::Right }, k.shift),
                    (vk::HOME, _) => e.go(Go::Home, k.shift),
                    (vk::END, _) => e.go(Go::End, k.shift),
                    (vk::ENTER, false) => o.enter = true,
                    (0x41, true) => e.select_all(),
                    (0x43 | 0x58, true) => {
                        if !e.selected().is_empty() {
                            set_clipboard(&e.selected());
                            if k.vk == 0x58 {
                                e.insert("");
                            }
                        }
                    }
                    (0x56, true) => e.insert(&clipboard().unwrap_or_default().replace(['\r', '\n'], " ")),
                    _ => self.inp.keys.push(k),
                }
                o.changed |= before != e.text();
            }
            let s: String = std::mem::take(&mut self.inp.chars).chars().filter(|c| !c.is_control()).collect();
            if !s.is_empty() {
                e.insert(&s);
                o.changed = true;
            }
            if o.changed {
                self.again();
            }
        }
        let t = e.text();
        self.g.clip(m.inset(-1.0, -2.0));
        let line = rect(m.x + shift, m.y, full.max(m.w) + 4.0, m.h);
        if t.is_empty() {
            self.text(r, hint, st.color(self.t.text2));
        } else {
            let (a, b) = e.range();
            if o.focus && a != b {
                let (x, y) = (self.g.caret_x(&t, &st, a), self.g.caret_x(&t, &st, b));
                self.g.fill(rect(line.x + x.min(y), m.cy() - st.size * 0.72, (x - y).abs(), st.size * 1.44), 3.0, self.t.accent.a(0.45));
            }
            let own = Style { align: if right { Align::End } else { Align::Start }, color: st.color.fade(self.fade), ..st };
            let w = self.measure(&t, &st);
            self.g.text(rect(line.x, line.y, w + 2.0, line.h), &t, &own, false);
        }
        if o.focus {
            let x = if t.is_empty() { if self.rtl { m.r() - 1.0 } else { m.x } } else { line.x + self.g.caret_x(&t, &st, e.caret) };
            self.g.fill(rect(x, m.cy() - st.size * 0.68, 1.5, st.size * 1.36), 0.0, self.t.accent2);
        }
        self.g.unclip();
        o
    }
    pub fn field(&mut self, i: Id, r: Rect, icon: &str, e: &mut Edit, hint: &str) -> Field {
        let on = self.mem.focus == Some(i);
        self.fill(r, radius::BUTTON, self.t.fill.fade(1.2));
        let k = self.glow(i ^ 3, on, r);
        self.stroke(r, radius::BUTTON, self.t.line.fade(1.5).mix(self.t.accent2.a(0.8), k), 1.0);
        let x = if icon.is_empty() { 12.0 } else { 38.0 };
        if !icon.is_empty() {
            self.icon(icon, r.x + 13.0, r.cy(), 15.0, self.t.text2);
        }
        self.edit(i, rect(r.x + x, r.y, r.w - x - 10.0, r.h), e, hint, Style::new(14.0, self.t.text))
    }

    // ------------------------------------------------------------------ charts
    /// Values from 0 to `top`, the newest at the end. Time always runs to the right.
    pub fn chart(&mut self, r: Rect, v: &[f32], room: usize, top: f32, c: C, width: f32, area: f32) {
        let r = self.m(r);
        let n = room.max(2);
        let v = &v[v.len().saturating_sub(n)..];
        let pts: Vec<(f32, f32)> = v
            .iter()
            .enumerate()
            .map(|(i, x)| (r.r() - (v.len() - 1 - i) as f32 * r.w / (n - 1) as f32, r.b() - (x / top.max(1e-6)).clamp(0.0, 1.0) * (r.h - width) - width / 2.0))
            .collect();
        self.g.clip(rect(r.x, r.y - 1.0, r.w + 1.0, r.h + 2.0));
        self.g.graph(&pts, r.b(), c.fade(self.fade), width, area);
        self.g.unclip();
    }
    pub fn grid(&mut self, r: Rect, nx: i32, ny: i32) {
        for i in 0..=ny {
            self.fill(rect(r.x, r.y + r.h * i as f32 / ny as f32, r.w, 1.0), 0.0, self.t.line.fade(0.6));
        }
        for i in 0..=nx {
            self.fill(rect(r.x + r.w * i as f32 / nx as f32, r.y, 1.0, r.h), 0.0, self.t.line.fade(0.6));
        }
    }
    /// Something is being fetched, and it is not known how long it takes.
    pub fn spinner(&mut self, x: f32, cy: f32, size: f32) {
        let t = (self.mem.clock() * 0.9).fract();
        let x = if self.rtl { self.w - x } else { x };
        self.g.arc(x, cy, size / 2.0, 0.0, 1.0, self.t.text.a(0.12), 2.5);
        let (a, k) = (self.t.accent2, if self.t.motion { t } else { 0.0 });
        self.g.arc(x, cy, size / 2.0, k, k + 0.28, a, 2.5);
        if self.t.motion {
            self.again();
        }
    }
}
impl Mem {
    pub fn clock(&self) -> f32 {
        use std::sync::OnceLock;
        static T: OnceLock<std::time::Instant> = OnceLock::new();
        (T.get_or_init(std::time::Instant::now).elapsed().as_millis() % 1_000_000) as f32 / 1000.0
    }
}
