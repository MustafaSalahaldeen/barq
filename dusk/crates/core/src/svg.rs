//! Path data of SVG icons ("M5 12h14"), turned into lines and cubic curves only.

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Seg {
    Move(f32, f32),
    Line(f32, f32),
    Cubic([f32; 6]),
    Close,
}

struct Reader<'a> {
    s: &'a [u8],
    i: usize,
}
impl Reader<'_> {
    fn skip(&mut self) {
        while self.i < self.s.len() && matches!(self.s[self.i], b' ' | b',' | b'\n' | b'\r' | b'\t')
        {
            self.i += 1;
        }
    }
    fn command(&mut self) -> Option<u8> {
        self.skip();
        let c = *self.s.get(self.i)?;
        c.is_ascii_alphabetic().then(|| {
            self.i += 1;
            c
        })
    }
    fn num(&mut self) -> Option<f32> {
        self.skip();
        let from = self.i;
        let (mut dot, mut exp) = (false, false);
        while let Some(&c) = self.s.get(self.i) {
            let first = self.i == from || matches!(self.s[self.i - 1], b'e' | b'E');
            match c {
                b'0'..=b'9' => {}
                b'-' | b'+' if first => {}
                b'.' if !dot && !exp => dot = true,
                b'e' | b'E' if !exp && self.i > from => exp = true,
                _ => break,
            }
            self.i += 1;
        }
        std::str::from_utf8(&self.s[from..self.i])
            .ok()?
            .parse()
            .ok()
    }
    fn flag(&mut self) -> Option<bool> {
        self.skip(); // flags may be written without anything between them: "a1 1 0 011 1"
        let c = *self.s.get(self.i)?;
        self.i += 1;
        matches!(c, b'0' | b'1').then_some(c == b'1')
    }
}

/// What can be read before the first mistake, or all of it.
pub fn parse(d: &str) -> Vec<Seg> {
    let mut out = vec![];
    let _ = read(d, &mut out);
    out
}

fn read(d: &str, out: &mut Vec<Seg>) -> Option<()> {
    let mut r = Reader {
        s: d.as_bytes(),
        i: 0,
    };
    let (mut x, mut y, mut sx, mut sy) = (0f32, 0f32, 0f32, 0f32);
    let (mut cx, mut cy) = (0f32, 0f32); // the last control point, for S and T
    let (mut cmd, mut last) = (b'M', b' ');
    loop {
        if let Some(c) = r.command() {
            cmd = c;
        } else {
            r.skip();
            if r.i >= r.s.len() {
                return Some(());
            }
            cmd = match cmd {
                b'M' => b'L',
                b'm' => b'l',
                b'z' | b'Z' => return None,
                c => c,
            };
        }
        let rel = cmd.is_ascii_lowercase();
        let (ox, oy) = if rel { (x, y) } else { (0.0, 0.0) };
        let up = cmd.to_ascii_uppercase();
        match up {
            b'Z' => {
                out.push(Seg::Close);
                (x, y) = (sx, sy);
            }
            b'M' | b'L' => {
                (x, y) = (r.num()? + ox, r.num()? + oy);
                if up == b'M' {
                    (sx, sy) = (x, y);
                    out.push(Seg::Move(x, y));
                } else {
                    out.push(Seg::Line(x, y));
                }
            }
            b'H' => {
                x = r.num()? + ox;
                out.push(Seg::Line(x, y));
            }
            b'V' => {
                y = r.num()? + oy;
                out.push(Seg::Line(x, y));
            }
            b'C' | b'S' => {
                let (ax, ay) = if up == b'C' {
                    (r.num()? + ox, r.num()? + oy)
                } else if matches!(last, b'C' | b'S') {
                    (2.0 * x - cx, 2.0 * y - cy)
                } else {
                    (x, y)
                };
                let (bx, by) = (r.num()? + ox, r.num()? + oy);
                let (ex, ey) = (r.num()? + ox, r.num()? + oy);
                out.push(Seg::Cubic([ax, ay, bx, by, ex, ey]));
                (cx, cy, x, y) = (bx, by, ex, ey);
            }
            b'Q' | b'T' => {
                let (qx, qy) = if up == b'Q' {
                    (r.num()? + ox, r.num()? + oy)
                } else if matches!(last, b'Q' | b'T') {
                    (2.0 * x - cx, 2.0 * y - cy)
                } else {
                    (x, y)
                };
                let (ex, ey) = (r.num()? + ox, r.num()? + oy);
                let t = 2.0 / 3.0;
                out.push(Seg::Cubic([
                    x + t * (qx - x),
                    y + t * (qy - y),
                    ex + t * (qx - ex),
                    ey + t * (qy - ey),
                    ex,
                    ey,
                ]));
                (cx, cy, x, y) = (qx, qy, ex, ey);
            }
            b'A' => {
                let (rx, ry, turn) = (r.num()?, r.num()?, r.num()?);
                let (large, sweep) = (r.flag()?, r.flag()?);
                let (ex, ey) = (r.num()? + ox, r.num()? + oy);
                arc(out, (x, y), (ex, ey), rx, ry, turn, large, sweep);
                (x, y) = (ex, ey);
            }
            _ => return None,
        }
        last = up;
    }
}

