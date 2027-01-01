//! Motion. Every moving value is a spring without overshoot: it can be sent somewhere else at any time and
//! keeps its speed, so nothing jumps when an animation is interrupted. It is exact for any frame time.

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Spring {
    pub x: f32,
    pub v: f32,
}

impl Spring {
    pub fn at(x: f32) -> Self {
        Self { x, v: 0.0 }
    }
    /// Moves towards `target`; true while it is still on its way. `speed` is about 4.7 / seconds until it is there.
    pub fn step(&mut self, target: f32, dt: f32, speed: f32) -> bool {
        let d = self.x - target;
        let k = (self.v + speed * d) * dt;
        let e = (-speed * dt).exp();
        self.x = target + (d + k) * e;
        self.v = (self.v - speed * k) * e;
        if (self.x - target).abs() < 0.0015 * target.abs().max(1.0)
            && self.v.abs() < 0.02 * target.abs().max(1.0)
        {
            *self = Spring::at(target);
            return false;
        }
        true
    }
}

/// Times of the design system in seconds, as springs (see `Spring::step`).
pub mod speed {
    pub const HOVER: f32 = 4.7 / 0.13;
    pub const PRESS: f32 = 4.7 / 0.09;
    pub const MENU: f32 = 4.7 / 0.17;
    pub const WINDOW: f32 = 4.7 / 0.25;
    pub const NAVIGATE: f32 = 4.7 / 0.22;
    pub const DOCK: f32 = 4.7 / 0.17;
    pub const SCROLL: f32 = 4.7 / 0.20;
}

/// How much an icon of the dock grows when the mouse is `d` icon widths away from its middle.
pub fn magnify(d: f32, strength: f32, reach: f32) -> f32 {
    let t = (d.abs() / reach.max(0.1)).min(1.0);
    1.0 + strength * (1.0 + (t * std::f32::consts::PI).cos()) / 2.0
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn same_path_at_every_refresh_rate() {
        let run = |hz: f32| {
            let mut s = Spring::at(0.0);
            for _ in 0..(hz * 0.1) as i32 {
                s.step(100.0, 1.0 / hz, 30.0);
            }
            s.x
        };
        assert!((run(60.0) - run(180.0)).abs() < 0.5);
    }
    #[test]
    fn arrives_and_rests_without_overshoot() {
        let mut s = Spring::at(0.0);
        let mut n = 0;
        while s.step(1.0, 1.0 / 60.0, speed::HOVER) {
            assert!(s.x <= 1.0001);
            n += 1;
            assert!(n < 60);
        }
        assert_eq!(s, Spring::at(1.0));
    }
    #[test]
    fn interruption_keeps_speed() {
        let mut s = Spring::at(0.0);
        s.step(1.0, 0.03, 20.0);
        let v = s.v;
        s.step(-1.0, 0.0001, 20.0);
        assert!((s.v - v).abs() < 0.1);
    }
    #[test]
    fn dock_wave() {
        assert!((magnify(0.0, 0.4, 2.5) - 1.4).abs() < 1e-5);
        assert!((magnify(9.0, 0.4, 2.5) - 1.0).abs() < 1e-5);
        assert!(magnify(1.0, 0.4, 2.5) > magnify(2.0, 0.4, 2.5));
    }
}
