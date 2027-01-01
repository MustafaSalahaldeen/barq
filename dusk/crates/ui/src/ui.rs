//! One frame of one window: where the mouse is, what was clicked, what moves. Places are in units of the design and
//! written left to right; for Arabic the whole window is mirrored here, in `m`, and nowhere else.
use crate::gfx::*;
use crate::theme::{Glass, Theme};
use dusk_core::anim::{Spring, speed};
use dusk_core::geom::{Rect, rect};
use std::collections::HashMap;

pub type Id = u64;
pub fn id(name: &str, i: usize) -> Id {
    name.bytes().fold(0xcbf29ce484222325u64, |h, b| (h ^ b as u64).wrapping_mul(0x100000001b3)).wrapping_add((i as u64).wrapping_mul(0x9E3779B97F4A7C15))
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Key {
    pub vk: u16,
    pub ctrl: bool,
    pub shift: bool,
    pub alt: bool,
}
pub mod vk {
    pub const BACK: u16 = 8;
    pub const TAB: u16 = 9;
    pub const ENTER: u16 = 13;
    pub const ESC: u16 = 27;
    pub const SPACE: u16 = 32;
    pub const PRIOR: u16 = 33;
    pub const NEXT: u16 = 34;
    pub const END: u16 = 35;
    pub const HOME: u16 = 36;
    pub const LEFT: u16 = 37;
    pub const UP: u16 = 38;
    pub const RIGHT: u16 = 39;
    pub const DOWN: u16 = 40;
    pub const DEL: u16 = 46;
    pub const APPS: u16 = 93;
    pub const F2: u16 = 113;
    pub const F5: u16 = 116;
}
/// What came in since the last frame.
#[derive(Clone, Debug, Default)]
pub struct Input {
    /// As drawn, that is mirrored already in Arabic.
    pub mouse: (f32, f32),
    pub inside: bool,
    pub down: bool,
    pub pressed: bool,
    pub released: bool,
    pub double: bool,
    pub right: bool,
    pub middle: bool,
    pub wheel: (f32, f32),
    pub keys: Vec<Key>,
    pub chars: String,
    pub ctrl: bool,
    pub shift: bool,
}
impl Input {
    pub fn busy(&self) -> bool {
        self.pressed || self.released || self.double || self.right || self.middle || self.wheel != (0.0, 0.0) || !self.keys.is_empty() || !self.chars.is_empty()
    }
    /// Once; afterwards it is gone.
    pub fn key(&mut self, vk: u16) -> bool {
        self.combo(vk, false, false, false)
    }
    pub fn combo(&mut self, vk: u16, ctrl: bool, shift: bool, alt: bool) -> bool {
        let k = Key { vk, ctrl, shift, alt };
        let n = self.keys.len();
        self.keys.retain(|x| *x != k);
        n != self.keys.len()
    }
}

struct Anim {
    s: Spring,
    at: Option<Rect>,
    frame: u32,
    moving: bool,
}
#[derive(Clone, Copy, Debug)]
pub struct Hit {
    pub id: Id,
    pub r: Rect,
    tab: bool,
}
/// What a window remembers from one frame to the next.
#[derive(Default)]
pub struct Mem {
    anims: HashMap<Id, Anim>,
    /// As drawn. The last one that holds the mouse is the one on top.
    pub hits: Vec<Hit>,
    new: Vec<Hit>,
    scrolls: Vec<(Id, Rect)>,
    new_scrolls: Vec<(Id, Rect)>,
    pub hot: Option<Id>,
    hot_rect: Rect,
    active: Option<Id>,
    grab: (f32, f32),
    pub focus: Option<Id>,
    wish: Option<Id>,
    /// The keyboard was used last, so it is shown where it is.
    pub keyboard: bool,
    targets: HashMap<Id, f32>,
    frame: u32,
    /// More frames are needed: `None` nothing, otherwise what has to be drawn again.
    pub dirty: Option<Rect>,
    pub all: bool,
    tip: Option<(Id, String, Rect)>,
    pub tip_since: Option<std::time::Instant>,
    /// Where a window can be taken and moved.
    pub drag: Vec<Rect>,
    last_click: Option<Id>,
}
impl Mem {
    pub fn at(&self, x: f32, y: f32) -> Option<&Hit> {
        self.hits.iter().rev().find(|h| h.r.has(x, y))
    }
    pub fn mark(&mut self, r: Rect) {
        self.dirty = Some(match self.dirty {
            None => r,
            Some(o) => {
                let (x, y) = (o.x.min(r.x), o.y.min(r.y));
                rect(x, y, o.r().max(r.r()) - x, o.b().max(r.b()) - y)
            }
        });
    }
    /// The mouse moved. True: something else is under it now, which has to be seen.
    pub fn hover(&mut self, x: f32, y: f32, inside: bool) -> bool {
        if self.active.is_some() {
            return true;
        }
        let h = if inside { self.at(x, y).map(|h| (h.id, h.r)) } else { None };
        if h.map(|h| h.0) == self.hot {
            return false;
        }
        let old = self.hot_rect;
        self.mark(old.inset(-3.0, -3.0));
        if let Some((_, r)) = h {
            self.mark(r.inset(-3.0, -3.0));
            self.hot_rect = r;
        }
        self.hot = h.map(|h| h.0);
        self.tip_since = h.map(|_| std::time::Instant::now());
        if self.tip.take().is_some() {
            self.all = true;
        }
        true
    }
    pub fn moving(&self) -> bool {
        self.all || self.dirty.is_some()
    }
    pub fn grabbed(&self) -> bool {
        self.active.is_some()
    }
}

#[derive(Clone, Copy, Debug, Default)]
pub struct Resp {
    pub hover: bool,
    pub down: bool,
    pub click: bool,
    pub double: bool,
    pub right: bool,
    pub middle: bool,
    pub focus: bool,
    /// Since it was pressed; only while it is held.
    pub drag: Option<(f32, f32)>,
    /// It was let go after having been moved.
    pub dropped: bool,
}

pub struct Ui<'a> {
    pub g: &'a mut Gfx,
    pub t: &'a Theme,
    pub mem: &'a mut Mem,
    pub inp: &'a mut Input,
    pub w: f32,
    pub h: f32,
    pub rtl: bool,
    pub dt: f32,
    clips: Vec<Rect>,
    /// Everything fainter: for what cannot be used now.
    pub fade: f32,
    modal: usize,
}

