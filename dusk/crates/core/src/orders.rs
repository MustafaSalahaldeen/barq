//! Plain words that do something, for the search in Start: "shut down in an hour", "volume 30", "مؤقت ربع ساعة".
//! Only if all of the text is a command: "how to shut down" is a question. The words and the checks are Barq's.
use crate::remind::{Sec, among, digit, number, time_only, words_of};
use std::collections::HashMap;
use std::sync::OnceLock;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Do {
    Off,
    Restart,
    SignOut,
    Sleep,
    Lock,
    Stay,
    Mute,
    Unmute,
    Volume,
    Louder,
    Quieter,
    Light,
    Brighter,
    Dimmer,
    Timer,
    TimerEnd,
    MicOff,
    MicOn,
    Dark,
    Bright,
    Focus,
    FocusEnd,
    Play,
    Pause,
    Next,
    Previous,
    Shot,
    Night,
    NightOff,
    /// `n` is its place in the list.
    Mode,
    ModeEnd,
    Quiet,
    QuietOff,
    /// Those that suit the hour.
    Adhkar,
    AdhkarMorning,
    AdhkarEvening,
}
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Order {
    pub what: Do,
    /// Percent, or the seconds of a timer.
    pub n: Option<f64>,
    /// Not now but then.
    pub at: Option<Sec>,
}
#[rustfmt::skip]
const PHRASES: &[(Do, &str)] = &[
    (Do::Off, "shut down|shutdown|turn off|switch off|power off|turn the pc off|turn off the pc|turn off the computer|turn my pc off|shut the pc down|طفي|اطفي|طفيه|اطفئ|اطفاء|سكر الجهاز|سكر الكمبيوتر|سكر اللابتوب|ايقاف التشغيل|وقف التشغيل|طفي الجهاز"),
    (Do::Restart, "restart|reboot|restart the pc|ريستارت|رستارت|رستر|اعد التشغيل|اعادة التشغيل|اعد تشغيل|اعادة تشغيل|شغل الجهاز من جديد|طفي وشغل"),
    (Do::SignOut, "sign out|log out|logout|log off|logoff|sign off|تسجيل خروج|تسجيل الخروج|سجل خروج|سجل الخروج"),
    (Do::Sleep, "sleep|go to sleep|put the pc to sleep|نام|نوم|نيم|سكون|سليب|خليه ينام|خلي الجهاز ينام"),
    (Do::Lock, "lock|lock the pc|lock the screen|lock screen|اقفل|قفل|اقفل الشاشة|قفل الشاشة"),
    (Do::Stay, "cancel shutdown|cancel the shutdown|cancel shut down|stop the shutdown|don't shut down|dont shut down|do not shut down|cancel sleep|cancel restart|لا تطفي|لا تطفي الجهاز|الغي الاطفاء|الغ الاطفاء|الغي السكون|بطل تطفي|خليه شغال"),
    (Do::Mute, "mute|mute the sound|mute sound|sound off|volume off|turn off the sound|turn the sound off|اكتم|اكتم الصوت|كتم|كتم الصوت|سكت الصوت|طفي الصوت|سكر الصوت|بدون صوت"),
    (Do::Unmute, "unmute|unmute the sound|sound on|volume on|turn on the sound|turn the sound on|رجع الصوت|شغل الصوت|افتح الصوت|فك الكتم|الغي الكتم"),
    (Do::Volume, "volume|the volume|sound|set volume|set the volume|turn the volume|الصوت|صوت|خلي الصوت|حط الصوت"),
    (Do::Louder, "volume up|turn up the volume|turn the volume up|louder|sound up|علي الصوت|ارفع الصوت|زيد الصوت|كبر الصوت"),
    (Do::Quieter, "volume down|turn down the volume|turn the volume down|quieter|sound down|وطي الصوت|نزل الصوت|خفض الصوت|اخفض الصوت|قلل الصوت"),
    (Do::Light, "brightness|screen brightness|the brightness|set brightness|set the brightness|السطوع|سطوع|سطوع الشاشة|الاضاءة|اضاءة|اضاءة الشاشة|ضو الشاشة|خلي السطوع|خلي الاضاءة|خلي اضاءة الشاشة"),
    (Do::Brighter, "brightness up|brighter|turn up the brightness|ارفع السطوع|زيد السطوع|علي السطوع|ارفع الاضاءة|زيد الاضاءة|علي الاضاءة"),
    (Do::Dimmer, "brightness down|turn down the brightness|نزل السطوع|وطي السطوع|خفض السطوع|نزل الاضاءة|وطي الاضاءة|خفف الاضاءة"),
    (Do::Timer, "timer|a timer|set timer|set a timer|start timer|start a timer|مؤقت|المؤقت|تايمر|حط مؤقت|شغل مؤقت|اعمل مؤقت|حط تايمر|شغل تايمر"),
    (Do::TimerEnd, "stop timer|stop the timer|cancel timer|cancel the timer|timer off|وقف المؤقت|الغي المؤقت|سكر المؤقت|وقف التايمر|الغي التايمر"),
    (Do::MicOff, "mute mic|mute the mic|mute my mic|mic off|mute microphone|mute the microphone|turn off the mic|اكتم المايك|سكر المايك|طفي المايك|كتم المايك|اكتم المايكروفون|سكر المايكروفون"),
    (Do::MicOn, "unmute mic|unmute the mic|unmute my mic|mic on|unmute microphone|unmute the microphone|turn on the mic|افتح المايك|شغل المايك|رجع المايك|افتح المايكروفون"),
    (Do::Dark, "dark|dark mode|dark theme|go dark|windows dark|غامق|داكن|الوضع الغامق|الوضع الداكن|الوضع الليلي|وضع ليلي|دارك مود|خلي الويندوز غامق"),
    (Do::Bright, "light mode|light theme|windows light|dark mode off|الوضع الفاتح|وضع فاتح|لايت مود|خلي الويندوز فاتح"),
    (Do::Night, "night light|night light on|turn on night light|turn on the night light|warm colors|warm screen|ضوء الليل|الضوء الليلي|شغل ضوء الليل|شغل الضوء الليلي|دفي الشاشة|الوان دافئة"),
    (Do::NightOff, "night light off|turn off night light|turn off the night light|normal colors|طفي ضوء الليل|طفي الضوء الليلي|وقف الضوء الليلي|الوان عادية"),
    (Do::ModeEnd, "normal mode|end the mode|end mode|stop mode|stop the mode|leave the mode|mode off|as it was|الوضع العادي|وقف الوضع|انهي الوضع|اطلع من الوضع|رجع كل شي|رجع زي ما كان"),
    (Do::Quiet, "quiet|be quiet|do not disturb|don't disturb|dont disturb|عدم الازعاج|لا تزعجني|بدون ازعاج"),
    (Do::QuietOff, "quiet off|disturb me|do not disturb off|الغي عدم الازعاج|وقف عدم الازعاج"),
    (Do::Adhkar, "adhkar|azkar|athkar|my adhkar|اذكار|الاذكار|افتح الاذكار"),
    (Do::AdhkarMorning, "morning adhkar|morning azkar|adhkar of the morning|اذكار الصباح|اذكار الصبح"),
    (Do::AdhkarEvening, "evening adhkar|evening azkar|adhkar of the evening|اذكار المساء|اذكار المسا"),
    (Do::Focus, "focus|focus mode|start focus|start focusing|ركز|تركيز|ابدا تركيز|شغل التركيز|بدي اركز"),
    (Do::FocusEnd, "stop focus|end focus|stop focusing|focus off|وقف التركيز|الغي التركيز|خلص تركيز"),
    (Do::Play, "play music|play the music|resume music|شغل الموسيقى|شغل الاغنية|كمل الاغنية"),
    (Do::Pause, "pause|pause music|pause the music|stop music|stop the music|وقف الموسيقى|وقف الاغنية|وقف الاغاني|سكر الاغنية"),
    (Do::Next, "next song|next track|skip song|skip this song|الاغنية اللي بعدها|الاغنية الجاي|غير الاغنية|اغنية ثانية"),
    (Do::Previous, "previous song|previous track|last song again|الاغنية اللي قبلها|رجع الاغنية"),
    (Do::Shot, "screenshot|take a screenshot|screen shot|لقطة شاشة|سكرين شوت|سكرينشوت|صور الشاشة|خد لقطة شاشة"),
];
fn all() -> &'static HashMap<String, Do> {
    static ALL: OnceLock<HashMap<String, Do>> = OnceLock::new();
    ALL.get_or_init(|| PHRASES.iter().flat_map(|(d, p)| p.split('|').map(|x| (words_of(x).join(" "), *d))).collect())
}