// The way of the SVG standard (F.6.5), cut into pieces of at most a quarter turn.
fn arc(
    out: &mut Vec<Seg>,
    a: (f32, f32),
    b: (f32, f32),
    rx: f32,
    ry: f32,
    turn: f32,
    large: bool,
    sweep: bool,
) {
    let (mut rx, mut ry) = (rx.abs() as f64, ry.abs() as f64);
    if rx < 1e-6 || ry < 1e-6 || a == b {
        out.push(Seg::Line(b.0, b.1));
        return;
    }
    let (x1, y1, x2, y2) = (a.0 as f64, a.1 as f64, b.0 as f64, b.1 as f64);
    let (sp, cp) = (turn as f64).to_radians().sin_cos();
    let (dx, dy) = ((x1 - x2) / 2.0, (y1 - y2) / 2.0);
    let (px, py) = (cp * dx + sp * dy, -sp * dx + cp * dy);
    let l = px * px / (rx * rx) + py * py / (ry * ry);
    if l > 1.0 {
        rx *= l.sqrt();
        ry *= l.sqrt();
    }
    let den = rx * rx * py * py + ry * ry * px * px;
    let mut k = ((rx * rx * ry * ry - den) / den).max(0.0).sqrt();
    if large == sweep {
        k = -k;
    }
    let (qx, qy) = (k * rx * py / ry, -k * ry * px / rx);
    let (mx, my) = (
        cp * qx - sp * qy + (x1 + x2) / 2.0,
        sp * qx + cp * qy + (y1 + y2) / 2.0,
    );
    let from = ((py - qy) / ry).atan2((px - qx) / rx);
    let mut by = ((-py - qy) / ry).atan2((-px - qx) / rx) - from;
    let full = std::f64::consts::TAU;
    if sweep && by < 0.0 {
        by += full;
    } else if !sweep && by > 0.0 {
        by -= full;
    }
    let n = (by.abs() / (full / 4.0) - 1e-9).ceil().max(1.0);
    let step = by / n;
    let t = 4.0 / 3.0 * (step / 4.0).tan();
    let at = |u: f64, v: f64| {
        (
            (cp * rx * u - sp * ry * v + mx) as f32,
            (sp * rx * u + cp * ry * v + my) as f32,
        )
    };
    for i in 0..n as i32 {
        let (s0, c0) = (from + step * i as f64).sin_cos();
        let (s1, c1) = (from + step * (i + 1) as f64).sin_cos();
        let (p, q) = (at(c0 - t * s0, s0 + t * c0), at(c1 + t * s1, s1 - t * c1));
        let e = if i + 1 == n as i32 { b } else { at(c1, s1) };
        out.push(Seg::Cubic([p.0, p.1, q.0, q.1, e.0, e.1]));
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn reads_lines_and_repeats() {
        assert_eq!(
            parse("M5 12h14"),
            [Seg::Move(5.0, 12.0), Seg::Line(19.0, 12.0)]
        );
        assert_eq!(
            parse("m6 9 6 6 6-6"),
            [
                Seg::Move(6.0, 9.0),
                Seg::Line(12.0, 15.0),
                Seg::Line(18.0, 9.0)
            ]
        );
        assert_eq!(parse("M1.5.5L-1e1,2Z").len(), 3);
    }
    #[test]
    fn arcs_stay_on_the_circle() {
        for d in [
            "M22 12a10 10 0 1 1-20 0 10 10 0 0 1 20 0",
            "M22 12a10 10 0 11-20 0 10 10 0 01 20 0",
        ] {
            let v = parse(d);
            assert!(v.len() >= 5);
            for s in &v {
                if let Seg::Cubic(c) = s {
                    assert!(((c[4] - 12.0).hypot(c[5] - 12.0) - 10.0).abs() < 0.01);
                }
            }
        }
    }
    #[test]
    fn nonsense_does_not_hang_or_panic() {
        for d in [
            "", "M", "M 1", "Z 5", "M1 1 K 3", "A1 1", "M0 0 a", "é", "M--1",
        ] {
            parse(d);
        }
    }
}
