//! What comes along from Barq 0.x: read once from `%APPDATA%\Barq`, never written to.
use crate::config::{Config, Note, Pin};
use std::collections::HashMap;
use std::path::Path;

pub fn ini(s: &str) -> HashMap<&str, &str> {
    s.lines().filter(|l| !l.starts_with('#')).filter_map(|l| l.trim_end().split_once('=')).collect()
}

/// Returns what was taken over, for the log.
pub fn import(dir: &Path, c: &mut Config) -> Vec<&'static str> {
    let mut did = vec![];
    let Ok(text) = std::fs::read_to_string(dir.join("barq.ini")) else {
        return did;
    };
    let v = ini(text.trim_start_matches('\u{feff}'));
    let num = |k: &str| v.get(k).and_then(|s| s.parse::<f64>().ok()).filter(|n| n.is_finite());
    let on = |k: &str, def: bool| v.get(k).map_or(def, |s| *s == "1");
    if let (Some(lat), Some(lon)) = (num("weather.lat"), num("weather.lon")) {
        c.prayer.place.lat = lat;
        c.prayer.place.lon = lon;
        c.prayer.place.name = v.get("weather.city").filter(|s| !s.is_empty()).unwrap_or(&"Barq").to_string();
        c.weather.on = true;
        did.push("town");
    }
    if let Some(m) = v.get("pray.method").filter(|m| **m != "auto") {
        c.prayer.method = m.to_string();
        did.push("prayer method");
    }
    c.prayer.hanafi = on("pray.hanafi", false);
    for (i, a) in c.prayer.adjust.iter_mut().enumerate() {
        *a = num(&format!("pray.fix{i}")).unwrap_or(0.0).clamp(-60.0, 60.0) as i32;
    }
    c.prayer.hijri_shift = num("hijri.shift").unwrap_or(0.0).clamp(-3.0, 3.0) as i32;
    c.weather.fahrenheit = v.get("weather.unit") == Some(&"f");
    c.money.on = on("money.on", false);
    for (k, to) in [("money.home", &mut c.money.home), ("money.second", &mut c.money.second)] {
        if let Some(m) = v.get(k).map(|s| s.to_uppercase()).filter(|m| crate::money::CURRENCIES.iter().any(|c| c.0 == m)) {
            *to = m;
        }
    }
    c.clipboard.on = on("clip.on", true);
    c.clipboard.paste = on("clip.paste", true);
    let cities: Vec<String> = v.get("city.list").unwrap_or(&"").split(',').map(|s| s.trim().to_string()).filter(|c| crate::cities::by_id(c).is_some()).collect();
    if !cities.is_empty() {
        c.daily.cities = cities;
        did.push("cities");
    }
    c.night.on = on("night.on", false);
    c.night.warm = num("night.k").unwrap_or(0.5).clamp(0.05, 1.0) as f32;
    c.night.slow = num("night.slow").unwrap_or(45.0).clamp(0.0, 120.0) as i32;
    c.night.games = on("night.game", true);
    for (k, to, of) in [("ramadan.mode", &mut c.ramadan.mode, ["auto", "on", "off"]), ("ramadan.isl", &mut c.ramadan.bar, ["all", "near", "off"])] {
        if let Some(s) = v.get(k).filter(|s| of.contains(s)) {
            *to = s.to_string();
        }
    }
    c.ramadan.tell = on("ramadan.say", true);
    c.adhkar.on = on("adhkar.on", false);
    c.adhkar.morning = on("adhkar.am", true);
    c.adhkar.evening = on("adhkar.pm", true);
    for (k, to, most) in [
        ("ramadan.imsak", &mut c.ramadan.imsak, 30.0),
        ("ramadan.tarawih", &mut c.ramadan.tarawih, 120.0),
        ("adhkar.am.after", &mut c.adhkar.after_fajr, 120.0),
        ("adhkar.pm.after", &mut c.adhkar.after_asr, 120.0),
    ] {
        *to = num(k).map_or(*to, |n| n.clamp(0.0, most) as i32);
    }
    for m in &mut c.modes.list {
        if let Some(n) = v.get(format!("mode.{}.name", m.id).as_str()) {
            m.name = n.trim().into();
        }
        m.quiet = on(&format!("mode.{}.hush", m.id), m.quiet);
        m.volume = num(&format!("mode.{}.vol", m.id)).unwrap_or(-1.0).clamp(-1.0, 100.0) as i32;
    }
    if let Some(p) = v.get("dock.pins") {
        // "name>target>args>#key|..."
        let pins: Vec<Pin> = p
            .split('|')
            .filter_map(|p| {
                let f: Vec<&str> = p.split('>').collect();
                let target = f.get(1).filter(|t| !t.is_empty() && !t.starts_with("barq:"))?;
                let args = f.iter().skip(2).find(|a| !a.starts_with('#')).unwrap_or(&"");
                Some(Pin { name: f[0].into(), target: target.to_string(), args: args.to_string() })
            })
            .collect();
        if !pins.is_empty() {
            c.pins.splice(1..1, pins);
            did.push("dock");
        }
    }
    if let Ok(t) = std::fs::read_to_string(dir.join("todo.txt")) {
        c.notes.extend(t.lines().filter_map(|l| l.split_once(' ')).filter(|l| !l.1.trim().is_empty()).map(|(d, t)| Note { text: t.trim().into(), done: d == "x" }));
        did.push("to-dos");
    }
    did
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn takes_over_a_barq_folder() {
        let d = std::env::temp_dir().join(format!("dusk-legacy-{}", std::process::id()));
        std::fs::create_dir_all(&d).unwrap();
        std::fs::write(d.join("barq.ini"), "# Barq\r\nweather.lat=32.07\r\nweather.lon=36.09\r\nweather.city=الزرقاء\r\npray.fix2=3\r\npray.method=jordan\r\nmoney.on=1\r\nmoney.home=eur\r\nnight.on=1\r\nnight.k=0.8\r\nadhkar.on=1\r\nramadan.isl=near\r\nramadan.imsak=12\r\nmode.work.vol=30\r\nmode.study.hush=0\r\ncity.list=tokyo, nowhere,cairo\r\ndock.pins=Code>C:\\code.exe>-n>#code|Start>barq:start\r\n").unwrap();
        std::fs::write(d.join("todo.txt"), "x done\n- مهمة\n- \n").unwrap();
        let mut c = Config::default();
        let did = import(&d, &mut c);
        assert_eq!(did, ["town", "prayer method", "cities", "dock", "to-dos"]);
        assert_eq!((c.prayer.place.name.as_str(), c.prayer.adjust[2]), ("الزرقاء", 3));
        assert_eq!(c.pins[1], Pin { name: "Code".into(), target: "C:\\code.exe".into(), args: "-n".into() });
        assert_eq!(c.notes, [Note { text: "done".into(), done: true }, Note { text: "مهمة".into(), done: false }]);
        assert_eq!((c.money.on, c.money.home.as_str(), c.daily.cities.len()), (true, "EUR", 2));
        assert_eq!((c.night.on, c.night.warm, c.modes.list[0].volume, c.modes.list[1].quiet, c.modes.list[2].volume), (true, 0.8, 30, false, -1));
        assert_eq!((c.adhkar.on, c.ramadan.bar.as_str(), c.ramadan.mode.as_str(), c.ramadan.imsak, c.ramadan.tarawih), (true, "near", "auto", 12, 20));
        assert!(import(Path::new("/nowhere"), &mut c).is_empty());
    }
}
