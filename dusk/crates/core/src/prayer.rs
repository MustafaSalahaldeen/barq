//! Prayer times, worked out on this PC. Carried over from `src/pray.cpp`, checks included.
use crate::dates::{Day, number};
use serde::{Deserialize, Serialize};

pub struct Method {
    pub id: &'static str,
    pub en: &'static str,
    pub ar: &'static str,
    fajr: f64,
    isha: f64,
    isha_min: i32,
    maghrib_min: i32,
}
const fn m(
    id: &'static str,
    en: &'static str,
    ar: &'static str,
    fajr: f64,
    isha: f64,
    isha_min: i32,
    maghrib_min: i32,
) -> Method {
    Method {
        id,
        en,
        ar,
        fajr,
        isha,
        isha_min,
        maghrib_min,
    }
}
pub static METHODS: [Method; 15] = [
    m(
        "jordan",
        "Jordan, Ministry of Awqaf",
        "الأردن، وزارة الأوقاف",
        18.0,
        18.0,
        0,
        5,
    ),
    m(
        "makkah",
        "Umm al-Qura, Makkah",
        "أم القرى، مكة",
        18.5,
        0.0,
        90,
        0,
    ),
    m(
        "egypt",
        "Egypt, Survey Authority",
        "مصر، هيئة المساحة",
        19.5,
        17.5,
        0,
        0,
    ),
    m(
        "mwl",
        "Muslim World League",
        "رابطة العالم الإسلامي",
        18.0,
        17.0,
        0,
        0,
    ),
    m("gulf", "Gulf", "الخليج", 19.5, 0.0, 90, 0),
    m("kuwait", "Kuwait", "الكويت", 18.0, 17.5, 0, 0),
    m("qatar", "Qatar", "قطر", 18.0, 0.0, 90, 0),
    m("turkey", "Turkey", "تركيا", 18.0, 17.0, 0, 0),
    m("morocco", "Morocco", "المغرب", 19.0, 17.0, 0, 0),
    m("algeria", "Algeria", "الجزائر", 18.0, 17.0, 0, 0),
    m("tunisia", "Tunisia", "تونس", 18.0, 18.0, 0, 0),
    m("karachi", "Karachi", "كراتشي", 18.0, 18.0, 0, 0),
    m(
        "singapore",
        "South East Asia",
        "جنوب شرق آسيا",
        20.0,
        18.0,
        0,
        0,
    ),
    m(
        "isna",
        "North America (ISNA)",
        "أمريكا الشمالية (ISNA)",
        15.0,
        15.0,
        0,
        0,
    ),
    m("france", "France", "فرنسا", 12.0, 12.0, 0, 0),
];
/// What people around a time zone go by.
pub fn method_of_zone(zone: &str) -> Option<&'static str> {
    Some(match zone {
        "Jordan Standard Time" => "jordan",
        "Arab Standard Time" => "makkah",
        "Egypt Standard Time" | "Sudan Standard Time" | "Libya Standard Time" => "egypt",
        "Arabian Standard Time" => "gulf",
        "Arabic Standard Time"
        | "Syria Standard Time"
        | "Middle East Standard Time"
        | "West Bank Standard Time" => "mwl",
        "Turkey Standard Time" => "turkey",
        "Morocco Standard Time" => "morocco",
        "W. Central Africa Standard Time" => "algeria",
        "Pakistan Standard Time" | "Bangladesh Standard Time" | "Afghanistan Standard Time" => {
            "karachi"
        }
        _ => return None,
    })
}
pub fn method(id: &str) -> &'static Method {
    METHODS.iter().find(|k| k.id == id).unwrap_or(&METHODS[3])
}

pub const NAMES: [[&str; 6]; 2] = [
    ["Fajr", "Sunrise", "Dhuhr", "Asr", "Maghrib", "Isha"],
    ["الفجر", "الشروق", "الظهر", "العصر", "المغرب", "العشاء"],
];
pub const ICONS: [&str; 6] = ["moon", "sunrise", "sun", "cloud-sun", "sunset", "moon-star"];