/// 30, 30%, "to thirty", "ل50", "خمسة وعشرين", "max"
fn percent(w: &[String]) -> Option<f64> {
    let mut w: Vec<&str> = w.iter().map(|s| s.as_str()).collect();
    if w.first().is_some_and(|x| among(x, "to at on على علي ل ع الى الي =")) {
        w.remove(0);
    }
    if w.last().is_some_and(|x| among(x, "percent % بالميه بالمايه")) {
        w.pop();
    }
    fn one(x: &str) -> Option<f64> {
        let x = x.strip_prefix(['ل', 'ع']).filter(|y| digit(y)).unwrap_or(x);
        let x = x.trim_matches(['%', '٪']);
        const MORE: [(f64, &str); 6] = [
            (0.0, "zero صفر"),
            (60.0, "sixty ستين"),
            (70.0, "seventy سبعين"),
            (80.0, "eighty تمانين ثمانين"),
            (90.0, "ninety تسعين"),
            (100.0, "hundred max maximum full ميه مايه للاخر عالاخر"),
        ];
        MORE.iter().find(|m| among(x, m.1)).map(|m| m.0).or_else(|| number(x))
    }
    match w[..] {
        [a] => one(a),
        [a, b] => {
            let (x, and) = (one(a)?, b.strip_prefix('و').and_then(one));
            if digit(a) {
                None
            } else if let Some(y) = and.filter(|y| (1.0..10.0).contains(&x) && (20.0..100.0).contains(y)) {
                Some(x + y) // five and twenty
            } else {
                one(b).filter(|y| (20.0..100.0).contains(&x) && (1.0..10.0).contains(y)).map(|y| x + y)
            }
        }
        _ => None,
    }
}
/// Without "the pc", "my computer", "الجهاز" in front.
fn no_object(v: &[String]) -> &[String] {
    let n = if v.len() > 1 && among(&v[0], "the my this") { 2 } else { 1 };
    if v.len() >= n && among(&v[n - 1], "pc computer laptop الجهاز جهازي الكمبيوتر كمبيوتري اللابتوب الحاسوب البيسي") {
        &v[n..]
    } else {
        v
    }
}
pub fn read(s: &str, now: Sec, m: Option<&[i32; 6]>) -> Option<Order> {
    if s.chars().count() > 80 {
        return None;
    }
    let mut w = words_of(s);
    let polite = |x: &String| among(x, "please pls plz بليز رجاء رجا dusk");
    while w.first().is_some_and(polite) {
        w.remove(0);
    }
    while w.last().is_some_and(polite) {
        w.pop();
    }
    let kind = |x: &[String]| matches!(x.join(" ").as_str(), "لو سمحت" | "من فضلك");
    if w.len() > 2 && kind(&w[..2]) {
        w.drain(..2);
    }
    if w.len() > 2 && kind(&w[w.len() - 2..]) {
        w.truncate(w.len() - 2);
    }
    if w.is_empty() || w.len() > 12 {
        return None;
    }
    // The longest phrase it begins with.
    for n in (1..=w.len()).rev() {
        if let Some(o) = all().get(&w[..n].join(" ")).and_then(|d| fits(*d, &w[n..], now, m)) {
            return Some(o);
        }
    }
    // "in an hour shut down", "10 minute timer"
    for n in 1..w.len() {
        let end = |e: usize| e == w.len() || no_object(&w[e..]).is_empty();
        if let Some(d) = (n + 1..=w.len()).rev().filter(|e| end(*e)).find_map(|e| all().get(&w[n..e].join(" "))) {
            return matches!(d, Do::Off | Do::Restart | Do::Sleep | Do::Timer).then(|| fits(*d, &w[..n], now, m)).flatten();
        }
    }
    None
}
fn fits(d: Do, v: &[String], now: Sec, m: Option<&[i32; 6]>) -> Option<Order> {
    let mut o = Order { what: d, n: None, at: None };
    match d {
        Do::Off | Do::Restart | Do::SignOut | Do::Sleep | Do::Lock => {
            let v = no_object(v);
            match v {
                [] => {}
                [x] if among(x, "now هسا هسه الان هلا هلق") => {}
                _ if matches!(d, Do::Lock | Do::SignOut) => return None,
                [x] if !among(x, "tonight midnight") && !x.contains(':') => return None, // "restart 5": five what?
                [x, ..] if x == "for" => return None,
                _ => o.at = Some(time_only(&v.join(" "), now, m).filter(|t| *t > now && *t - now <= 48 * 3600)?),
            }
        }
        Do::Volume | Do::Louder | Do::Quieter | Do::Light | Do::Brighter | Do::Dimmer => {
            if v.is_empty() {
                return (!matches!(d, Do::Volume | Do::Light)).then_some(o);
            }
            o.n = Some(percent(v).filter(|n| (0.0..=100.0).contains(n))?);
            o.what = if matches!(d, Do::Volume | Do::Louder | Do::Quieter) { Do::Volume } else { Do::Light };
        }
        Do::Timer => {
            let mut z = v.to_vec();
            if z.first().is_some_and(|x| among(x, "for of ل لمده مده")) {
                z.remove(0);
            }
            let f = z.first_mut()?;
            if let Some(x) = f.strip_prefix('ل').filter(|x| digit(x)) {
                *f = x.to_string();
            }
            let n = if let Some(n) = percent(&z) {
                n * 60.0
            } else if among(&z[0], "in after within بعد كمان خلال at @ الساعه") {
                return None;
            } else {
                (time_only(&format!("in {}", z.join(" ")), now, m)? - now) as f64
            };
            o.n = Some(Some(n).filter(|n| (1.0..=24.0 * 3600.0).contains(n))?);
        }
        _ if !v.is_empty() => return None,
        _ => {}
    }
    Some(o)
}
/// "1 h 30 min", "10 min", "45 s"
pub fn span(sec: i64, ar: bool) -> String {
    let (h, m, s) = (sec / 3600, sec / 60 % 60, sec % 60);
    if !ar {
        return match (h, m, s) {
            (0, 0, s) => format!("{s} s"),
            (0, m, 0) => format!("{m} min"),
            (0, m, s) => format!("{m}:{s:02} min"),
            (h, 0, _) => format!("{h} h"),
            (h, m, _) => format!("{h} h {m} min"),
        };
    }
    let many = |n: i64, one: &str, two: &str, few: &str| match n {
        1 => one.to_string(),
        2 => two.into(),
        3..=10 => format!("{n} {few}"),
        _ => format!("{n} {one}"),
    };
    let (a, b) = (many(h, "ساعة", "ساعتان", "ساعات"), many(m, "دقيقة", "دقيقتان", "دقائق"));
    match (h, m, s) {
        (0, 0, s) => many(s, "ثانية", "ثانيتان", "ثوانٍ"),
        (0, _, 0) => b,
        (0, m, s) => format!("{m}:{s:02} دقيقة"),
        (_, 0, _) => a,
        _ => format!("{a} و{b}"),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    const SUN: [i32; 6] = [240, 330, 750, 960, 1140, 1230];
    const NOW: Sec = 20000 * 86400 + 20 * 3600; // eight in the evening
    #[test]
    #[rustfmt::skip]
    fn commands() {
        let mut bad = vec![];
        for (s, what, n, after) in [
        ("shut down in an hour", Do::Off, -1.0, 3600),
        ("shutdown", Do::Off, -1.0, 0),
        ("Shut down the PC", Do::Off, -1.0, 0),
        ("turn off the computer in 30 minutes", Do::Off, -1.0, 1800),
        ("in an hour shut down", Do::Off, -1.0, 3600),
        ("shut down in 2 hours please", Do::Off, -1.0, 7200),
        ("shut down at 11 pm", Do::Off, -1.0, 3 * 3600),
        ("in 10 minutes turn off the pc", Do::Off, -1.0, 600),
        ("restart", Do::Restart, -1.0, 0),
        ("reboot now", Do::Restart, -1.0, 0),
        ("sign out", Do::SignOut, -1.0, 0),
        ("sleep", Do::Sleep, -1.0, 0),
        ("sleep in 20 min", Do::Sleep, -1.0, 1200),
        ("lock", Do::Lock, -1.0, 0),
        ("lock the pc", Do::Lock, -1.0, 0),
        ("cancel the shutdown", Do::Stay, -1.0, 0),
        ("mute", Do::Mute, -1.0, 0),
        ("Unmute", Do::Unmute, -1.0, 0),
        ("volume 30", Do::Volume, 30.0, 0),
        ("volume to 45%", Do::Volume, 45.0, 0),
        ("set the volume to thirty", Do::Volume, 30.0, 0),
        ("volume twenty five", Do::Volume, 25.0, 0),
        ("volume max", Do::Volume, 100.0, 0),
        ("volume 0", Do::Volume, 0.0, 0),
        ("volume up", Do::Louder, -1.0, 0),
        ("turn the volume up to 50", Do::Volume, 50.0, 0),
        ("louder", Do::Louder, -1.0, 0),
        ("timer 10", Do::Timer, 600.0, 0),
        ("timer 10 minutes", Do::Timer, 600.0, 0),
        ("set a timer for 1h30m", Do::Timer, 5400.0, 0),
        ("10 minute timer", Do::Timer, 600.0, 0),
        ("timer 45 seconds", Do::Timer, 45.0, 0),
        ("timer half an hour", Do::Timer, 1800.0, 0),
        ("stop the timer", Do::TimerEnd, -1.0, 0),
        ("dark", Do::Dark, -1.0, 0),
        ("dark mode", Do::Dark, -1.0, 0),
        ("light mode", Do::Bright, -1.0, 0),
        ("brightness 60", Do::Light, 60.0, 0),
        ("set brightness to 60 percent", Do::Light, 60.0, 0),
        ("mute the mic", Do::MicOff, -1.0, 0),
        ("focus", Do::Focus, -1.0, 0),
        ("turn on the night light", Do::Night, -1.0, 0),
        ("night light off", Do::NightOff, -1.0, 0),
        ("الضوء الليلي", Do::Night, -1.0, 0),
        ("طفي الضوء الليلي", Do::NightOff, -1.0, 0),
        ("رجّع كل شي", Do::ModeEnd, -1.0, 0),
        ("do not disturb", Do::Quiet, -1.0, 0),
        ("أذكار الصباح", Do::AdhkarMorning, -1.0, 0),
        ("أذكار المساء", Do::AdhkarEvening, -1.0, 0),
        ("adhkar", Do::Adhkar, -1.0, 0),
        ("pause", Do::Pause, -1.0, 0),
        ("next song", Do::Next, -1.0, 0),
        ("screenshot", Do::Shot, -1.0, 0),
        ("طفّي بعد ساعة", Do::Off, -1.0, 3600),
        ("طفي الجهاز", Do::Off, -1.0, 0),
        ("طفّي الكمبيوتر بعد نص ساعة", Do::Off, -1.0, 1800),
        ("بعد ساعة طفي الجهاز", Do::Off, -1.0, 3600),
        ("بعد ساعتين ونص طفّي", Do::Off, -1.0, 9000),
        ("طفي الجهاز الساعة 11 بالليل", Do::Off, -1.0, 3 * 3600),
        ("اطفي بعد ١٠ دقايق لو سمحت", Do::Off, -1.0, 600),
        ("إيقاف التشغيل", Do::Off, -1.0, 0),
        ("أعد التشغيل", Do::Restart, -1.0, 0),
        ("إعادة تشغيل الجهاز", Do::Restart, -1.0, 0),
        ("تسجيل الخروج", Do::SignOut, -1.0, 0),
        ("نام", Do::Sleep, -1.0, 0),
        ("نام بعد ربع ساعة", Do::Sleep, -1.0, 900),
        ("اقفل", Do::Lock, -1.0, 0),
        ("اقفل الجهاز", Do::Lock, -1.0, 0),
        ("لا تطفي", Do::Stay, -1.0, 0),
        ("اكتم", Do::Mute, -1.0, 0),
        ("اكتم الصوت", Do::Mute, -1.0, 0),
        ("طفي الصوت", Do::Mute, -1.0, 0),
        ("رجّع الصوت", Do::Unmute, -1.0, 0),
        ("الصوت 30", Do::Volume, 30.0, 0),
        ("الصوت على ٥٠٪", Do::Volume, 50.0, 0),
        ("خلّي الصوت خمسة وعشرين بالمية", Do::Volume, 25.0, 0),
        ("حط الصوت ل40", Do::Volume, 40.0, 0),
        ("علّي الصوت", Do::Louder, -1.0, 0),
        ("وطّي الصوت", Do::Quieter, -1.0, 0),
        ("الصوت للآخر", Do::Volume, 100.0, 0),
        ("مؤقت 10", Do::Timer, 600.0, 0),
        ("مؤقت ربع ساعة", Do::Timer, 900.0, 0),
        ("حط مؤقت ل10 دقايق", Do::Timer, 600.0, 0),
        ("تايمر 5 دقايق", Do::Timer, 300.0, 0),
        ("مؤقت خمس دقايق", Do::Timer, 300.0, 0),
        ("وقّف المؤقت", Do::TimerEnd, -1.0, 0),
        ("غامق", Do::Dark, -1.0, 0),
        ("الوضع الفاتح", Do::Bright, -1.0, 0),
        ("السطوع 60", Do::Light, 60.0, 0),
        ("إضاءة الشاشة 40%", Do::Light, 40.0, 0),
        ("اكتم المايك", Do::MicOff, -1.0, 0),
        ("افتح المايك", Do::MicOn, -1.0, 0),
        ("ركّز", Do::Focus, -1.0, 0),
        ("وقّف الموسيقى", Do::Pause, -1.0, 0),
        ("لقطة شاشة", Do::Shot, -1.0, 0),
        ] {
            let o = read(s, NOW, Some(&SUN));
            let ok = o.is_some_and(|o| o.what == what && o.n.unwrap_or(-1.0) == n && o.at.map_or(0, |a| a - NOW) == after);
            if !ok {
                bad.push(format!("{s} -> {o:?}"));
            }
        }
        assert!(bad.is_empty(), "{}", bad.join("\n"));
    }
    #[test]
    #[rustfmt::skip]
    fn no_commands() {
        for s in [
        "",
        "shut",
        "how to shut down",
        "shut down button",
        "shut down 10",
        "restart 5",
        "restart game",
        "reboot movie",
        "sleep music",
        "sleep 8",
        "sleeping dogs",
        "lock picking",
        "lock screen wallpaper",
        "lock in an hour",
        "mute swan",
        "volume",
        "volume 300",
        "volume -5",
        "volume 30 manga",
        "volume control",
        "sound blaster",
        "timer",
        "timer 0",
        "timer app",
        "timer 10 songs",
        "timer 99999",
        "dark souls",
        "darktable",
        "light",
        "lightroom",
        "brightness",
        "brightness 101",
        "focus tree",
        "next",
        "play",
        "screenshot tool",
        "turn off notifications",
        "turn off wifi",
        "shut down every day at 5",
        "in an hour",
        "remind me in an hour to shut down",
        "sign out of google",
        "طفي اللمبة",
        "طفي النار بعد ساعة",
        "كيف اطفي الجهاز",
        "طفي 10",
        "نام الولد",
        "نام بكير",
        "اقفل الباب",
        "اكتم السر",
        "الصوت",
        "الصوت والصورة",
        "الصوت 300",
        "صوت المطر",
        "مؤقت",
        "مؤقت المطبخ",
        "السطوع",
        "غامق وفاتح",
        "ركز معي",
        "ذكرني بعد ساعة اطفي الجهاز",
        "بعد ساعة",
        "وقف",
        "فاتح",
        ] {
            assert_eq!(read(s, NOW, Some(&SUN)), None, "{s}");
        }
    }
    #[test]
    fn spans() {
        assert_eq!([span(45, false), span(600, false), span(605, false), span(5400, false)], ["45 s", "10 min", "10:05 min", "1 h 30 min"]);
        assert_eq!(span(9000, true), "ساعتان و30 دقيقة");
    }
}
