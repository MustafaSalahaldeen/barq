//! The Dusk wallpaper: an evening over mountains and a lake, painted here so that no picture has to be shipped.

fn noise(x: f32, seed: u32) -> f32 {
    let h = |i: i32| {
        let mut n = (i as u32)
            .wrapping_mul(374761393)
            .wrapping_add(seed.wrapping_mul(668265263));
        n = (n ^ (n >> 13)).wrapping_mul(1274126177);
        ((n ^ (n >> 16)) & 0xffff) as f32 / 65535.0
    };
    let i = x.floor();
    let t = x - i;
    let t = t * t * (3.0 - 2.0 * t);
    h(i as i32) * (1.0 - t) + h(i as i32 + 1) * t
}
fn ridge(x: f32, seed: u32, rough: f32) -> f32 {
    let (mut f, mut a, mut s) = (1.0, 0.5, 0.0);
    for k in 0..7 {
        let n = noise(x * f, seed + k);
        s += a * if k < 3 {
            1.0 - (2.0 * n - 1.0).abs()
        } else {
            n
        };
        f *= 2.1;
        a *= rough;
    }
    s
}
type C = [f32; 3];
fn mix(a: C, b: C, t: f32) -> C {
    let t = t.clamp(0.0, 1.0);
    [
        a[0] + (b[0] - a[0]) * t,
        a[1] + (b[1] - a[1]) * t,
        a[2] + (b[2] - a[2]) * t,
    ]
}
fn hex(v: u32) -> C {
    [
        (v >> 16 & 255) as f32,
        (v >> 8 & 255) as f32,
        (v & 255) as f32,
    ]
}
fn sky(t: f32, glow: f32) -> C {
    const S: [(f32, u32); 6] = [
        (0.0, 0x232a68),
        (0.35, 0x4a4690),
        (0.6, 0x8d68a8),
        (0.78, 0xd184a0),
        (0.9, 0xf09a86),
        (1.0, 0xffb877),
    ];
    let i = S
        .iter()
        .rposition(|s| s.0 <= t)
        .unwrap_or(0)
        .min(S.len() - 2);
    let (a, b) = (S[i], S[i + 1]);
    let c = mix(hex(a.1), hex(b.1), (t - a.0) / (b.0 - a.0));
    mix(c, hex(0x2b3576), (1.0 - glow) * 0.45 * t)
}

/// BGRA, any size and shape.
pub fn dusk(w: usize, h: usize) -> Vec<u32> {
    let (wf, hf) = (w as f32, h as f32);
    let shore = 0.69 * hf;
    let unit = hf.min(wf * 0.75);
    // From far to near: height of the foot, height of the peaks, width, colour of rock, seed, light on the peaks.
    let layers: [(f32, f32, f32, u32, u32, f32); 4] = [
        (0.56, 0.20, 2.6, 0x5a5c9c, 11, 0.75),
        (0.62, 0.30, 1.7, 0x3a4684, 29, 0.6),
        (0.67, 0.22, 2.2, 0x24356c, 47, 0.12),
        (0.70, 0.16, 3.1, 0x14234e, 83, 0.0),
    ];
    let lines: Vec<Vec<f32>> = layers
        .iter()
        .enumerate()
        .map(|(k, l)| {
            (0..w)
                .map(|x| {
                    let u = x as f32 / wf;
                    let side = (2.0 * (u - 0.52)).abs().powf(1.25); // a valley in the middle, where the light is
                    let high = l.1
                        * (0.25 + 1.15 * side)
                        * if k == 1 {
                            1.0 + 0.35 * ((0.5 - u) / 0.25).clamp(0.0, 1.0)
                        } else {
                            1.0
                        };
                    l.0 * hf - ridge(x as f32 / unit * l.2, l.4, 0.48) * high * hf
                })
                .collect()
        })
        .collect();
    let col = |x: usize, y: f32| -> C {
        let u = x as f32 / wf;
        let glow = (-((u - 0.5) / 0.33).powi(2)).exp();
        let mut c = sky((y / (0.60 * hf)).clamp(0.0, 1.0), glow);
        let wisp = noise(u * 5.0 + y / hf * 9.0, 7) * noise(u * 2.0 - y / hf * 26.0, 5);
        c = mix(
            c,
            hex(0xff8fa0),
            ((wisp - 0.45) * 1.6).clamp(0.0, 0.35)
                * (1.0 - (y / hf - 0.3).abs() * 4.0).clamp(0.0, 1.0),
        );
        for (l, line) in layers.iter().zip(&lines) {
            let d = y - line[x];
            if d > 0.0 {
                let slope = line[(x + 3).min(w - 1)] - line[x.saturating_sub(3)];
                let warm = (1.0 - d / (0.10 * hf)).clamp(0.0, 1.0)
                    * ((slope / unit * 90.0) * if u < 0.5 { 1.0 } else { -1.0 } + 0.35)
                        .clamp(0.0, 1.0)
                    * l.5;
                let grain = ridge(x as f32 / unit * 26.0 + d / unit * 21.0, l.4 + 9, 0.55) - 0.5;
                let base = mix(hex(l.3), hex(0x0b1738), grain * 0.7 + 0.1);
                let haze = ((d / hf) * 3.2).clamp(0.0, 0.62) * if l.0 > 0.69 { 0.6 } else { 1.0 };
                let body = mix(mix(base, hex(0xf08c86), warm), hex(0x6a6fae), haze);
                c = mix(c, body, d.clamp(0.0, 1.0));
            }
        }
        c
    };
    let mut px = vec![0u32; w * h];
    for (y, row) in px.chunks_mut(w).enumerate() {
        let yf = y as f32;
        for (x, p) in row.iter_mut().enumerate() {
            let c = if yf < shore {
                let c = col(x, yf);
                mix(
                    c,
                    hex(0x8d90c8),
                    (1.0 - (shore - yf) / (0.05 * hf)).clamp(0.0, 1.0) * 0.5,
                )
            } else {
                let d = (yf - shore) / (hf - shore);
                let wave = (noise(yf * 0.35 + 3.0, 3) - 0.5) * (4.0 + 26.0 * d) * unit / 900.0
                    + (noise(x as f32 / unit * 30.0, 4) - 0.5) * 9.0 * d;
                let sx = (x as f32 + wave).clamp(0.0, wf - 1.0) as usize;
                let c = col(sx, (shore - (yf - shore) * 1.75 - 1.0).max(0.0));
                mix(
                    mix(c, hex(0x12225a), 0.38 + 0.38 * d),
                    hex(0x8d90c8),
                    (1.0 - d * 9.0).clamp(0.0, 1.0) * 0.45,
                )
            };
            let (dx, dy) = (x as f32 / wf - 0.5, yf / hf - 0.5);
            let v = 1.0 - 0.55 * (dx * dx + dy * dy);
            let n = (noise(x as f32 * 7.3 + yf * 3.1, 77) - 0.5) * 1.6; // against visible steps in the sky
            let q = |k: usize| (c[k] * v + n).clamp(0.0, 255.0) as u32;
            *p = 0xff00_0000 | q(0) << 16 | q(1) << 8 | q(2);
        }
    }
    px
}

#[cfg(test)]
mod tests {
    #[test]
    fn any_shape() {
        for (w, h) in [(160, 90), (54, 96), (1, 1), (7, 3)] {
            let p = super::dusk(w, h);
            assert!(p.len() == w * h && p.iter().all(|c| c >> 24 == 255));
        }
    }
}