#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct Place {
    pub name: String,
    pub lat: f64,
    pub lon: f64,
}
impl Default for Place {
    fn default() -> Self {
        Self {
            name: String::new(),
            lat: 0.0,
            lon: 0.0,
        }
    }
}
impl Place {
    /// Without a town the times would be wrong, so nothing is shown until one is chosen.
    pub fn known(&self) -> bool {
        !self.name.is_empty()
    }
}

fn fix(a: f64, b: f64) -> f64 {
    a.rem_euclid(b)
}
fn sun_at(jd: f64) -> (f64, f64) {
    let (sind, cosd) = (|d: f64| d.to_radians().sin(), |d: f64| d.to_radians().cos());
    let d = jd - 2451545.0;
    let (g, q) = (
        fix(357.529 + 0.98560028 * d, 360.0),
        fix(280.459 + 0.98564736 * d, 360.0),
    );
    let (l, e) = (
        fix(q + 1.915 * sind(g) + 0.020 * sind(2.0 * g), 360.0),
        23.439 - 0.00000036 * d,
    );
    let ra = fix((cosd(e) * sind(l)).atan2(cosd(l)).to_degrees() / 15.0, 24.0);
    let t = q / 15.0 - ra;
    (
        (sind(e) * sind(l)).asin().to_degrees(),
        if t > 12.0 {
            t - 24.0
        } else if t < -12.0 {
            t + 24.0
        } else {
            t
        },
    )
}

