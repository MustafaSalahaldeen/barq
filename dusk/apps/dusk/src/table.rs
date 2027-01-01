//! Lists with a head that can be sorted, of any length: only the rows that are seen are drawn. And questions in the
//! middle of a window.
use crate::shell::{Cx, Slot, taken};
use dusk_ui::ui::{Id, vk};
use dusk_ui::*;
use std::time::Instant;

pub struct Col {
    pub name: String,
    /// Share of the width.
    pub w: f32,
}
pub fn col(name: &str, w: f32) -> Col {
    Col { name: name.into(), w }
}
#[derive(Default)]
pub struct Table {
    pub sort: Option<usize>,
    pub down: bool,
    /// The key of the chosen row.
    pub sel: Option<u64>,
}
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Did {
    pub click: Option<usize>,
    pub double: Option<usize>,
    pub right: Option<usize>,
    pub sorted: bool,
}
impl Table {
    pub fn by(sort: usize, down: bool) -> Table {
        Table { sort: Some(sort), down, sel: None }
    }
    /// `cell` draws one cell into the place it is given.
    pub fn show(&mut self, ui: &mut Ui, i: Id, r: Rect, row: f32, cols: &[Col], keys: &[u64], mut cell: impl FnMut(&mut Ui, usize, usize, Rect)) -> Did {
        let t = ui.t.clone();
        let mut did = Did::default();
        let head = rect(r.x, r.y, r.w, 38.0);
        ui.fill(head, 10.0, t.fill.fade(0.8));
        let all: f32 = cols.iter().map(|c| c.w).sum();
        let inner = r.w - 24.0;
        let xs: Vec<(f32, f32)> = cols
            .iter()
            .scan(r.x + 12.0, |x, c| {
                let w = inner * c.w / all;
                *x += w;
                Some((*x - w, w - 10.0))
            })
            .collect();
        for (n, c) in cols.iter().enumerate() {
            let b = rect(xs[n].0, head.y, xs[n].1, head.h);
            let on = self.sort == Some(n);
            let w = ui.text(b, &c.name, t.small());
            if c.name.is_empty() || self.sort.is_none() {
                continue;
            }
            if on {
                ui.icon(if self.down { "arrow-down" } else { "arrow-up" }, b.x + w + 4.0, b.cy(), 12.0, t.text2);
            }
            let k = i.wrapping_add(900 + n as u64);
            let h = ui.hit(k, rect(b.x - 8.0, b.y + 3.0, (w + 32.0).min(b.w + 10.0), b.h - 6.0));
            ui.wash(k, rect(b.x - 8.0, b.y + 3.0, (w + 32.0).min(b.w + 10.0), b.h - 6.0), 8.0, &h);
            if h.click {
                (self.sort, self.down) = (Some(n), if on { !self.down } else { n > 0 });
                did.sorted = true;
                ui.again();
            }
        }
        let view = rect(r.x, r.y + 40.0, r.w, r.h - 40.0);
        if keys.is_empty() {
            let s = if ui.rtl { "لا شيء هنا" } else { "Nothing here" };
            ui.text(rect(view.x, view.y + 24.0, view.w, 30.0), s, t.small().center());
            return did;
        }
        let s = i ^ 0x5c;
        let sc = ui.scroll(s, view, keys.len() as f32 * row);
        let at = self.sel.and_then(|k| keys.iter().position(|x| *x == k));
        if ui.mem.focus.is_none_or(|f| f == i) && !keys.is_empty() {
            let page = (view.h / row) as usize;
            let to = [(vk::DOWN, 1i64), (vk::UP, -1), (vk::NEXT, page as i64), (vk::PRIOR, -(page as i64)), (vk::HOME, -1_000_000), (vk::END, 1_000_000)]
                .into_iter()
                .find(|(k, _)| ui.inp.key(*k));
            if let Some((_, d)) = to {
                let n = at.map_or(0, |a| (a as i64 + d).clamp(0, keys.len() as i64 - 1)) as usize;
                self.sel = Some(keys[n]);
                did.click = Some(n);
                ui.scroll_into(s, view.h, n as f32 * row, (n + 1) as f32 * row);
                ui.again();
            }
            if let Some(a) = at
                && ui.inp.key(vk::ENTER)
            {
                did.double = Some(a);
            }
        }
        ui.clip(view);
        let first = (sc / row).floor().max(0.0) as usize;
        let last = (((sc + view.h) / row).ceil() as usize).min(keys.len());
        for (n, key) in keys.iter().enumerate().take(last).skip(first) {
            let b = rect(r.x, view.y + n as f32 * row - sc, r.w, row);
            let on = self.sel == Some(*key);
            let k = i.wrapping_add(key.wrapping_mul(31)) ^ 0x77;
            let h = ui.touch(k, b, false);
            if on {
                let g = b.inset(0.0, 0.5);
                let m = ui.m(g);
                ui.g.fill_gradient(m, 9.0, t.accent.a(0.40), t.accent.a(0.28), false);
                ui.stroke(g, 9.0, t.accent2.a(0.30), 1.0);
            }
            ui.wash(k, b, 9.0, &h);
            if !on {
                ui.divider(b.x, b.b() - 1.0, b.w);
            }
            for (c, (x, w)) in xs.iter().enumerate() {
                cell(ui, n, c, rect(*x, b.y, *w, b.h));
            }
            if h.click || h.right {
                self.sel = Some(*key);
                ui.mem.focus = None;
                ui.again();
            }
            if h.click {
                did.click = Some(n);
            }
            if h.double {
                did.double = Some(n);
            }
            if h.right {
                did.right = Some(n);
            }
        }
        ui.unclip();
        did
    }
}

