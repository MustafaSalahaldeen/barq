//! Finding things by name. Arabic letters people mix up count as the same, as in Barq.
use crate::calc::western;

pub fn normal(s: &str) -> String {
    s.chars()
        .filter(|c| !matches!(*c as u32, 0x64b..=0x652 | 0x640))
        .flat_map(|c| {
            let c = match c {
                'أ' | 'إ' | 'آ' | 'ٱ' => 'ا',
                'ى' | 'ئ' => 'ي',
                'ة' => 'ه',
                'ؤ' => 'و',
                c => western(c),
            };
            c.to_lowercase()
        })
        .collect()
}

/// How well `name` answers `query` (both as `normal` makes them); 0 is not at all.
pub fn score(name: &str, query: &str) -> i32 {
    if query.is_empty() {
        return 0;
    }
    if name == query {
        return 1000;
    }
    if name.starts_with(query) {
        return 800 - name.len().min(100) as i32;
    }
    let begins = |c: char| !c.is_alphanumeric();
    let words: Vec<&str> = name.split(begins).filter(|w| !w.is_empty()).collect();
    if words.iter().any(|w| w.starts_with(query)) {
        return 600 - name.len().min(100) as i32;
    }
    let parts: Vec<&str> = query.split_whitespace().collect();
    if parts.len() > 1 && parts.iter().all(|p| name.contains(p)) {
        return 500 - name.len().min(100) as i32;
    }
    if name.contains(query) {
        return 400 - name.len().min(100) as i32;
    }
    let first: String = words.iter().filter_map(|w| w.chars().next()).collect();
    if query.chars().count() > 1 && first.starts_with(query) {
        return 300; // "vsc" for "Visual Studio Code"
    }
    0
}

pub fn best<'a, T>(
    items: &'a [T],
    query: &str,
    name: impl Fn(&T) -> &str,
    most: usize,
) -> Vec<&'a T> {
    let q = normal(query.trim());
    let mut v: Vec<(i32, &T)> = items
        .iter()
        .map(|t| (score(&normal(name(t)), &q), t))
        .filter(|x| x.0 > 0)
        .collect();
    v.sort_by(|a, b| b.0.cmp(&a.0).then_with(|| name(a.1).cmp(name(b.1))));
    v.into_iter().take(most).map(|x| x.1).collect()
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn order() {
        let all = ["Visual Studio Code", "Code Writer", "Barcode", "Notes"];
        assert_eq!(
            best(&all, "code", |s| s, 9),
            [&"Code Writer", &"Visual Studio Code", &"Barcode"]
        );
        assert_eq!(best(&all, "vsc", |s| s, 9), [&"Visual Studio Code"]);
        assert!(best(&all, "  ", |s| s, 9).is_empty());
    }
    #[test]
    fn arabic() {
        assert_eq!(
            best(&["إعدادات", "الآلة الحاسبة"], "اعدادات", |s| s, 9),
            [&"إعدادات"]
        );
        assert_eq!(best(&["الآلة الحاسبة"], "الاله", |s| s, 9).len(), 1);
        assert_eq!(normal("مُحَمَّد"), "محمد");
    }
}
