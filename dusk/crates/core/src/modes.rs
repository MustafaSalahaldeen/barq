//! Modes: work, study, play and one's own. Everything a mode can change is one key with one text. What it was before the
//! first mode is kept in the settings, so the way back is still there after a restart.
use crate::config::{ModeSet, Modes};
use crate::geom::PxRect;
use crate::search::normal;
use std::collections::BTreeMap;

pub type Bits = BTreeMap<String, String>;

/// What has to be changed now. `was` learns what there was before, and forgets what this mode no longer touches.
/// What `now` does not know cannot be brought back, so it is not changed either.
pub fn plan(want: &Bits, was: &mut Bits, now: impl Fn(&str) -> Option<String>) -> Bits {
    let mut out = Bits::new();
    let mut keep = Bits::new();
    for (k, v) in want {
        let Some(n) = now(k) else { continue };
        keep.insert(k.clone(), was.get(k).cloned().unwrap_or_else(|| n.clone()));
        if n != *v {
            out.insert(k.clone(), v.clone());
        }
    }
    for (k, v) in std::mem::replace(was, keep) {
        if !was.contains_key(&k) {
            out.insert(k, v);
        }
    }
    out
}
/// What a mode asks for, on this sound device and these displays.
pub fn wants(m: &ModeSet, sound: Option<&str>, screens: &[String]) -> Bits {
    let mut b = Bits::new();
    if m.quiet {
        b.insert("quiet".into(), "1".into());
    }
    if !m.look.is_empty() {
        b.insert("look".into(), m.look.clone());
    }
    if let Some(s) = sound.filter(|_| m.volume >= 0) {
        b.insert(format!("vol:{s}"), format!("{:.2}", m.volume.min(100) as f32 / 100.0));
    }
    if !m.wall.is_empty() {
        b.extend(screens.iter().map(|s| (format!("wall:{s}"), m.wall.clone())));
    }
    b
}
pub fn name(m: &ModeSet, ar: bool) -> String {
    if !m.name.trim().is_empty() {
        return m.name.trim().into();
    }
    let (e, a) = match m.id.as_str() {
        "work" => ("Work", "عمل"),
        "study" => ("Study", "دراسة"),
        "play" => ("Play", "لعب"),
        _ => ("My mode", "وضعي"),
    };
    if ar { a } else { e }.into()
}
/// "work mode", "study", "وضع الدراسة": which one is meant.
pub fn find(q: &str, m: &Modes) -> Option<usize> {
    let q = normal(q.trim());
    let bare = |s: &str| s.strip_prefix("ال").unwrap_or(s).to_string();
    let cut = ["mode ", "وضع "].iter().find_map(|p| q.strip_prefix(*p)).or(q.strip_suffix(" mode")).unwrap_or(&q).trim().to_string();
    if cut.is_empty() {
        return None;
    }
    m.list.iter().position(|x| [name(x, false), name(x, true)].iter().any(|n| bare(&normal(n)) == bare(&cut)))
}
pub fn add(m: &mut Modes) -> usize {
    let id = (1..).map(|n| format!("own{n}")).find(|i| !m.list.iter().any(|x| x.id == *i)).unwrap_or_default();
    m.list.push(ModeSet { id, icon: "star".into(), ..Default::default() });
    m.list.len() - 1
}

/// Where a window stands, in thousandths of the free area of its display, so that it fits another resolution too.
pub fn share(r: PxRect, work: PxRect) -> [i32; 4] {
    let f = |v: i32, of: i32| (v as f64 * 1000.0 / of.max(1) as f64).round() as i32;
    [f(r.x - work.x, work.w), f(r.y - work.y, work.h), f(r.w, work.w), f(r.h, work.h)]
}
pub fn unshare(s: [i32; 4], work: PxRect) -> PxRect {
    let f = |v: i32, of: i32| (v.clamp(-1000, 2000) as f64 * of as f64 / 1000.0).round() as i32;
    PxRect::new(work.x + f(s[0], work.w), work.y + f(s[1], work.h), f(s[2], work.w).max(120), f(s[3], work.h).max(60))
}

#[cfg(test)]
mod tests {
    use super::*;
    fn b(v: &[(&str, &str)]) -> Bits {
        v.iter().map(|(a, b)| (a.to_string(), b.to_string())).collect()
    }
    #[test]
    fn there_and_back() {
        let first = b(&[("a", "1"), ("b", "x"), ("c", "")]);
        let (mut pc, mut was) = (first.clone(), Bits::new());
        let mut go = |want: &[(&str, &str)], was: &mut Bits| {
            let todo = plan(&b(want), was, |k| pc.get(k).cloned());
            pc.extend(todo);
            pc.clone()
        };
        let p = go(&[("a", "2"), ("c", "k=v"), ("unknown", "9")], &mut was);
        assert_eq!((p["a"].as_str(), p["b"].as_str(), p.contains_key("unknown")), ("2", "x", false));
        assert_eq!(was, b(&[("a", "1"), ("c", "")]));
        // From one right to the next: what only the first had changed goes back.
        let p = go(&[("a", "3"), ("b", "y")], &mut was);
        assert_eq!((p["a"].as_str(), p["b"].as_str(), p["c"].as_str()), ("3", "y", ""));
        assert_eq!(was, b(&[("a", "1"), ("b", "x")]));
        go(&[("a", "3"), ("b", "y")], &mut was); // twice the same
        assert_eq!((go(&[], &mut was), was.is_empty()), (first, true));
    }
    #[test]
    fn what_it_asks_for() {
        let m = ModeSet { id: "x".into(), wall: "c:\\a.png".into(), volume: 40, quiet: true, look: "light".into(), ..Default::default() };
        let w = wants(&m, Some("S"), &["1".into(), "2".into()]);
        assert_eq!(w, b(&[("quiet", "1"), ("look", "light"), ("vol:S", "0.40"), ("wall:1", "c:\\a.png"), ("wall:2", "c:\\a.png")]));
        assert_eq!(wants(&m, None, &[]), b(&[("quiet", "1"), ("look", "light")]));
        assert!(wants(&ModeSet::default(), Some("S"), &["1".into()]).is_empty());
    }
    #[test]
    fn by_name() {
        let mut m = Modes::default();
        let i = add(&mut m);
        m.list[i].name = "Video edit".into();
        for (q, n) in [("work mode", 0), ("mode study", 1), ("Play", 2), ("وضع الدراسة", 1), ("عمل", 0), ("video edit mode", 3)] {
            assert_eq!(find(q, &m), Some(n), "{q}");
        }
        assert_eq!((find("mode", &m), find("", &m), find("workshop", &m)), (None, None, None));
        let n = add(&mut m);
        assert_eq!((n, m.list[3].id.as_str(), m.list[4].id.as_str()), (4, "own1", "own2"));
    }
    #[test]
    fn places() {
        let (a, b) = (PxRect::new(-1080, -200, 1080, 1880), PxRect::new(0, 64, 2560, 1376));
        let r = PxRect::new(-1080, 740, 1080, 940);
        assert_eq!(unshare(share(r, a), a), r);
        assert_eq!(unshare(share(r, a), b), PxRect::new(0, 752, 2560, 688));
    }
}
