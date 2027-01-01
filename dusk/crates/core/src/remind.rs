//! Reminders in plain words, in English and Arabic: "remind me in an hour to call", "ذكرني بكرا الساعة 5 اجتماع".
//! The reading is Barq's, and so are the sentences it is checked with.
use crate::dates::{self, Day, Now};

/// Seconds of the clock on the wall since 1970: summer time does not move a reminder.
pub type Sec = i64;
pub const DAY: Sec = 86400;

pub fn sec_of(n: Now) -> Sec {
    dates::number(n.day) * DAY + n.sec as Sec
}
pub fn now_of(s: Sec) -> Now {
    Now { day: dates::from_number(s.div_euclid(DAY)), sec: s.rem_euclid(DAY) as i32 }
}
fn weekday(s: Sec) -> i64 {
    (s.div_euclid(DAY) + 4).rem_euclid(7)
}

// ---------------------------------------------------------------- words
#[derive(Clone, Debug)]
struct Tok {
    raw: String,
    n: String,
    used: bool,
}
/// Letters people write in different ways count as the same.
fn plain(s: &str) -> String {
    let s: String = crate::search::normal(s).chars().filter(|c| !matches!(*c as u32, 0x621 | 0x200e | 0x200f)).collect();
    s.trim_end_matches(['.', ',', '،', '!', '?', '؟', ':', ';', '؛']).to_string()
}
fn toks(s: &str) -> Vec<Tok> {
    s.split_whitespace().map(|w| Tok { raw: w.into(), n: plain(w), used: false }).filter(|t| !t.n.is_empty()).collect()
}
/// One of a list with spaces between them.
pub(crate) fn among(n: &str, words: &str) -> bool {
    !n.is_empty() && words.split(' ').any(|w| w == n)
}
pub(crate) fn digit(s: &str) -> bool {
    s.starts_with(|c: char| c.is_ascii_digit())
}
pub(crate) fn words_of(s: &str) -> Vec<String> {
    toks(s).into_iter().map(|t| t.n).collect()
}
const NUMBERS: [(f64, &str); 17] = [
    (1.0, "one واحد واحده وحده"),
    (2.0, "two اثنين اتنين ثنتين تنتين ثنين"),
    (3.0, "three ثلاث ثلاثه تلات تلاته تلت"),
    (4.0, "four اربع اربعه"),
    (5.0, "five خمس خمسه"),
    (6.0, "six ست سته"),
    (7.0, "seven سبع سبعه"),
    (8.0, "eight ثمان ثمانيه ثماني تمن تمنيه تمانيه تمان"),
    (9.0, "nine تسع تسعه"),
    (10.0, "ten عشر عشره"),
    (11.0, "eleven احدعش حدعش احداشر"),
    (12.0, "twelve اثنعش اطنعش طنعش تنعش"),
    (15.0, "fifteen خمسطعش خمستاشر"),
    (20.0, "twenty عشرين"),
    (30.0, "thirty ثلاثين تلاتين"),
    (40.0, "forty اربعين"),
    (50.0, "fifty خمسين"),
];
pub(crate) fn number(n: &str) -> Option<f64> {
    if digit(n) {
        return if n.bytes().all(|c| c.is_ascii_digit() || c == b'.') { n.parse().ok() } else { None };
    }
    NUMBERS.iter().find(|w| among(n, w.1)).map(|w| w.0)
}
fn part(n: &str) -> Option<f64> {
    match n {
        "half" | "نص" | "نصف" => Some(0.5),
        "quarter" | "ربع" => Some(0.25),
        "third" | "ثلث" | "تلت" => Some(1.0 / 3.0),
        _ => None,
    }
}
#[derive(Clone, Copy, Default)]
struct Unit {
    sec: f64,
    days: i64,
    months: i32,
    many: bool,
    /// What half of it is half of: two hours and a half are two and a half hours.
    one: f64,
}
fn unit(n: &str, after_number: bool) -> Option<Unit> {
    let sec = |sec: f64, many: bool| Some(Unit { sec, many, one: sec, ..Default::default() });
    let days = |days: i64| Some(Unit { days, ..Default::default() });
    let months = |months: i32| Some(Unit { months, ..Default::default() });
    match n {
        "second" | "sec" | "ثانيه" => sec(1.0, false),
        "seconds" | "secs" | "ثواني" => sec(1.0, true),
        "minute" | "min" | "دقيقه" => sec(60.0, false),
        "minutes" | "mins" | "دقايق" => sec(60.0, true),
        "دقيقتين" => Some(Unit { sec: 120.0, one: 60.0, ..Default::default() }),
        "hour" | "hr" | "ساعه" => sec(3600.0, false),
        "hours" | "hrs" | "ساعات" => sec(3600.0, true),
        "ساعتين" => Some(Unit { sec: 7200.0, one: 3600.0, ..Default::default() }),
        "day" | "days" | "يوم" | "ايام" => days(1),
        "يومين" => days(2),
        "week" | "weeks" | "اسبوع" | "اسابيع" => days(7),
        "اسبوعين" => days(14),
        "month" | "months" | "شهر" | "اشهر" | "شهور" => months(1),
        "شهرين" => months(2),
        "s" | "ث" if after_number => sec(1.0, false),
        "m" | "د" if after_number => sec(60.0, false),
        "h" | "س" if after_number => sec(3600.0, false),
        "d" if after_number => days(1),
        "w" if after_number => days(7),
        _ => None,
    }
}
#[derive(Clone, Copy, Default)]
struct Span {
    sec: f64,
    days: i64,
    months: i32,
    any: bool,
    last: f64,
}
impl Span {
    fn add(&mut self, n: f64, u: Unit) {
        self.sec += n * u.sec;
        self.days += (n * u.days as f64) as i64;
        self.months += (n * u.months as f64) as i32;
        self.any = true;
        self.last = u.one;
    }
}
fn word(t: &[Tok], k: usize) -> &str {
    t.get(k).filter(|t| !t.used).map_or("", |t| &t.n)
}
/// "10m", "1h30m"
fn glued(n: &str, s: &mut Span) -> Option<()> {
    let mut rest = n;
    while !rest.is_empty() {
        let a = rest.find(|c: char| !c.is_ascii_digit() && c != '.')?;
        let b = rest[a..].find(|c: char| c.is_ascii_digit()).map_or(rest.len(), |b| a + b);
        s.add(rest[..a].parse().ok()?, unit(&rest[a..b], true)?);
        rest = &rest[b..];
    }
    Some(())
}
/// "2 hours and 15 minutes", "half an hour", "ساعة ونص", "ساعتين وعشر دقايق", from word `i` on; and where it ends.
fn span(t: &[Tok], i: usize) -> Option<(Span, usize)> {
    let (mut j, mut s) = (i, Span::default());
    loop {
        let mut k = j;
        let mut n = word(t, k);
        let mut and = false;
        if n.is_empty() {
            break;
        }
        if s.any {
            if n == "and" || n == "و" {
                k += 1;
                n = word(t, k);
                and = true;
            } else if let Some(x) = n.strip_prefix('و').filter(|x| part(x).is_some() || number(x).is_some() || unit(x, false).is_some()) {
                n = x;
                and = true;
            } else if n == "الا"
                && s.last > 0.0
                && let Some(f) = part(word(t, k + 1))
            {
                s.sec -= s.last * f;
                j = k + 2;
                continue;
            }
        }
        if (n == "a" || n == "an") && (part(word(t, k + 1)).is_some() || unit(word(t, k + 1), false).is_some()) {
            k += 1;
            n = word(t, k);
        }
        if let Some(f) = part(n) {
            // Half an hour, or an hour and a half.
            let mut q = k + 1;
            while ["a", "an", "of"].contains(&word(t, q)) {
                q += 1;
            }
            match unit(word(t, q), false) {
                Some(u) if u.many && n == "تلت" => {
                    s.add(3.0, u); // three hours, not a third of one
                    j = q + 1;
                    continue;
                }
                Some(u) if u.sec > 0.0 => {
                    s.add(f, u);
                    j = q + 1;
                    continue;
                }
                _ if and && s.last > 0.0 => {
                    s.sec += f * s.last;
                    j = k + 1;
                    continue;
                }
                _ => {}
            }
        }
        if (!s.any || and)
            && let Some(u) = unit(n, false)
        {
            s.add(1.0, u);
            j = k + 1;
            continue;
        }
        if let Some(mut v) = number(n) {
            let mut q = k + 1;
            let x = word(t, q);
            if let Some(y) = x.strip_prefix('و').and_then(number).filter(|y| v < 10.0 && *y >= 20.0) {
                v += y; // خمسة وعشرين
                q += 1;
            } else if let Some(y) = number(x).filter(|y| v >= 20.0 && !digit(n) && (1.0..10.0).contains(y)) {
                v += y; // twenty five
                q += 1;
            }
            if let Some(u) = unit(word(t, q), true) {
                s.add(v, u);
                j = q + 1;
                continue;
            }
            break;
        }
        if digit(n) {
            let was = s;
            if glued(n, &mut s).is_some() {
                j = k + 1;
                continue;
            }
            s = was;
        }
        break;
    }
    (s.any && (s.sec >= 1.0 || s.days > 0 || s.months > 0)).then_some((s, j))
}
fn prayer(n: &str) -> Option<usize> {
    const L: [&str; 6] = ["fajr الفجر", "", "dhuhr zuhr duhr zohr الظهر", "asr العصر", "maghrib magrib المغرب", "isha العشا"];
    L.iter().position(|l| among(n, l))
}
#[derive(Clone, Copy, PartialEq, Debug)]
enum Half {
    Am,
    Pm,
    Night,
}
/// A part of the day, and the minute that is meant when no hour is given.
fn part_of(n: &str, m: &[i32; 6]) -> Option<(Half, i32)> {
    if let Some(p) = prayer(n) {
        return Some((if p == 0 { Half::Am } else { Half::Pm }, m[p]));
    }
    Some(match n {
        "morning" | "الصبح" | "الصباح" | "صباحا" | "عالصبح" => (Half::Am, 540),
        "noon" | "ظهرا" => (Half::Pm, 720),
        "afternoon" => (Half::Pm, 900),
        "evening" | "المسا" | "مسا" => (Half::Pm, 1140),
        "night" | "بالليل" | "الليل" | "ليلا" => (Half::Night, 1260),
        "midnight" => (Half::Night, 1440),
        _ => return None,
    })
}
/// `led`: a word before it says that a day is meant.
fn weekday_of(n: &str, led: bool) -> Option<i64> {
    const L: [&str; 7] =
        ["sunday الاحد", "monday الاثنين الاتنين التنين", "tuesday الثلاثا التلاتا التلات", "wednesday الاربعا", "thursday الخميس", "friday الجمعه", "saturday السبت"];
    const SHORT: [&str; 7] = ["sun", "mon", "tue", "wed", "thu", "fri", "sat"];
    (0..7).find(|i| among(n, L[*i]) || (led && !n.is_empty() && (n == SHORT[*i] || among(&format!("ال{n}"), L[*i])))).map(|i| i as i64)
}
fn month_of(n: &str) -> Option<i32> {
    const L: [&str; 12] = [
        "january jan يناير",
        "february feb شباط فبراير",
        "march mar اذار مارس",
        "april apr نيسان ابريل",
        "may ايار مايو",
        "june jun حزيران يونيو",
        "july jul تموز يوليو",
        "august aug اب اغسطس",
        "september sep sept ايلول سبتمبر",
        "october oct اكتوبر",
        "november nov نوفمبر",
        "december dec ديسمبر",
    ];
    L.iter().position(|l| among(n, l)).map(|i| i as i32 + 1)
}
/// 5/6/2027, 5-6-2027, 2027-6-5
pub fn date(s: &str) -> Option<Day> {
    let by = s.chars().find(|c| matches!(c, '/' | '-' | '.'))?;
    let v: Vec<i32> = s.trim().split(by).map(|x| x.parse().ok()).collect::<Option<_>>()?;
    let [mut d, m, mut y] = v[..] else { return None };
    if d > 31 {
        std::mem::swap(&mut d, &mut y);
    }
    if y < 100 {
        y += 2000;
    }
    ((1970..=2200).contains(&y) && (1..=12).contains(&m) && d >= 1 && d <= Day::new(y, m, 1).month_length()).then(|| Day::new(y, m, d))
}
#[derive(Clone, Copy)]
struct Clock {
    h: i64,
    m: i64,
    hint: Option<Half>,
    /// Written with 24 hours.
    sure: bool,
    colon: bool,
}
fn clock(n: &str) -> Option<Clock> {
    let (mut n, mut hint) = (n, None);
    if digit(n) {
        for (e, k) in [("a.m", Half::Am), ("p.m", Half::Pm), ("am", Half::Am), ("pm", Half::Pm), ("ص", Half::Am), ("م", Half::Pm)] {
            if let Some(x) = n.strip_suffix(e) {
                (n, hint) = (x, Some(k));
                break;
            }
        }
    }
    let mut c = Clock { h: 0, m: 0, hint, sure: false, colon: false };
    if let Some((h, m)) = n.split_once(':') {
        let (a, b) = (number(h)?, number(m)?);
        if b > 59.0 || m.len() != 2 {
            return None;
        }
        (c.h, c.m, c.colon, c.sure) = (a as i64, b as i64, true, n.starts_with('0') || a > 12.0);
    } else {
        let h = number(n)?;
        if h.fract() != 0.0 {
            return None;
        }
        (c.h, c.sure) = (h as i64, h > 12.0);
    }
    if c.h > 24 || (c.hint.is_some() && !(1..=12).contains(&c.h)) {
        return None;
    }
    if c.h == 0 || c.h == 24 {
        (c.h, c.sure) = (0, true);
    }
    Some(c)
}

