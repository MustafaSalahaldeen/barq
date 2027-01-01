//! Keys, shortcuts, keyboard languages, the clipboard.
use crate::util::*;
use windows::Win32::Foundation::*;
use windows::Win32::Globalization::*;
use windows::Win32::System::DataExchange::*;
use windows::Win32::System::Memory::*;
use windows::Win32::System::Ole::*;
use windows::Win32::UI::Input::KeyboardAndMouse::*;
use windows::Win32::UI::WindowsAndMessaging::*;
use windows::core::*;

fn key(k: VIRTUAL_KEY, up: bool) -> INPUT {
    INPUT {
        r#type: INPUT_KEYBOARD,
        Anonymous: INPUT_0 { ki: KEYBDINPUT { wVk: k, dwFlags: if up { KEYEVENTF_KEYUP } else { KEYBD_EVENT_FLAGS(0) }, ..Default::default() } },
    }
}
/// All of them down, then all of them up again.
pub fn press(keys: &[VIRTUAL_KEY]) {
    let v: Vec<INPUT> = keys.iter().map(|k| key(*k, false)).chain(keys.iter().rev().map(|k| key(*k, true))).collect();
    // SAFETY: the slice knows its length.
    unsafe { SendInput(&v, size_of::<INPUT>() as i32) };
}
pub fn tap(k: VIRTUAL_KEY) {
    press(&[k])
}
pub fn down(k: VIRTUAL_KEY) -> bool {
    // SAFETY: reads only.
    unsafe { GetAsyncKeyState(k.0 as i32) < 0 }
}
pub fn down_ctrl() -> bool {
    down(VK_CONTROL)
}
pub fn down_shift() -> bool {
    down(VK_SHIFT)
}
pub fn down_named(k: &str) -> bool {
    down(match k {
        "ctrl" => VK_CONTROL,
        "alt" => VK_MENU,
        _ => VK_SHIFT,
    })
}
pub fn down_mouse() -> bool {
    down(VK_LBUTTON) || down(VK_RBUTTON) // swapped for left-handed people
}
/// Win+D, and Win+Shift+S for the screenshot tool of Windows.
pub fn show_desktop() {
    press(&[VK_LWIN, VK_D])
}
pub fn screenshot() {
    press(&[VK_LWIN, VK_LSHIFT, VK_S])
}
/// Seconds since a key or the mouse was touched.
pub fn idle() -> u64 {
    let mut l = LASTINPUTINFO { cbSize: size_of::<LASTINPUTINFO>() as u32, dwTime: 0 };
    // SAFETY: the struct knows its size. Both counters turn over together.
    unsafe {
        let _ = GetLastInputInfo(&mut l);
        windows::Win32::System::SystemInformation::GetTickCount().wrapping_sub(l.dwTime) as u64 / 1000
    }
}
pub fn mouse() -> (i32, i32) {
    let mut p = POINT::default();
    // SAFETY: plain struct.
    unsafe {
        let _ = GetCursorPos(&mut p);
    }
    (p.x, p.y)
}

