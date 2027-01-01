//! Numbers as people read them.

pub fn size(bytes: u64) -> String {
    let b = bytes as f64;
    const K: f64 = 1024.0;
    match b {
        ..1024.0 => format!("{bytes} B"),
        ..1048576.0 => format!("{:.0} KB", b / K),
        ..1073741824.0 => unit(b / K / K, "MB"),
        ..1099511627776.0 => unit(b / K / K / K, "GB"),
        _ => format!("{:.2} TB", b / K / K / K / K),
    }
}
fn unit(v: f64, u: &str) -> String {
    if v < 100.0 { format!("{v:.1} {u}") } else { format!("{v:.0} {u}") }
}

/// Network speed in bits, as adapters are sold.
pub fn bits(bytes_per_second: f64) -> String {
    let m = bytes_per_second * 8.0 / 1e6;
    if m >= 1000.0 {
        format!("{:.1} Gbps", m / 1000.0)
    } else if m >= 0.05 {
        format!("{m:.1} Mbps")
    } else if bytes_per_second * 8.0 >= 1000.0 {
        format!("{:.0} Kbps", bytes_per_second * 8.0 / 1000.0)
    } else {
        "0 Mbps".into()
    }
}
pub fn rate(bytes_per_second: f64) -> String {
    format!("{:.1} MB/s", bytes_per_second / 1048576.0)
}
pub fn thousands(n: u64) -> String {
    let s = n.to_string();
    let mut o = String::new();
    for (i, c) in s.chars().enumerate() {
        if i > 0 && (s.len() - i).is_multiple_of(3) {
            o.push(',');
        }
        o.push(c);
    }
    o
}
/// "04:26:13", with days where there are any.
pub fn duration(sec: u64) -> String {
    let (d, h, m, s) = (sec / 86400, sec / 3600 % 24, sec / 60 % 60, sec % 60);
    if d > 0 { format!("{d}:{h:02}:{m:02}:{s:02}") } else { format!("{h:02}:{m:02}:{s:02}") }
}
/// "%USERPROFILE%\\x" as people write it. What is not known stays as it is.
pub fn expand(s: &str) -> String {
    let (mut out, mut rest) = (String::new(), s);
    while let Some(a) = rest.find('%') {
        let Some(n) = rest[a + 1..].find('%') else { break };
        let name = &rest[a + 1..a + 1 + n];
        match std::env::var(name) {
            Ok(v) if !name.is_empty() => {
                out += &rest[..a];
                out += &v;
                rest = &rest[a + n + 2..];
            }
            _ => {
                out += &rest[..a + 1];
                rest = &rest[a + 1..];
            }
        }
    }
    out + rest
}
/// The first letter that has a direction decides.
pub fn is_rtl(s: &str) -> bool {
    s.chars().find(|c| c.is_alphabetic()).is_some_and(|c| matches!(c as u32, 0x590..=0x8ff | 0xfb1d..=0xfdff | 0xfe70..=0xfeff))
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn variables() {
        let home = std::env::var("PATH").unwrap();
        assert_eq!(expand("a %PATH% 100% %no such% b"), format!("a {home} 100% %no such% b"));
    }
    #[test]
    fn readable() {
        assert_eq!(size(8_808_038), "8.4 MB");
        assert_eq!(size(49152), "48 KB");
        assert_eq!(size(953 * (1 << 30)), "953 GB");
        assert_eq!(bits(1_025_000.0), "8.2 Mbps");
        assert_eq!(bits(125e6), "1.0 Gbps");
        assert_eq!(thousands(1234567), "1,234,567");
        assert_eq!(duration(15973), "04:26:13");
        assert!(is_rtl("١ ملف report") && !is_rtl("report ملف"));
    }
}
