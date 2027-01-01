//! Which city lies in which time zone of Windows. Windows knows when their summer time begins, so nothing is asked
//! from the internet. The list is Barq's.

/// Id, English, Arabic, other names it is found by, name of the zone.
#[rustfmt::skip]
pub static CITIES: &[(&str, &str, &str, &str, &str)] = &[
    ("amman", "Amman", "عمّان", "jordan الأردن", "Jordan Standard Time"),
    ("irbid", "Irbid", "إربد", "jordan الأردن", "Jordan Standard Time"),
    ("aqaba", "Aqaba", "العقبة", "jordan الأردن", "Jordan Standard Time"),
    ("jerusalem", "Jerusalem", "القدس", "palestine فلسطين al quds", "West Bank Standard Time"),
    ("gaza", "Gaza", "غزة", "palestine فلسطين", "West Bank Standard Time"),
    ("ramallah", "Ramallah", "رام الله", "palestine فلسطين", "West Bank Standard Time"),
    ("damascus", "Damascus", "دمشق", "syria سوريا الشام", "Syria Standard Time"),
    ("beirut", "Beirut", "بيروت", "lebanon لبنان", "Middle East Standard Time"),
    ("baghdad", "Baghdad", "بغداد", "iraq العراق", "Arabic Standard Time"),
    ("mecca", "Mecca", "مكة", "makkah saudi السعودية", "Arab Standard Time"),
    ("medina", "Medina", "المدينة المنورة", "madinah saudi السعودية", "Arab Standard Time"),
    ("riyadh", "Riyadh", "الرياض", "saudi السعودية", "Arab Standard Time"),
    ("jeddah", "Jeddah", "جدة", "saudi السعودية", "Arab Standard Time"),
    ("kuwait", "Kuwait City", "الكويت", "", "Arab Standard Time"),
    ("doha", "Doha", "الدوحة", "qatar قطر", "Arab Standard Time"),
    ("manama", "Manama", "المنامة", "bahrain البحرين", "Arab Standard Time"),
    ("dubai", "Dubai", "دبي", "emirates uae الإمارات", "Arabian Standard Time"),
    ("abudhabi", "Abu Dhabi", "أبو ظبي", "emirates uae الإمارات", "Arabian Standard Time"),
    ("muscat", "Muscat", "مسقط", "oman عمان", "Arabian Standard Time"),
    ("sanaa", "Sanaa", "صنعاء", "yemen اليمن", "Arab Standard Time"),
    ("cairo", "Cairo", "القاهرة", "egypt مصر", "Egypt Standard Time"),
    ("khartoum", "Khartoum", "الخرطوم", "sudan السودان", "Sudan Standard Time"),
    ("tripoli", "Tripoli", "طرابلس", "libya ليبيا", "Libya Standard Time"),
    ("tunis", "Tunis", "تونس", "tunisia", "W. Central Africa Standard Time"),
    ("algiers", "Algiers", "الجزائر", "algeria", "W. Central Africa Standard Time"),
    ("casablanca", "Casablanca", "الدار البيضاء", "morocco rabat المغرب الرباط", "Morocco Standard Time"),
    ("istanbul", "Istanbul", "إسطنبول", "turkey ankara تركيا أنقرة", "Turkey Standard Time"),
    ("tehran", "Tehran", "طهران", "iran إيران", "Iran Standard Time"),
    ("london", "London", "لندن", "england uk britain بريطانيا", "GMT Standard Time"),
    ("dublin", "Dublin", "دبلن", "ireland إيرلندا", "GMT Standard Time"),
    ("lisbon", "Lisbon", "لشبونة", "portugal البرتغال", "GMT Standard Time"),
    ("paris", "Paris", "باريس", "france فرنسا", "Romance Standard Time"),
    ("madrid", "Madrid", "مدريد", "spain barcelona إسبانيا برشلونة", "Romance Standard Time"),
    ("berlin", "Berlin", "برلين", "germany munich ألمانيا ميونخ", "W. Europe Standard Time"),
    ("vienna", "Vienna", "فيينا", "austria النمسا", "W. Europe Standard Time"),
    ("rome", "Rome", "روما", "italy milan إيطاليا ميلانو", "W. Europe Standard Time"),
    ("amsterdam", "Amsterdam", "أمستردام", "netherlands holland هولندا", "W. Europe Standard Time"),
    ("brussels", "Brussels", "بروكسل", "belgium بلجيكا", "Romance Standard Time"),
    ("zurich", "Zurich", "زيورخ", "switzerland geneva سويسرا جنيف", "W. Europe Standard Time"),
    ("stockholm", "Stockholm", "ستوكهولم", "sweden السويد", "W. Europe Standard Time"),
    ("oslo", "Oslo", "أوسلو", "norway النرويج", "W. Europe Standard Time"),
    ("copenhagen", "Copenhagen", "كوبنهاغن", "denmark الدنمارك", "Romance Standard Time"),
    ("athens", "Athens", "أثينا", "greece اليونان", "GTB Standard Time"),
    ("warsaw", "Warsaw", "وارسو", "poland بولندا", "Central European Standard Time"),
    ("kyiv", "Kyiv", "كييف", "ukraine kiev أوكرانيا", "FLE Standard Time"),
    ("moscow", "Moscow", "موسكو", "russia روسيا", "Russian Standard Time"),
    ("karachi", "Karachi", "كراتشي", "pakistan islamabad باكستان", "Pakistan Standard Time"),
    ("delhi", "New Delhi", "نيودلهي", "india mumbai الهند مومباي", "India Standard Time"),
    ("dhaka", "Dhaka", "دكا", "bangladesh بنغلادش", "Bangladesh Standard Time"),
    ("bangkok", "Bangkok", "بانكوك", "thailand تايلاند", "SE Asia Standard Time"),
    ("jakarta", "Jakarta", "جاكرتا", "indonesia إندونيسيا", "SE Asia Standard Time"),
    ("kualalumpur", "Kuala Lumpur", "كوالالمبور", "malaysia ماليزيا", "Singapore Standard Time"),
    ("singapore", "Singapore", "سنغافورة", "", "Singapore Standard Time"),
    ("hongkong", "Hong Kong", "هونغ كونغ", "", "China Standard Time"),
    ("beijing", "Beijing", "بكين", "china shanghai الصين شنغهاي", "China Standard Time"),
    ("seoul", "Seoul", "سيول", "korea كوريا", "Korea Standard Time"),
    ("tokyo", "Tokyo", "طوكيو", "japan اليابان", "Tokyo Standard Time"),
    ("sydney", "Sydney", "سيدني", "australia melbourne أستراليا ملبورن", "AUS Eastern Standard Time"),
    ("auckland", "Auckland", "أوكلاند", "new zealand نيوزيلندا", "New Zealand Standard Time"),
    ("newyork", "New York", "نيويورك", "usa washington boston أمريكا واشنطن", "Eastern Standard Time"),
    ("miami", "Miami", "ميامي", "usa florida أمريكا", "Eastern Standard Time"),
    ("toronto", "Toronto", "تورنتو", "canada montreal كندا مونتريال", "Eastern Standard Time"),
    ("chicago", "Chicago", "شيكاغو", "usa houston dallas أمريكا هيوستن دالاس", "Central Standard Time"),
    ("denver", "Denver", "دنفر", "usa أمريكا", "Mountain Standard Time"),
    ("losangeles", "Los Angeles", "لوس أنجلوس", "usa san francisco california أمريكا كاليفورنيا", "Pacific Standard Time"),
    ("vancouver", "Vancouver", "فانكوفر", "canada كندا", "Pacific Standard Time"),
    ("mexico", "Mexico City", "مكسيكو سيتي", "المكسيك", "Central Standard Time (Mexico)"),
    ("saopaulo", "São Paulo", "ساو باولو", "brazil sao paulo البرازيل", "E. South America Standard Time"),
    ("buenosaires", "Buenos Aires", "بوينس آيرس", "argentina الأرجنتين", "Argentina Standard Time"),
    ("lagos", "Lagos", "لاغوس", "nigeria نيجيريا", "W. Central Africa Standard Time"),
    ("nairobi", "Nairobi", "نيروبي", "kenya كينيا", "E. Africa Standard Time"),
    ("johannesburg", "Johannesburg", "جوهانسبرغ", "south africa جنوب أفريقيا", "South Africa Standard Time"),
];

pub fn by_id(id: &str) -> Option<&'static (&'static str, &'static str, &'static str, &'static str, &'static str)> {
    CITIES.iter().find(|c| c.0 == id)
}
/// "+2 h", "−3:30 h": how far it is ahead of here, in minutes.
pub fn ahead(min: i64, ar: bool) -> String {
    if min == 0 {
        return if ar { "نفس التوقيت" } else { "Same time" }.into();
    }
    let (s, a) = (if min < 0 { "−" } else { "+" }, min.abs());
    let n = if a % 60 == 0 { format!("{}", a / 60) } else { format!("{}:{:02}", a / 60, a % 60) };
    if ar { format!("\u{200e}{s}{n}\u{200e} س") } else { format!("{s}{n} h") }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn cities() {
        let mut ids: Vec<_> = CITIES.iter().map(|c| c.0).collect();
        ids.sort();
        ids.dedup();
        assert_eq!(ids.len(), CITIES.len());
        assert_eq!(by_id("amman").map(|c| c.4), Some("Jordan Standard Time"));
        assert_eq!([ahead(0, false), ahead(120, false), ahead(-210, false)], ["Same time", "+2 h", "−3:30 h"]);
    }
}