/// "Ctrl+Alt+Space" as Windows wants it.
pub fn combo(s: &str) -> Option<(HOT_KEY_MODIFIERS, u32)> {
    let mut m = HOT_KEY_MODIFIERS(0);
    let mut k = None;
    for p in s.split('+').map(str::trim) {
        match p.to_ascii_lowercase().as_str() {
            "ctrl" => m |= MOD_CONTROL,
            "alt" => m |= MOD_ALT,
            "shift" => m |= MOD_SHIFT,
            "win" => m |= MOD_WIN,
            "space" => k = Some(VK_SPACE.0 as u32),
            "tab" => k = Some(VK_TAB.0 as u32),
            "escape" | "esc" => k = Some(VK_ESCAPE.0 as u32),
            "enter" => k = Some(VK_RETURN.0 as u32),
            "left" => k = Some(VK_LEFT.0 as u32),
            "right" => k = Some(VK_RIGHT.0 as u32),
            "up" => k = Some(VK_UP.0 as u32),
            "down" => k = Some(VK_DOWN.0 as u32),
            q if q.len() == 1 && q.as_bytes()[0].is_ascii_alphanumeric() => k = Some(q.as_bytes()[0].to_ascii_uppercase() as u32),
            q if q.starts_with('f') => k = q[1..].parse().ok().filter(|n| (1..=24).contains(n)).map(|n: u32| 0x6f + n),
            _ => return None,
        }
    }
    (m.0 != 0).then_some((m, k?))
}
/// The other way round. None while only Ctrl and the like are held, or where nothing of them is.
pub fn combo_name(ctrl: bool, alt: bool, shift: bool, k: u16) -> Option<String> {
    let key = match k {
        0x20 => "Space".into(),
        0x09 => "Tab".into(),
        0x0d => "Enter".into(),
        0x25 => "Left".into(),
        0x26 => "Up".into(),
        0x27 => "Right".into(),
        0x28 => "Down".into(),
        0x30..=0x39 | 0x41..=0x5a => char::from(k as u8).to_string(),
        0x70..=0x87 => format!("F{}", k - 0x6f),
        _ => return None,
    };
    let held: String = [(ctrl, "Ctrl+"), (alt, "Alt+"), (shift, "Shift+")].into_iter().filter(|h| h.0).map(|h| h.1).collect();
    (ctrl || alt).then(|| held + &key)
}
pub fn no_hotkey(w: isize, id: i32) {
    // SAFETY: a window of this thread.
    unsafe {
        let _ = UnregisterHotKey(Some(HWND(w as _)), id);
    }
}
/// False: another program has it already.
pub fn hotkey(w: isize, id: i32, c: &str) -> bool {
    let Some((m, k)) = combo(c) else { return false };
    // SAFETY: a window of this thread.
    unsafe {
        let _ = UnregisterHotKey(Some(HWND(w as _)), id);
        RegisterHotKey(Some(HWND(w as _)), id, m | MOD_NOREPEAT, k).is_ok()
    }
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Layout {
    pub id: isize,
    /// "EN"
    pub short: String,
    /// In its own language.
    pub name: String,
}
fn locale(lang: u32, what: u32) -> String {
    let mut b = [0u16; 128];
    // SAFETY: the buffer's length goes along.
    unsafe { GetLocaleInfoW(lang, what, Some(&mut b)) };
    text(&b)
}
pub fn layouts() -> Vec<Layout> {
    // SAFETY: asked for the number first.
    unsafe {
        let n = GetKeyboardLayoutList(None);
        let mut v = vec![HKL::default(); n.max(0) as usize];
        GetKeyboardLayoutList(Some(&mut v));
        v.iter().map(|k| layout(k.0 as isize)).collect()
    }
}
fn layout(id: isize) -> Layout {
    let lang = (id as usize & 0xffff) as u32;
    Layout { id, short: locale(lang, LOCALE_SISO639LANGNAME).to_uppercase(), name: locale(lang, LOCALE_SNATIVEDISPLAYNAME) }
}
/// Of the window in front, which is the one that matters.
pub fn layout_now() -> Layout {
    // SAFETY: reads only.
    unsafe { layout(GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), None)).0 as isize) }
}
pub fn set_layout(id: isize, window: isize) {
    // SAFETY: the window decides itself; this is what the language bar of Windows sends as well.
    unsafe {
        let _ = PostMessageW(Some(HWND(window as _)), WM_INPUTLANGCHANGEREQUEST, WPARAM(0), LPARAM(id));
    }
}