// ---------------------------------------------------------------- a sentence
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Repeat {
    #[default]
    Once,
    Daily,
    Weekly,
}
#[derive(Clone, Debug, Default, PartialEq)]
pub struct When {
    /// It began with "remind me".
    pub asked: bool,
    pub ok: bool,
    pub past: bool,
    /// It speaks of a prayer, and nobody has said for which town.
    pub no_town: bool,
    pub at: Sec,
    pub rep: Repeat,
    pub text: String,
}
#[derive(Clone, Copy, PartialEq)]
enum How {
    None,
    Today,
    Day,
    Week,
    Year,
}
pub const ASK: &str = "remind reminder ذكرني ذكريني ذكرنا فكرني فكريني نبهني نبهيني تذكير";

/// `m`: the prayer times of today, in minutes after midnight.
pub fn read(s: &str, now: Sec, m: Option<&[i32; 6]>) -> When {
    let mut o = When::default();
    let mut t = toks(s);
    let mut first = 0;
    if t.first().is_some_and(|t| among(&t.n, ASK)) {
        o.asked = true;
        t[0].used = true;
        first = 1;
        if t.get(1).is_some_and(|t| t.n == "me") {
            t[1].used = true;
            first = 2;
        }
    }
    // Without a town the names of the prayers still name parts of the day.
    let sun = *m.unwrap_or(&[300, 360, 720, 930, 1110, 1200]);
    let day0 = now - now.rem_euclid(DAY);
    let (mut day, mut how) = (0, How::None);
    let mut rel: Option<Span> = None;
    let mut c: Option<Clock> = None;
    let mut pt: Option<(Half, i32)> = None;
    // Seconds of the day of a prayer, with what was added.
    let mut praying: Option<Sec> = None;
    // Right here a bare number or "العصر" is a time.
    let mut after_day = first;
    fn mark(t: &mut [Tok], a: usize, b: usize) {
        let e = b.min(t.len());
        t[a..e].iter_mut().for_each(|t| t.used = true);
    }
    let mut i = first;
    while i < t.len() {
        let here = i;
        i += 1;
        if t[here].used {
            continue;
        }
        let i = here;
        let w = t[i].n.clone();
        let w = w.as_str();
        // ---- every day, every friday
        if o.rep == Repeat::Once && among(w, "daily يوميا") {
            o.rep = Repeat::Daily;
            mark(&mut t, i, i + 1);
            after_day = i + 1;
            continue;
        }
        if o.rep == Repeat::Once && among(w, "every each كل") {
            let mut j = i + 1;
            if among(word(&t, j), "day يوم") {
                if weekday_of(word(&t, j + 1), word(&t, j) == "يوم").is_none() {
                    o.rep = Repeat::Daily;
                    mark(&mut t, i, j + 1);
                    after_day = j + 1;
                    continue;
                }
                j += 1;
            }
            if let Some(k) = weekday_of(word(&t, j), true) {
                o.rep = Repeat::Weekly;
                (day, how) = (day0 + (k - weekday(now) + 7) % 7 * DAY, How::Week);
                mark(&mut t, i, j + 1);
                after_day = j + 1;
                continue;
            }
            if among(word(&t, j), "week اسبوع") {
                o.rep = Repeat::Weekly;
                mark(&mut t, i, j + 1);
                after_day = j + 1;
                continue;
            }
            if among(word(&t, j), "morning night evening") {
                o.rep = Repeat::Daily;
                mark(&mut t, i, j);
                after_day = j;
                continue;
            }
        }
        // ---- which day
        if how == How::None
            && let Some((d, h, e, tonight)) = which_day(&t, i, now)
        {
            (day, how) = (d, h);
            mark(&mut t, i, e);
            after_day = e;
            if tonight {
                pt = Some((Half::Night, 1200));
            }
            continue;
        }
        // ---- after maghrib, قبل العشاء بعشر دقايق, 10 minutes before maghrib
        if praying.is_none() && c.is_none() && rel.is_none() {
            let (ahead, j) = span(&t, i).map_or((None, i), |(s, j)| (Some(s), j));
            let side = match word(&t, j) {
                "after" | "بعد" => Some(1),
                "before" | "قبل" => Some(-1),
                "at" | "ع" | "مع" | "عند" | "وقت" if ahead.is_none() => Some(0),
                _ => None,
            };
            if let Some(side) = side {
                let mut k = j + 1;
                if among(word(&t, k), "the صلاه") {
                    k += 1;
                }
                if let Some(p) = prayer(word(&t, k)) {
                    k += 1;
                    if word(&t, k) == "prayer" {
                        k += 1;
                    }
                    // Time to pray, and to get ready.
                    let mut by = [900.0, 0.0, 1200.0][(side + 1) as usize];
                    if let Some(a) = ahead {
                        by = a.sec;
                    } else if let Some(x) = word(&t, k).strip_prefix('ب').filter(|x| side != 0 && !x.is_empty()) {
                        let (x, was) = (x.to_string(), t[k].n.clone()); // ... بنص ساعة
                        t[k].n = x;
                        match span(&t, k) {
                            Some((s, q)) => (by, k) = (s.sec, q),
                            None => t[k].n = was,
                        }
                    }
                    o.no_town = m.is_none();
                    praying = Some(sun[p] as Sec * 60 + (side as f64 * by) as Sec);
                    mark(&mut t, i, k);
                    continue;
                }
            }
        }
        // ---- in an hour, بعد ساعة
        if rel.is_none()
            && among(w, "in after within بعد كمان خلال")
            && let Some((s, j)) = span(&t, i + 1)
        {
            rel = Some(s);
            mark(&mut t, i, j);
            after_day = j;
            continue;
        }
        // ---- at 5, 5:30 pm, الساعة 5 ونص المسا
        if c.is_none() && praying.is_none() {
            let (mut j, mut said) = (i, false);
            if among(word(&t, j), "ع علي at @") && among(word(&t, j + 1), "الساعه ساعه") {
                (j, said) = (j + 2, true);
            } else if among(word(&t, j), "at @ الساعه عالساعه بالساعه للساعه") {
                (j, said) = (j + 1, true);
            }
            // half past 5, 10 to 6
            let f = part(word(&t, j)).map(|p| p * 60.0).or_else(|| number(word(&t, j))).filter(|f| *f > 0.0 && *f < 60.0);
            let mut past = false;
            let mut x = None;
            if let (Some(f), true) = (f, among(word(&t, j + 1), "past to"))
                && let Some(mut y) = clock(word(&t, j + 2)).filter(|y| !y.colon && !y.sure)
            {
                if word(&t, j + 1) == "past" {
                    y.m = f as i64;
                } else {
                    (y.m, y.h) = (60 - f as i64, if y.h == 1 { 12 } else { y.h - 1 });
                }
                (past, j, said, x) = (true, j + 2, true, Some(y));
            }
            if let Some(mut x) = x.or_else(|| clock(word(&t, j))) {
                let mut k = j + 1;
                if !x.colon && !past {
                    let q = word(&t, k);
                    let y = q.strip_prefix('و').unwrap_or("");
                    if let Some(f) = part(y) {
                        x.m = (f * 60.0).round() as i64;
                        k += 1;
                    } else if let Some(v) = number(y).filter(|v| [5.0, 10.0, 20.0].contains(v)) {
                        x.m = v as i64;
                        k += 1;
                    } else if q == "الا"
                        && let Some(v) =
                            part(word(&t, k + 1)).map(|f| (f * 60.0).round()).or_else(|| number(word(&t, k + 1)).filter(|v| [5.0, 10.0, 15.0, 20.0].contains(v)))
                    {
                        x.h = (x.h + 23) % 24;
                        x.h = if x.h == 0 { 12 } else { x.h };
                        x.m = 60 - v as i64;
                        k += 2;
                    }
                }
                if among(word(&t, k), "o'clock oclock") {
                    (k, said) = (k + 1, true);
                }
                let mut marked = x.hint.is_some();
                let q = k + if word(&t, k) == "in" && word(&t, k + 1) == "the" {
                    2
                } else if among(word(&t, k), "at بعد") {
                    1
                } else {
                    0
                };
                if !marked {
                    if among(word(&t, k), "am a.m ص") {
                        (x.hint, marked, k) = (Some(Half::Am), true, k + 1);
                    } else if among(word(&t, k), "pm p.m م") {
                        (x.hint, marked, k) = (Some(Half::Pm), true, k + 1);
                    } else if let Some(p) = part_of(word(&t, q), &sun) {
                        (x.hint, marked, k) = (Some(p.0), true, q + 1);
                    }
                }
                if said || x.colon || marked || (i == after_day && i > first && x.h <= 12) {
                    c = Some(x);
                    mark(&mut t, i, k);
                    continue;
                }
            }
            let q = if among(w, "in at") { i + 1 + (word(&t, i + 1) == "the") as usize } else { i };
            if pt.is_none()
                && (q > i || i == after_day || among(w, "noon midnight"))
                && let Some(p) = part_of(word(&t, q), &sun)
            {
                pt = Some(p);
                mark(&mut t, i, q + 1);
                after_day = q + 1;
                continue;
            }
        }
    }
    // ---- the words that are left are what it is about
    let mut left: Vec<&str> = t.iter().filter(|t| !t.used).map(|t| t.raw.as_str()).collect();
    while left.first().is_some_and(|w| among(&plain(w), "to that about اني انه انو ان عن -")) {
        left.remove(0);
    }
    while left.last().is_some_and(|w| among(&plain(w), "on at and")) {
        left.pop();
    }
    o.text = left.join(" ").trim_end_matches([',', '،', ':']).to_string();
    if o.text.starts_with(|c: char| c.is_ascii()) {
        o.text[..1].make_ascii_uppercase();
    }
    if o.no_town {
        return o;
    }

    // ---- and when that is
    let months = |s: Sec, by: i32| {
        let n = now_of(s);
        let k = n.day.y * 12 + n.day.m - 1 + by;
        let d = Day::new(k.div_euclid(12), k.rem_euclid(12) + 1, 1); // there is no 31st of June
        sec_of(Now { day: Day { d: n.day.d.min(d.month_length()), ..d }, sec: n.sec })
    };
    if let (Some(r), How::None) = (rel, how) {
        if r.sec > 0.0 || (c.is_none() && pt.is_none() && praying.is_none()) {
            o.at = months(now, r.months) + r.sec as Sec + r.days * DAY;
            o.ok = true;
            return o;
        }
        (day, how) = (months(day0, r.months) + r.days * DAY, How::Day);
    }
    if how == How::None && c.is_none() && pt.is_none() && praying.is_none() && o.rep == Repeat::Once {
        return o; // no time was named
    }
    let free = matches!(how, How::None | How::Today);
    let now_min = now.rem_euclid(DAY) / 60;
    if how == How::None {
        day = day0;
    }
    let add = if let Some(p) = praying {
        p
    } else if let Some(c) = c {
        let mut h = c.h;
        if !c.sure {
            h = match c.hint.or(pt.map(|p| p.0)) {
                Some(Half::Am) => h % 12,
                Some(Half::Pm) => h % 12 + 12,
                Some(Half::Night) if h == 12 => 24,
                Some(Half::Night) if h <= 4 => h + 24,
                Some(Half::Night) => h + 12,
                // The next time the clock shows it, but nobody means three in the morning.
                None if free && o.rep == Repeat::Once => match [h % 12, h % 12 + 12].into_iter().find(|k| k * 60 + c.m > now_min && (*k > 5 || now_min < 300)) {
                    Some(k) => k,
                    None if how == How::Today => h % 12 + 12,
                    None if h < 7 => h + 12,
                    None => h,
                },
                None if h < 7 => h + 12,
                None => h,
            };
        }
        h * 3600 + c.m * 60
    } else if let Some(p) = pt {
        p.1 as Sec * 60
    } else if how == How::Today || (day == day0 && now_min >= 540 && how != How::Week) {
        now - day0 + 3600 // just "today"
    } else {
        540 * 60
    };
    o.at = day + add;
    o.ok = true;
    if o.at <= now {
        match how {
            How::None => o.at += (now - o.at).div_euclid(DAY) * DAY + DAY,
            How::Week => o.at += 7 * DAY,
            _ if o.rep != Repeat::Once => o.at = next(o.at, o.rep, now),
            How::Year => {
                let n = now_of(o.at);
                let d = Day::new(n.day.y + 1, n.day.m, 1);
                o.at = sec_of(Now { day: Day { d: n.day.d.min(d.month_length()), ..d }, sec: n.sec });
            }
            _ => (o.past, o.ok) = (true, false),
        }
    }
    o
}
/// The day that word `i` begins to name, what kind of day, where it ends, and whether the evening was meant.
fn which_day(t: &[Tok], i: usize, now: Sec) -> Option<(Sec, How, usize, bool)> {
    let day0 = now - now.rem_euclid(DAY);
    let n = |k: usize| word(t, k);
    let w = n(i);
    let tomorrow = |x: &str| among(x, "tomorrow tmrw tmr tomorow tommorow tommorrow بكرا بكره غدا");
    let j = i + (w == "the") as usize;
    if n(j) == "day" && n(j + 1) == "after" && n(j + 2) == "tomorrow" {
        return Some((day0 + 2 * DAY, How::Day, j + 3, false));
    }
    if w == "بعد" && tomorrow(n(i + 1)) {
        return Some((day0 + 2 * DAY, How::Day, i + 2, false));
    }
    if tomorrow(w) {
        return Some((day0 + DAY, How::Day, i + 1, false));
    }
    if among(w, "today اليوم") || (w == "this" && among(n(i + 1), "morning afternoon evening")) {
        return Some((day0, How::Today, i + 1, false));
    }
    if among(w, "tonight الليله") {
        return Some((day0, How::Today, i + 1, true));
    }
    let led = among(w, "on next this coming يوم");
    let mut j = i + led as usize;
    if led && n(j) == "next" {
        j += 1;
    }
    if let Some(k) = weekday_of(n(j), led) {
        j += 1;
        let mut next = w == "next";
        if among(n(j), "الجاي الجايه القادم القادمه") {
            (j, next) = (j + 1, true);
        }
        let d = (k - weekday(now) + 7) % 7;
        return Some((day0 + if d == 0 && next { 7 } else { d } * DAY, How::Week, j, false));
    }
    // ---- 5/6, 5/6/2027, 5 june, june 5
    let j = i + (w == "on" || w == "يوم") as usize;
    let (x, y) = (n(j), now_of(now).day.y);
    let (got, year, e) = if x.matches(['/', '-']).count() == 2 {
        (date(x), true, j + 1)
    } else if x.matches('/').count() == 1 && x.bytes().all(|c| c.is_ascii_digit() || c == b'/') {
        (date(&format!("{x}/{y}")), false, j + 1)
    } else if let (Some(mm), Some(d)) = (month_of(n(j + 1)), number(x).filter(|d| (1.0..=31.0).contains(d))) {
        (date(&format!("{}/{mm}/{y}", d as i32)), false, j + 2)
    } else if let (Some(mm), true, Ok(d)) = (month_of(x), j == i, n(j + 1).parse::<i32>()) {
        (date(&format!("{d}/{mm}/{y}")), false, j + 2)
    } else {
        return None;
    };
    let mut d = got?;
    if !year && dates::number(d) * DAY < day0 {
        d.y += 1;
        d.d = d.d.min(Day::new(d.y, d.m, 1).month_length());
    }
    Some((dates::number(d) * DAY, if year { How::Day } else { How::Year }, e, false))
}
fn next(at: Sec, rep: Repeat, now: Sec) -> Sec {
    let step = if rep == Repeat::Weekly { 7 * DAY } else { DAY };
    if at > now { at } else { at + ((now - at) / step + 1) * step }
}
/// For commands: a time and nothing else.
pub fn time_only(s: &str, now: Sec, m: Option<&[i32; 6]>) -> Option<Sec> {
    let w = read(&format!("remind me {s}"), now, m);
    (w.ok && w.text.is_empty() && w.rep == Repeat::Once).then_some(w.at)
}

