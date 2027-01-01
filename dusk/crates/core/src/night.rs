//! Night light: how warm, when, and what a display had before. It works with the color tables of the graphics card,
//! so it costs nothing while it is on. What was there is written down before anything is changed.

/// Red, green, blue, 256 steps each.
pub type Ramp = Vec<u16>;
pub const STEPS: usize = 768;

pub fn straight() -> Ramp {
    (0..STEPS).map(|i| (i as u16 & 255) * 257).collect()
}
/// 0: as it is, 1: like a warm lamp. Below 3400 K Windows refuses the table.
pub fn tone(v: f32) -> [f32; 3] {
    // The color of a glowing body, after Tanner Helland.
    let at = |k: f64| {
        let t = k / 100.0;
        (99.4708 * t.ln() - 161.1196, 138.5177 * (t - 10.0).ln() - 305.0448)
    };
    let (a, b) = (at(6500.0), at(6500.0 - 3100.0 * v.clamp(0.0, 1.0) as f64));
    [1.0, ((b.0 / a.0) as f32).clamp(0.51, 1.0), ((b.1 / a.1) as f32).clamp(0.51, 1.0)]
}
pub fn warm(r: &[u16], t: [f32; 3]) -> Ramp {
    r.iter().enumerate().map(|(i, v)| (*v as f32 * t[(i / 256).min(2)] + 0.5).min(65535.0) as u16).collect()
}
/// How much of it there is at this minute of the day. It is gone at `to`, not only on its way.
pub fn level(min: f32, from: i32, to: i32, slow: f32) -> f32 {
    let (gone, len) = ((min - from as f32).rem_euclid(1440.0), (to - from).rem_euclid(1440) as f32);
    if gone >= len {
        return 0.0;
    }
    let v = (gone.min(len - gone) / slow.max(1.0)).clamp(0.0, 1.0);
    v * v * (3.0 - 2.0 * v)
}

/// What one display had.
#[derive(Clone, Debug, PartialEq)]
pub struct Old {
    pub device: String,
    /// The monitor behind it: after plugging, the same device name can mean another one.
    pub id: String,
    pub ramp: Ramp,
}
/// With the process that changed it, so that only its own guard puts it back.
pub fn to_text(pid: u32, v: &[Old]) -> String {
    let mut s = format!("by {pid}\n");
    for o in v {
        s += &format!("{}\t{}\t", o.device, o.id);
        o.ramp.iter().for_each(|n| s += &format!("{n:04x}"));
        s.push('\n');
    }
    s
}
pub fn from_text(s: &str) -> (u32, Vec<Old>) {
    let pid = s.lines().next().and_then(|l| l.strip_prefix("by ")?.trim().parse().ok()).unwrap_or(0);
    let one = |l: &str| {
        let mut f = l.split('\t');
        let (device, id, r) = (f.next()?, f.next()?, f.next()?);
        if r.len() != STEPS * 4 || !r.is_ascii() {
            return None; // half a line after a power cut
        }
        let ramp = (0..STEPS).map(|i| u16::from_str_radix(&r[i * 4..i * 4 + 4], 16).ok()).collect::<Option<Ramp>>()?;
        Some(Old { device: device.into(), id: id.into(), ramp })
    };
    (pid, s.lines().skip(1).filter_map(one).collect())
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn hours() {
        let l = |m| level(m, 1066, 369, 45.0); // from the evening to the morning
        assert_eq!([1000.0, 1066.0, 1111.0, 0.0, 369.0, 700.0].map(l), [0.0, 0.0, 1.0, 1.0, 0.0, 0.0]);
        assert!((l(1088.5) - 0.5).abs() < 0.01 && (l(346.5) - 0.5).abs() < 0.01);
        // Nothing jumps, not even at midnight.
        let v: Vec<f32> = (0..=86400).map(|s| l((s % 86400) as f32 / 60.0)).collect();
        assert!(v.windows(2).all(|w| (w[0] - w[1]).abs() < 0.002));
        assert_eq!([500.0, 700.0, 900.0, 1300.0].map(|m| level(m, 600, 800, 0.0)), [0.0, 1.0, 0.0, 0.0]); // within one day
        assert_eq!(level(600.0, 600, 600, 0.0), 0.0);
    }
    #[test]
    fn always_warmer_and_what_windows_accepts() {
        let a = straight();
        assert_eq!(warm(&a, tone(0.0)), a);
        let mut was = [1.0, 1.0];
        for i in 1..=20 {
            let t = tone(i as f32 / 20.0);
            assert!(t[0] == 1.0 && t[1] < was[0] && t[2] < was[1] && t[2] < t[1] && t[2] > 0.5);
            was = [t[1], t[2]];
            let r = warm(&a, t);
            assert!((0..STEPS).all(|n| (n % 256 == 0 || r[n] >= r[n - 1]) && a[n] - r[n] < 32768));
        }
    }
    #[test]
    fn written_down() {
        let v = vec![
            Old { device: r"\\.\DISPLAY1".into(), id: "x#1".into(), ramp: straight() },
            Old { device: r"\\.\DISPLAY2".into(), id: String::new(), ramp: warm(&straight(), tone(1.0)) },
        ];
        let s = to_text(77, &v);
        assert_eq!(from_text(&s), (77, v.clone()));
        assert_eq!(from_text(&s[..s.len() - 9]).1, v[..1]);
        assert_eq!(from_text("rubbish"), (0, vec![]));
    }
}