impl<'a> Ui<'a> {
    pub fn new(g: &'a mut Gfx, t: &'a Theme, mem: &'a mut Mem, inp: &'a mut Input, size: (f32, f32), rtl: bool, dt: f32) -> Self {
        mem.frame = mem.frame.wrapping_add(1);
        mem.new.clear();
        mem.new_scrolls.clear();
        mem.drag.clear();
        mem.dirty = None;
        mem.all = false;
        if inp.pressed || inp.right {
            mem.keyboard = false;
            let on = mem.at(inp.mouse.0, inp.mouse.1).copied();
            if mem.focus != on.map(|h| h.id) {
                mem.focus = None;
            }
            if inp.pressed {
                mem.active = on.map(|h| h.id);
                mem.grab = inp.mouse;
            }
            mem.hot = on.map(|h| h.id);
            mem.tip_since = None;
            mem.tip = None;
        }
        let back = inp.combo(vk::TAB, false, true, false);
        if back || inp.key(vk::TAB) {
            let v: Vec<Id> = mem.hits.iter().filter(|h| h.tab).map(|h| h.id).collect();
            if !v.is_empty() {
                let at = mem.focus.and_then(|f| v.iter().position(|i| *i == f));
                let n = v.len();
                mem.focus = Some(
                    v[match at {
                        None => {
                            if back {
                                n - 1
                            } else {
                                0
                            }
                        }
                        Some(i) => {
                            if back {
                                (i + n - 1) % n
                            } else {
                                (i + 1) % n
                            }
                        }
                    }],
                );
                mem.keyboard = true;
            }
        }
        Ui { g, t, mem, inp, w: size.0, h: size.1, rtl, dt, clips: vec![], fade: 1.0, modal: 0 }
    }
    /// The last thing in a frame. What is not seen any more is forgotten.
    pub fn finish(self) {
        let m = self.mem;
        std::mem::swap(&mut m.hits, &mut m.new);
        std::mem::swap(&mut m.scrolls, &mut m.new_scrolls);
        let f = m.frame;
        m.anims.retain(|_, a| f.wrapping_sub(a.frame) < 240);
        let (mut all, mut v) = (false, vec![]);
        for a in m.anims.values().filter(|a| a.moving && a.frame == f) {
            match a.at {
                Some(r) => v.push(r),
                None => all = true,
            }
        }
        m.all |= all;
        v.into_iter().for_each(|r| m.mark(r));
        if !self.inp.down {
            m.active = None;
        }
        // What was given the focus just now may be drawn for the first time in the next frame.
        let wish = m.wish.take();
        if m.focus != wish && !m.hits.iter().any(|h| Some(h.id) == m.focus) {
            m.focus = None;
        }
        // Something else may have come under a mouse that did not move.
        let (x, y) = self.inp.mouse;
        m.hover(x, y, self.inp.inside);
    }