/// A list that is read on another thread, once or again and again.
pub struct Load<T> {
    pub data: Vec<T>,
    slot: Option<Slot<Vec<T>>>,
    at: Option<Instant>,
}
impl<T> Default for Load<T> {
    fn default() -> Self {
        Load { data: vec![], slot: None, at: None }
    }
}
impl<T: Send + 'static> Load<T> {
    pub fn get(&mut self, cx: &Cx, every: Option<u64>, f: impl FnOnce() -> Vec<T> + Send + 'static) {
        if let Some(s) = &self.slot {
            if let Some(v) = taken(s) {
                self.data = v;
                self.slot = None;
                self.at = Some(Instant::now());
            }
            return;
        }
        if self.at.is_none_or(|a| every.is_some_and(|e| a.elapsed().as_secs() >= e)) {
            self.slot = Some(cx.work.slot("tasks", f));
        }
    }
    pub fn again(&mut self) {
        self.at = None;
    }
    pub fn first(&self) -> bool {
        self.at.is_none() && self.data.is_empty()
    }
}

/// A question above everything else. Returns what is free inside, and whether the cross or Esc was pressed.
pub fn dialog(ui: &mut Ui, w: f32, h: f32, tile: &str, title: &str) -> (Rect, bool) {
    let t = ui.t.clone();
    ui.modal();
    ui.touch(id("shade", 0), rect(0.0, 0.0, ui.w, ui.h), false);
    let k = ui.anim_from(id("dialog", 0), 0.0, 1.0, dusk_core::anim::speed::MENU);
    ui.fill(rect(0.0, 0.0, ui.w, ui.h), 23.0, C::hex(0x060C1A).a(0.42 * k));
    let w = w.min(ui.w - 40.0);
    let r = rect((ui.w - w) / 2.0, ((ui.h - h) / 2.0 - 10.0).max(12.0) + (1.0 - k) * 10.0, w, h.min(ui.h - 24.0));
    ui.shadow(r, 20.0, 18.0, 0.5 * k);
    let (a, b) = t.glass(Glass::Float);
    ui.fill(r, 20.0, a.mix(b, 0.6).a(0.97));
    ui.stroke(r, 20.0, t.line.fade(1.8), 1.0);
    ui.tile(rect(r.x + 25.0, r.y + 22.0, 31.0, 31.0), tile);
    ui.text(rect(r.x + 68.0, r.y + 20.0, r.w - 130.0, 35.0), title, t.head());
    let x = ui.icon_button(id("dlgx", 0), rect(r.r() - 52.0, r.y + 20.0, 34.0, 34.0), "x", 17.0, "");
    let esc = ui.inp.key(vk::ESC);
    (rect(r.x + 25.0, r.y + 68.0, r.w - 50.0, r.h - 68.0 - 24.0), x || esc)
}
/// Buttons at its lower right, the main one last. Returns the one that was pressed; Enter is the last.
pub fn answers(ui: &mut Ui, r: Rect, labels: &[(&str, Btn)]) -> Option<usize> {
    let mut x = r.r();
    let mut hit = None;
    for (i, (s, k)) in labels.iter().enumerate().rev() {
        let w = ui.button_width("", s).max(64.0);
        if ui.button(id("answer", i), rect(x - w, r.b() - 34.0, w, 34.0), "", s, *k) {
            hit = Some(i);
        }
        x -= w + 12.0;
    }
    if hit.is_none() && ui.inp.key(vk::ENTER) {
        hit = Some(labels.len() - 1);
    }
    hit
}
