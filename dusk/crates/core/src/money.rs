//! "50 usd", "20 dinar to euro", "50 دولار بالدينار", for the search in Start. The rates come once a day from the
//! internet as one table, and only if that was switched on; what is typed stays here. From Barq.
use crate::units::{bare, cuts, number, one_space, plain, show, ways};
use std::collections::BTreeMap;

pub const URL: &str = "https://open.er-api.com/v6/latest/USD";
/// Code, English, Arabic, how people write it.
#[rustfmt::skip]
pub static CURRENCIES: &[(&str, &str, &str, &str)] = &[
    ("JOD", "Jordanian dinar", "دينار أردني", "jod,jd,jds,dinar,dinars,دينار,دنانير,دينار اردني,اردني"),
    ("USD", "US dollar", "دولار أمريكي", "usd,$,us$,dollar,dollars,bucks,دولار,دولارات,دولار امريكي"),
    ("EUR", "Euro", "يورو", "eur,€,euro,euros,يورو,اورو"),
    ("SAR", "Saudi riyal", "ريال سعودي", "sar,riyal,riyals,ريال,ريالات,ريال سعودي,سعودي"),
    ("AED", "UAE dirham", "درهم إماراتي", "aed,dhs,dirham,dirhams,درهم,دراهم,درهم اماراتي,اماراتي"),
    ("ILS", "Israeli shekel", "شيكل", "ils,nis,₪,shekel,shekels,شيكل,شيقل,شواكل"),
    ("EGP", "Egyptian pound", "جنيه مصري", "egp,جنيه,جنيهات,جنيه مصري,مصري"),
    ("TRY", "Turkish lira", "ليرة تركية", "₺,tl,lira,ليره,ليرات,ليره تركيه,ليره تركي,تركي"),
    ("GBP", "British pound", "جنيه إسترليني", "gbp,£,sterling,british pound,british pounds,استرليني,جنيه استرليني,باوند استرليني"),
    ("KWD", "Kuwaiti dinar", "دينار كويتي", "kwd,دينار كويتي,كويتي"),
    ("QAR", "Qatari riyal", "ريال قطري", "qar,ريال قطري,قطري"),
    ("BHD", "Bahraini dinar", "دينار بحريني", "bhd,دينار بحريني,بحريني"),
    ("OMR", "Omani rial", "ريال عماني", "omr,ريال عماني,عماني"),
    ("IQD", "Iraqi dinar", "دينار عراقي", "iqd,دينار عراقي,عراقي"),
    ("SYP", "Syrian pound", "ليرة سورية", "syp,ليره سوريه,ليره سوري,سوري"),
    ("LBP", "Lebanese pound", "ليرة لبنانية", "lbp,ليره لبنانيه,ليره لبناني,لبناني"),
    ("MAD", "Moroccan dirham", "درهم مغربي", "درهم مغربي,مغربي"),
    ("TND", "Tunisian dinar", "دينار تونسي", "tnd,دينار تونسي,تونسي"),
    ("DZD", "Algerian dinar", "دينار جزائري", "dzd,دينار جزايري,جزايري"),
    ("CHF", "Swiss franc", "فرنك سويسري", "chf,franc,francs,فرنك,فرنك سويسري"),
    ("CAD", "Canadian dollar", "دولار كندي", "cad,ca$,دولار كندي,كندي"),
    ("AUD", "Australian dollar", "دولار أسترالي", "aud,دولار استرالي,استرالي"),
    ("JPY", "Japanese yen", "ين ياباني", "jpy,¥,yen,ين,ين ياباني"),
    ("CNY", "Chinese yuan", "يوان صيني", "cny,rmb,yuan,يوان,يوان صيني"),
    ("INR", "Indian rupee", "روبية هندية", "inr,₹,rupee,rupees,روبيه,روبيه هنديه"),
    ("KRW", "Korean won", "وون كوري", "krw,₩,won,وون"),
    ("RUB", "Russian rouble", "روبل روسي", "rub,₽,rouble,ruble,rubles,روبل"),
    ("SEK", "Swedish krona", "كرونة سويدية", "sek,كرونه,كرونه سويديه"),
    ("BRL", "Brazilian real", "ريال برازيلي", "brl,ريال برازيلي"),
    ("MYR", "Malaysian ringgit", "رينغيت ماليزي", "myr,ringgit,رينغيت,رنجيت"),
];

