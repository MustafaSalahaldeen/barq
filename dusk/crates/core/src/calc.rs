//! The calculator of the search field: "12*(3+4)/2", "2^10", "15% * 80".

pub fn eval(s: &str) -> Option<f64> {
    let t: Vec<char> = s
        .chars()
        .filter(|c| !c.is_whitespace())
        .map(western)
        .collect();
    if !t.iter().any(|c| "+-*/^%×÷".contains(*c))
        || !t.iter().any(char::is_ascii_digit)
        || t.len() > 200
    {
        return None;
    }
    let mut p = P { t, i: 0, deep: 0 };
    let v = p.sum()?;
    (p.i == p.t.len() && v.is_finite()).then_some(v)
}

/// ٣ and ۳ are 3.
pub fn western(c: char) -> char {
    match c {
        '٠'..='٩' => (b'0' + (c as u32 - '٠' as u32) as u8) as char,
        '۰'..='۹' => (b'0' + (c as u32 - '۰' as u32) as u8) as char,
        '٫' => '.',
        c => c,
    }
}

struct P {
    t: Vec<char>,
    i: usize,
    deep: u32,
}
impl P {
    fn take(&mut self, set: &str) -> Option<char> {
        let c = *self.t.get(self.i)?;
        set.contains(c).then(|| {
            self.i += 1;
            c
        })
    }
    fn sum(&mut self) -> Option<f64> {
        let mut v = self.product()?;
        while let Some(c) = self.take("+-") {
            let b = self.product()?;
            v = if c == '+' { v + b } else { v - b };
        }
        Some(v)
    }
    fn product(&mut self) -> Option<f64> {
        let mut v = self.power()?;
        while let Some(c) = self.take("*/×÷") {
            let b = self.power()?;
            v = if matches!(c, '*' | '×') {
                v * b
            } else {
                v / b
            };
        }
        Some(v)
    }
    fn power(&mut self) -> Option<f64> {
        let sign = if self.take("-").is_some() { -1.0 } else { 1.0 };
        let mut v = self.atom()?;
        while self.take("%").is_some() {
            v /= 100.0;
        }
        if self.take("^").is_some() {
            self.deep += 1;
            if self.deep > 50 {
                return None;
            }
            v = v.powf(self.power()?);
        }
        Some(sign * v)
    }
    fn atom(&mut self) -> Option<f64> {
        if self.take("(").is_some() {
            self.deep += 1;
            if self.deep > 50 {
                return None;
            }
            let v = self.sum()?;
            self.take(")")?;
            return Some(v);
        }
        let from = self.i;
        while self
            .t
            .get(self.i)
            .is_some_and(|c| c.is_ascii_digit() || matches!(c, '.' | ','))
        {
            self.i += 1;
        }
        self.t[from..self.i]
            .iter()
            .filter(|c| **c != ',')
            .collect::<String>()
            .parse()
            .ok()
    }
}

pub fn show(v: f64) -> String {
    let s = format!("{v:.8}");
    let s = s.trim_end_matches('0').trim_end_matches('.');
    if s == "-0" { "0".into() } else { s.into() }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn sums() {
        for (s, v) in [
            ("1+2*3", 7.0),
            ("(1+2)*3", 9.0),
            ("2^3^2", 512.0),
            ("-2^2", -4.0),
            ("15% * 80", 12.0),
            ("1,000/8", 125.0),
            ("٣+٤", 7.0),
            ("2--3", 5.0),
        ] {
            assert_eq!(eval(s), Some(v), "{s}");
        }
        for s in ["", "5", "1+", "(1+2", "a+b", "1/0", "+", &"(".repeat(150)] {
            assert_eq!(eval(s), None, "{s}");
        }
        assert_eq!(show(0.1 + 0.2), "0.3");
    }
}
