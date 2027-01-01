//! Days and times. Windows says what time it is; everything that is counted from there is here.

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, PartialOrd, Ord)]
pub struct Day {
    pub y: i32,
    pub m: i32,
    pub d: i32,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Now {
    pub day: Day,
    /// Seconds after midnight.
    pub sec: i32,
}

/// Days since 1 January 1970.
pub fn number(t: Day) -> i64 {
    let y = t.y as i64 - (t.m <= 2) as i64;
    let era = y.div_euclid(400);
    let yoe = y.rem_euclid(400);
    let doy = (153 * ((t.m as i64 + 9) % 12) + 2) / 5 + t.d as i64 - 1;
    era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468
}

pub fn from_number(n: i64) -> Day {
    let z = n + 719468;
    let era = z.div_euclid(146097);
    let doe = z.rem_euclid(146097);
    let yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let (d, m) = (
        doy - (153 * mp + 2) / 5 + 1,
        if mp < 10 { mp + 3 } else { mp - 9 },
    );
    Day {
        y: (yoe + era * 400 + (m <= 2) as i64) as i32,
        m: m as i32,
        d: d as i32,
    }
}

impl Day {
    pub fn new(y: i32, m: i32, d: i32) -> Self {
        Self { y, m, d }
    }
    pub fn plus(self, days: i64) -> Self {
        from_number(number(self) + days)
    }
    /// 0 is Sunday.
    pub fn weekday(self) -> usize {
        (number(self) + 4).rem_euclid(7) as usize
    }
    pub fn month_length(self) -> i32 {
        let next = if self.m == 12 {
            Day::new(self.y + 1, 1, 1)
        } else {
            Day::new(self.y, self.m + 1, 1)
        };
        (number(next) - number(Day::new(self.y, self.m, 1))) as i32
    }
}

const DAYS: [[&str; 7]; 2] = [
    [
        "Sunday",
        "Monday",
        "Tuesday",
        "Wednesday",
        "Thursday",
        "Friday",
        "Saturday",
    ],
    [
        "الأحد",
        "الاثنين",
        "الثلاثاء",
        "الأربعاء",
        "الخميس",
        "الجمعة",
        "السبت",
    ],
];
const MONTHS: [[&str; 12]; 2] = [
    [
        "January",
        "February",
        "March",
        "April",
        "May",
        "June",
        "July",
        "August",
        "September",
        "October",
        "November",
        "December",
    ],
    [
        "كانون الثاني",
        "شباط",
        "آذار",
        "نيسان",
        "أيار",
        "حزيران",
        "تموز",
        "آب",
        "أيلول",
        "تشرين الأول",
        "تشرين الثاني",
        "كانون الأول",
    ],
];
const HIJRI: [[&str; 12]; 2] = [
    [
        "Muharram",
        "Safar",
        "Rabi I",
        "Rabi II",
        "Jumada I",
        "Jumada II",
        "Rajab",
        "Sha'ban",
        "Ramadan",
        "Shawwal",
        "Dhu al-Qa'dah",
        "Dhu al-Hijjah",
    ],
    [
        "محرم",
        "صفر",
        "ربيع الأول",
        "ربيع الآخر",
        "جمادى الأولى",
        "جمادى الآخرة",
        "رجب",
        "شعبان",
        "رمضان",
        "شوال",
        "ذو القعدة",
        "ذو الحجة",
    ],
];

pub fn weekday_name(i: usize, ar: bool, short: bool) -> &'static str {
    let s = DAYS[ar as usize][i % 7];
    if short && !ar { &s[..3] } else { s }
}
pub fn month_name(m: i32, ar: bool, short: bool) -> &'static str {
    let s = MONTHS[ar as usize][(m - 1).rem_euclid(12) as usize];
    if short && !ar { &s[..3] } else { s }
}
pub fn hijri_month(m: i32, ar: bool) -> &'static str {
    HIJRI[ar as usize][(m - 1).rem_euclid(12) as usize]
}

