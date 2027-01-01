//! Open windows of other programs: which there are, and the ordinary things one can do with them. Nothing is ever
//! injected; a window of an administrator simply does not obey, and that is fine.
use crate::screens::px;
use crate::util::*;
use dusk_core::geom::PxRect;
use windows::Win32::Foundation::*;
use windows::Win32::Graphics::Dwm::*;
use windows::Win32::Graphics::Gdi::*;
use windows::Win32::System::Com::*;
use windows::Win32::System::Threading::*;
use windows::Win32::UI::Input::KeyboardAndMouse::*;
use windows::Win32::UI::Shell::*;
use windows::Win32::UI::WindowsAndMessaging::*;
use windows::core::*;

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Win {
    pub hwnd: isize,
    pub title: String,
    pub path: String,
    pub pid: u32,
    /// HMONITOR.
    pub screen: isize,
    pub rect: PxRect,
    pub minimized: bool,
    pub maximized: bool,
    pub top: bool,
}
pub fn h(w: isize) -> HWND {
    HWND(w as _)
}

pub fn class(w: isize) -> String {
    let mut c = [0u16; 128];
    // SAFETY: the buffer's length goes along.
    unsafe { GetClassNameW(h(w), &mut c) };
    text(&c)
}
pub fn title(w: isize) -> String {
    let mut b = [0u16; 512];
    // SAFETY: the buffer's length goes along.
    unsafe { GetWindowTextW(h(w), &mut b) };
    text(&b)
}
pub fn path_of(pid: u32) -> String {
    // SAFETY: the handle is closed by its guard.
    unsafe {
        let Some(p) = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, pid).ok().and_then(Handle::new) else {
            return String::new();
        };
        let mut b = [0u16; 1024];
        let mut n = 1024;
        if QueryFullProcessImageNameW(p.0, PROCESS_NAME_WIN32, PWSTR(b.as_mut_ptr()), &mut n).is_ok() { text(&b) } else { String::new() }
    }
}
fn attribute<T: Default>(w: isize, a: DWMWINDOWATTRIBUTE) -> Option<T> {
    let mut v = T::default();
    // SAFETY: the size of v goes along.
    unsafe { DwmGetWindowAttribute(h(w), a, &mut v as *mut _ as _, size_of::<T>() as u32).ok().map(|_| v) }
}
/// What is seen of it, without the invisible border that Windows 10 and 11 add.
pub fn frame(w: isize) -> PxRect {
    if let Some(r) = attribute::<RECT>(w, DWMWA_EXTENDED_FRAME_BOUNDS) {
        return px(&r);
    }
    let mut r = RECT::default();
    // SAFETY: plain struct.
    unsafe {
        let _ = GetWindowRect(h(w), &mut r);
    }
    px(&r)
}