/// Minutes after midnight: Fajr, sunrise, Dhuhr, Asr, Maghrib, Isha. `zone`: hours from UTC on that day.
pub fn times(
    day: Day,
    lat: f64,
    lon: f64,
    zone: f64,
    k: &Method,
    hanafi: bool,
    ramadan: bool,
) -> [i32; 6] {
    let (sind, cosd) = (|d: f64| d.to_radians().sin(), |d: f64| d.to_radians().cos());
    let jd = number(day) as f64 + 2440587.5 - lon / 360.0;
    let noon = |t: f64| fix(12.0 - sun_at(jd + t / 24.0).1, 24.0);
    let at = |angle: f64, t: f64, side: f64| {
        let dec = sun_at(jd + t / 24.0).0;
        let c = (-sind(angle) - sind(dec) * sind(lat)) / (cosd(dec) * cosd(lat));
        noon(t) + side * c.acos().to_degrees() / 15.0 // not a number where the sun never gets that low
    };
    let asr = |t: f64| {
        let dec = sun_at(jd + t / 24.0).0;
        at(
            -(1.0 / (if hanafi { 2.0 } else { 1.0 } + (lat - dec).abs().to_radians().tan()))
                .atan()
                .to_degrees(),
            t,
            1.0,
        )
    };
    let (mut rise, mut set) = (at(0.833, 6.0, -1.0), at(0.833, 18.0, 1.0));
    if rise.is_nan() || set.is_nan() {
        (rise, set) = (6.0, 18.0);
    }
    let mut f = at(k.fajr, 5.0, -1.0);
    let mut i = if k.isha > 0.0 {
        at(k.isha, 18.0, 1.0)
    } else {
        set + if ramadan && k.id == "makkah" {
            120
        } else {
            k.isha_min
        } as f64
            / 60.0
    };
    let night = 24.0 - (set - rise); // far north the twilight can last all night: then a share of the night counts
    if f.is_nan() || (lat > 48.0 && rise - f > night * k.fajr / 60.0) {
        f = rise - night * k.fajr / 60.0;
    }
    if i.is_nan() || (lat > 48.0 && k.isha > 0.0 && i - set > night * k.isha / 60.0) {
        i = set + night * k.isha / 60.0;
    }
    [
        f,
        rise,
        noon(12.0),
        asr(13.0),
        set + k.maghrib_min as f64 / 60.0,
        i,
    ]
    .map(|v| ((v + zone - lon / 15.0) * 60.0 + 0.5).floor() as i32)
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Status {
    pub at: [i32; 6],
    /// The next one, never the sunrise.
    pub next: usize,
    /// The one before it, whose time it is now.
    pub before: usize,
    pub before_at: i32,
    pub next_at: i32,
    /// Seconds until the next one.
    pub left: i32,
    pub progress: f32,
}

/// Where the day stands at `sec` seconds after midnight.
pub fn status(today: [i32; 6], tomorrow: [i32; 6], yesterday_isha: i32, sec: i32) -> Status {
    let (mut from, mut before, mut before_at) = ((yesterday_isha - 1440) * 60, 5, yesterday_isha);
    let make = |next, next_sec: i32, next_at, before, before_at, from: i32| Status {
        at: today,
        next,
        before,
        before_at,
        next_at,
        left: next_sec - sec,
        progress: ((sec - from) as f32 / (next_sec - from).max(1) as f32).clamp(0.0, 1.0),
    };
    for n in [0, 2, 3, 4, 5] {
        let t = today[n] * 60;
        if t > sec {
            return make(n, t, today[n], before, before_at, from);
        }
        (from, before, before_at) = (t, n, today[n]);
    }
    make(
        0,
        86400 + tomorrow[0] * 60,
        tomorrow[0],
        before,
        before_at,
        from,
    )
}

/// "36 min", "2 h 05 min".
pub fn left_text(sec: i32, ar: bool) -> String {
    let m = (sec.max(0) + 59) / 60;
    match (m >= 60, ar) {
        (true, false) => format!("{} h {:02} min", m / 60, m % 60),
        (true, true) => format!("{} س {:02} د", m / 60, m % 60),
        (false, false) => format!("{m} min"),
        (false, true) => format!("{m} د"),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn amman_matches_the_ministry() {
        // The same table as in Barq, checked there against api.aladhan.com; a minute of rounding is allowed.
        let table = [
            ((2026, 12, 30), [369, 456, 759, 923, 1066, 1149]),
            ((2027, 2, 8), [362, 445, 770, 953, 1101, 1179]),
            ((2027, 3, 21), [318, 399, 763, 970, 1133, 1210]),
            ((2027, 6, 21), [230, 331, 758, 978, 1190, 1285]),
            ((2027, 9, 22), [303, 384, 749, 957, 1118, 1195]),
        ];
        for ((y, mo, d), want) in table {
            let got = times(
                Day::new(y, mo, d),
                31.955,
                35.945,
                3.0,
                method("jordan"),
                false,
                false,
            );
            for i in 0..6 {
                assert!(
                    (got[i] - want[i]).abs() <= 1,
                    "{y}-{mo}-{d}: {got:?} {want:?}"
                );
            }
        }
    }
    #[test]
    fn oslo_at_midsummer_is_in_order() {
        let t = times(
            Day::new(2027, 6, 21),
            59.91,
            10.75,
            2.0,
            method("mwl"),
            false,
            false,
        );
        assert!(t.windows(2).all(|w| w[1] > w[0]), "{t:?}");
    }
    #[test]
    fn a_whole_day_second_by_second() {
        let t = [369, 456, 759, 923, 1066, 1149];
        for sec in 0..86400 {
            let s = status(t, t, t[5], sec);
            assert!(s.left > 0 && s.next != 1 && (0.0..=1.0).contains(&s.progress));
        }
        let s = status(t, t, t[5], 1113 * 60);
        assert_eq!((s.next, s.before, s.left), (5, 4, 36 * 60));
        assert_eq!(status(t, t, t[5], 1200 * 60).next, 0);
        assert_eq!(left_text(36 * 60, false), "36 min");
        assert_eq!(left_text(36 * 60 - 59, false), "36 min");
    }
}