/// The Hijri date by arithmetic (civil calendar). Windows is asked first for the calendar of Umm al-Qura;
/// this is what is used where it has none, and it can be a day off.
pub fn hijri_by_rule(t: Day) -> Day {
    let n = number(t) + 2440588 - 1948440 + 10632; // the Julian day number, from the first of Muharram 1
    let c = (n - 1) / 10631;
    let l = n - 10631 * c + 354;
    let j = ((10985 - l) / 5316) * ((50 * l) / 17719) + (l / 5670) * ((43 * l) / 15238);
    let l = l - ((30 - j) / 15) * ((17719 * j) / 50) - (j / 16) * ((15238 * j) / 43) + 29;
    let m = (24 * l) / 709;
    Day::new(
        (30 * c + j - 30) as i32,
        m as i32,
        (l - (709 * m) / 24) as i32,
    )
}

pub fn clock(minutes: i32, h24: bool) -> String {
    let m = minutes.rem_euclid(1440);
    if h24 {
        format!("{:02}:{:02}", m / 60, m % 60)
    } else {
        format!(
            "{}:{:02} {}",
            if m / 60 % 12 == 0 { 12 } else { m / 60 % 12 },
            m % 60,
            if m < 720 { "AM" } else { "PM" }
        )
    }
}

/// "Today, 17:42", "Yesterday, 21:03", "29 Dec 2026".
pub fn relative(t: Now, now: Day, ar: bool) -> String {
    let c = clock(t.sec / 60, true);
    match number(now) - number(t.day) {
        0 if ar => format!("اليوم، {c}"),
        0 => format!("Today, {c}"),
        1 if ar => format!("أمس، {c}"),
        1 => format!("Yesterday, {c}"),
        _ => format!("{} {} {}", t.day.d, month_name(t.day.m, ar, true), t.day.y),
    }
}

/// "51 min ago".
pub fn ago(t: Now, now: Now, ar: bool) -> String {
    let s = (number(now.day) - number(t.day)) * 86400 + (now.sec - t.sec) as i64;
    match s {
        ..60 => {
            if ar {
                "الآن".into()
            } else {
                "Just now".into()
            }
        }
        60..3600 => {
            if ar {
                format!("قبل {} د", s / 60)
            } else {
                format!("{} min ago", s / 60)
            }
        }
        3600..86400 => {
            if ar {
                format!("قبل {} س", s / 3600)
            } else {
                format!("{} h ago", s / 3600)
            }
        }
        _ => relative(t, now.day, ar),
    }
}

/// From the time of files: 100 ns since 1601, already moved to local time.
pub fn from_filetime(ft: u64) -> Now {
    let s = (ft / 10_000_000) as i64;
    Now {
        day: from_number(s.div_euclid(86400) - 134774),
        sec: s.rem_euclid(86400) as i32,
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn days_count_both_ways() {
        assert_eq!(number(Day::new(1970, 1, 1)), 0);
        for n in (-200_000..200_000).step_by(37) {
            assert_eq!(number(from_number(n)), n);
        }
        assert_eq!(Day::new(2027, 1, 1).weekday(), 5);
        assert_eq!(Day::new(2028, 2, 10).month_length(), 29);
        assert_eq!(Day::new(2026, 12, 31).plus(1), Day::new(2027, 1, 1));
    }
    #[test]
    fn hijri_is_within_a_day() {
        // From the checks of Barq: 30.12.2026 is 21 Rajab, 8.2.2027 is 1 Ramadan 1448.
        for (g, h) in [
            (Day::new(2026, 12, 30), (1448, 7, 21)),
            (Day::new(2027, 2, 8), (1448, 9, 1)),
        ] {
            let near = [-1, 0, 1].map(|k| hijri_by_rule(g.plus(k)));
            assert!(near.contains(&Day::new(h.0, h.1, h.2)), "{near:?}");
        }
    }
    #[test]
    fn words() {
        let now = Day::new(2027, 1, 1);
        let t = |d, sec| Now { day: d, sec };
        assert_eq!(relative(t(now, 63720), now, false), "Today, 17:42");
        assert_eq!(relative(t(now.plus(-1), 0), now, false), "Yesterday, 00:00");
        assert_eq!(relative(t(now.plus(-3), 0), now, false), "29 Dec 2026");
        assert_eq!(ago(t(now, 0), t(now, 3060), false), "51 min ago");
        assert_eq!(clock(1149, true), "19:09");
        assert_eq!(clock(1149, false), "7:09 PM");
        assert_eq!(
            from_filetime(116444736000000000),
            Now {
                day: Day::new(1970, 1, 1),
                sec: 0
            }
        );
    }
}