fn wanted(w: HWND, own: u32) -> Option<Win> {
    // SAFETY: a window that is gone in the meantime only makes these calls fail.
    unsafe {
        if !IsWindowVisible(w).as_bool() {
            return None;
        }
        let (ex, st) = (GetWindowLongW(w, GWL_EXSTYLE) as u32, GetWindowLongW(w, GWL_STYLE) as u32);
        let owner = GetWindow(w, GW_OWNER).is_ok_and(|o| !o.is_invalid());
        if ex & WS_EX_TOOLWINDOW.0 != 0 || st & WS_CHILD.0 != 0 || (owner && ex & WS_EX_APPWINDOW.0 == 0) || ex & WS_EX_NOACTIVATE.0 != 0 && ex & WS_EX_APPWINDOW.0 == 0 {
            return None;
        }
        let id = w.0 as isize;
        if attribute::<u32>(id, DWMWA_CLOAKED).unwrap_or(0) != 0 {
            return None; // of another virtual desktop, or a sleeping store app
        }
        let title = title(id);
        if title.is_empty() {
            return None;
        }
        let mut c = [0u16; 64];
        GetClassNameW(w, &mut c);
        if matches!(text(&c).as_str(), "Progman" | "WorkerW" | "Shell_TrayWnd") {
            return None;
        }
        let mut pid = 0;
        GetWindowThreadProcessId(w, Some(&mut pid));
        let path = if pid == own { format!("dusk:{}", title.split(" — ").next().unwrap_or("")) } else { path_of(real_process(w, pid)) };
        Some(Win {
            hwnd: id,
            title,
            path,
            pid,
            screen: MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST).0 as isize,
            rect: frame(id),
            minimized: IsIconic(w).as_bool(),
            maximized: IsZoomed(w).as_bool(),
            top: ex & WS_EX_TOPMOST.0 != 0,
        })
    }
}
/// Store apps sit inside a window of ApplicationFrameHost; the one inside says who it is.
fn real_process(w: HWND, pid: u32) -> u32 {
    unsafe extern "system" fn each(c: HWND, l: LPARAM) -> BOOL {
        // SAFETY: l is the pair below.
        unsafe {
            let o = &mut *(l.0 as *mut (u32, u32));
            let mut p = 0;
            GetWindowThreadProcessId(c, Some(&mut p));
            if p != o.0 {
                o.1 = p;
            }
            (p == o.0).into()
        }
    }
    let mut c = [0u16; 64];
    let mut o = (pid, pid);
    // SAFETY: the callback runs only during the call.
    unsafe {
        GetClassNameW(w, &mut c);
        if text(&c) == "ApplicationFrameWindow" {
            let _ = EnumChildWindows(Some(w), Some(each), LPARAM(&mut o as *mut _ as isize));
        }
    }
    o.1
}
/// The one in front comes first.
pub fn all() -> Vec<Win> {
    unsafe extern "system" fn each(w: HWND, l: LPARAM) -> BOOL {
        // SAFETY: l is the vector below.
        unsafe { (*(l.0 as *mut Vec<HWND>)).push(w) };
        true.into()
    }
    let mut v: Vec<HWND> = vec![];
    // SAFETY: the callback runs only during the call.
    let own = unsafe {
        let _ = EnumWindows(Some(each), LPARAM(&mut v as *mut _ as isize));
        GetCurrentProcessId()
    };
    v.into_iter().filter_map(|w| wanted(w, own)).collect()
}

