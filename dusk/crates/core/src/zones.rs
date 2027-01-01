//! Places on a screen that windows are dropped into. A zone is in parts of the free area, from 0 to 1.
use crate::geom::PxRect;
use serde::{Deserialize, Serialize};

#[derive(Clone, Copy, Debug, PartialEq, Serialize, Deserialize)]
pub struct Zone {
    pub x: f32,
    pub y: f32,
    pub w: f32,
    pub h: f32,
}
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct Layout {
    pub name: String,
    pub zones: Vec<Zone>,
}
const fn z(x: f32, y: f32, w: f32, h: f32) -> Zone {
    Zone { x, y, w, h }
}

pub fn defaults() -> Vec<Layout> {
    let l = |name: &str, zones: &[Zone]| Layout {
        name: name.into(),
        zones: zones.to_vec(),
    };
    let t = 1.0 / 3.0;
    vec![
        l("Halves", &[z(0.0, 0.0, 0.5, 1.0), z(0.5, 0.0, 0.5, 1.0)]),
        l(
            "Focus",
            &[
                z(0.0, 0.0, 0.63, 1.0),
                z(0.63, 0.0, 0.37, 0.5),
                z(0.63, 0.5, 0.37, 0.5),
            ],
        ),
        l(
            "Priority grid",
            &[
                z(0.0, 0.0, 0.25, 1.0),
                z(0.25, 0.0, 0.5, 1.0),
                z(0.75, 0.0, 0.25, 1.0),
            ],
        ),
        l(
            "Four panes",
            &[
                z(0.0, 0.0, 0.5, 0.5),
                z(0.5, 0.0, 0.5, 0.5),
                z(0.0, 0.5, 0.5, 0.5),
                z(0.5, 0.5, 0.5, 0.5),
            ],
        ),
        l(
            "Columns",
            &[
                z(0.0, 0.0, t, 1.0),
                z(t, 0.0, t, 1.0),
                z(2.0 * t, 0.0, t, 1.0),
            ],
        ),
        l("Rows", &[z(0.0, 0.0, 1.0, 0.5), z(0.0, 0.5, 1.0, 0.5)]),
        l(
            "Stack",
            &[
                z(0.0, 0.0, 1.0, t),
                z(0.0, t, 1.0, t),
                z(0.0, 2.0 * t, 1.0, t),
            ],
        ),
    ]
}

impl Zone {
    fn r(&self) -> f32 {
        self.x + self.w
    }
    fn b(&self) -> f32 {
        self.y + self.h
    }
    pub fn has(&self, x: f32, y: f32) -> bool {
        x >= self.x && y >= self.y && x < self.r() && y < self.b()
    }
}

/// Where a zone is on the screen, with `margin` around all of them and `gap` between two.
pub fn place(zone: &Zone, area: PxRect, margin: i32, gap: i32) -> PxRect {
    let (w, h) = (
        (area.w - 2 * margin + gap) as f32,
        (area.h - 2 * margin + gap) as f32,
    );
    let (ox, oy) = (area.x + margin, area.y + margin);
    let (x0, y0) = (
        ox + (zone.x * w).round() as i32,
        oy + (zone.y * h).round() as i32,
    );
    let (x1, y1) = (
        ox + (zone.r() * w).round() as i32 - gap,
        oy + (zone.b() * h).round() as i32 - gap,
    );
    PxRect::new(x0, y0, (x1 - x0).max(1), (y1 - y0).max(1))
}
pub fn all(l: &Layout, area: PxRect, margin: i32, gap: i32) -> Vec<PxRect> {
    l.zones
        .iter()
        .map(|q| place(q, area, margin, gap))
        .collect()
}
/// The zone under the mouse, or the nearest one within the gap.
pub fn under(zones: &[PxRect], x: i32, y: i32) -> Option<usize> {
    let away = |r: &PxRect| {
        (r.x - x)
            .max(x - r.r() + 1)
            .max(0)
            .max((r.y - y).max(y - r.b() + 1).max(0))
    };
    (0..zones.len())
        .min_by_key(|i| (away(&zones[*i]), zones[*i].w as i64 * zones[*i].h as i64))
        .filter(|i| away(&zones[*i]) < 60)
}
/// The box around several zones, for a window across all of them.
pub fn join(v: &[PxRect]) -> Option<PxRect> {
    let f = v.first()?;
    let (x, y) = v
        .iter()
        .fold((f.x, f.y), |a, r| (a.0.min(r.x), a.1.min(r.y)));
    let (r, b) = v
        .iter()
        .fold((f.r(), f.b()), |a, q| (a.0.max(q.r()), a.1.max(q.b())));
    Some(PxRect::new(x, y, r - x, b - y))
}
/// The neighbour in a direction, for moving a window with the keyboard. (dx, dy) is one of the four ways.
pub fn neighbour(zones: &[PxRect], from: usize, dx: i32, dy: i32) -> Option<usize> {
    let mid = |r: &PxRect| (r.x + r.w / 2, r.y + r.h / 2);
    let (cx, cy) = mid(zones.get(from)?);
    (0..zones.len())
        .filter(|&i| i != from)
        .filter_map(|i| {
            let (x, y) = mid(&zones[i]);
            let (ahead, aside) = (
                (x - cx) * dx + (y - cy) * dy,
                ((x - cx) * dy).abs() + ((y - cy) * dx).abs(),
            );
            (ahead > 8).then_some((ahead + 2 * aside, i))
        })
        .min()
        .map(|a| a.1)
}

