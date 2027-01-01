//! "5 kg", "30 inch to cm", "100 f", "5 كيلو", "30 انش كم سم": units, for the search in Start. From Barq.

#[derive(Clone, Copy, PartialEq, Debug)]
enum Kind {
    Len,
    Weight,
    Temp,
    Vol,
    Speed,
    Data,
    Rate,
}
use Kind::*;
struct Unit {
    id: &'static str,
    kind: Kind,
    /// Times k, plus add, is the first unit of its kind.
    k: f64,
    add: f64,
    en: &'static str,
    ar: &'static str,
    /// How people write it, as `plain` makes it.
    also: &'static str,
    /// What is shown when nobody says into what.
    to: &'static str,
    /// Only with a target: "5k" is rarely Kelvin.
    shy: bool,
}
#[rustfmt::skip]
static UNITS: &[Unit] = &[
    Unit { id: "m", kind: Len, k: 1.0, add: 0.0, en: "m", ar: "متر", also: "m,meter,meters,metre,metres,م,متر,امتار,مترات", to: "ft,in", shy: false },
    Unit { id: "cm", kind: Len, k: 0.01, add: 0.0, en: "cm", ar: "سم", also: "cm,cms,centimeter,centimeters,centimetre,centimetres,سم,سنتي,سنتيمتر,سنتمتر,سانتي", to: "in,ft", shy: false },
    Unit { id: "mm", kind: Len, k: 0.001, add: 0.0, en: "mm", ar: "ملم", also: "mm,millimeter,millimeters,millimetre,millimetres,ملم,مم,ميلي,ملي,مليمتر,ميليمتر", to: "cm,in", shy: false },
    Unit { id: "km", kind: Len, k: 1000.0, add: 0.0, en: "km", ar: "كم", also: "km,kms,kilometer,kilometers,kilometre,kilometres,كم,كيلومتر,كيلو متر,كيلومترات", to: "mi,m", shy: false },
    Unit { id: "in", kind: Len, k: 0.0254, add: 0.0, en: "in", ar: "إنش", also: "in,inch,inches,\",″,”,انش,انشات,بوصه,بوصات,انج", to: "cm", shy: false },
    Unit { id: "ft", kind: Len, k: 0.3048, add: 0.0, en: "ft", ar: "قدم", also: "ft,foot,feet,قدم,اقدام,فوت", to: "cm,m", shy: false },
    Unit { id: "yd", kind: Len, k: 0.9144, add: 0.0, en: "yd", ar: "ياردة", also: "yd,yds,yard,yards,يارد,يارده,ياردات", to: "m", shy: false },
    Unit { id: "mi", kind: Len, k: 1609.344, add: 0.0, en: "mi", ar: "ميل", also: "mi,mile,miles,ميل,اميال", to: "km", shy: false },
    Unit { id: "nmi", kind: Len, k: 1852.0, add: 0.0, en: "nmi", ar: "ميل بحري", also: "nmi,nautical mile,nautical miles,ميل بحري", to: "km", shy: false },
    Unit { id: "kg", kind: Weight, k: 1.0, add: 0.0, en: "kg", ar: "كغم", also: "kg,kgs,kilo,kilos,kilogram,kilograms,كغ,كغم,كجم,كيلو,كيلوغرام,كيلوجرام,كيلو غرام,كيلو جرام", to: "lb,g", shy: false },
    Unit { id: "g", kind: Weight, k: 0.001, add: 0.0, en: "g", ar: "غم", also: "g,gr,gram,grams,غ,غم,جم,غرام,جرام,غرامات,جرامات", to: "oz,kg", shy: false },
    Unit { id: "mg", kind: Weight, k: 1e-6, add: 0.0, en: "mg", ar: "ملغم", also: "mg,milligram,milligrams,ملغ,ملغم,مليغرام,ميليغرام,ملليجرام", to: "g", shy: false },
    Unit { id: "t", kind: Weight, k: 1000.0, add: 0.0, en: "t", ar: "طن", also: "t,ton,tons,tonne,tonnes,طن,اطنان", to: "kg,lb", shy: false },
    Unit { id: "lb", kind: Weight, k: 0.45359237, add: 0.0, en: "lb", ar: "باوند", also: "lb,lbs,pound,pounds,باوند,باوندات,رطل", to: "kg,g", shy: false },
    Unit { id: "oz", kind: Weight, k: 0.028349523125, add: 0.0, en: "oz", ar: "أونصة", also: "oz,ounce,ounces,اونصه,اونصات,اونس", to: "g", shy: false },
    Unit { id: "st", kind: Weight, k: 6.35029318, add: 0.0, en: "st", ar: "ستون", also: "st,stone,stones,ستون", to: "kg", shy: false },
    Unit { id: "c", kind: Temp, k: 1.0, add: 0.0, en: "°C", ar: "°م", also: "c,°c,celsius,centigrade,degrees c,degrees celsius,°م,ميويه,ميوي,درجه ميويه,سيليزيوس,سلسيوس", to: "f", shy: false },
    Unit { id: "f", kind: Temp, k: 5.0 / 9.0, add: -160.0 / 9.0, en: "°F", ar: "°ف", also: "f,°f,fahrenheit,degrees f,degrees fahrenheit,ف,°ف,فهرنهايت,درجه فهرنهايت,درجه فهرنهايتيه", to: "c", shy: false },
    Unit { id: "k", kind: Temp, k: 1.0, add: -273.15, en: "K", ar: "كلفن", also: "kelvin,كلفن,كالفن", to: "c", shy: false },
    Unit { id: "k", kind: Temp, k: 1.0, add: -273.15, en: "K", ar: "كلفن", also: "k", to: "c", shy: true },
    Unit { id: "l", kind: Vol, k: 1.0, add: 0.0, en: "L", ar: "لتر", also: "l,lt,ltr,liter,liters,litre,litres,لتر,ليتر,لترات", to: "gal,ml", shy: false },
    Unit { id: "ml", kind: Vol, k: 0.001, add: 0.0, en: "ml", ar: "مل", also: "ml,milliliter,milliliters,millilitre,millilitres,مل,ملل,مليلتر,ميليلتر", to: "floz,l", shy: false },
    Unit { id: "m3", kind: Vol, k: 1000.0, add: 0.0, en: "m³", ar: "م³", also: "m3,m³,cubic meter,cubic meters,متر مكعب,م3,م³", to: "l", shy: false },
    Unit { id: "gal", kind: Vol, k: 3.785411784, add: 0.0, en: "gal", ar: "غالون", also: "gal,gallon,gallons,غالون,جالون,غالونات", to: "l", shy: false },
    Unit { id: "qt", kind: Vol, k: 0.946352946, add: 0.0, en: "qt", ar: "كوارت", also: "qt,quart,quarts,كوارت", to: "l", shy: false },
    Unit { id: "pt", kind: Vol, k: 0.473176473, add: 0.0, en: "pt", ar: "باينت", also: "pt,pint,pints,باينت", to: "ml", shy: false },
    Unit { id: "cup", kind: Vol, k: 0.2365882365, add: 0.0, en: "cups", ar: "كوب", also: "cup,cups,كوب,كاسه,اكواب", to: "ml", shy: false },
    Unit { id: "floz", kind: Vol, k: 0.0295735295625, add: 0.0, en: "fl oz", ar: "أونصة سائلة", also: "floz,fl oz,fluid ounce,fluid ounces,اونصه سايله", to: "ml", shy: false },
    Unit { id: "tbsp", kind: Vol, k: 0.01478676478125, add: 0.0, en: "tbsp", ar: "ملعقة كبيرة", also: "tbsp,tablespoon,tablespoons,ملعقه كبيره,ملاعق كبيره", to: "ml", shy: false },
    Unit { id: "tsp", kind: Vol, k: 0.00492892159375, add: 0.0, en: "tsp", ar: "ملعقة صغيرة", also: "tsp,teaspoon,teaspoons,ملعقه صغيره,ملاعق صغيره", to: "ml", shy: false },
    Unit { id: "kmh", kind: Speed, k: 1.0, add: 0.0, en: "km/h", ar: "كم/س", also: "km/h,kmh,kph,kmph,كم/س,كم/ساعه,كم بالساعه,كيلو بالساعه,كيلومتر بالساعه", to: "mph,ms", shy: false },
    Unit { id: "mph", kind: Speed, k: 1.609344, add: 0.0, en: "mph", ar: "ميل/س", also: "mph,mi/h,miles per hour,ميل/س,ميل/ساعه,ميل بالساعه", to: "kmh", shy: false },
    Unit { id: "ms", kind: Speed, k: 3.6, add: 0.0, en: "m/s", ar: "م/ث", also: "m/s,mps,meters per second,م/ث,م/ثانيه,متر بالثانيه", to: "kmh", shy: false },
    Unit { id: "kn", kind: Speed, k: 1.852, add: 0.0, en: "kn", ar: "عقدة", also: "kn,knot,knots,عقده,عقد", to: "kmh", shy: false },
    Unit { id: "fts", kind: Speed, k: 1.09728, add: 0.0, en: "ft/s", ar: "قدم/ث", also: "ft/s,fps,قدم/ث", to: "ms", shy: false },
    Unit { id: "b", kind: Data, k: 1.0, add: 0.0, en: "bytes", ar: "بايت", also: "b,byte,bytes,بايت", to: "kb", shy: false },
    Unit { id: "kb", kind: Data, k: 1e3, add: 0.0, en: "KB", ar: "KB", also: "kb,kilobyte,kilobytes,كيلوبايت,كيلو بايت", to: "mb", shy: false },
    Unit { id: "mb", kind: Data, k: 1e6, add: 0.0, en: "MB", ar: "MB", also: "mb,meg,megabyte,megabytes,ميغا,ميجا,ميغابايت,ميجابايت,ميجا بايت", to: "gb,mib", shy: false },
    Unit { id: "gb", kind: Data, k: 1e9, add: 0.0, en: "GB", ar: "GB", also: "gb,gig,gigs,gigabyte,gigabytes,غيغا,جيجا,غيغابايت,جيجابايت,جيجا بايت", to: "mb,gib", shy: false },
    Unit { id: "tb", kind: Data, k: 1e12, add: 0.0, en: "TB", ar: "TB", also: "tb,terabyte,terabytes,تيرا,تيرابايت,تيرا بايت", to: "gb,gib", shy: false },
    Unit { id: "kib", kind: Data, k: 1024.0, add: 0.0, en: "KiB", ar: "KiB", also: "kib,kibibyte", to: "kb", shy: false },
    Unit { id: "mib", kind: Data, k: 1048576.0, add: 0.0, en: "MiB", ar: "MiB", also: "mib,mebibyte", to: "mb", shy: false },
    Unit { id: "gib", kind: Data, k: 1073741824.0, add: 0.0, en: "GiB", ar: "GiB", also: "gib,gibibyte", to: "gb", shy: false },
    Unit { id: "tib", kind: Data, k: 1099511627776.0, add: 0.0, en: "TiB", ar: "TiB", also: "tib,tebibyte", to: "tb", shy: false },
    Unit { id: "mbps", kind: Rate, k: 1.0, add: 0.0, en: "Mbps", ar: "Mbps", also: "mbps,mbit/s,mbit,megabit,megabits,ميجابت,ميغابت", to: "mbs", shy: false },
    Unit { id: "gbps", kind: Rate, k: 1000.0, add: 0.0, en: "Gbps", ar: "Gbps", also: "gbps,gbit/s,gbit,gigabit,جيجابت,غيغابت", to: "mbs", shy: false },
    Unit { id: "kbps", kind: Rate, k: 0.001, add: 0.0, en: "Kbps", ar: "Kbps", also: "kbps,kbit/s,kbit", to: "kbs", shy: false },
    Unit { id: "mbs", kind: Rate, k: 8.0, add: 0.0, en: "MB/s", ar: "MB/s", also: "mb/s,ميجا بالثانيه,ميغا بالثانيه", to: "mbps", shy: false },
    Unit { id: "kbs", kind: Rate, k: 0.008, add: 0.0, en: "KB/s", ar: "KB/s", also: "kb/s", to: "mbps", shy: false },
];

