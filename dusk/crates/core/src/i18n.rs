//! Both languages stand side by side where a text is used: `t(ar, "Home", "الرئيسية")`.
pub fn t<'a>(ar: bool, en: &'a str, arabic: &'a str) -> &'a str {
    if ar { arabic } else { en }
}
