//! Weather from open-meteo.com: free, no account. Only the rounded position of the town is sent.
use crate::prayer::Place;
use serde_json::Value;

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Forecast {
    pub day: String,
    pub code: i32,
    pub hi: f32,
    pub lo: f32,
}
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Weather {
    pub temp: f32,
    pub feels: f32,
    pub humidity: f32,
    pub wind: f32,
    pub code: i32,
    pub is_day: bool,
    pub days: Vec<Forecast>,
}

pub fn url(p: &Place, fahrenheit: bool) -> String {
    format!(
        "https://api.open-meteo.com/v1/forecast?latitude={:.2}&longitude={:.2}&current=temperature_2m,apparent_temperature,relative_humidity_2m,wind_speed_10m,weather_code,is_day&daily=weather_code,temperature_2m_max,temperature_2m_min&forecast_days=6&timezone=auto{}",
        p.lat,
        p.lon,
        if fahrenheit {
            "&temperature_unit=fahrenheit"
        } else {
            ""
        }
    )
}
pub fn city_url(q: &str, ar: bool) -> String {
    format!(
        "https://geocoding-api.open-meteo.com/v1/search?count=5&language={}&name={}",
        if ar { "ar" } else { "en" },
        encode(q)
    )
}
pub fn encode(s: &str) -> String {
    s.bytes()
        .map(|b| {
            if b.is_ascii_alphanumeric() || b"-_.~".contains(&b) {
                (b as char).to_string()
            } else {
                format!("%{b:02X}")
            }
        })
        .collect()
}

pub fn parse(s: &str) -> Option<Weather> {
    let v: Value = serde_json::from_str(s).ok()?;
    let c = &v["current"];
    let f = |k: &str| c[k].as_f64().unwrap_or(0.0) as f32;
    let d = &v["daily"];
    let at = |k: &str, i: usize| d[k][i].as_f64().unwrap_or(0.0) as f32;
    Some(Weather {
        temp: c["temperature_2m"].as_f64()? as f32,
        feels: f("apparent_temperature"),
        humidity: f("relative_humidity_2m"),
        wind: f("wind_speed_10m"),
        code: f("weather_code") as i32,
        is_day: f("is_day") > 0.0,
        days: d["time"].as_array().map_or(vec![], |a| {
            a.iter()
                .enumerate()
                .map(|(i, t)| Forecast {
                    day: t.as_str().unwrap_or("").into(),
                    code: at("weather_code", i) as i32,
                    hi: at("temperature_2m_max", i),
                    lo: at("temperature_2m_min", i),
                })
                .collect()
        }),
    })
}
/// Towns with their country, for choosing one.
pub fn parse_cities(s: &str) -> Vec<Place> {
    let v: Value = serde_json::from_str(s).unwrap_or(Value::Null);
    let Some(a) = v["results"].as_array() else {
        return vec![];
    };
    a.iter()
        .filter_map(|c| {
            let (n, country) = (c["name"].as_str()?, c["country"].as_str().unwrap_or(""));
            Some(Place {
                name: if country.is_empty() {
                    n.into()
                } else {
                    format!("{n}, {country}")
                },
                lat: c["latitude"].as_f64()?,
                lon: c["longitude"].as_f64()?,
            })
        })
        .collect()
}

pub fn icon(code: i32, day: bool) -> &'static str {
    match code {
        0 | 1 => {
            if day {
                "sun"
            } else {
                "moon-star"
            }
        }
        2 => {
            if day {
                "cloud-sun"
            } else {
                "cloud"
            }
        }
        45 | 48 => "cloud-fog",
        51..=67 | 80..=82 => "cloud-rain",
        71..=77 | 85 | 86 => "cloud-snow",
        95.. => "cloud-lightning",
        _ => "cloud",
    }
}
pub fn words(code: i32, ar: bool) -> &'static str {
    let (en, a) = match code {
        0 => ("Clear", "صافي"),
        1 | 2 => ("Partly cloudy", "غائم جزئياً"),
        45 | 48 => ("Fog", "ضباب"),
        51..=57 => ("Drizzle", "رذاذ"),
        61..=67 | 80..=82 => ("Rain", "مطر"),
        71..=77 | 85 | 86 => ("Snow", "ثلج"),
        95.. => ("Thunderstorm", "عاصفة رعدية"),
        _ => ("Cloudy", "غائم"),
    };
    if ar { a } else { en }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn answer_of_the_service() {
        let w = parse(r#"{"current":{"temperature_2m":8.4,"is_day":0,"weather_code":1},"daily":{"time":["2027-01-01"],"weather_code":[3],"temperature_2m_max":[12.1],"temperature_2m_min":[4]}}"#).unwrap();
        assert!(w.temp == 8.4 && !w.is_day && w.days[0].hi == 12.1);
        assert_eq!(parse("{}"), None);
        assert_eq!(parse("<html>"), None);
        let c = parse_cities(
            r#"{"results":[{"name":"Zarqa","country":"Jordan","latitude":32.07,"longitude":36.09},{"name":1}]}"#,
        );
        assert_eq!((c.len(), c[0].name.as_str()), (1, "Zarqa, Jordan"));
        assert_eq!(encode("عمان a"), "%D8%B9%D9%85%D8%A7%D9%86%20a");
    }
}