pub use crate::search::normal as plain;

fn by_name(w: &str, shy: bool) -> Option<&'static Unit> {
    UNITS.iter().find(|u| !w.is_empty() && (shy || !u.shy) && u.also.split(',').any(|a| a == w))
}
/// A number at the beginning, 1,000.5 and 2,5 as well, and what comes after it.
pub fn number(s: &str) -> Option<(f64, &str)> {
    let mut n = String::new();
    let (mut comma, mut after, mut dot, mut end, mut digits) = (0, 0, false, 0, 0);
    for (i, c) in s.char_indices() {
        let c2 = crate::calc::western(c);
        match c2 {
            '-' | '+' if i == 0 => n.push(c2),
            '0'..='9' => {
                n.push(c2);
                digits += 1;
                after += (comma > 0) as i32;
            }
            '.' if !dot => {
                n.push('.');
                dot = true;
            }
            ',' | '٬' if !dot && digits > 0 && (comma == 0 || after == 3) => {
                comma += 1;
                after = 0;
                n.push(',');
            }
            _ => break,
        }
        end = i + c.len_utf8();
    }
    if digits == 0 || n.ends_with(',') {
        return None;
    }
    if comma == 1 && !dot && after != 3 {
        n = n.replace(',', ".");
    }
    Some((n.replace(',', "").parse().ok()?, &s[end..]))
}
pub fn show(v: f64) -> String {
    let a = v.abs();
    if a != 0.0 && !(1e-9..1e15).contains(&a) {
        return format!("{v:.4e}");
    }
    let d = if a >= 1000.0 {
        1
    } else if a >= 1.0 || a == 0.0 {
        3
    } else {
        (3 - a.log10().floor() as i32).min(12)
    };
    let s = format!("{v:.*}", d as usize);
    let s = s.trim_end_matches('0').trim_end_matches('.');
    if s == "-0" { "0".into() } else { s.into() }
}
/// Words in front and marks behind that only make it a question.
pub(crate) fn bare<'a>(s: &'a str, ask: &[&str]) -> &'a str {
    let s = s.trim();
    let s = ask.iter().find_map(|a| s.strip_prefix(a)).unwrap_or(s);
    s.trim_end_matches(['?', '؟', '=', ' ']).trim()
}
/// Every way to read what stands behind "to": with the words for it and the Arabic letters taken off.
pub(crate) fn ways(b: &str, words: &[&str], letters: &[&str]) -> Vec<String> {
    let mut v = vec![b.to_string()];
    v.extend(words.iter().filter_map(|w| b.strip_prefix(w)).map(|s| s.trim().to_string()));
    for w in letters {
        let more: Vec<String> = v.iter().filter_map(|x| x.strip_prefix(w)).map(String::from).collect();
        v.extend(more);
    }
    v
}
/// Cuts at every gap, the last one first.
pub(crate) fn cuts(s: &str) -> impl Iterator<Item = (&str, &str)> {
    s.char_indices().rev().filter(|(i, c)| *i > 0 && matches!(c, ' ' | '=' | '>')).map(|(i, _)| (s[..i].trim_end_matches(['=', '-', '>', ' ']), s[i + 1..].trim()))
}
pub(crate) fn one_space(s: &str) -> String {
    s.split_whitespace().collect::<Vec<_>>().join(" ")
}