// ---------------------------------------------------------------- the list
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Reminder {
    /// Says which one is meant as long as Dusk runs.
    pub id: u32,
    pub at: Sec,
    /// Later than `at` if it was put off.
    pub due: Sec,
    pub rep: Repeat,
    /// It was shown and nobody has answered yet.
    pub said: bool,
    pub text: String,
}
#[derive(Clone, Debug, Default, PartialEq)]
pub struct List(pub Vec<Reminder>);
fn stamp(s: Sec) -> String {
    let n = now_of(s);
    format!("{:04}-{:02}-{:02} {:02}:{:02}:{:02}", n.day.y, n.day.m, n.day.d, n.sec / 3600, n.sec / 60 % 60, n.sec % 60)
}
fn unstamp(s: &str) -> Option<Sec> {
    let (d, t) = s.split_once(' ')?;
    let v: Vec<i64> = t.split(':').map(|x| x.parse().ok()).collect::<Option<_>>()?;
    let [h, m, s] = v[..] else { return None };
    Some(dates::number(date(d)?) * DAY + h * 3600 + m * 60 + s)
}
impl List {
    /// time|due|said|done|repeat|text, as Barq writes it, so that its file can be taken over.
    pub fn from_text(s: &str) -> List {
        let mut l = List(
            s.lines()
                .filter_map(|l| {
                    let v: Vec<&str> = l.splitn(6, '|').collect();
                    let [at, due, said, done, rep, text] = v[..] else { return None };
                    let rep = match rep {
                        "d" => Repeat::Daily,
                        "w" => Repeat::Weekly,
                        _ => Repeat::Once,
                    };
                    (done != "1").then_some(Reminder { at: unstamp(at)?, due: unstamp(due)?, said: said != "0", rep, text: text.trim().into(), id: 0 })
                })
                .collect(),
        );
        l.0.iter_mut().enumerate().for_each(|(i, r)| r.id = i as u32 + 1);
        l
    }
    pub fn to_text(&self) -> String {
        let rep = |r| match r {
            Repeat::Once => '-',
            Repeat::Daily => 'd',
            Repeat::Weekly => 'w',
        };
        let clean = |s: &str| s.replace(|c: char| c < ' ', " ");
        self.0.iter().map(|r| format!("{}|{}|{}|0|{}|{}\n", stamp(r.at), stamp(r.due), r.said as i32, rep(r.rep), clean(&r.text))).collect()
    }
    pub fn add(&mut self, at: Sec, rep: Repeat, text: &str) -> u32 {
        let id = self.0.iter().map(|r| r.id).max().unwrap_or(0) + 1;
        self.0.push(Reminder { id, at, due: at, rep, said: false, text: text.into() });
        self.sort();
        id
    }
    fn sort(&mut self) {
        self.0.sort_by_key(|r| r.due);
    }
    /// It is done: gone, or waiting for its next day.
    pub fn done(&mut self, id: u32, now: Sec) {
        self.0.retain(|r| r.id != id || r.rep != Repeat::Once);
        if let Some(r) = self.0.iter_mut().find(|r| r.id == id) {
            r.at = next(r.at, r.rep, now.max(r.at));
            (r.due, r.said) = (r.at, false);
        }
        self.sort();
    }
    pub fn later(&mut self, id: u32, due: Sec) {
        if let Some(r) = self.0.iter_mut().find(|r| r.id == id) {
            (r.due, r.said) = (due, false);
        }
        self.sort();
    }
    pub fn drop(&mut self, id: u32) {
        self.0.retain(|r| r.id != id);
    }
    /// The next one whose time has come and that was not shown yet.
    pub fn due(&mut self, now: Sec) -> Option<Reminder> {
        let r = self.0.iter_mut().find(|r| !r.said && r.due <= now)?;
        r.said = true;
        Some(r.clone())
    }
    pub fn on(&self, d: Day) -> bool {
        let a = dates::number(d) * DAY;
        self.0.iter().any(|r| {
            let b = r.due - r.due.rem_euclid(DAY);
            b == a || (a > b && (r.rep == Repeat::Daily || (r.rep == Repeat::Weekly && weekday(a) == weekday(b))))
        })
    }
}
/// "Tomorrow · 17:00 · every day"
pub fn say(at: Sec, rep: Repeat, now: Sec, ar: bool, clock: &str) -> String {
    let (d, n) = (at.div_euclid(DAY) - now.div_euclid(DAY), now_of(at).day);
    let t = |en: &'static str, a: &'static str| if ar { a } else { en };
    let day = match d {
        0 => t("Today", "اليوم").to_string(),
        1 => t("Tomorrow", "غدًا").into(),
        -1 => t("Yesterday", "أمس").into(),
        -300..300 => format!("{}{} {} {}", dates::weekday_name(n.weekday(), ar, !ar), t("", "،"), n.d, dates::month_name(n.m, ar, true)),
        _ => format!("{} {} {}", n.d, dates::month_name(n.m, ar, true), n.y),
    };
    let rep = match rep {
        Repeat::Once => "",
        Repeat::Daily => t(" · every day", " · كل يوم"),
        Repeat::Weekly => t(" · every week", " · كل أسبوع"),
    };
    format!("{day} · {clock}{rep}")
}

