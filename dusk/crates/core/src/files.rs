//! What a folder shows: sorting, kinds, names. Reading folders is the work of the platform.
use crate::search::normal;
use std::cmp::Ordering;

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Item {
    pub name: String,
    pub path: String,
    pub dir: bool,
    pub size: u64,
    /// 100 ns since 1601, local time.
    pub modified: u64,
    pub hidden: bool,
    pub system: bool,
    pub readonly: bool,
    pub link: bool,
    /// Kept by a cloud provider; `offline`: its content is not on this PC.
    pub cloud: bool,
    pub offline: bool,
    /// Set in the Recycle Bin: where it came from.
    pub origin: Option<String>,
}
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, serde::Serialize, serde::Deserialize)]
pub enum SortBy {
    #[default]
    Name,
    Modified,
    Type,
    Size,
}

pub fn ext(name: &str) -> String {
    match name.rsplit_once('.') {
        Some((a, e)) if !a.is_empty() => e.to_lowercase(),
        _ => String::new(),
    }
}

/// "file2" comes before "file10".
pub fn natural(a: &str, b: &str) -> Ordering {
    let (a, b): (Vec<char>, Vec<char>) = (normal(a).chars().collect(), normal(b).chars().collect());
    let (mut i, mut j) = (0, 0);
    while i < a.len() && j < b.len() {
        if a[i].is_ascii_digit() && b[j].is_ascii_digit() {
            let run = |v: &[char], from: usize| {
                let s = (from..v.len()).find(|k| v[*k] != '0').unwrap_or(v.len());
                let e = (s..v.len())
                    .find(|k| !v[*k].is_ascii_digit())
                    .unwrap_or(v.len());
                (s, e)
            };
            let ((s, e), (p, q)) = (run(&a, i), run(&b, j));
            let o = (e - s).cmp(&(q - p)).then_with(|| a[s..e].cmp(&b[p..q]));
            if o != Ordering::Equal {
                return o;
            }
            (i, j) = (e, q);
        } else if a[i] != b[j] {
            return a[i].cmp(&b[j]);
        } else {
            i += 1;
            j += 1;
        }
    }
    (a.len() - i).cmp(&(b.len() - j))
}

pub fn sort(v: &mut [Item], by: SortBy, down: bool) {
    v.sort_by(|a, b| {
        let o = match by {
            SortBy::Name => Ordering::Equal,
            SortBy::Modified => a.modified.cmp(&b.modified),
            SortBy::Type => ext(&a.name).cmp(&ext(&b.name)),
            SortBy::Size => a.size.cmp(&b.size),
        }
        .then_with(|| natural(&a.name, &b.name));
        b.dir.cmp(&a.dir).then(if down { o.reverse() } else { o }) // folders stay on top either way
    });
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    Folder,
    Image,
    Video,
    Audio,
    Pdf,
    Doc,
    Sheet,
    Archive,
    Code,
    Text,
    Program,
    Other,
}
pub fn kind(name: &str, dir: bool) -> Kind {
    if dir {
        return Kind::Folder;
    }
    match ext(name).as_str() {
        "jpg" | "jpeg" | "png" | "gif" | "bmp" | "webp" | "tif" | "tiff" | "heic" | "avif"
        | "ico" | "svg" => Kind::Image,
        "mp4" | "mkv" | "mov" | "avi" | "webm" | "wmv" | "m4v" => Kind::Video,
        "mp3" | "wav" | "flac" | "ogg" | "m4a" | "aac" | "opus" | "wma" => Kind::Audio,
        "pdf" => Kind::Pdf,
        "doc" | "docx" | "odt" | "rtf" | "ppt" | "pptx" => Kind::Doc,
        "xls" | "xlsx" | "ods" | "csv" => Kind::Sheet,
        "zip" | "7z" | "rar" | "tar" | "gz" | "xz" | "zst" | "cab" => Kind::Archive,
        "rs" | "c" | "h" | "cpp" | "cs" | "js" | "ts" | "tsx" | "jsx" | "py" | "java" | "go"
        | "html" | "css" | "json" | "toml" | "yaml" | "yml" | "xml" | "sh" | "ps1" | "bat"
        | "sql" => Kind::Code,
        "txt" | "md" | "log" | "ini" | "cfg" => Kind::Text,
        "exe" | "msi" | "lnk" | "msix" | "appx" => Kind::Program,
        _ => Kind::Other,
    }
}

