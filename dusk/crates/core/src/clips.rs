//! What was copied lately. In memory only, never on the disk.

#[derive(Clone, Debug, PartialEq)]
pub struct Clip {
    pub text: String,
    pub pinned: bool,
}
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Clips(pub Vec<Clip>);
/// Longer texts are not kept whole: this is a list to choose from, not an archive.
pub const LONGEST: usize = 20_000;

impl Clips {
    /// The newest first, every text once, the pinned ones never pushed out.
    pub fn add(&mut self, text: String, most: usize) -> bool {
        if text.trim().is_empty() || text.chars().count() > LONGEST || self.0.first().is_some_and(|c| c.text == text) {
            return false;
        }
        let was = self.0.iter().position(|c| c.text == text).map(|i| self.0.remove(i));
        self.0.insert(0, Clip { text, pinned: was.is_some_and(|c| c.pinned) });
        while self.0.len() > most.max(1) {
            let Some(i) = self.0.iter().rposition(|c| !c.pinned) else { break };
            self.0.remove(i);
        }
        true
    }
    pub fn clear(&mut self) {
        self.0.retain(|c| c.pinned);
    }
}
/// The first words in one line.
pub fn short(s: &str) -> String {
    let w = s.split_whitespace().take(40).collect::<Vec<_>>().join(" ");
    w.chars().take(200).collect()
}
/// One kind of line end, no hard spaces, no marks nobody sees.
pub fn plain(s: &str) -> String {
    s.replace("\r\n", "\n")
        .chars()
        .filter(|c| !matches!(c, '\u{ad}' | '\u{feff}' | '\u{fffc}'))
        .map(|c| match c {
            '\r' | '\u{2028}' | '\u{2029}' => '\n',
            '\u{a0}' | '\u{202f}' => ' ',
            c => c,
        })
        .collect::<String>()
        .replace('\n', "\r\n")
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn newest_first_and_pinned_stay() {
        let mut c = Clips::default();
        assert!(c.add("a".into(), 3) && !c.add("a".into(), 3) && !c.add("  ".into(), 3));
        c.0[0].pinned = true;
        for s in ["b", "c", "d", "a"] {
            c.add(s.into(), 3);
        }
        assert_eq!(c.0.iter().map(|c| c.text.as_str()).collect::<Vec<_>>(), ["a", "d", "c"]);
        assert!(c.0[0].pinned);
        c.clear();
        assert_eq!(c.0.len(), 1);
        assert!(!c.add("x".repeat(LONGEST + 1), 3));
    }
    #[test]
    fn plain_text() {
        assert_eq!(plain("a\u{a0}b\nc\r\nd\u{ad}\re"), "a b\r\nc\r\nd\r\ne");
        assert_eq!(short(" a \n  b "), "a b");
    }
}
