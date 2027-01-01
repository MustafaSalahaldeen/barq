//! What was copied, and putting text into the window in front. Waits for other programs, so for threads of its own.
use crate::input::{Clip, clipboard, down, press, put, set_clipboard};
use std::sync::atomic::{AtomicBool, Ordering::*};
use std::time::{Duration, Instant};
use windows::Win32::Foundation::*;
use windows::Win32::System::DataExchange::*;
use windows::Win32::System::Ole::CF_UNICODETEXT;
use windows::Win32::UI::Input::KeyboardAndMouse::*;
use windows::core::*;

/// While something only passes through the clipboard.
static QUIET: AtomicBool = AtomicBool::new(false);

/// `w` is told whenever something is copied.
pub fn watch(w: isize, on: bool) {
    // SAFETY: a window of this thread; Windows forgets it with the window.
    unsafe {
        let _ = if on { AddClipboardFormatListener(HWND(w as _)) } else { RemoveClipboardFormatListener(HWND(w as _)) };
    }
}
fn format(n: PCWSTR) -> u32 {
    // SAFETY: a fixed name.
    unsafe { RegisterClipboardFormatW(n) }
}
fn has(f: u32) -> bool {
    // SAFETY: a plain question.
    unsafe { IsClipboardFormatAvailable(f).is_ok() }
}
/// The text that was copied, unless the program that copied it asks that nobody remembers it, as password managers do.
pub fn copied() -> Option<String> {
    use windows::Win32::System::Memory::*;
    if QUIET.load(Relaxed) || has(format(w!("ExcludeClipboardContentFromMonitorProcessing"))) || has(format(w!("Clipboard Viewer Ignore"))) {
        return None;
    }
    let may = format(w!("CanIncludeInClipboardHistory"));
    if has(may) {
        let _c = Clip::open()?;
        // SAFETY: the clipboard is open, and no more is read than there is.
        unsafe {
            let g = HGLOBAL(GetClipboardData(may).ok()?.0);
            let p = GlobalLock(g) as *const u32;
            let no = p.is_null() || GlobalSize(g) < 4 || p.read_unaligned() == 0;
            let _ = GlobalUnlock(g);
            if no {
                return None;
            }
        }
    }
    has(CF_UNICODETEXT.0 as u32).then(clipboard)?
}
/// Neither ours nor the history of Windows keeps this one.
fn set_private(s: &str) -> bool {
    let ok = set_clipboard(s);
    if let Some(_c) = Clip::open() {
        for n in [w!("ExcludeClipboardContentFromMonitorProcessing"), w!("CanIncludeInClipboardHistory"), w!("CanUploadToCloudClipboard")] {
            put(format(n), &0u32.to_le_bytes());
        }
    }
    ok
}
fn wait(most: u64, done: impl Fn() -> bool) -> bool {
    let t = Instant::now();
    while !done() {
        if t.elapsed() > Duration::from_millis(most) {
            return false;
        }
        std::thread::sleep(Duration::from_millis(8));
    }
    true
}
/// The keys of the shortcut itself are still down; together with ours they would mean something else.
fn hands_off() -> bool {
    wait(1500, || ![VK_CONTROL, VK_MENU, VK_SHIFT, VK_LWIN, VK_RWIN].into_iter().any(down))
}
/// Ctrl+V for `w`, once it is in front. False: it did not come.
pub fn into(w: isize, text: &str) -> bool {
    set_clipboard(text) && hands_off() && wait(700, || crate::wins::foreground() == w) && {
        std::thread::sleep(Duration::from_millis(40));
        press(&[VK_CONTROL, VK_V]);
        true
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Swap {
    Done,
    /// Nothing is selected, or it is no text.
    Nothing,
    /// The clipboard holds what could not be put back.
    Full,
    /// In a console Ctrl+C means stop.
    Console,
}
/// Takes what is selected in the window in front, and puts what `f` makes of it in its place. The text that was in the
/// clipboard is there again afterwards.
pub fn swap(f: impl Fn(&str) -> Option<String>) -> Swap {
    let w = crate::wins::foreground();
    let class = crate::wins::class(w).to_lowercase();
    if ["console", "cascadia", "mintty", "putty", "terminal"].iter().any(|c| class.contains(c)) {
        return Swap::Console;
    }
    // SAFETY: plain questions.
    let (n, seq) = unsafe { (CountClipboardFormats(), || GetClipboardSequenceNumber()) };
    let was = if has(CF_UNICODETEXT.0 as u32) { clipboard() } else { None };
    if n > 0 && was.is_none() {
        return Swap::Full;
    }
    if !hands_off() {
        return Swap::Nothing;
    }
    QUIET.store(true, Relaxed);
    let before = seq();
    press(&[VK_CONTROL, VK_C]);
    let got = if wait(600, || seq() != before) {
        std::thread::sleep(Duration::from_millis(30));
        clipboard()
    } else {
        None
    };
    // Editors copy the whole line when nothing is selected.
    let new = got.filter(|s| !s.ends_with('\n') && crate::wins::foreground() == w).and_then(|s| f(&s));
    let did = new.is_some_and(|s| {
        let ok = set_private(&s);
        if ok {
            press(&[VK_CONTROL, VK_V]);
            std::thread::sleep(Duration::from_millis(350)); // until the program has taken it
        }
        ok
    });
    if seq() != before {
        match was {
            Some(s) => drop(set_private(&s)),
            None => crate::input::clear_clipboard(),
        }
    }
    std::thread::sleep(Duration::from_millis(60));
    QUIET.store(false, Relaxed);
    if did { Swap::Done } else { Swap::Nothing }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn what_asks_not_to_be_remembered_is_not() {
        assert!(set_clipboard("for everybody"));
        assert_eq!(copied().as_deref(), Some("for everybody"));
        assert!(set_private("only passing through"));
        assert_eq!(clipboard().as_deref(), Some("only passing through"));
        assert_eq!(copied(), None);
        crate::input::clear_clipboard();
        assert_eq!(copied(), None);
    }
}