/// Windows would refuse these, and says less clearly why.
pub fn name_problem(name: &str) -> Option<&'static str> {
    let n = name.trim();
    if n.is_empty() {
        return Some("Type a name");
    }
    if n.chars()
        .any(|c| "\\/:*?\"<>|".contains(c) || (c as u32) < 32)
    {
        return Some("A name cannot contain \\ / : * ? \" < > |");
    }
    if name.ends_with(['.', ' ']) {
        return Some("A name cannot end with a dot or a space");
    }
    let stem = n.split('.').next().unwrap_or("").to_ascii_uppercase();
    let number = |p: &str| {
        stem.strip_prefix(p)
            .is_some_and(|r| r.len() == 1 && r.as_bytes()[0].is_ascii_digit() && r != "0")
    };
    if matches!(stem.as_str(), "CON" | "PRN" | "AUX" | "NUL") || number("COM") || number("LPT") {
        return Some("Windows keeps this name for itself");
    }
    (n.encode_utf16().count() > 255).then_some("This name is too long")
}

/// "a.txt" becomes "a (2).txt", or whatever is free.
pub fn free_name(name: &str, taken: impl Fn(&str) -> bool) -> String {
    if !taken(name) {
        return name.into();
    }
    let (stem, e) = match name.rsplit_once('.') {
        Some((a, e)) if !a.is_empty() => (a, format!(".{e}")),
        _ => (name, String::new()),
    };
    (2..)
        .map(|i| format!("{stem} ({i}){e}"))
        .find(|n| !taken(n))
        .unwrap_or_else(|| name.into())
}

/// The parts of a path with where each leads: "C:\", "C:\Users"...
pub fn crumbs(path: &str) -> Vec<(String, String)> {
    let mut out: Vec<(String, String)> = vec![];
    let unc = path.starts_with("\\\\");
    let mut full = if unc {
        String::from("\\\\")
    } else {
        String::new()
    };
    for (i, p) in path
        .trim_start_matches('\\')
        .split('\\')
        .filter(|p| !p.is_empty())
        .enumerate()
    {
        if i > 0 && !full.ends_with('\\') {
            full.push('\\');
        }
        full += p;
        if i == 0 && p.ends_with(':') {
            full.push('\\');
        }
        out.push((p.to_string(), full.clone()));
    }
    out
}
pub fn parent(path: &str) -> Option<String> {
    let c = crumbs(path);
    (c.len() > 1).then(|| c[c.len() - 2].1.clone())
}

/// Whether moving or copying `from` into folder `to` would put a folder into itself.
pub fn into_itself(from: &str, to: &str) -> bool {
    let f = |s: &str| format!("{}\\", s.trim_end_matches('\\').to_lowercase());
    f(to).starts_with(&f(from))
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn order() {
        let it = |n: &str, dir, size| Item {
            name: n.into(),
            dir,
            size,
            ..Default::default()
        };
        let mut v = vec![
            it("file10.txt", false, 1),
            it("file2.txt", false, 9),
            it("Zoo", true, 0),
            it("أحمد.txt", false, 5),
            it("file02.txt", false, 9),
        ];
        sort(&mut v, SortBy::Name, false);
        assert_eq!(
            v.iter().map(|i| i.name.as_str()).collect::<Vec<_>>(),
            ["Zoo", "file2.txt", "file02.txt", "file10.txt", "أحمد.txt"]
        );
        sort(&mut v, SortBy::Size, true);
        assert!(v[0].dir && v[1].size == 9);
        assert_eq!(natural("a", "A"), Ordering::Equal);
    }
    #[test]
    fn names() {
        for bad in ["", "a/b", "con", "COM1.txt", "a.", "a ", "x:y", "a\nb"] {
            assert!(name_problem(bad).is_some(), "{bad}");
        }
        for good in ["ملف جديد.txt", ".gitignore", "common", "COM0", "a.b.c"] {
            assert_eq!(name_problem(good), None, "{good}");
        }
        assert_eq!(
            free_name("a.txt", |n| n == "a.txt" || n == "a (2).txt"),
            "a (3).txt"
        );
        assert_eq!(free_name(".env", |n| n == ".env"), ".env (2)");
    }
    #[test]
    fn paths() {
        assert_eq!(crumbs(r"C:\Users\مصطفى")[2].1, r"C:\Users\مصطفى");
        assert_eq!(crumbs(r"\\nas\share\x")[1].1, r"\\nas\share");
        assert_eq!(parent(r"C:\Users"), Some("C:\\".into()));
        assert_eq!(parent("C:\\"), None);
        assert!(
            into_itself(r"C:\a", r"c:\A\b")
                && into_itself(r"C:\a", r"C:\a\")
                && !into_itself(r"C:\a", r"C:\ab")
        );
    }
}