pub fn foreground() -> isize {
    // SAFETY: no arguments.
    unsafe { GetForegroundWindow().0 as isize }
}
pub fn activate(w: isize) {
    // SAFETY: an Alt that is pressed and let go makes Windows allow the change.
    unsafe {
        if IsIconic(h(w)).as_bool() {
            let _ = ShowWindowAsync(h(w), SW_RESTORE);
        }
        if !SetForegroundWindow(h(w)).as_bool() {
            crate::input::tap(VK_MENU);
            let _ = SetForegroundWindow(h(w));
        }
    }
}
pub fn close(w: isize) {
    // SAFETY: asks; the program may still want to save something.
    unsafe {
        let _ = PostMessageW(Some(h(w)), WM_SYSCOMMAND, WPARAM(SC_CLOSE as usize), LPARAM(0));
    }
}
pub fn show(w: isize, how: SHOW_WINDOW_CMD) {
    // SAFETY: does not wait for the other program.
    unsafe {
        let _ = ShowWindowAsync(h(w), how);
    }
}
pub fn minimize(w: isize) {
    show(w, SW_MINIMIZE)
}
pub fn maximize(w: isize, on: bool) {
    show(w, if on { SW_MAXIMIZE } else { SW_RESTORE })
}
pub fn set_top(w: isize, on: bool) {
    // SAFETY: neither moves nor sizes it.
    unsafe {
        let _ = SetWindowPos(h(w), Some(if on { HWND_TOPMOST } else { HWND_NOTOPMOST }), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    }
}
pub fn minimized(w: isize) -> bool {
    // SAFETY: wrong windows are answered with no.
    unsafe { IsIconic(h(w)).as_bool() }
}
pub fn is_max(w: isize) -> bool {
    // SAFETY: reads only.
    unsafe { IsZoomed(h(w)).as_bool() }
}
pub fn resizable(w: isize) -> bool {
    // SAFETY: reads only.
    unsafe { GetWindowLongW(h(w), GWL_STYLE) as u32 & WS_THICKFRAME.0 != 0 }
}
/// Puts what is seen of a window onto exactly this place. Done twice: a screen with another DPI changes its size.
pub fn place(w: isize, to: PxRect) {
    // SAFETY: the other window answers by itself; a minimum size of its own wins.
    unsafe {
        if IsZoomed(h(w)).as_bool() || IsIconic(h(w)).as_bool() {
            let _ = ShowWindow(h(w), SW_RESTORE);
        }
        for _ in 0..2 {
            let (mut r, f) = (RECT::default(), frame(w));
            let _ = GetWindowRect(h(w), &mut r);
            let (l, t, rr, b) = (f.x - r.left, f.y - r.top, r.right - f.r(), r.bottom - f.b());
            let size = if resizable(w) { SET_WINDOW_POS_FLAGS(0) } else { SWP_NOSIZE };
            let _ = SetWindowPos(h(w), None, to.x - l, to.y - t, to.w + l + rr, to.h + t + b, SWP_NOZORDER | SWP_NOACTIVATE | size);
        }
    }
}
/// To the same part of another screen, in the same proportions.
pub fn move_to(w: &Win, from: PxRect, to: PxRect) {
    if w.maximized {
        place(w.hwnd, PxRect::new(to.x + to.w / 8, to.y + to.h / 8, to.w * 3 / 4, to.h * 3 / 4));
        return maximize(w.hwnd, true);
    }
    let (ww, hh) = (w.rect.w.min(to.w), w.rect.h.min(to.h));
    let at = |p: i32, size: i32, f0: i32, fl: i32, t0: i32, tl: i32, new: i32| {
        let free = (fl - size).max(1) as f32;
        t0 + (((p - f0) as f32 / free).clamp(0.0, 1.0) * (tl - new) as f32) as i32
    };
    place(w.hwnd, PxRect::new(at(w.rect.x, w.rect.w, from.x, from.w, to.x, to.w, ww), at(w.rect.y, w.rect.h, from.y, from.h, to.y, to.h, hh), ww, hh));
}
/// Something fills a whole screen: a game, a film, a presentation.
pub fn full_screen() -> Option<isize> {
    let w = foreground();
    // SAFETY: reads only.
    unsafe {
        let mut c = [0u16; 64];
        GetClassNameW(h(w), &mut c);
        let mut pid = 0;
        GetWindowThreadProcessId(h(w), Some(&mut pid));
        if w == 0
            || pid == GetCurrentProcessId()
            || matches!(text(&c).as_str(), "Progman" | "WorkerW" | "#32769")
            || IsZoomed(h(w)).as_bool() && GetWindowLongW(h(w), GWL_STYLE) as u32 & WS_CAPTION.0 == WS_CAPTION.0
        {
            return None;
        }
        let mut i = MONITORINFO { cbSize: size_of::<MONITORINFO>() as u32, ..Default::default() };
        let _ = GetMonitorInfoW(MonitorFromWindow(h(w), MONITOR_DEFAULTTONEAREST), &mut i);
        let (f, m) = (frame(w), px(&i.rcMonitor));
        (f.x <= m.x && f.y <= m.y && f.r() >= m.r() && f.b() >= m.b()).then_some(w)
    }
}

/// A live picture of another window, painted by Windows itself into a part of ours.
pub struct Thumb {
    id: isize,
    pub source: isize,
}
impl Thumb {
    pub fn new(ours: isize, source: isize) -> Option<Thumb> {
        // SAFETY: unregistered in drop.
        unsafe { DwmRegisterThumbnail(h(ours), h(source)).ok().map(|id| Thumb { id, source }) }
    }
    pub fn size(&self) -> (i32, i32) {
        // SAFETY: the id is ours.
        unsafe { DwmQueryThumbnailSourceSize(self.id).map(|s| (s.cx, s.cy)).unwrap_or((16, 10)) }
    }
    pub fn place(&self, r: PxRect, opacity: f32) {
        let p = DWM_THUMBNAIL_PROPERTIES {
            dwFlags: DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY,
            rcDestination: RECT { left: r.x, top: r.y, right: r.r(), bottom: r.b() },
            opacity: (opacity * 255.0) as u8,
            fVisible: true.into(),
            ..Default::default()
        };
        // SAFETY: the id is ours.
        unsafe {
            let _ = DwmUpdateThumbnailProperties(self.id, &p);
        }
    }
}
impl Drop for Thumb {
    fn drop(&mut self) {
        // SAFETY: registered by us.
        unsafe {
            let _ = DwmUnregisterThumbnail(self.id);
        }
    }
}

/// Virtual desktops, as far as Windows documents them: on which one a window is, and moving our own ones.
pub struct Desktops(IVirtualDesktopManager);
impl Desktops {
    pub fn new() -> Option<Self> {
        // SAFETY: COM is running on this thread.
        unsafe { CoCreateInstance(&VirtualDesktopManager, None, CLSCTX_ALL).ok().map(Desktops) }
    }
    pub fn of(&self, w: isize) -> Option<u128> {
        // SAFETY: a plain question.
        unsafe { self.0.GetWindowDesktopId(h(w)).ok().map(|g| g.to_u128()) }
    }
}
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Desktop {
    pub id: u128,
    pub name: String,
}
/// The list Explorer keeps of them, and which one is seen. Reading it is the only way without undocumented interfaces.
pub fn desktops() -> (Vec<Desktop>, usize) {
    const P: &str = r"Software\Microsoft\Windows\CurrentVersion\Explorer\VirtualDesktops";
    let root = windows::Win32::System::Registry::HKEY_CURRENT_USER;
    let Some(k) = Key::open(root, P) else {
        return (vec![Desktop::default()], 0);
    };
    let id = |b: &[u8]| {
        b.try_into().ok().map(|a: [u8; 16]| GUID {
            data1: u32::from_le_bytes([a[0], a[1], a[2], a[3]]),
            data2: u16::from_le_bytes([a[4], a[5]]),
            data3: u16::from_le_bytes([a[6], a[7]]),
            data4: [a[8], a[9], a[10], a[11], a[12], a[13], a[14], a[15]],
        })
    };
    let v: Vec<Desktop> = k
        .bytes("VirtualDesktopIDs")
        .unwrap_or_default()
        .as_chunks::<16>()
        .0
        .iter()
        .filter_map(|b| id(b))
        .map(|g| Desktop { id: g.to_u128(), name: Key::open(root, &format!("{P}\\Desktops\\{{{g:?}}}")).and_then(|k| k.str("Name")).unwrap_or_default() })
        .collect();
    let now = k.bytes("CurrentVirtualDesktop").and_then(|b| id(&b)).map(|g| g.to_u128());
    let at = v.iter().position(|d| Some(d.id) == now).unwrap_or(0);
    if v.is_empty() { (vec![Desktop::default()], 0) } else { (v, at) }
}
/// With the shortcuts of Windows, which are the documented way.
pub mod desktop {
    use crate::input::press;
    use windows::Win32::UI::Input::KeyboardAndMouse::*;
    pub fn new() {
        press(&[VK_LWIN, VK_CONTROL, VK_D]);
    }
    /// So many to the right, or to the left.
    pub fn go(steps: i32) {
        for _ in 0..steps.abs() {
            press(&[VK_LWIN, VK_CONTROL, if steps > 0 { VK_RIGHT } else { VK_LEFT }]);
        }
    }
}

/// Tells of windows that come, go, move or get another title; on the thread that asked, from its message loop.
pub fn watch(tell: fn(u32, isize)) -> bool {
    use windows::Win32::UI::Accessibility::*;
    thread_local!(static TELL: std::cell::Cell<Option<fn(u32, isize)>> = const { std::cell::Cell::new(None) });
    unsafe extern "system" fn hook(_: HWINEVENTHOOK, e: u32, w: HWND, obj: i32, child: i32, _: u32, _: u32) {
        if obj == 0
            && child == 0
            && !w.is_invalid()
            && let Some(f) = TELL.get()
        {
            f(e, w.0 as isize);
        }
    }
    TELL.set(Some(tell));
    // SAFETY: out of context, so nothing of ours is loaded into other programs; the hooks end with the process.
    unsafe {
        [
            (EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND),
            (EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND),
            (EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND),
            (EVENT_OBJECT_DESTROY, EVENT_OBJECT_HIDE),
            (EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_NAMECHANGE),
            (EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED),
        ]
        .iter()
        .all(|(a, b)| !SetWinEventHook(*a, *b, None, Some(hook), 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS).is_invalid())
    }
}
pub mod event {
    pub use windows::Win32::UI::WindowsAndMessaging::{
        EVENT_OBJECT_LOCATIONCHANGE as MOVED, EVENT_SYSTEM_FOREGROUND as FRONT, EVENT_SYSTEM_MOVESIZEEND as DRAG_END, EVENT_SYSTEM_MOVESIZESTART as DRAG_START,
    };
}