#[cfg(test)]
mod tests {
    use super::*;
    const SUN: [i32; 6] = [369, 456, 759, 923, 1066, 1149];
    fn at(s: &str) -> Sec {
        unstamp(s).unwrap()
    }
    #[test]
    #[rustfmt::skip]
    fn sentences() {
        let now = at("2027-01-04 14:09:41"); // a Monday
        let mut bad = vec![];
        for (q, when, text, rep) in [
        ("remind me in an hour to call", "2027-01-04 15:09:41", "Call", '-'),
        ("remind me to call Omar in 1h30m", "2027-01-04 15:39:41", "Call Omar", '-'),
        ("remind me in half an hour tea", "2027-01-04 14:39:41", "Tea", '-'),
        ("remind me in an hour and a half to leave", "2027-01-04 15:39:41", "Leave", '-'),
        ("remind me in 2 hours and 15 minutes to eat", "2027-01-04 16:24:41", "Eat", '-'),
        ("remind me tomorrow at 5 meeting", "2027-01-05 17:00:00", "Meeting", '-'),
        ("remind me at 5 to buy 6 eggs", "2027-01-04 17:00:00", "Buy 6 eggs", '-'),
        ("remind me at 9 to sleep", "2027-01-04 21:00:00", "Sleep", '-'),
        ("remind me at 1 to eat", "2027-01-05 13:00:00", "Eat", '-'),
        ("remind me 5:30pm gym", "2027-01-04 17:30:00", "Gym", '-'),
        ("remind me tomorrow morning to run", "2027-01-05 09:00:00", "Run", '-'),
        ("remind me on friday at 8 am trip", "2027-01-08 08:00:00", "Trip", '-'),
        ("remind me monday at 10 am report", "2027-01-11 10:00:00", "Report", '-'),
        ("remind me on 5/6 at 14:00 exam", "2027-06-05 14:00:00", "Exam", '-'),
        ("remind me june 5 exam", "2027-06-05 09:00:00", "Exam", '-'),
        ("remind me every day at 8 to take the medicine", "2027-01-05 08:00:00", "Take the medicine", 'd'),
        ("remind me every friday at 11 am call home", "2027-01-08 11:00:00", "Call home", 'w'),
        ("remind me 10 minutes before maghrib to pray", "2027-01-04 17:36:00", "Pray", '-'),
        ("remind me the day after tomorrow at noon lunch", "2027-01-06 12:00:00", "Lunch", '-'),
        ("remind me tonight at 9 film", "2027-01-04 21:00:00", "Film", '-'),
        ("remind me in 3 days at 4 pm visit", "2027-01-07 16:00:00", "Visit", '-'),
        ("ذكرني بعد ساعة اتصل", "2027-01-04 15:09:41", "اتصل", '-'),
        ("ذكرني بكرا الساعة 5 اجتماع", "2027-01-05 17:00:00", "اجتماع", '-'),
        ("ذكّرني بكرة الساعة ٥ ونص اجتماع الشغل", "2027-01-05 17:30:00", "اجتماع الشغل", '-'),
        ("ذكرني بعد نص ساعة أشرب مي", "2027-01-04 14:39:41", "أشرب مي", '-'),
        ("ذكرني بعد ساعة ونص الدوا", "2027-01-04 15:39:41", "الدوا", '-'),
        ("ذكرني بعد ساعتين وربع اطلع", "2027-01-04 16:24:41", "اطلع", '-'),
        ("ذكرني بعد عشر دقايق الشاي", "2027-01-04 14:19:41", "الشاي", '-'),
        ("ذكرني بعد خمسة وعشرين دقيقة الشاي", "2027-01-04 14:34:41", "الشاي", '-'),
        ("ذكرني اتصل بأمي كمان ساعتين", "2027-01-04 16:09:41", "اتصل بأمي", '-'),
        ("ذكرني الساعة 8 الصبح الدوا", "2027-01-05 08:00:00", "الدوا", '-'),
        ("ذكرني الساعة 6 إلا ربع أطلع", "2027-01-04 17:45:00", "أطلع", '-'),
        ("ذكرني يوم الجمعة الساعة 10 الصبح رحلة", "2027-01-08 10:00:00", "رحلة", '-'),
        ("ذكرني الخميس 7 المسا عشاء عند خالي", "2027-01-07 19:00:00", "عشاء عند خالي", '-'),
        ("ذكرني بعد المغرب أمشي", "2027-01-04 18:06:00", "أمشي", '-'),
        ("ذكرني قبل العشاء بعشر دقايق أتوضى", "2027-01-04 18:59:00", "أتوضى", '-'),
        ("ذكرني بعد بكرا الساعة 3 العصر دكتور", "2027-01-06 15:00:00", "دكتور", '-'),
        ("ذكرني كل يوم الساعة 9 بالليل أقرأ", "2027-01-04 21:00:00", "أقرأ", 'd'),
        ("ذكرني كل جمعة الساعة 11 الصبح الكهف", "2027-01-08 11:00:00", "الكهف", 'w'),
        ("ذكرني 25/6 الساعة 2 تخرج", "2027-06-25 14:00:00", "تخرج", '-'),
        ("ذكرني بعد أسبوع فاتورة", "2027-01-11 14:09:41", "فاتورة", '-'),
        ("ذكرني بعد تلت ساعات أنام", "2027-01-04 17:09:41", "أنام", '-'),
        ("ذكرني بعد تلت ساعة أنام", "2027-01-04 14:29:41", "أنام", '-'),
        ("remind me at half past 5 to cook", "2027-01-04 17:30:00", "Cook", '-'),
        ("remind me at quarter to 6 pm to leave", "2027-01-04 17:45:00", "Leave", '-'),
        ("remind me about the call at work on sunday", "2027-01-10 09:00:00", "The call at work", '-'),
        ("remind me next monday x", "2027-01-11 09:00:00", "X", '-'),
        ("remind me this evening x", "2027-01-04 19:00:00", "X", '-'),
        ("remind me at 17:30 to buy 2 books", "2027-01-04 17:30:00", "Buy 2 books", '-'),
        ("ذكرني اشتري 5 كيلو تفاح بعد ساعة", "2027-01-04 15:09:41", "اشتري 5 كيلو تفاح", '-'),
        ("ذكرني بعد ساعة أصلي العصر", "2027-01-04 15:09:41", "أصلي العصر", '-'),
        ("ذكرني العصر أمر على أحمد", "2027-01-04 15:23:00", "أمر على أحمد", '-'),
        ("ذكرني بكرا العصر زيارة", "2027-01-05 15:23:00", "زيارة", '-'),
        ("ذكرني عالساعة 8 أحضر المباراة", "2027-01-04 20:00:00", "أحضر المباراة", '-'),
        ("ذكرني يوم الأحد الجاي الساعة ١٠ وربع الصبح امتحان", "2027-01-10 10:15:00", "امتحان", '-'),
        ("ذكرني الساعة 12 بالليل نوم", "2027-01-05 00:00:00", "نوم", '-'),
        ] {
            let w = read(q, now, Some(&SUN));
            let r = match w.rep { Repeat::Once => '-', Repeat::Daily => 'd', Repeat::Weekly => 'w' };
            if !(w.asked && w.ok && stamp(w.at) == when && w.text == text && r == rep) {
                bad.push(format!("{q} -> {} {} [{}] {r}", w.ok, stamp(w.at), w.text));
            }
        }
        assert!(bad.is_empty(), "{}", bad.join("\n"));
    }
    #[test]
    fn not_a_time() {
        let now = at("2027-01-04 14:09:41");
        assert!(!read("remind me to call", now, Some(&SUN)).ok);
        assert!(read("remind me today at 9 am x", now, Some(&SUN)).past);
        assert!(!read("reminders app", now, Some(&SUN)).asked);
        assert_eq!(read("every day 5/1/2027 17:00 x", now, Some(&SUN)).at, at("2027-01-05 17:00:00"));
        assert_eq!(read("remind me in a month x", at("2027-01-31 10:00:00"), Some(&SUN)).at, at("2027-02-28 10:00:00"));
        let w = read("remind me after maghrib to walk", now, None);
        assert!(w.no_town && !w.ok);
        assert!(read("remind me 29/2 x", now, None).at < at("2028-03-01 00:00:00"));
        for s in ["remind", "remind me", "ذكرني", "remind me at", "remind me in", "remind me 99999999999999999999 h x", "remind me 1/", "remind me on", "é"] {
            read(s, now, None);
        }
    }
    #[test]
    fn the_list() {
        let now = at("2027-01-04 14:09:41");
        let mut l = List::default();
        let a = l.add(now - 3 * DAY, Repeat::Daily, "مرحبا");
        let b = l.add(now + 600, Repeat::Once, "a | b");
        assert_eq!(List::from_text(&l.to_text()), l);
        assert!(l.on(now_of(now + 9 * DAY).day));
        assert_eq!(l.due(now).map(|r| r.id), Some(a));
        assert_eq!(l.due(now), None, "told once");
        l.done(a, now);
        assert_eq!((l.0.len(), l.0[1].due, l.0[1].said), (2, now + DAY, false));
        l.later(b, now + 300);
        assert_eq!(l.0[0].due, now + 300);
        l.done(b, now);
        l.drop(a);
        assert!(l.0.is_empty());
        assert_eq!(List::from_text("nonsense\n1|2|3").0.len(), 0);
    }
}