const LEAST: f32 = 0.08;
impl Layout {
    /// The zone becomes two, at `at` (0 to 1 of the screen).
    pub fn split(&mut self, i: usize, at: f32, across: bool) -> bool {
        let Some(&a) = self.zones.get(i) else {
            return false;
        };
        let (from, len) = if across { (a.y, a.h) } else { (a.x, a.w) };
        if len < 2.0 * LEAST || self.zones.len() >= 24 {
            return false;
        }
        let cut = (at - from).clamp(LEAST, len - LEAST);
        let (mut p, mut q) = (a, a);
        if across {
            p.h = cut;
            (q.y, q.h) = (from + cut, len - cut);
        } else {
            p.w = cut;
            (q.x, q.w) = (from + cut, len - cut);
        }
        self.zones[i] = p;
        self.zones.insert(i + 1, q);
        true
    }
    /// Two zones that share a whole side become one.
    pub fn merge(&mut self, a: usize, b: usize) -> bool {
        let (Some(&p), Some(&q)) = (self.zones.get(a), self.zones.get(b)) else {
            return false;
        };
        let eq = |u: f32, v: f32| (u - v).abs() < 0.004;
        let beside = eq(p.y, q.y) && eq(p.h, q.h) && (eq(p.r(), q.x) || eq(q.r(), p.x));
        let stacked = eq(p.x, q.x) && eq(p.w, q.w) && (eq(p.b(), q.y) || eq(q.b(), p.y));
        if a == b || !(beside || stacked) {
            return false;
        }
        let (x, y) = (p.x.min(q.x), p.y.min(q.y));
        self.zones[a] = z(x, y, p.r().max(q.r()) - x, p.b().max(q.b()) - y);
        self.zones.remove(b);
        true
    }
    /// Moves one line between zones; everything that touches it goes along. Returns where it ended up.
    pub fn drag(&mut self, line: f32, to: f32, across: bool) -> f32 {
        let eq = |u: f32| (u - line).abs() < 0.004;
        let (mut lo, mut hi) = (0.0f32, 1.0f32);
        for q in &self.zones {
            let (s, e) = if across { (q.y, q.b()) } else { (q.x, q.r()) };
            if eq(e) {
                lo = lo.max(s + LEAST);
            }
            if eq(s) {
                hi = hi.min(e - LEAST);
            }
        }
        if lo > hi || line < 0.01 || line > 0.99 {
            return line;
        }
        let to = to.clamp(lo, hi);
        for q in &mut self.zones {
            let (r, b) = (q.r(), q.b());
            if across {
                if eq(b) {
                    q.h = to - q.y;
                } else if eq(q.y) {
                    q.y = to;
                    q.h = b - to;
                }
            } else if eq(r) {
                q.w = to - q.x;
            } else if eq(q.x) {
                q.x = to;
                q.w = r - to;
            }
        }
        to
    }
    /// From a file of somebody else: nothing outside the screen, nothing too small.
    pub fn valid(&self) -> bool {
        !self.zones.is_empty()
            && self.zones.len() <= 24
            && self.zones.iter().all(|q| {
                [q.x, q.y, q.w, q.h].iter().all(|v| v.is_finite())
                    && q.x >= 0.0
                    && q.y >= 0.0
                    && q.r() <= 1.001
                    && q.b() <= 1.001
                    && q.w > 0.02
                    && q.h > 0.02
            })
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    const AREA: PxRect = PxRect::new(-1080, 100, 1080, 1800);
    #[test]
    fn defaults_fill_the_screen() {
        for l in defaults() {
            assert!(l.valid());
            let sum: f32 = l.zones.iter().map(|q| q.w * q.h).sum();
            assert!((sum - 1.0).abs() < 0.001, "{}", l.name);
            let v = all(&l, AREA, 16, 18);
            for (i, a) in v.iter().enumerate() {
                assert!(
                    a.x >= AREA.x + 16
                        && a.r() <= AREA.r() - 15
                        && a.y >= AREA.y + 16
                        && a.b() <= AREA.b() - 15
                );
                assert!(v.iter().skip(i + 1).all(|b| a.overlap(b) == 0));
            }
        }
    }
    #[test]
    fn split_merge_drag() {
        let mut l = defaults().remove(0);
        assert!(l.split(0, 0.3, true) && l.zones.len() == 3);
        assert!(!l.merge(0, 2));
        assert!(l.merge(0, 1) && l.zones.len() == 2);
        assert!((l.drag(0.5, 0.7, false) - 0.7).abs() < 1e-5);
        assert!((l.zones[1].x - 0.7).abs() < 1e-5 && (l.zones[1].w - 0.3).abs() < 1e-5);
        assert!(l.drag(0.7, 5.0, false) <= 1.0 - LEAST + 1e-5);
        assert!(l.valid());
    }
    #[test]
    fn finding() {
        let v = all(&defaults()[1], PxRect::new(0, 0, 2000, 1000), 10, 10);
        assert_eq!(under(&v, 100, 500), Some(0));
        assert_eq!(under(&v, 1900, 900), Some(2));
        assert_eq!(under(&v, 9000, 900), None);
        assert_eq!(neighbour(&v, 0, 1, 0).map(|i| i > 0), Some(true));
        assert_eq!(neighbour(&v, 1, 0, 1), Some(2));
        assert_eq!(neighbour(&v, 1, 0, -1), None);
        assert_eq!(join(&[v[1], v[2]]).map(|r| r.h), Some(980));
    }
}