/// What it is in other units, and what was asked.
pub fn find(typed: &str, ar: bool) -> Vec<(String, String)> {
    let q = plain(typed);
    // "how many cm are 30 inches" is left to the web
    let s = bare(&q, &["كم في ", "كم ", "how much is ", "convert ", "حول "]);
    let Some((v, rest)) = number(s) else { return vec![] };
    let s = one_space(rest);
    let (mut from, mut to) = (by_name(&s, false), None);
    if from.is_none() {
        let words = ["to ", "in ", "into ", "as ", "= ", "> ", "-> ", "الي ", "ل ", "كم ", "ب ", "بال ", "في "];
        'cut: for (a, b) in cuts(&s) {
            let Some(f) = by_name(a, true) else { continue };
            for w in ways(b, &words, &["لل", "بال", "ال", "ل", "ب"]) {
                if let Some(t) = by_name(&w, true).filter(|t| t.kind == f.kind) {
                    (from, to) = (Some(f), Some(t));
                    break 'cut;
                }
            }
        }
    }
    let Some(f) = from else { return vec![] };
    let base = v * f.k + f.add;
    if (f.kind != Temp && v < 0.0) || (f.kind == Temp && base < -273.15 - 1e-9) {
        return vec![];
    }
    let goals: Vec<&Unit> = match to {
        Some(t) => vec![t],
        None => f.to.split(',').filter_map(|w| UNITS.iter().find(|u| u.id == w)).collect(),
    };
    let name = |u: &Unit| if ar { u.ar } else { u.en };
    goals.into_iter().map(|t| (format!("{} {}", show((base - t.add) / t.k), name(t)), format!("{} {}", show(v), name(f)))).collect()
}

