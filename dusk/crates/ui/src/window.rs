//! Real windows. Each one owns a bitmap with alpha that Windows lays onto the screen (`UpdateLayeredWindow`), so glass
//! can have any shape and a click beside it goes through. The window procedure only notes down what happened; the main
//! loop reads it from `take` and so never meets itself.
use crate::gfx::Gfx;
use crate::ui::Key;
use dusk_core::geom::{PxRect, Rect};
use std::cell::{Cell, RefCell};
use std::collections::{HashMap, VecDeque};
use windows::Win32::Foundation::*;
use windows::Win32::Graphics::Gdi::*;
use windows::Win32::System::LibraryLoader::GetModuleHandleW;
use windows::Win32::UI::Input::KeyboardAndMouse::*;
use windows::Win32::UI::Shell::*;
use windows::Win32::UI::WindowsAndMessaging::*;
use windows::core::*;

#[derive(Clone, Debug, PartialEq)]
pub enum Ev {
    /// Pixels from the corner of the window.
    Move(i32, i32),
    Leave,
    Down(i32, i32),
    Double(i32, i32),
    Up(i32, i32),
    Right(i32, i32),
    Middle(i32, i32),
    Wheel(f32, f32),
    Key(Key),
    Char(char),
    Active(bool),
    /// Moved or sized by somebody else than us.
    Placed,
    /// Being dragged by its title; `false` when it is let go.
    Dragging(bool),
    Close,
    Hotkey(i32),
    Timer(usize),
    Displays,
    Settings,
    Drop(Vec<String>),
    /// Work is done on another thread.
    Wake,
    App(u32, usize, isize),
    Power(bool),
    /// Something was copied. Only the window that asked for it hears this.
    Clipboard,
    End,
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    /// Never seen; takes messages.
    Host,
    /// On the desktop, below all windows.
    Desk,
    /// The bar, the dock: above windows, never takes the keyboard.
    Shell,
    /// Comes, takes the keyboard, goes when something else is clicked.
    Popup,
    /// Over everything and for the eye only.
    Overlay,
    /// An ordinary window with a place on the taskbar.
    App,
}
#[derive(Clone, Debug, Default)]
pub struct Nc {
    /// Units of the design for one pixel.
    pub k: f32,
    pub caption: Vec<Rect>,
    pub hits: Vec<Rect>,
    /// Inside, where the glass begins: what lies further out belongs to whoever is below.
    pub body: Option<Rect>,
    pub min: (i32, i32),
}
thread_local! {
    static QUEUE: RefCell<VecDeque<(isize, Ev)>> = const { RefCell::new(VecDeque::new()) };
    static KINDS: RefCell<HashMap<isize, Kind>> = RefCell::new(HashMap::new());
    static NC: RefCell<HashMap<isize, Nc>> = RefCell::new(HashMap::new());
    static PUMP: Cell<Option<fn()>> = const { Cell::new(None) };
    static OURS: Cell<bool> = const { Cell::new(false) };
    static INSIDE: Cell<isize> = const { Cell::new(0) };
}
pub const WAKE: u32 = WM_APP + 1;
pub const APPBAR: u32 = WM_APP + 2;

/// While a window is dragged Windows runs a loop of its own; this is called from inside of it.
pub fn set_pump(f: fn()) {
    PUMP.set(Some(f));
}
pub fn take() -> Option<(isize, Ev)> {
    QUEUE.with_borrow_mut(|q| q.pop_front())
}
pub fn set_nc(h: isize, n: Nc) {
    NC.with_borrow_mut(|m| {
        m.insert(h, n);
    });
}
fn put(h: HWND, e: Ev) {
    QUEUE.with_borrow_mut(|q| {
        // Only the last of many moves counts.
        if let (Ev::Move(..), Some(l)) = (&e, q.back_mut())
            && l.0 == h.0 as isize
            && matches!(l.1, Ev::Move(..))
        {
            l.1 = e;
        } else {
            q.push_back((h.0 as isize, e));
        }
    });
}
fn pump() {
    if let Some(f) = PUMP.get() {
        f();
    }
}

const CLASS: PCWSTR = w!("DuskWindow");

