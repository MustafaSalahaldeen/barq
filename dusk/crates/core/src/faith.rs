//! The day of a Muslim beside the prayer times: how long until iftar and imsak, and the adhkar of morning and evening.
//! Carried over from `src/day.cpp`, checks included.
use crate::dates::{Day, number};
use crate::prayer::left_text;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum What {
    Suhoor,
    /// Between imsak and Fajr.
    Imsak,
    Iftar,
}
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Fast {
    pub what: What,
    /// Minutes after midnight.
    pub at: i32,
    /// Seconds.
    pub left: i32,
    pub part: f32,
}
/// `sec` after midnight; Fajr today and tomorrow, Maghrib, and how many minutes imsak is before Fajr; whether today and
/// tomorrow are days of fasting.
pub fn fast_at(sec: i32, fajr: [i32; 2], maghrib: i32, imsak: i32, fasting: [bool; 2]) -> Option<Fast> {
    let (end, f, m) = ((fajr[0] - imsak) * 60, fajr[0] * 60, maghrib * 60);
    let part = |from: i32, to: i32| ((sec - from) as f32 / (to - from).max(1) as f32).clamp(0.0, 1.0);
    let (what, at, left, part) = if sec >= m {
        let end = 86400 + (fajr[1] - imsak) * 60;
        (What::Suhoor, fajr[1] - imsak, end - sec, part(m, end))
    } else if sec < end {
        (What::Suhoor, fajr[0] - imsak, end - sec, part(m - 86400, end))
    } else if sec < f {
        (What::Imsak, fajr[0], f - sec, 1.0)
    } else {
        (What::Iftar, maghrib, m - sec, part(f, m))
    };
    fasting[(sec >= m) as usize].then_some(Fast { what, at, left, part })
}
/// "Iftar in 2 h 05 min"; the last ten minutes are counted in seconds.
pub fn words(f: &Fast, ar: bool) -> String {
    let (en, a) = match f.what {
        What::Suhoor => ("Suhoor ends in", "الإمساك بعد"),
        What::Imsak => ("Imsak, Fajr in", "إمساك، الفجر بعد"),
        What::Iftar => ("Iftar in", "الإفطار بعد"),
    };
    format!("{} {}", if ar { a } else { en }, left(f.left, ar))
}
pub fn left(sec: i32, ar: bool) -> String {
    if sec < 600 { format!("{:02}:{:02}", sec.max(0) / 60, sec.max(0) % 60) } else { left_text(sec, ar) }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Part {
    Morning = 1,
    Evening = 2,
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Zikr {
    /// How often.
    pub n: u32,
    pub text: &'static str,
    /// Only the name of the verses is written here: they are to be read.
    pub read: bool,
}
/// Only short ones that everybody knows. Of the Quran only the name of the verses is here, not the words.
/// 1: morning, 2: evening, 3: both; how often; the words.
const ALL: &[(u8, u32, &str)] = &[
    (3, 1, "آية الكرسي"),
    (3, 3, "سورة الإخلاص، وسورة الفلق، وسورة الناس"),
    (1, 1, "أصبحنا وأصبح الملك لله، والحمد لله، لا إله إلا الله وحده لا شريك له، له الملك وله الحمد، وهو على كل شيء قدير"),
    (2, 1, "أمسينا وأمسى الملك لله، والحمد لله، لا إله إلا الله وحده لا شريك له، له الملك وله الحمد، وهو على كل شيء قدير"),
    (1, 1, "اللهم بك أصبحنا، وبك أمسينا، وبك نحيا، وبك نموت، وإليك النشور"),
    (2, 1, "اللهم بك أمسينا، وبك أصبحنا، وبك نحيا، وبك نموت، وإليك المصير"),
    (
        3,
        1,
        "اللهم أنت ربي لا إله إلا أنت، خلقتني وأنا عبدك، وأنا على عهدك ووعدك ما استطعت، أعوذ بك من شر ما صنعت، أبوء لك بنعمتك عليّ، وأبوء بذنبي، فاغفر لي فإنه لا يغفر الذنوب إلا أنت",
    ),
    (3, 3, "بسم الله الذي لا يضر مع اسمه شيء في الأرض ولا في السماء، وهو السميع العليم"),
    (3, 3, "رضيت بالله ربًّا، وبالإسلام دينًا، وبمحمد ﷺ نبيًّا"),
    (2, 3, "أعوذ بكلمات الله التامات من شر ما خلق"),
    (3, 7, "حسبي الله لا إله إلا هو، عليه توكلت، وهو رب العرش العظيم"),
    (3, 1, "يا حي يا قيوم برحمتك أستغيث، أصلح لي شأني كله، ولا تكلني إلى نفسي طرفة عين"),
    (1, 3, "سبحان الله وبحمده، عدد خلقه، ورضا نفسه، وزنة عرشه، ومداد كلماته"),
    (3, 100, "سبحان الله وبحمده"),
];
pub fn adhkar(p: Part) -> Vec<Zikr> {
    ALL.iter().enumerate().filter(|(_, z)| z.0 & p as u8 != 0).map(|(i, z)| Zikr { n: z.1, text: z.2, read: i < 2 }).collect()
}
/// Whose time it is: some minutes after Fajr until Dhuhr, some minutes after Asr until Isha.
pub fn part_at(min: i32, m: &[i32; 6], after_fajr: i32, after_asr: i32) -> Option<Part> {
    if min >= m[0] + after_fajr && min < m[2] { Some(Part::Morning) } else { (min >= m[3] + after_asr && min < m[5]).then_some(Part::Evening) }
}
/// The one that suits this hour when somebody asks for it outside of its time.
pub fn nearest(min: i32, m: Option<&[i32; 6]>) -> Part {
    let (from, to) = m.map_or((4 * 60, 15 * 60), |m| (m[0], m[3]));
    if min >= from && min < to { Part::Morning } else { Part::Evening }
}

/// How far somebody is, kept so that a restart goes on where it was.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Place {
    pub i: usize,
    /// How often this one was said already.
    pub n: u32,
    pub done: bool,
}
impl Place {
    /// Once more. True: that was the last of all.
    pub fn step(&mut self, v: &[Zikr]) -> bool {
        let Some(z) = v.get(self.i) else { return false };
        if self.done {
            return false;
        }
        self.n += 1;
        if self.n < z.n {
            return false;
        }
        self.n = 0;
        if self.i + 1 < v.len() {
            self.i += 1;
            return false;
        }
        self.done = true;
        true
    }
    /// To the next or the one before; past the last one it is done.
    pub fn go(&mut self, by: i32, v: &[Zikr]) {
        if by > 0 && self.i + 1 >= v.len() {
            (self.n, self.done) = (0, true);
        } else {
            (self.i, self.n) = (self.i.saturating_add_signed(by as isize).min(v.len().saturating_sub(1)), 0);
        }
    }
}
/// "20860 3 1 0" for the morning and the same for the evening.
pub fn to_text(day: Day, p: &[Place; 2]) -> String {
    p.iter().map(|p| format!("{} {} {} {}\n", number(day), p.i, p.n, p.done as u8)).collect()
}
/// What is from another day begins anew.
pub fn from_text(s: &str, day: Day) -> [Place; 2] {
    let mut out = [Place::default(); 2];
    for ((l, o), p) in s.lines().zip(&mut out).zip([Part::Morning, Part::Evening]) {
        let v: Vec<i64> = l.split(' ').filter_map(|x| x.parse().ok()).collect();
        let all = adhkar(p);
        if let [d, i, n, done] = v[..]
            && d == number(day)
            && let Some((i, z)) = usize::try_from(i).ok().and_then(|i| Some((i, all.get(i)?)))
        {
            *o = Place { i, n: n.clamp(0, z.n as i64 - 1) as u32, done: done == 1 };
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;
    const M: [i32; 6] = [300, 390, 720, 930, 1080, 1170];
    #[test]
    fn counts_to_iftar_and_imsak() {
        // Fajr 5:00 (tomorrow 4:59), Maghrib 18:00, imsak ten minutes before
        let f = |min: i32, a, b| fast_at(min * 60, [300, 299], 1080, 10, [a, b]);
        let is = |x: Option<Fast>| x.map(|x| (x.what, x.at, x.left));
        assert_eq!(is(f(600, true, true)), Some((What::Iftar, 1080, 480 * 60)));
        assert_eq!(is(f(120, true, true)), Some((What::Suhoor, 290, 170 * 60)));
        assert_eq!(is(f(295, true, true)), Some((What::Imsak, 300, 300)));
        assert_eq!(is(f(1200, true, true)), Some((What::Suhoor, 289, (1440 - 1200 + 289) * 60)));
        // The evening before the first day, and the last one.
        assert_eq!(f(600, false, true), None);
        assert_eq!(f(1200, false, true).map(|x| x.what), Some(What::Suhoor));
        assert_eq!(f(1200, true, false), None);
        assert_eq!(f(1079, true, false).map(|x| x.what), Some(What::Iftar));
        for s in 0..86400 {
            let q = fast_at(s, [300, 299], 1080, 10, [true; 2]).unwrap();
            assert!(q.left > 0 && (0.0..=1.0).contains(&q.part));
        }
    }
    #[test]
    fn says_it() {
        let f = |left| Fast { what: What::Iftar, at: 1080, left, part: 0.5 };
        assert_eq!(words(&f(7500), false), "Iftar in 2 h 05 min");
        assert_eq!(words(&f(581), false), "Iftar in 09:41");
        assert_eq!(words(&f(600), true), "الإفطار بعد 10 د");
    }
    #[test]
    fn the_time_of_the_adhkar() {
        let p = |min| part_at(min, &M, 20, 20);
        assert_eq!([310, 720, 940, 1170, 60].map(p), [None; 5]);
        assert_eq!([320, 719].map(p), [Some(Part::Morning); 2]);
        assert_eq!(p(950), Some(Part::Evening));
        assert_eq!([60, 300, 929, 930, 1300].map(|m| nearest(m, Some(&M)) == Part::Morning), [false, true, true, false, false]);
    }
    #[test]
    fn counting_ends_after_as_many_as_there_are() {
        for p in [Part::Morning, Part::Evening] {
            let v = adhkar(p);
            let (all, mut at, mut clicks) = (v.iter().map(|z| z.n).sum::<u32>(), Place::default(), 1);
            while !at.step(&v) {
                clicks += 1;
                assert!(clicks < 999);
            }
            assert!(at.done && clicks == all && v.len() == 11 && v[0].read && v[1].read && !v[2].read);
            assert!(!at.step(&v));
        }
    }
    #[test]
    fn steps_over_and_back() {
        let v = adhkar(Part::Morning);
        let mut p = Place { i: 1, n: 2, done: false };
        p.go(-1, &v);
        p.go(-1, &v);
        assert_eq!(p, Place::default());
        (0..11).for_each(|_| p.go(1, &v));
        assert_eq!((p.i, p.done), (10, true));
    }
    #[test]
    fn goes_on_where_it_was_but_only_on_the_same_day() {
        let (d, p) = (Day::new(2027, 2, 8), [Place { i: 5, n: 1, done: false }, Place { i: 10, n: 0, done: true }]);
        let s = to_text(d, &p);
        assert_eq!(from_text(&s, d), p);
        assert_eq!(from_text(&s, d.plus(1)), [Place::default(); 2]);
        assert_eq!(from_text(&format!("{0} 99 0 0\n{0} -1 0 0", number(d)), d), [Place::default(); 2]);
        assert_eq!(from_text(&format!("{0} 2 99 0\nx", number(d)), d)[0], Place { i: 2, n: 0, done: false });
    }
}
