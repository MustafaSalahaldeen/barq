//! One line of text being typed. Positions are in UTF-16, as DirectWrite counts them.

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Edit {
    t: Vec<u16>,
    pub caret: usize,
    pub anchor: usize,
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Go {
    Left,
    Right,
    WordLeft,
    WordRight,
    Home,
    End,
}

impl Edit {
    pub fn new(s: &str) -> Self {
        let mut e = Self::default();
        e.set(s);
        e
    }
    pub fn text(&self) -> String {
        String::from_utf16_lossy(&self.t)
    }
    pub fn is_empty(&self) -> bool {
        self.t.is_empty()
    }
    pub fn len(&self) -> usize {
        self.t.len()
    }
    pub fn set(&mut self, s: &str) {
        self.t = s.encode_utf16().collect();
        self.caret = self.t.len();
        self.anchor = self.caret;
    }
    pub fn range(&self) -> (usize, usize) {
        (self.caret.min(self.anchor), self.caret.max(self.anchor))
    }
    pub fn selected(&self) -> String {
        let (a, b) = self.range();
        String::from_utf16_lossy(&self.t[a..b])
    }
    pub fn select(&mut self, a: usize, b: usize) {
        self.anchor = self.snap(a);
        self.caret = self.snap(b);
    }
    pub fn select_all(&mut self) {
        self.select(0, self.t.len());
    }
    /// The name without its ending, as when a file is renamed.
    pub fn select_stem(&mut self) {
        let n = self
            .t
            .iter()
            .rposition(|c| *c == b'.' as u16)
            .filter(|i| *i > 0)
            .unwrap_or(self.t.len());
        self.select(0, n);
    }
    fn snap(&self, i: usize) -> usize {
        let i = i.min(self.t.len());
        if i > 0 && i < self.t.len() && (0xdc00..0xe000).contains(&self.t[i]) {
            i - 1
        } else {
            i
        } // not inside an emoji
    }
    pub fn insert(&mut self, s: &str) {
        let (a, b) = self.range();
        let new: Vec<u16> = s
            .chars()
            .filter(|c| !c.is_control())
            .collect::<String>()
            .encode_utf16()
            .collect();
        self.caret = a + new.len();
        self.anchor = self.caret;
        self.t.splice(a..b, new);
    }
    pub fn erase(&mut self, back: bool, word: bool) {
        if self.caret == self.anchor {
            self.go(
                if back {
                    if word { Go::WordLeft } else { Go::Left }
                } else if word {
                    Go::WordRight
                } else {
                    Go::Right
                },
                true,
            );
        }
        self.insert("");
    }
    pub fn go(&mut self, to: Go, keep: bool) {
        let space = |i: usize| self.t.get(i).is_some_and(|c| *c == 32);
        let n = self.t.len();
        let (a, b) = self.range();
        let mut c = self.caret;
        match to {
            Go::Left if !keep && a != b => c = a,
            Go::Right if !keep && a != b => c = b,
            Go::Left => c = self.snap(c.saturating_sub(1)),
            Go::Right => {
                c = (c + 1).min(n);
                if c < n && (0xdc00..0xe000).contains(&self.t[c]) {
                    c += 1;
                }
            }
            Go::WordLeft => {
                while c > 0 && space(c - 1) {
                    c -= 1;
                }
                while c > 0 && !space(c - 1) {
                    c -= 1;
                }
            }
            Go::WordRight => {
                while c < n && !space(c) {
                    c += 1;
                }
                while c < n && space(c) {
                    c += 1;
                }
            }
            Go::Home => c = 0,
            Go::End => c = n,
        }
        self.caret = c;
        if !keep {
            self.anchor = c;
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn typing() {
        let mut e = Edit::new("Wadi Rum.jpg");
        e.select_stem();
        assert_eq!(e.selected(), "Wadi Rum");
        e.insert("صحراء 🌙");
        assert_eq!(e.text(), "صحراء 🌙.jpg");
        e.erase(true, false);
        assert_eq!(e.text(), "صحراء .jpg");
        e.go(Go::End, false);
        e.erase(true, true);
        assert_eq!(e.text(), "صحراء ");
        e.go(Go::Home, true);
        e.insert("a\r\nb\tc");
        assert_eq!(e.text(), "abc");
        e.go(Go::Left, false);
        e.erase(false, false);
        assert_eq!((e.text().as_str(), e.caret), ("ab", 2));
    }
    #[test]
    fn never_inside_an_emoji() {
        let mut e = Edit::new("🌙");
        e.select(1, 1);
        assert_eq!(e.caret, 0);
        e.erase(false, false);
        assert!(e.is_empty());
        e.erase(true, true);
        e.erase(false, true);
        assert!(e.is_empty() && e.caret == 0);
    }
}