/// What is copied has to belong to a window; without one Windows refuses it.
static OWNER: std::sync::atomic::AtomicIsize = std::sync::atomic::AtomicIsize::new(0);
pub fn own_clipboard(w: isize) {
    OWNER.store(w, std::sync::atomic::Ordering::Relaxed);
}
pub(crate) struct Clip;
impl Clip {
    pub(crate) fn open() -> Option<Clip> {
        (0..5).find_map(|i| {
            // SAFETY: closed in drop.
            let w = OWNER.load(std::sync::atomic::Ordering::Relaxed);
            let ok = unsafe { OpenClipboard((w != 0).then_some(HWND(w as _))).is_ok() };
            if !ok && i < 4 {
                std::thread::sleep(std::time::Duration::from_millis(8));
            }
            ok.then_some(Clip)
        })
    }
}
impl Drop for Clip {
    fn drop(&mut self) {
        // SAFETY: opened by us.
        unsafe {
            let _ = CloseClipboard();
        }
    }
}
pub fn clipboard() -> Option<String> {
    let _c = Clip::open()?;
    // SAFETY: the block is locked while it is read, and read no further than it is long.
    unsafe {
        let g = HGLOBAL(GetClipboardData(CF_UNICODETEXT.0 as u32).ok()?.0);
        let p = GlobalLock(g) as *const u16;
        if p.is_null() {
            return None;
        }
        let s = text(std::slice::from_raw_parts(p, GlobalSize(g) / 2));
        let _ = GlobalUnlock(g);
        Some(s)
    }
}
pub(crate) fn put(format: u32, bytes: &[u8]) -> Option<()> {
    // SAFETY: the block is as large as what is copied; Windows owns it after SetClipboardData.
    unsafe {
        let g = GlobalAlloc(GMEM_MOVEABLE, bytes.len()).ok()?;
        let p = GlobalLock(g) as *mut u8;
        if p.is_null() {
            return None;
        }
        p.copy_from_nonoverlapping(bytes.as_ptr(), bytes.len());
        let _ = GlobalUnlock(g);
        SetClipboardData(format, Some(HANDLE(g.0))).ok().map(|_| ())
    }
}
pub fn set_clipboard(s: &str) -> bool {
    let Some(_c) = Clip::open() else { return false };
    // SAFETY: open.
    unsafe {
        let _ = EmptyClipboard();
    }
    put(CF_UNICODETEXT.0 as u32, &sz(s)).is_some()
}
/// Files, so that Explorer and other programs can paste them too.
pub fn set_clipboard_files(paths: &[String], cut: bool) -> bool {
    let Some(_c) = Clip::open() else { return false };
    let mut b: Vec<u8> = vec![20, 0, 0, 0]; // DROPFILES: where the names begin, and that they are wide
    b.extend([0; 12]);
    b.extend([1, 0, 0, 0]);
    paths.iter().for_each(|p| b.extend(sz(p)));
    b.extend([0, 0]);
    // SAFETY: open.
    let f = unsafe {
        let _ = EmptyClipboard();
        RegisterClipboardFormatW(w!("Preferred DropEffect"))
    };
    put(CF_HDROP.0 as u32, &b).and_then(|_| put(f, &if cut { 2u32 } else { 5 }.to_le_bytes())).is_some()
}
/// A look without opening it, cheap enough for every frame.
pub fn has_files() -> bool {
    // SAFETY: a plain question.
    unsafe { IsClipboardFormatAvailable(CF_HDROP.0 as u32).is_ok() }
}
/// Files and whether they were cut.
pub fn clipboard_files() -> Option<(Vec<String>, bool)> {
    use windows::Win32::UI::Shell::{DragQueryFileW, HDROP};
    let _c = Clip::open()?;
    // SAFETY: the handle stays valid while the clipboard is open.
    unsafe {
        let d = HDROP(GetClipboardData(CF_HDROP.0 as u32).ok()?.0);
        let n = DragQueryFileW(d, u32::MAX, None);
        let v = (0..n)
            .map(|i| {
                let mut b = vec![0u16; DragQueryFileW(d, i, None) as usize + 1];
                DragQueryFileW(d, i, Some(&mut b));
                text(&b)
            })
            .collect();
        let cut = GetClipboardData(RegisterClipboardFormatW(w!("Preferred DropEffect"))).is_ok_and(|h| {
            let g = HGLOBAL(h.0);
            let p = GlobalLock(g) as *const u32;
            let c = !p.is_null() && GlobalSize(g) >= 4 && p.read_unaligned() & 2 != 0;
            let _ = GlobalUnlock(g);
            c
        });
        Some((v, cut))
    }
}
pub fn clear_clipboard() {
    if let Some(_c) = Clip::open() {
        // SAFETY: open.
        unsafe {
            let _ = EmptyClipboard();
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn what_is_caught_can_be_registered() {
        for k in (0x30..0x5b).chain(0x70..0x88).chain([0x20, 0x09, 0x0d, 0x25, 0x26, 0x27, 0x28]) {
            if let Some(n) = combo_name(true, true, true, k) {
                assert_eq!(combo(&n), Some((MOD_CONTROL | MOD_ALT | MOD_SHIFT, k as u32)), "{n}");
            }
        }
        assert_eq!(combo_name(false, false, true, 0x41), None); // or every capital A would be taken
        assert_eq!(combo("A"), None);
        assert_eq!(combo_name(true, false, false, 0x11), None);
    }
}