pub struct Window {
    pub hwnd: isize,
    pub kind: Kind,
    dc: HDC,
    bmp: HBITMAP,
    bits: *mut u32,
    cap: (i32, i32),
    pub rect: PxRect,
    pub shown: bool,
}
fn instance() -> HINSTANCE {
    // SAFETY: our own module is always there.
    unsafe { GetModuleHandleW(None).map(|m| HINSTANCE(m.0)).unwrap_or_default() }
}
pub fn register() {
    let c = WNDCLASSEXW {
        cbSize: size_of::<WNDCLASSEXW>() as u32,
        style: CS_DBLCLKS,
        lpfnWndProc: Some(proc),
        hInstance: instance(),
        // SAFETY: a cursor of the system; the icon is number 1 in our own resources, or none.
        hCursor: unsafe { LoadCursorW(None, IDC_ARROW).unwrap_or_default() },
        hIcon: unsafe { LoadIconW(Some(instance()), PCWSTR(1 as _)).unwrap_or_default() },
        lpszClassName: CLASS,
        ..Default::default()
    };
    // SAFETY: the struct is complete.
    unsafe { RegisterClassExW(&c) };
}

impl Window {
    pub fn new(kind: Kind, title: &str, r: PxRect) -> Result<Window> {
        let (ex, st) = match kind {
            Kind::Host => (WS_EX_TOOLWINDOW, WS_POPUP),
            Kind::Desk => (WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, WS_POPUP),
            Kind::Shell => (WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, WS_POPUP),
            Kind::Popup => (WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, WS_POPUP),
            Kind::Overlay => (WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TRANSPARENT, WS_POPUP),
            Kind::App => (WS_EX_LAYERED | WS_EX_APPWINDOW | WS_EX_ACCEPTFILES, WS_POPUP | WS_THICKFRAME | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX),
        };
        // SAFETY: the class is registered; the DC belongs to us until drop.
        unsafe {
            let keep = HSTRING::from(title);
            OURS.set(true);
            let h = CreateWindowExW(ex, CLASS, &keep, st, r.x, r.y, r.w, r.h, None, None, Some(instance()), None);
            OURS.set(false);
            let h = h?;
            KINDS.with_borrow_mut(|m| m.insert(h.0 as isize, kind));
            if kind == Kind::App {
                // So that WM_NCCALCSIZE is asked again, now that the kind is known.
                let _ = SetWindowPos(h, None, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
            Ok(Window { hwnd: h.0 as isize, kind, dc: CreateCompatibleDC(None), bmp: HBITMAP::default(), bits: std::ptr::null_mut(), cap: (0, 0), rect: r, shown: false })
        }
    }
    fn h(&self) -> HWND {
        HWND(self.hwnd as _)
    }
    fn room(&mut self, w: i32, h: i32) -> bool {
        if w <= self.cap.0 && h <= self.cap.1 && (self.cap.0 * self.cap.1) as i64 <= 2 * w as i64 * h as i64 + 65536 {
            return true;
        }
        let (w, h) = (w.max(1), h.max(1));
        let bi = BITMAPINFO {
            bmiHeader: BITMAPINFOHEADER { biSize: size_of::<BITMAPINFOHEADER>() as u32, biWidth: w, biHeight: -h, biPlanes: 1, biBitCount: 32, ..Default::default() },
            ..Default::default()
        };
        // SAFETY: the old bitmap is no longer selected when it is deleted.
        unsafe {
            let mut bits = std::ptr::null_mut();
            let Ok(b) = CreateDIBSection(Some(self.dc), &bi, DIB_RGB_COLORS, &mut bits, None, 0) else { return false };
            SelectObject(self.dc, b.into());
            if !self.bmp.is_invalid() {
                let _ = DeleteObject(self.bmp.into());
            }
            (self.bmp, self.bits, self.cap) = (b, bits as _, (w, h));
        }
        true
    }
    /// Draws with `f` into the bitmap. `clip`: only there, the rest stays as it is. False: draw again, the target was lost.
    pub fn draw(&mut self, g: &mut Gfx, scale: f32, screen: isize, clip: Option<Rect>, f: impl FnOnce(&mut Gfx)) -> bool {
        let old = self.cap;
        if !self.room(self.rect.w, self.rect.h) {
            return true;
        }
        let clip = if old != self.cap { None } else { clip };
        g.origin = (self.rect.x, self.rect.y);
        g.screen = screen;
        if !g.begin(self.dc, self.rect.w, self.rect.h, scale, clip) {
            return false;
        }
        f(g);
        g.end()
    }
    /// Shows what was drawn, at its place, with this opacity.
    pub fn present(&mut self, opacity: f32, lift: i32) {
        let (r, a) = (self.rect, (opacity.clamp(0.0, 1.0) * 255.0) as u8);
        let (p, s, z) = (POINT { x: r.x, y: r.y + lift }, SIZE { cx: r.w, cy: r.h }, POINT::default());
        let b = BLENDFUNCTION { BlendOp: AC_SRC_OVER as u8, SourceConstantAlpha: a, AlphaFormat: AC_SRC_ALPHA as u8, ..Default::default() };
        OURS.set(true);
        // SAFETY: the bitmap is at least as large as s.
        unsafe {
            let zoomed = IsZoomed(self.h()).as_bool();
            let _ = UpdateLayeredWindow(self.h(), None, if zoomed { None } else { Some(&p) }, Some(&s), Some(self.dc), Some(&z), COLORREF(0), Some(&b), ULW_ALPHA);
        }
        OURS.set(false);
    }
    pub fn show(&mut self, front: bool) {
        if !self.shown {
            self.shown = true;
            OURS.set(true); // where it is while it comes in is not where it belongs
            // SAFETY: our own window.
            unsafe {
                let _ = ShowWindow(self.h(), if front { SW_SHOW } else { SW_SHOWNA });
            }
            OURS.set(false);
        }
        if front {
            dusk_platform::wins::activate(self.hwnd);
        }
    }
    pub fn hide(&mut self) {
        if self.shown {
            self.shown = false;
            // SAFETY: our own window.
            unsafe {
                let _ = ShowWindow(self.h(), SW_HIDE);
            }
        }
    }
    /// Where Windows has put it.
    pub fn reread(&mut self) -> bool {
        let mut r = RECT::default();
        // SAFETY: plain struct.
        unsafe {
            if IsIconic(self.h()).as_bool() {
                return false;
            }
            let _ = GetWindowRect(self.h(), &mut r);
        }
        let n = dusk_platform::screens::px(&r);
        let sized = (n.w, n.h) != (self.rect.w, self.rect.h);
        self.rect = n;
        sized
    }
    pub fn to_bottom(&self) {
        // SAFETY: our own window.
        unsafe {
            let _ = SetWindowPos(self.h(), Some(HWND_BOTTOM), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
    }
    pub fn to_top(&self) {
        // SAFETY: our own window.
        unsafe {
            let _ = SetWindowPos(self.h(), Some(HWND_TOPMOST), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
    }
    pub fn set_title(&self, s: &str) {
        // SAFETY: our own window.
        unsafe {
            let _ = SetWindowTextW(self.h(), &HSTRING::from(s));
        }
    }
    pub fn timer(&self, id: usize, ms: u32) {
        // SAFETY: our own window; zero ends it.
        unsafe {
            if ms > 0 {
                SetTimer(Some(self.h()), id, ms, None);
            } else {
                let _ = KillTimer(Some(self.h()), id);
            }
        }
    }
    pub fn pixels(&self) -> Vec<u32> {
        let (w, h) = (self.rect.w as usize, self.rect.h as usize);
        if self.bits.is_null() {
            return vec![0; w * h];
        }
        // SAFETY: rows are cap.0 long and there are at least h of them.
        unsafe {
            let _ = GdiFlush();
            (0..h).flat_map(|y| std::slice::from_raw_parts(self.bits.add(y * self.cap.0 as usize), w).to_vec()).collect()
        }
    }
}
impl Drop for Window {
    fn drop(&mut self) {
        KINDS.with_borrow_mut(|m| m.remove(&self.hwnd));
        NC.with_borrow_mut(|m| m.remove(&self.hwnd));
        // SAFETY: nothing of it is used afterwards.
        unsafe {
            let _ = DestroyWindow(self.h());
            let _ = DeleteDC(self.dc);
            if !self.bmp.is_invalid() {
                let _ = DeleteObject(self.bmp.into());
            }
        }
    }
}

fn xy(l: LPARAM) -> (i32, i32) {
    (l.0 as i16 as i32, (l.0 >> 16) as i16 as i32)
}
fn mods(vk: u16) -> Key {
    // SAFETY: reads the state that belongs to the message.
    let d = |k: VIRTUAL_KEY| unsafe { GetKeyState(k.0 as i32) < 0 };
    Key { vk, ctrl: d(VK_CONTROL), shift: d(VK_SHIFT), alt: d(VK_MENU) }
}
/// Where in a window without a frame a click would move or size it.
fn nc_test(h: HWND, l: LPARAM) -> u32 {
    let (x, y) = xy(l);
    let mut r = RECT::default();
    // SAFETY: plain struct.
    unsafe {
        let _ = GetWindowRect(h, &mut r);
    }
    let kind = KINDS.with_borrow(|m| m.get(&(h.0 as isize)).copied());
    NC.with_borrow(|m| {
        let Some(n) = m.get(&(h.0 as isize)) else { return HTCLIENT };
        let (px, py) = ((x - r.left) as f32 * n.k, (y - r.top) as f32 * n.k);
        if kind == Some(Kind::App) {
            // SAFETY: reads only.
            let zoomed = unsafe { IsZoomed(h).as_bool() };
            let e = (5.0 / n.k.max(0.1)) as i32;
            let (a, b, c, d) = (x < r.left + e, x >= r.right - e, y < r.top + e, y >= r.bottom - e);
            if !zoomed && (a || b || c || d) {
                return match (a, b, c, d) {
                    (true, _, true, _) => HTTOPLEFT,
                    (true, _, _, true) => HTBOTTOMLEFT,
                    (_, true, true, _) => HTTOPRIGHT,
                    (_, true, _, true) => HTBOTTOMRIGHT,
                    (true, ..) => HTLEFT,
                    (_, true, ..) => HTRIGHT,
                    (_, _, true, _) => HTTOP,
                    _ => HTBOTTOM,
                };
            }
            if n.caption.iter().any(|q| q.has(px, py)) && !n.hits.iter().any(|q| q.has(px, py)) {
                return HTCAPTION;
            }
        }
        HTCLIENT
    })
}

unsafe extern "system" fn proc(h: HWND, m: u32, w: WPARAM, l: LPARAM) -> LRESULT {
    let kind = KINDS.with_borrow(|k| k.get(&(h.0 as isize)).copied());
    let app = kind == Some(Kind::App);
    // SAFETY: called by Windows with the arguments each message defines. No borrow is held over DefWindowProc.
    unsafe {
        match m {
            WM_NCCALCSIZE if app && w.0 != 0 => return LRESULT(0), // all of it is ours to draw
            WM_NCACTIVATE if app => return LRESULT(1),
            WM_NCPAINT | WM_PAINT if app => {
                let _ = ValidateRect(Some(h), None);
                return LRESULT(0);
            }
            WM_NCHITTEST if kind.is_some() && kind != Some(Kind::Overlay) => return LRESULT(nc_test(h, l) as isize),
            WM_MOUSEACTIVATE if matches!(kind, Some(Kind::Shell | Kind::Desk)) => return LRESULT(MA_NOACTIVATE as isize),
            WM_MOUSEMOVE => {
                if INSIDE.replace(h.0 as isize) != h.0 as isize {
                    let mut t = TRACKMOUSEEVENT { cbSize: size_of::<TRACKMOUSEEVENT>() as u32, dwFlags: TME_LEAVE, hwndTrack: h, dwHoverTime: 0 };
                    let _ = TrackMouseEvent(&mut t);
                }
                let (x, y) = xy(l);
                put(h, Ev::Move(x, y));
                return LRESULT(0);
            }
            windows::Win32::UI::Controls::WM_MOUSELEAVE => {
                INSIDE.set(0);
                put(h, Ev::Leave);
            }
            WM_LBUTTONDOWN | WM_LBUTTONDBLCLK => {
                SetCapture(h);
                let (x, y) = xy(l);
                put(h, Ev::Down(x, y));
                if m == WM_LBUTTONDBLCLK {
                    put(h, Ev::Double(x, y));
                }
                return LRESULT(0);
            }
            WM_LBUTTONUP => {
                let _ = ReleaseCapture();
                let (x, y) = xy(l);
                put(h, Ev::Up(x, y));
                return LRESULT(0);
            }
            WM_RBUTTONUP | WM_MBUTTONUP => {
                let (x, y) = xy(l);
                put(h, if m == WM_RBUTTONUP { Ev::Right(x, y) } else { Ev::Middle(x, y) });
                return LRESULT(0);
            }
            WM_NCRBUTTONUP if app => {
                let mut p = POINT { x: xy(l).0, y: xy(l).1 };
                let _ = ScreenToClient(h, &mut p);
                put(h, Ev::Right(p.x, p.y));
                return LRESULT(0);
            }
            WM_MOUSEWHEEL | WM_MOUSEHWHEEL => {
                let d = (w.0 >> 16) as i16 as f32 / 120.0;
                put(h, if m == WM_MOUSEWHEEL { Ev::Wheel(0.0, d) } else { Ev::Wheel(d, 0.0) });
                return LRESULT(0);
            }
            WM_KEYDOWN => {
                put(h, Ev::Key(mods(w.0 as u16)));
                return LRESULT(0);
            }
            WM_SYSKEYDOWN => {
                let k = mods(w.0 as u16);
                put(h, Ev::Key(Key { alt: true, ..k })); // Alt+F4 and the like still go on to Windows
            }
            WM_CHAR => {
                thread_local!(static HIGH: Cell<u16> = const { Cell::new(0) });
                let c = w.0 as u16;
                if (0xd800..0xdc00).contains(&c) {
                    HIGH.set(c);
                } else if let Some(Ok(c)) = char::decode_utf16([HIGH.take(), c].into_iter().skip_while(|x| *x == 0)).next() {
                    put(h, Ev::Char(c));
                }
                return LRESULT(0);
            }
            WM_ACTIVATE => put(h, Ev::Active(w.0 & 0xffff != 0)),
            WM_WINDOWPOSCHANGING if kind == Some(Kind::Desk) => {
                // Cards belong to the desktop: whatever brings them forward, they stay behind every window.
                let p = &mut *(l.0 as *mut WINDOWPOS);
                p.hwndInsertAfter = HWND_BOTTOM;
                p.flags &= !SWP_NOZORDER;
                return LRESULT(0);
            }
            WM_WINDOWPOSCHANGING if app && IsZoomed(h).as_bool() => {
                let p = &mut *(l.0 as *mut WINDOWPOS);
                let mut i = MONITORINFO { cbSize: size_of::<MONITORINFO>() as u32, ..Default::default() };
                let _ = GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mut i);
                let r = i.rcWork;
                if !p.flags.contains(SWP_NOSIZE) {
                    (p.x, p.y, p.cx, p.cy) = (r.left, r.top, r.right - r.left, r.bottom - r.top);
                }
                return LRESULT(0);
            }
            WM_GETMINMAXINFO if app => {
                let p = &mut *(l.0 as *mut MINMAXINFO);
                NC.with_borrow(|m| {
                    if let Some(n) = m.get(&(h.0 as isize)) {
                        p.ptMinTrackSize = POINT { x: n.min.0, y: n.min.1 };
                    }
                });
                return LRESULT(0);
            }
            WM_WINDOWPOSCHANGED if !OURS.get() => {
                put(h, Ev::Placed);
                pump();
                return LRESULT(0);
            }
            WM_ENTERSIZEMOVE | WM_EXITSIZEMOVE => {
                put(h, Ev::Dragging(m == WM_ENTERSIZEMOVE));
                pump();
            }
            WM_CLOSE => {
                put(h, Ev::Close);
                return LRESULT(0);
            }
            WM_HOTKEY => put(h, Ev::Hotkey(w.0 as i32)),
            WM_TIMER => {
                put(h, Ev::Timer(w.0));
                pump();
                return LRESULT(0);
            }
            WM_CLIPBOARDUPDATE => put(h, Ev::Clipboard),
            WM_DISPLAYCHANGE => put(h, Ev::Displays),
            WM_SETTINGCHANGE | WM_THEMECHANGED => put(h, Ev::Settings),
            WM_DPICHANGED => return LRESULT(0), // sizes follow from the screen, see geom::auto_scale
            WM_POWERBROADCAST => {
                if w.0 as u32 == PBT_APMSUSPEND || w.0 as u32 == PBT_APMRESUMEAUTOMATIC {
                    put(h, Ev::Power(w.0 as u32 == PBT_APMRESUMEAUTOMATIC));
                }
                return LRESULT(1);
            }
            WM_ENDSESSION if w.0 != 0 => {
                put(h, Ev::End);
                pump();
            }
            WM_DROPFILES => {
                let d = HDROP(w.0 as _);
                let v = (0..DragQueryFileW(d, u32::MAX, None))
                    .map(|i| {
                        let mut b = vec![0u16; DragQueryFileW(d, i, None) as usize + 1];
                        DragQueryFileW(d, i, Some(&mut b));
                        dusk_platform::util::text(&b)
                    })
                    .collect();
                DragFinish(d);
                put(h, Ev::Drop(v));
                return LRESULT(0);
            }
            WAKE => {
                put(h, Ev::Wake);
                return LRESULT(0);
            }
            x if x > WAKE && x < WM_APP + 64 => {
                put(h, Ev::App(x - WM_APP, w.0, l.0));
                return LRESULT(0);
            }
            _ => {}
        }
        DefWindowProcW(h, m, w, l)
    }
}
/// Waits for the next message and hands it out. False: the program ends.
pub fn wait(block: bool) -> bool {
    let mut m = MSG::default();
    // SAFETY: plain message loop.
    unsafe {
        if block && !GetMessageW(&mut m, None, 0, 0).as_bool() {
            return false;
        }
        if block {
            let _ = TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        while PeekMessageW(&mut m, None, 0, 0, PM_REMOVE).as_bool() {
            if m.message == WM_QUIT {
                return false;
            }
            let _ = TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    true
}
pub fn wake(host: isize) {
    // SAFETY: may be called from any thread.
    unsafe {
        let _ = PostMessageW(Some(HWND(host as _)), WAKE, WPARAM(0), LPARAM(0));
    }
}