    // --------------------------------------------------------------- places
    /// From the design to the screen.
    pub fn m(&self, r: Rect) -> Rect {
        if self.rtl { rect(self.w - r.r(), r.y, r.w, r.h) } else { r }
    }
    /// The mouse as the design sees it.
    pub fn mouse(&self) -> (f32, f32) {
        let (x, y) = self.inp.mouse;
        (if self.rtl { self.w - x } else { x }, y)
    }
    /// An arrow or chevron that points forward.
    pub fn dir(&self, left: &'static str, right: &'static str) -> &'static str {
        if self.rtl { left } else { right }
    }
    pub fn clip(&mut self, r: Rect) {
        let r = self.m(r);
        self.g.clip(r);
        let r = self.clips.last().map_or(r, |c| c.intersect(&r));
        self.clips.push(r);
    }
    pub fn unclip(&mut self) {
        self.g.unclip();
        self.clips.pop();
    }
    pub fn visible(&self, r: Rect) -> bool {
        let r = self.m(r);
        self.clips.last().is_none_or(|c| c.y < r.b() && r.y < c.b())
    }

    // --------------------------------------------------------------- touching
    pub fn hit(&mut self, id: Id, r: Rect) -> Resp {
        self.touch(id, r, true)
    }
    /// The same without a place in the order of the Tab key.
    pub fn touch(&mut self, id: Id, r: Rect, tab: bool) -> Resp {
        let r = self.m(r);
        let r = self.clips.last().map_or(r, |c| c.intersect(&r));
        if r.w <= 0.0 || r.h <= 0.0 {
            return Resp::default();
        }
        self.mem.new.push(Hit { id, r, tab });
        let m = &mut *self.mem;
        let i = &mut *self.inp;
        let hover = i.inside && m.hot == Some(id) && m.active.is_none_or(|a| a == id);
        let mine = m.active == Some(id);
        let d = (i.mouse.0 - m.grab.0, i.mouse.1 - m.grab.1);
        let moved = mine && d.0.hypot(d.1) > 4.0;
        let mut o = Resp {
            hover,
            down: mine && i.down,
            focus: m.focus == Some(id),
            right: i.right && m.hot == Some(id),
            middle: i.middle && m.hot == Some(id),
            ..Default::default()
        };
        o.double = i.double && m.hot == Some(id);
        if mine {
            o.drag = (i.down && (moved || m.targets.get(&id) == Some(&-1.0))).then_some((if self.rtl { -d.0 } else { d.0 }, d.1));
            if o.drag.is_some() {
                m.targets.insert(id, -1.0);
            }
            if i.released {
                o.dropped = m.targets.remove(&id).is_some();
                o.click = m.at(i.mouse.0, i.mouse.1).is_some_and(|h| h.id == id) && !o.dropped;
                if tab && o.click {
                    m.focus = Some(id);
                    m.last_click = Some(id);
                }
            }
        }
        if o.focus && tab && m.keyboard && (i.key(vk::ENTER) || i.key(vk::SPACE)) {
            o.click = true;
        }
        o
    }
    /// What is drawn from here on lies above everything so far, which cannot be touched any more.
    pub fn modal(&mut self) {
        self.mem.new.clear();
        self.mem.new_scrolls.clear();
        self.modal += 1;
    }
    pub fn focus(&mut self, id: Id) {
        self.mem.focus = Some(id);
        self.mem.wish = Some(id);
        self.again();
    }
    /// Draw once more, all of it.
    pub fn again(&mut self) {
        self.mem.all = true;
    }

    // --------------------------------------------------------------- moving
    fn spring(&mut self, id: Id, target: f32, speed: f32, at: Option<Rect>, first: f32) -> f32 {
        let (dt, on, frame) = (self.dt, self.t.motion, self.mem.frame);
        let a = self.mem.anims.entry(id).or_insert(Anim { s: Spring::at(first), at, frame, moving: false });
        if frame.wrapping_sub(a.frame) > 1 {
            a.s = Spring::at(first); // it was not there in between
        }
        a.at = at;
        a.frame = frame;
        if on {
            a.moving = a.s.step(target, dt, speed);
        } else {
            a.s = Spring::at(target);
            a.moving = false;
        }
        a.s.x
    }
    /// Goes smoothly to wherever `target` is now; starts there when it is new.
    pub fn anim(&mut self, i: Id, target: f32, speed: f32) -> f32 {
        self.spring(i, target, speed, None, target)
    }
    pub fn anim_from(&mut self, i: Id, first: f32, target: f32, speed: f32) -> f32 {
        self.spring(i, target, speed, None, first)
    }
    /// 0 to 1, and only the place `r` is drawn again meanwhile.
    pub fn glow(&mut self, i: Id, on: bool, r: Rect) -> f32 {
        let r = self.m(r).inset(-3.0, -3.0);
        self.spring(i ^ 0x5bd1e995, on as u8 as f32, speed::HOVER, Some(r), on as u8 as f32).clamp(0.0, 1.0)
    }

    // --------------------------------------------------------------- scrolling
    /// How far a list is scrolled. Draws the bar; the caller clips and moves what it draws.
    pub fn scroll(&mut self, i: Id, view: Rect, content: f32) -> f32 {
        let most = (content - view.h).max(0.0);
        let v = self.m(view);
        self.mem.new_scrolls.push((i, v));
        let (mx, my) = self.inp.mouse;
        let over = self.inp.inside && self.mem.scrolls.iter().rev().find(|s| s.1.has(mx, my)).is_some_and(|s| s.0 == i);
        let mut to = self.mem.targets.get(&i).copied().unwrap_or(0.0);
        if over && self.inp.wheel.1 != 0.0 {
            to -= self.inp.wheel.1 * 96.0;
            self.inp.wheel.1 = 0.0;
            self.mem.all = true;
        }
        to = to.clamp(0.0, most);
        let mut y = self.spring(i, to, speed::SCROLL, Some(v), to);
        if most > 0.0 {
            let track = rect(view.r() - 8.0, view.y + 4.0, 6.0, view.h - 8.0);
            let len = (track.h * view.h / content).max(32.0);
            let free = (track.h - len).max(1.0);
            let bar = rect(track.x, track.y + free * (y / most).clamp(0.0, 1.0), 6.0, len);
            let b = i ^ 0xb5;
            let h = self.touch(b, rect(track.x - 4.0, track.y, 14.0, track.h), false);
            if h.down {
                to = ((self.inp.mouse.1 - track.y - len / 2.0) / free * most).clamp(0.0, most);
                y = to;
                self.mem.anims.entry(i).and_modify(|a| a.s = Spring::at(to));
                self.mem.all = true;
            }
            let k = self.glow(b, h.hover || h.down, track);
            let c = self.t.text.a((0.16 + 0.2 * k) * self.fade);
            let w = 3.5 + 2.5 * k;
            let p = self.m(rect(bar.r() - w, bar.y, w, bar.h));
            self.g.fill(p, 3.0, c);
        }
        self.mem.targets.insert(i, to);
        y.clamp(0.0, most.max(0.0))
    }
    pub fn scroll_to(&mut self, i: Id, y: f32) {
        self.mem.targets.insert(i, y.max(0.0));
        self.mem.all = true;
    }
    /// So that the keyboard never leaves what is seen.
    pub fn scroll_into(&mut self, i: Id, view_h: f32, top: f32, bottom: f32) {
        let y = self.mem.targets.get(&i).copied().unwrap_or(0.0);
        if top < y {
            self.scroll_to(i, top);
        } else if bottom > y + view_h {
            self.scroll_to(i, bottom - view_h);
        }
    }

    // --------------------------------------------------------------- drawing, mirrored
    fn c(&self, c: C) -> C {
        c.fade(self.fade)
    }
    pub fn fill(&mut self, r: Rect, q: f32, c: C) {
        let (r, c) = (self.m(r), self.c(c));
        self.g.fill(r, q, c);
    }
    pub fn stroke(&mut self, r: Rect, q: f32, c: C, w: f32) {
        let (r, c) = (self.m(r), self.c(c));
        self.g.stroke(r, q, c, w);
    }
    pub fn circle(&mut self, x: f32, y: f32, r: f32, c: C) {
        let c = self.c(c);
        let x = if self.rtl { self.w - x } else { x };
        self.g.circle(x, y, r, c);
    }
    pub fn line(&mut self, x1: f32, y1: f32, x2: f32, y2: f32, c: C, w: f32) {
        let c = self.c(c);
        let f = |x: f32| if self.rtl { self.w - x } else { x };
        self.g.line(f(x1), y1, f(x2), y2, c, w);
    }
    /// The width it took.
    pub fn text(&mut self, r: Rect, s: &str, st: Style) -> f32 {
        let (r, c) = (self.m(r), self.c(st.color));
        self.g.text(r, s, &st.color(c), self.rtl)
    }
    pub fn measure(&mut self, s: &str, st: &Style) -> f32 {
        self.g.measure(s, &Style { align: Align::Start, ..*st }, 1e4).0
    }
    pub fn height(&mut self, s: &str, st: &Style, w: f32) -> f32 {
        self.g.measure(s, &st.wrap(), w).1
    }
    pub fn icon(&mut self, name: &str, x: f32, cy: f32, size: f32, c: C) {
        let r = self.m(rect(x, cy - size / 2.0, size, size));
        let c = self.c(c);
        self.g.icon(name, r, c, (size / 24.0 * 1.9).clamp(1.25, 3.0));
    }
    pub fn icon_in(&mut self, name: &str, r: Rect, size: f32, c: C) {
        self.icon(name, r.cx() - size / 2.0, r.cy(), size, c);
    }
    pub fn image(&mut self, key: &str, r: Rect, q: f32) -> bool {
        let r = self.m(r);
        self.g.image(key, r, q, self.fade)
    }
    /// A pane of glass with its rim.
    pub fn glass(&mut self, r: Rect, q: f32, g: Glass) {
        self.pane(r, [q; 4], g);
        self.rim(r, q);
    }
    pub fn pane(&mut self, r: Rect, q: [f32; 4], g: Glass) {
        let (a, b) = self.t.glass(g);
        let q = if self.rtl { [q[1], q[0], q[3], q[2]] } else { q };
        let r = self.m(r);
        self.g.glass(r, q, a, b, self.t.solid);
    }
    pub fn rim(&mut self, r: Rect, q: f32) {
        let (a, b) = self.t.rim();
        let r = self.m(r);
        self.g.stroke_gradient(r, q, a, b, 1.0);
    }
    pub fn shadow(&mut self, r: Rect, q: f32, spread: f32, k: f32) {
        let r = self.m(r);
        self.g.shadow(r, q, spread, k);
    }
    /// The help that appears when the mouse rests.
    pub fn tip(&mut self, i: Id, r: Rect, hover: bool, s: &str) {
        if !hover || s.is_empty() {
            return;
        }
        let r = self.m(r);
        if self.mem.tip_since.is_some_and(|t| t.elapsed().as_millis() > 550) {
            self.mem.tip = Some((i, s.to_string(), r));
        }
    }
    /// Draws it, above everything else, inside the window.
    pub fn show_tip(&mut self) {
        let Some((i, s, r)) = self.mem.tip.clone() else { return };
        if self.mem.hot != Some(i) {
            return;
        }
        let st = Style::new(12.5, self.t.text);
        let w = (self.g.measure(&s, &st, 1e4).0 + 20.0).min(self.w - 8.0);
        let below = r.b() + 36.0 < self.h;
        let b = rect((r.cx() - w / 2.0).clamp(4.0, (self.w - w - 4.0).max(4.0)), if below { r.b() + 6.0 } else { r.y - 34.0 }, w, 28.0);
        let (a, c) = self.t.glass(Glass::Float);
        self.g.shadow(b, 8.0, 8.0, 0.4);
        self.g.fill(b, 8.0, a.mix(c, 0.5).a(1.0));
        self.g.stroke(b, 8.0, self.t.line, 1.0);
        self.g.text(b, &s, &st.center(), self.rtl);
    }
}