#[cfg(test)]
mod tests {
    use super::*;
    fn all(ar: bool, v: &[(&str, Option<&str>)]) {
        for (q, want) in v {
            assert_eq!(find(q, ar).first().map(|x| x.0.as_str()), *want, "{q}");
        }
    }
    // The sentences are those Barq checks itself with.
    #[test]
    #[rustfmt::skip]
    fn english() {
        all(false, &[
        ("5 kg", Some("11.023 lb")),
        ("5kg", Some("11.023 lb")),
        ("30 inch to cm", Some("76.2 cm")),
        ("30 in in cm", Some("76.2 cm")),
        ("100 f", Some("37.778 °C")),
        ("-40 c", Some("-40 °F")),
        ("37,5 °c", Some("99.5 °F")),
        ("1,000 m to km", Some("1 km")),
        ("1 mm to km", Some("0.000001 km")),
        ("100 km/h", Some("62.137 mph")),
        ("1 tb in gib", Some("931.323 GiB")),
        ("100 mbps", Some("12.5 MB/s")),
        ("2 l = ml", Some("2000 ml")),
        ("300 k to c", Some("26.85 °C")),
        ("7 zip", None),
        ("5", None),
        ("5k", None),
        ("5 kg to cm", None),
        ("kg", None),
        ("-5 kg", None),
        ("-300 c", None),
        ("3d viewer", None),
        ("", None),
        ("1.2.3 m", None),
        ]);
    }
    #[test]
    #[rustfmt::skip]
    fn arabic() {
        all(true, &[
        ("5 كيلو", Some("11.023 باوند")),
        ("30 انش", Some("76.2 سم")),
        ("٣٠ انش كم سم", Some("76.2 سم")),
        ("30 انش للسم", Some("76.2 سم")),
        ("30 ميل كم", Some("48.28 كم")),
        ("100 فهرنهايت", Some("37.778 °م")),
        ("١٢٫٥ متر الى سم", Some("1250 سم")),
        ("كم 5 قدم بالمتر", Some("1.524 متر")),
        ("3 كيلو متر", Some("1.864 ميل")),
        ("80 كيلو بالساعه", Some("49.71 ميل/س")),
        ]);
    }
    #[test]
    fn every_target_is_there() {
        for u in UNITS {
            assert!(!u.to.is_empty(), "{}", u.id);
            assert!(u.to.split(',').all(|t| UNITS.iter().any(|x| x.id == t && x.kind == u.kind)), "{}", u.id);
            for a in u.also.split(',') {
                assert_eq!(plain(a), a, "{}", u.id);
            }
        }
    }
}