/// How much one dollar is.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Rates {
    /// Seconds since 1970.
    pub at: i64,
    pub of: BTreeMap<String, f64>,
}
impl Rates {
    fn good(self) -> Option<Rates> {
        let ok = self.of.len() >= 20 && self.of.contains_key("JOD") && self.of.get("USD").is_some_and(|u| (u - 1.0).abs() < 1e-6);
        ok.then_some(self)
    }
    fn take(at: i64, all: impl Iterator<Item = (String, f64)>) -> Option<Rates> {
        Rates { at, of: all.filter(|(k, v)| k.len() == 3 && *v > 0.0 && v.is_finite()).collect() }.good()
    }
    /// What the site says.
    pub fn from_site(s: &str, now: i64) -> Option<Rates> {
        let j: serde_json::Value = serde_json::from_str(s).ok()?;
        if j["result"] != "success" || j["base_code"] != "USD" {
            return None;
        }
        Self::take(now, j["rates"].as_object()?.iter().filter_map(|(k, v)| Some((k.clone(), v.as_f64()?))))
    }
    /// Our own file: "at <seconds>", then "JOD 0.709".
    pub fn from_file(s: &str, now: i64) -> Option<Rates> {
        let l = || s.lines().filter_map(|l| l.split_once(' '));
        let at = l().find(|l| l.0 == "at")?.1.trim().parse::<i64>().ok()?;
        Self::take(at.min(now), l().filter_map(|(k, v)| Some((k.to_string(), v.trim().parse().ok()?))))
    }
    pub fn to_file(&self) -> String {
        self.of.iter().fold(format!("at {}\n", self.at), |s, (k, v)| s + &format!("{k} {v}\n"))
    }
}

pub fn name(id: &str, ar: bool) -> String {
    CURRENCIES.iter().find(|c| c.0 == id).map_or(id, |c| if ar { c.2 } else { c.1 }).to_string()
}
/// `sure`: the other side is a currency as well, so any code will do.
fn which(w: &str, sure: bool, home: &str, r: Option<&Rates>) -> Option<String> {
    // People mean their own.
    let own = |w: &[&str], of: &[&str], x: &str| w.contains(&x) && of.contains(&home);
    if own(&["دينار", "دنانير", "dinar", "dinars"], &["KWD", "BHD", "IQD", "TND", "DZD"], w)
        || own(&["ليره", "ليرات", "lira"], &["JOD", "SYP", "LBP"], w)
        || own(&["ريال", "ريالات", "riyal"], &["QAR", "OMR"], w)
        || own(&["درهم", "دراهم", "dirham"], &["MAD"], w)
    {
        return Some(home.into());
    }
    if let Some(c) = CURRENCIES.iter().find(|c| !w.is_empty() && c.3.split(',').any(|a| a == w)) {
        return Some(c.0.into());
    }
    let u = w.to_ascii_uppercase();
    let code = sure && w.len() == 3 && w.bytes().all(|c| c.is_ascii_lowercase());
    (code && (CURRENCIES.iter().any(|c| c.0 == u) || r.is_some_and(|r| r.of.contains_key(&u)))).then_some(u)
}
fn parse(typed: &str, home: &str, r: Option<&Rates>) -> Option<(f64, String, Option<String>)> {
    let q = plain(typed);
    let s = bare(&q, &["كم ", "قديش ", "how much is ", "convert ", "حول "]);
    let sign = s.chars().next().filter(|c| "$€£¥₪₺₹₩₽".contains(*c));
    let s = sign.map_or(s, |c| s[c.len_utf8()..].trim());
    let n = number(s);
    let (v, rest) = n.unwrap_or((1.0, s));
    if !(0.0..=1e15).contains(&v) {
        return None;
    }
    let s = one_space(&format!("{} {rest}", sign.map(String::from).unwrap_or_default()));
    if let Some(f) = which(&s, false, home, r) {
        return n.map(|_| (v, f, None)); // "dinar" alone is just a word
    }
    for (a, b) in cuts(&s) {
        let a = [" to", " in", " كم", " الي", " ب"].iter().find_map(|w| a.strip_suffix(w)).unwrap_or(a).trim();
        let Some(f) = which(a, true, home, r) else { continue };
        let mut w = ways(b, &["to ", "in ", "into ", "الي ", "ل ", "كم ", "ب "], &["لل", "بال", "ال", "ل", "ب"]);
        let more: Vec<String> = w.iter().filter(|x| x.contains(" ال")).map(|x| x.replacen(" ال", " ", 1)).collect(); // بالدينار الاردني
        w.extend(more);
        if let Some(t) = w.iter().filter_map(|x| which(x, true, home, r)).find(|t| *t != f) {
            return Some((v, f, Some(t)));
        }
    }
    None
}
fn amount(v: f64) -> String {
    if v != 0.0 && v < 0.1 {
        return show(v);
    }
    let s = format!("{v:.2}");
    let (whole, part) = s.split_once('.').unwrap_or((&s, "00"));
    let mut o = String::new();
    for (i, c) in whole.chars().enumerate() {
        if i > 0 && (whole.len() - i).is_multiple_of(3) {
            o.push(',');
        }
        o.push(c);
    }
    if part == "00" { o } else { format!("{o}.{part}") }
}
#[derive(Debug, PartialEq)]
pub struct Hit {
    pub given: String,
    /// `None`: there is no table to look it up in.
    pub out: Option<String>,
}
pub fn find(typed: &str, home: &str, second: &str, r: Option<&Rates>, ar: bool) -> Option<Hit> {
    let (v, a, b) = parse(typed, home, r)?;
    let mut b = b.unwrap_or_else(|| if a != home { home.into() } else { second.into() });
    if a == b {
        b = if a == "USD" { "EUR" } else { "USD" }.into();
    }
    let given = format!("{} {}", amount(v), name(&a, ar));
    let Some(r) = r else { return Some(Hit { given, out: None }) };
    let out = v * r.of.get(&b)? / r.of.get(&a)?;
    Some(Hit { given, out: Some(format!("{} {}", amount(out), name(&b, ar))) })
}

