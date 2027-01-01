//! The glass: a small blurred copy of the wallpaper, made once per wallpaper and screen. Nothing of the
//! live desktop is ever captured.

/// Three box blurs, which is close to a Gauss curve. `px` is BGRA, `w * h` long.
pub fn blur(px: &mut [u32], w: usize, h: usize, radius: usize) {
    if radius == 0 || w == 0 || h == 0 || px.len() != w * h {
        return;
    }
    let mut tmp = vec![0u32; w * h];
    for _ in 0..3 {
        pass(px, &mut tmp, w, h, radius);
        pass(&tmp, px, h, w, radius);
    }
}

// One direction; the result is written turned by 90 degrees, so that both directions are the same code.
fn pass(src: &[u32], dst: &mut [u32], w: usize, h: usize, r: usize) {
    let n = (2 * r + 1) as u32;
    let ch = |p: u32| [p & 255, p >> 8 & 255, p >> 16 & 255, p >> 24];
    for y in 0..h {
        let row = &src[y * w..(y + 1) * w];
        let mut sum = [0u32; 4];
        for i in 0..=2 * r {
            let c = ch(row[i.saturating_sub(r).min(w - 1)]);
            (0..4).for_each(|k| sum[k] += c[k]);
        }
        for x in 0..w {
            let q = |k: usize| (sum[k] + n / 2) / n;
            dst[x * h + y] = q(0) | q(1) << 8 | q(2) << 16 | q(3) << 24;
            let (a, b) = (
                ch(row[(x + r + 1).min(w - 1)]),
                ch(row[x.saturating_sub(r)]),
            );
            (0..4).for_each(|k| sum[k] = sum[k] + a[k] - b[k]);
        }
    }
}

/// More colour and a little less light, as real glass over a picture looks.
pub fn saturate(px: &mut [u32], amount: f32) {
    for p in px {
        let (b, g, r) = (
            (*p & 255) as f32,
            (*p >> 8 & 255) as f32,
            (*p >> 16 & 255) as f32,
        );
        let l = 0.114 * b + 0.587 * g + 0.299 * r;
        let f = |c: f32| (l + (c - l) * amount).clamp(0.0, 255.0) as u32;
        *p = *p & 0xff00_0000 | f(r) << 16 | f(g) << 8 | f(b);
    }
}

/// Average colour (r, g, b) from 0 to 1, for tinting.
pub fn average(px: &[u32]) -> (f32, f32, f32) {
    let step = (px.len() / 4096).max(1);
    let (mut s, mut n) = ([0f64; 3], 0f64);
    for p in px.iter().step_by(step) {
        s[0] += (p >> 16 & 255) as f64;
        s[1] += (p >> 8 & 255) as f64;
        s[2] += (p & 255) as f64;
        n += 255.0;
    }
    let n = n.max(1.0);
    ((s[0] / n) as f32, (s[1] / n) as f32, (s[2] / n) as f32)
}

/// Alpha of a soft shadow around a rounded box: `size` x `size`, corner radius `r`, softness `b`.
pub fn shadow(size: usize, r: f32, b: usize) -> Vec<u32> {
    let m = b as f32 * 1.5;
    let (lo, hi) = (m, size as f32 - m);
    let mut px: Vec<u32> = (0..size * size)
        .map(|i| {
            let (x, y) = ((i % size) as f32 + 0.5, (i / size) as f32 + 0.5);
            let (dx, dy) = (
                (lo + r - x).max(x - hi + r).max(0.0),
                (lo + r - y).max(y - hi + r).max(0.0),
            );
            let d = if x < lo || y < lo || x > hi || y > hi {
                0.0
            } else {
                (r + 0.5 - (dx * dx + dy * dy).sqrt()).clamp(0.0, 1.0)
            };
            ((d * 255.0) as u32) << 24
        })
        .collect();
    blur(&mut px, size, size, (b / 2).max(1));
    px
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn keeps_even_colour_and_spreads_a_dot() {
        let mut a = vec![0xff336699u32; 40 * 30];
        blur(&mut a, 40, 30, 4);
        assert!(a.iter().all(|p| *p == 0xff336699));
        let mut b = vec![0xff000000u32; 41 * 41];
        b[20 * 41 + 20] = 0xffffffff;
        blur(&mut b, 41, 41, 2);
        assert!(b[20 * 41 + 20] & 255 < 60 && b[20 * 41 + 22] & 255 > 0 && b[0] == 0xff000000);
        assert_eq!(b[20 * 41 + 18], b[18 * 41 + 20]);
    }
    #[test]
    fn shadow_fades_outwards() {
        let s = shadow(64, 10.0, 12);
        assert!(
            s[32 * 64 + 32] >> 24 > 200
                && s[0] >> 24 < 20
                && s[32 * 64] >> 24 < s[32 * 64 + 14] >> 24
        );
    }
}
