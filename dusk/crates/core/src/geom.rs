//! Rectangles in device independent units (f32) and in screen pixels (i32).

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Rect {
    pub x: f32,
    pub y: f32,
    pub w: f32,
    pub h: f32,
}

pub const fn rect(x: f32, y: f32, w: f32, h: f32) -> Rect {
    Rect { x, y, w, h }
}

impl Rect {
    pub fn r(&self) -> f32 {
        self.x + self.w
    }
    pub fn b(&self) -> f32 {
        self.y + self.h
    }
    pub fn cx(&self) -> f32 {
        self.x + self.w / 2.0
    }
    pub fn cy(&self) -> f32 {
        self.y + self.h / 2.0
    }
    pub fn inset(&self, dx: f32, dy: f32) -> Rect {
        rect(
            self.x + dx,
            self.y + dy,
            (self.w - 2.0 * dx).max(0.0),
            (self.h - 2.0 * dy).max(0.0),
        )
    }
    pub fn has(&self, x: f32, y: f32) -> bool {
        x >= self.x && y >= self.y && x < self.r() && y < self.b()
    }
    pub fn intersect(&self, o: &Rect) -> Rect {
        let (x, y) = (self.x.max(o.x), self.y.max(o.y));
        rect(
            x,
            y,
            (self.r().min(o.r()) - x).max(0.0),
            (self.b().min(o.b()) - y).max(0.0),
        )
    }
    /// A box of this size in the middle.
    pub fn centered(&self, w: f32, h: f32) -> Rect {
        rect(self.cx() - w / 2.0, self.cy() - h / 2.0, w, h)
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, serde::Serialize, serde::Deserialize)]
pub struct PxRect {
    pub x: i32,
    pub y: i32,
    pub w: i32,
    pub h: i32,
}

impl PxRect {
    pub const fn new(x: i32, y: i32, w: i32, h: i32) -> Self {
        Self { x, y, w, h }
    }
    pub fn r(&self) -> i32 {
        self.x + self.w
    }
    pub fn b(&self) -> i32 {
        self.y + self.h
    }
    pub fn has(&self, x: i32, y: i32) -> bool {
        x >= self.x && y >= self.y && x < self.r() && y < self.b()
    }
    pub fn overlap(&self, o: &PxRect) -> i64 {
        let w = (self.r().min(o.r()) - self.x.max(o.x)).max(0) as i64;
        let h = (self.b().min(o.b()) - self.y.max(o.y)).max(0) as i64;
        w * h
    }
}

/// How large the interface is on a screen. The references are drawn for a desktop 900 units high
/// (2560x1440 at 160 %), so the interface follows the short edge and never goes below the DPI of Windows.
pub fn auto_scale(w: i32, h: i32, dpi: f32, user: f32) -> f32 {
    let by_size = (w.min(h) as f32 / 900.0).min(1.6);
    (by_size.max(dpi) * user.clamp(0.5, 2.0)).clamp(0.75, 4.0)
}

/// Keeps a window on a screen that exists. Used when a display goes away.
pub fn rescue(win: PxRect, screens: &[PxRect]) -> PxRect {
    if screens.is_empty()
        || screens
            .iter()
            .any(|s| s.overlap(&win) * 4 >= win.w as i64 * win.h as i64)
    {
        return win;
    }
    let (cx, cy) = (win.x + win.w / 2, win.y + win.h / 2);
    let far = |s: &PxRect| {
        let dx = (s.x - cx).max(cx - s.r()).max(0) as i64;
        let dy = (s.y - cy).max(cy - s.b()).max(0) as i64;
        dx * dx + dy * dy
    };
    let Some(s) = screens.iter().min_by_key(|s| far(s)) else {
        return win;
    };
    let (w, h) = (win.w.min(s.w), win.h.min(s.h));
    PxRect::new(
        win.x.clamp(s.x, s.r() - w),
        win.y.clamp(s.y, s.b() - h),
        w,
        h,
    )
}

/// Puts the real layout of all displays into a box, to scale. Negative coordinates are fine.
pub fn fit_displays(screens: &[PxRect], area: Rect, gap: f32) -> Vec<Rect> {
    let Some(first) = screens.first() else {
        return vec![];
    };
    let (mut l, mut t, mut r, mut b) = (first.x, first.y, first.r(), first.b());
    for s in screens {
        l = l.min(s.x);
        t = t.min(s.y);
        r = r.max(s.r());
        b = b.max(s.b());
    }
    let k = (area.w / (r - l).max(1) as f32).min(area.h / (b - t).max(1) as f32);
    let (ox, oy) = (
        area.cx() - (r - l) as f32 * k / 2.0,
        area.cy() - (b - t) as f32 * k / 2.0,
    );
    screens
        .iter()
        .map(|s| {
            rect(
                ox + (s.x - l) as f32 * k,
                oy + (s.y - t) as f32 * k,
                s.w as f32 * k,
                s.h as f32 * k,
            )
            .inset(gap / 2.0, gap / 2.0)
        })
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn scale_follows_references() {
        assert!((auto_scale(2560, 1440, 1.0, 1.0) - 1.6).abs() < 1e-5);
        assert!((auto_scale(1080, 1920, 1.0, 1.0) - 1.2).abs() < 1e-5);
        assert_eq!(auto_scale(3840, 2160, 2.0, 1.0), 2.0);
        assert!(auto_scale(1366, 768, 1.0, 1.0) >= 1.0);
    }
    #[test]
    fn windows_are_never_lost() {
        let main = PxRect::new(0, 0, 2560, 1440);
        let lost = PxRect::new(-1080, 100, 800, 600);
        let r = rescue(lost, &[main]);
        assert!(main.overlap(&r) == 800 * 600);
        assert_eq!(
            rescue(PxRect::new(10, 10, 100, 100), &[main]),
            PxRect::new(10, 10, 100, 100)
        );
        assert_eq!(rescue(PxRect::new(9000, 0, 9000, 9000), &[main]), main);
    }
    #[test]
    fn displays_keep_their_arrangement() {
        let s = [
            PxRect::new(-1080, -200, 1080, 1920),
            PxRect::new(0, 0, 2560, 1440),
            PxRect::new(2560, -300, 1080, 1920),
        ];
        let v = fit_displays(&s, rect(0.0, 0.0, 1000.0, 400.0), 0.0);
        assert!(v[0].r() <= v[1].x + 0.01 && v[1].r() <= v[2].x + 0.01);
        assert!(v[0].h > v[0].w && v[1].w > v[1].h && v[2].y < v[1].y);
        assert!(
            v.iter()
                .all(|r| r.x >= -0.01 && r.r() <= 1000.01 && r.b() <= 400.01)
        );
    }
}