#[cfg(test)]
mod tests {
    use super::*;
    fn site() -> String {
        let more: String = (b'A'..=b'T').map(|c| format!(",\"Q{}Z\":2", c as char)).collect();
        format!(r#"{{"result":"success","base_code":"USD","rates":{{"USD":1,"JOD":0.709,"EUR":0.8,"SAR":3.75,"ALL":84,"KWD":0.307,"TRY":40,"X":3,"BAD":-1{more}}}}}"#)
    }
    #[test]
    fn rates_are_checked() {
        for s in ["{}", "no", r#"{"result":"error"}"#, r#"{"result":"success","base_code":"USD","rates":{"USD":1,"JOD":0.7}}"#] {
            assert_eq!(Rates::from_site(s, 5), None);
        }
        let r = Rates::from_site(&site(), 1000).unwrap();
        assert_eq!(r.of.len(), 27);
        assert_eq!(Rates::from_file(&r.to_file(), 2000), Some(r));
        assert_eq!(Rates::from_file("at 5\nUSD 1\nJOD 0.7\n", 9), None);
    }
    // The sentences are those Barq checks itself with.
    #[test]
    #[rustfmt::skip]
    fn sentences() {
        let r = Rates::from_site(&site(), 1000);
        for (q, want) in [
        ("50 دولار", Some("35.45 Jordanian dinar")),
        ("50 دولار بالدينار", Some("35.45 Jordanian dinar")),
        ("$50", Some("35.45 Jordanian dinar")),
        ("50$ to eur", Some("40 Euro")),
        ("100 jod", Some("141.04 US dollar")),
        ("usd to jod", Some("0.71 Jordanian dinar")),
        ("10 ليرات", Some("14.10 US dollar")),
        ("1000000 usd", Some("709,000 Jordanian dinar")),
        ("10 دينار كويتي للدولار", Some("32.57 US dollar")),
        ("5 all to usd", Some("0.05952 US dollar")),
        ("100 ريال كم دولار", Some("26.67 US dollar")),
        ("20 دولار بالدينار الاردني", Some("14.18 Jordanian dinar")),
        ("دينار", None),
        ("5 kg", None),
        ("3 all", None),
        ("-5 usd", None),
        ("top 10", None),
        ("", None),
        ("$", None),
        ("50", None),
        ("dollar shave club", None),
        ("5 usd to kg", None),
        ] {
            assert_eq!(find(q, "JOD", "USD", r.as_ref(), false).and_then(|h| h.out), want.map(String::from), "{q}");
        }
        for c in CURRENCIES {
            assert!(c.3.split(',').all(|a| plain(a) == a), "{}", c.0);
        }
        assert_eq!(find("50 usd", "JOD", "USD", None, false), Some(Hit { given: "50 US dollar".into(), out: None }));
        assert_eq!(find("10 دينار", "KWD", "USD", r.as_ref(), true).unwrap().given, format!("10 {}", name("KWD", true)));
    }
}
