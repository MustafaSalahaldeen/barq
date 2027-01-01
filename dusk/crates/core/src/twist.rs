//! "اثممخ" was meant to be "hello": text typed with the keyboard in the wrong language, turned key by key into what the
//! fingers meant. For the English (US) and the Arabic (101) keyboard. From Barq.

// Every key from the top left to the bottom right, first alone, then with Shift. 1 to 4 write two letters.
const US: &str = "`1234567890-=qwertyuiop[]\\asdfghjkl;'zxcvbnm,./~!@#$%^&*()_+QWERTYUIOP{}|ASDFGHJKL:\"ZXCVBNM<>?";
const AR: &str =
    "ذ1234567890-=ضصثقفغعهخحجد\\شسيبلاتنمكطئءؤر\u{1}ىةوزظ\u{651}!@#$%^&*)(_+\u{64e}\u{64b}\u{64f}\u{64c}\u{2}إ‘÷×؛<>|\u{650}\u{64d}][\u{3}أـ،/:\"~\u{652}}{\u{4}آ’,.؟";
const TWO: [&str; 4] = ["لا", "لإ", "لأ", "لآ"];

fn arabic(c: char) -> bool {
    matches!(c, '\u{621}'..='\u{64a}' | '\u{671}'..='\u{6d3}')
}
/// What was meant, and whether that is Arabic. `None`: there are no letters in it.
pub fn turn(s: &str) -> Option<(String, bool)> {
    let (a, l) = s.chars().fold((0, 0), |(a, l), c| (a + arabic(c) as u32, l + c.is_ascii_alphabetic() as u32));
    if a + l == 0 {
        return None;
    }
    Some(if a > l { (to_english(s), false) } else { (to_arabic(s), true) })
}
fn to_arabic(s: &str) -> String {
    // Caps Lock is no Shift.
    let up = s.chars().filter(|c| c.is_ascii_uppercase()).count();
    let caps = up > 1 && !s.chars().any(|c| c.is_ascii_lowercase());
    let mut o = String::new();
    for c in s.chars() {
        let c = if caps { c.to_ascii_lowercase() } else { c };
        match US.chars().position(|k| k == c).and_then(|i| AR.chars().nth(i)) {
            Some(x) if (x as usize) < 5 => o.push_str(TWO[x as usize - 1]),
            x => o.push(x.unwrap_or(c)),
        }
    }
    o
}
fn to_english(s: &str) -> String {
    let (c, mut i) = (s.chars().collect::<Vec<_>>(), 0);
    let (mut o, mut word) = (String::new(), String::new());
    while i < c.len() {
        let pair: String = c[i..].iter().take(2).collect();
        // The key left of B writes two letters at once, the same two as the keys G and H one after the other.
        let gh = word.ends_with('i') || word.ends_with("ou") || word.ends_with("au"); // night, though, laugh
        let x = if let Some(k) = TWO.iter().position(|t| *t == pair) {
            i += 2;
            if k == 0 && gh { "gh".to_string() } else { ["b", "T", "G", "B"][k].into() }
        } else {
            i += 1;
            AR.chars().position(|k| k == c[i - 1]).and_then(|k| US.chars().nth(k)).unwrap_or(c[i - 1]).into()
        };
        if x.starts_with([' ', '\n']) {
            word.clear()
        } else {
            word += &x
        }
        o += &x;
    }
    o
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn both_ways() {
        assert_eq!((US.chars().count(), AR.chars().count()), (94, 94));
        for (q, want) in [
            ("اثممخ", "hello"),
            ("hello", "اثممخ"),
            ("lvpfh", "مرحبا"),
            ("LVPFH", "مرحبا"),
            (";dt phg;", "كيف حالك"),
            ("لاشقض", "barq"),
            ("ىهلاف", "night"),
            ("فاخعلا", "though"),
            ("شلاخعف", "about"),
            ("لاثسف 5", "best 5"),
            ("Hpl]", "أحمد"),
        ] {
            assert_eq!(turn(q).map(|x| x.0).as_deref(), Some(want), "{q}");
        }
        assert_eq!((turn("123 !"), turn("")), (None, None));
        assert_eq!(turn("lvpfh").map(|x| x.1), Some(true));
    }
}
