//! The taskbar of Windows can be hidden while Dusk runs. As in Barq every change is written down first, and a second tiny
//! process (`dusk-recovery --guard`) undoes it should Dusk ever end without doing so. Explorer itself keeps running.
use crate::util::*;
use std::path::{Path, PathBuf};
use windows::Win32::Foundation::*;
use windows::Win32::System::Threading::*;
use windows::Win32::UI::Shell::*;
use windows::Win32::UI::WindowsAndMessaging::*;
use windows::core::*;

pub fn note_file() -> PathBuf {
    data_dir().join("restore.txt")
}
fn bars() -> Vec<HWND> {
    let mut v = vec![];
    for c in [w!("Shell_TrayWnd"), w!("Shell_SecondaryTrayWnd")] {
        let mut last = None;
        // SAFETY: goes on from the one before.
        while let Ok(h) = unsafe { FindWindowExW(None, last, c, None) } {
            v.push(h);
            last = Some(h);
        }
    }
    v
}
fn state(set: Option<u32>) -> Option<u32> {
    let h = *bars().first()?;
    let mut d = APPBARDATA { cbSize: size_of::<APPBARDATA>() as u32, hWnd: h, lParam: LPARAM(set.unwrap_or(0) as isize), ..Default::default() };
    // SAFETY: the struct says how large it is.
    Some(unsafe { SHAppBarMessage(if set.is_some() { ABM_SETSTATE } else { ABM_GETSTATE }, &mut d) } as u32)
}
fn all(how: SHOW_WINDOW_CMD) {
    for h in bars() {
        // SAFETY: does not wait for Explorer.
        unsafe {
            let _ = ShowWindowAsync(h, how);
        }
    }
}
/// Returns false if it was not done; then nothing has been changed.
pub fn hide() -> bool {
    let Some(was) = state(None) else { return false };
    let f = note_file();
    if f.exists() {
        all(SW_HIDE); // Explorer likes to bring it back
        return true;
    }
    // SAFETY: no arguments.
    let me = unsafe { GetCurrentProcessId() };
    if std::fs::create_dir_all(data_dir()).is_err() || std::fs::write(&f, format!("by {me}\nbar {was}\n")).is_err() || !guarded() {
        let _ = std::fs::remove_file(&f);
        return false; // without a guard it stays where it is
    }
    state(Some(ABS_AUTOHIDE)); // gives its strip of the screen back
    all(SW_HIDE);
    true
}
/// Brings everything back that is written down. Harmless when there is nothing.
pub fn restore() -> bool {
    let Ok(s) = std::fs::read_to_string(note_file()) else {
        return false;
    };
    all(SW_SHOWNA);
    if let Some(v) = parse_note(&s) {
        state(Some(v));
    }
    let _ = std::fs::remove_file(note_file());
    true
}
pub fn parse_note(s: &str) -> Option<u32> {
    s.lines().find_map(|l| l.strip_prefix("bar ")?.trim().parse().ok())
}
/// Shows it whatever the notes say: for the recovery tool.
pub fn force_show() {
    put_back();
    all(SW_SHOWNA);
}
pub fn recovery_exe() -> Option<PathBuf> {
    std::env::current_exe().ok()?.parent().map(|d| d.join("dusk-recovery.exe")).filter(|p| p.exists())
}
fn guard(pid: u32) -> bool {
    use std::os::windows::process::CommandExt;
    let Some(exe) = recovery_exe() else {
        return false;
    };
    std::process::Command::new(exe).args(["--guard", &pid.to_string()]).creation_flags(CREATE_NO_WINDOW.0 | DETACHED_PROCESS.0).spawn().is_ok()
}
/// A guard for what else is changed while Dusk runs. One is enough, it looks after everything.
pub(crate) fn guarded() -> bool {
    static ONE: std::sync::Mutex<bool> = std::sync::Mutex::new(false);
    let mut one = ONE.lock().unwrap_or_else(|e| e.into_inner());
    // SAFETY: no arguments.
    *one = *one || guard(unsafe { GetCurrentProcessId() });
    *one
}
/// Everything that Dusk changes only while it runs: the taskbar and the colors of the displays.
pub fn put_back() {
    restore();
    crate::gamma::restore(None);
}
/// What the guard does: sleeps until Dusk is gone, then tidies up if that is still needed.
pub fn watch(pid: u32) {
    // SAFETY: the handle is closed by its guard.
    unsafe {
        if let Some(p) = OpenProcess(PROCESS_SYNCHRONIZE, false, pid).ok().and_then(Handle::new) {
            WaitForSingleObject(p.0, INFINITE);
        }
    }
    std::thread::sleep(std::time::Duration::from_millis(300));
    crate::gamma::restore(Some(pid));
    let mine = std::fs::read_to_string(note_file()).is_ok_and(|s| s.starts_with(&format!("by {pid}\n")));
    if mine && restore() {
        for _ in 0..12 {
            std::thread::sleep(std::time::Duration::from_millis(250)); // Explorer sometimes hides it once more
            all(SW_SHOWNA);
        }
    }
}

/// Room at the top edge for the bar, asked for in the way of every toolbar, so that maximized windows begin below it.
pub struct Strip(isize);
impl Strip {
    pub fn new(w: isize, callback: u32) -> Strip {
        let mut d = APPBARDATA { cbSize: size_of::<APPBARDATA>() as u32, hWnd: HWND(w as _), uCallbackMessage: callback, ..Default::default() };
        // SAFETY: removed in drop.
        unsafe { SHAppBarMessage(ABM_NEW, &mut d) };
        Strip(w)
    }
    pub fn set(&self, s: dusk_core::geom::PxRect, height: i32) {
        let mut d = APPBARDATA {
            cbSize: size_of::<APPBARDATA>() as u32,
            hWnd: HWND(self.0 as _),
            uEdge: ABE_TOP,
            rc: RECT { left: s.x, top: s.y, right: s.r(), bottom: s.y + height },
            ..Default::default()
        };
        // SAFETY: the struct says how large it is.
        unsafe {
            SHAppBarMessage(ABM_QUERYPOS, &mut d);
            d.rc.bottom = d.rc.top + height;
            SHAppBarMessage(ABM_SETPOS, &mut d);
        }
    }
}
impl Drop for Strip {
    fn drop(&mut self) {
        let mut d = APPBARDATA { cbSize: size_of::<APPBARDATA>() as u32, hWnd: HWND(self.0 as _), ..Default::default() };
        // SAFETY: registered by us.
        unsafe { SHAppBarMessage(ABM_REMOVE, &mut d) };
    }
}
/// A crash while starting, three times in a row, leads into safe mode.
pub fn crashes(dir: &Path, change: i32) -> i32 {
    let f = dir.join("starts.txt");
    let n = std::fs::read_to_string(&f).ok().and_then(|s| s.trim().parse().ok()).unwrap_or(0);
    let m = if change == 0 { 0 } else { n + change };
    let _ = std::fs::write(f, m.to_string());
    m
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn notes_and_starts() {
        assert_eq!((parse_note("by 12\nbar 3\n"), parse_note("by 12\n"), parse_note("bar x")), (Some(3), None, None));
        let d = std::env::temp_dir().join(format!("dusk-starts-{}", std::process::id()));
        std::fs::create_dir_all(&d).unwrap();
        assert_eq!((crashes(&d, 1), crashes(&d, 1), crashes(&d, 0), crashes(&d, 1)), (1, 2, 0, 1));
        let _ = std::fs::remove_dir_all(&d);
    }
}
