//! Displays: where they are, how large, how fast, and a name that stays the same when they are plugged in again.
use crate::util::{hs, text};
use dusk_core::geom::PxRect;
use windows::Win32::Foundation::*;
use windows::Win32::Graphics::Gdi::*;
use windows::Win32::System::Com::*;
use windows::Win32::System::Registry::HKEY_CURRENT_USER;
use windows::Win32::UI::HiDpi::*;
use windows::Win32::UI::Shell::*;
use windows::Win32::UI::WindowsAndMessaging::*;
use windows::core::*;

/// What bars of all kinds leave free right now.
pub fn work(screen: isize) -> Option<PxRect> {
    let mut i = MONITORINFO { cbSize: size_of::<MONITORINFO>() as u32, ..Default::default() };
    // SAFETY: a handle that is no longer valid only makes the call fail.
    unsafe { GetMonitorInfoW(HMONITOR(screen as _), &mut i).as_bool() }.then(|| px(&i.rcWork))
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Screen {
    /// HMONITOR, valid until the displays change.
    pub handle: isize,
    /// From the device path of the monitor, or "\\.\DISPLAY1" where there is none.
    pub id: String,
    pub device: String,
    pub name: String,
    pub full: PxRect,
    pub work: PxRect,
    pub dpi: f32,
    pub hz: u32,
    pub primary: bool,
}
impl Screen {
    pub fn portrait(&self) -> bool {
        self.full.h > self.full.w
    }
}

pub fn px(r: &RECT) -> PxRect {
    PxRect::new(r.left, r.top, r.right - r.left, r.bottom - r.top)
}

/// Left to right.
pub fn all() -> Vec<Screen> {
    unsafe extern "system" fn each(m: HMONITOR, _: HDC, _: *mut RECT, l: LPARAM) -> BOOL {
        // SAFETY: l is the vector below, which outlives the enumeration.
        unsafe { (*(l.0 as *mut Vec<HMONITOR>)).push(m) };
        true.into()
    }
    let mut v: Vec<HMONITOR> = vec![];
    // SAFETY: the callback runs only during the call.
    unsafe {
        let _ = EnumDisplayMonitors(None, None, Some(each), LPARAM(&mut v as *mut _ as isize));
    }
    let mut s: Vec<Screen> = v.into_iter().filter_map(one).collect();
    s.sort_by_key(|s| (s.full.x, s.full.y));
    s
}

fn one(m: HMONITOR) -> Option<Screen> {
    let mut i = MONITORINFOEXW::default();
    i.monitorInfo.cbSize = size_of::<MONITORINFOEXW>() as u32;
    // SAFETY: every struct says how large it is.
    unsafe {
        GetMonitorInfoW(m, &mut i as *mut _ as *mut MONITORINFO).ok().ok()?;
        let (mut dx, mut dy) = (96, 96);
        let _ = GetDpiForMonitor(m, MDT_EFFECTIVE_DPI, &mut dx, &mut dy);
        let mut d = DEVMODEW { dmSize: size_of::<DEVMODEW>() as u16, ..Default::default() };
        let _ = EnumDisplaySettingsW(PCWSTR(i.szDevice.as_ptr()), ENUM_CURRENT_SETTINGS, &mut d);
        let mut dev = DISPLAY_DEVICEW { cb: size_of::<DISPLAY_DEVICEW>() as u32, ..Default::default() };
        let known = EnumDisplayDevicesW(PCWSTR(i.szDevice.as_ptr()), 0, &mut dev, EDD_GET_DEVICE_INTERFACE_NAME).as_bool();
        let device = text(&i.szDevice);
        let id = text(&dev.DeviceID);
        Some(Screen {
            handle: m.0 as isize,
            id: if known && !id.is_empty() { id } else { device.clone() },
            name: text(&dev.DeviceString),
            device,
            full: px(&i.monitorInfo.rcMonitor),
            work: px(&i.monitorInfo.rcWork),
            dpi: dx as f32 / 96.0,
            hz: d.dmDisplayFrequency,
            primary: i.monitorInfo.dwFlags & MONITORINFOF_PRIMARY != 0,
        })
    }
}

/// The picture behind the icons of one display.
pub fn wallpaper(s: &Screen) -> Option<String> {
    // SAFETY: COM is running on this thread.
    unsafe {
        if let Ok(d) = CoCreateInstance::<_, IDesktopWallpaper>(&DesktopWallpaper, None, CLSCTX_ALL) {
            let p = crate::util::take(d.GetWallpaper(&hs(&s.id)).unwrap_or(PWSTR::null()));
            if !p.is_empty() {
                return Some(p);
            }
        }
        let mut b = [0u16; 1024];
        let _ = SystemParametersInfoW(SPI_GETDESKWALLPAPER, b.len() as u32, Some(b.as_mut_ptr() as _), SYSTEM_PARAMETERS_INFO_UPDATE_FLAGS(0));
        Some(text(&b)).filter(|s| !s.is_empty())
    }
}
/// `None`: on all displays.
pub fn set_wallpaper(s: Option<&Screen>, file: &str) -> Result<()> {
    // SAFETY: COM is running on this thread.
    unsafe {
        let d: IDesktopWallpaper = CoCreateInstance(&DesktopWallpaper, None, CLSCTX_ALL)?;
        match s {
            Some(s) => d.SetWallpaper(&hs(&s.id), &hs(file)),
            None => d.SetWallpaper(None, &hs(file)),
        }
    }
}
pub fn set_wallpaper_of(id: &str, file: &str) -> Result<()> {
    // SAFETY: COM is running on this thread.
    unsafe { CoCreateInstance::<_, IDesktopWallpaper>(&DesktopWallpaper, None, CLSCTX_ALL)?.SetWallpaper(&hs(id), &hs(file)) }
}
/// The picture of each display, but only if all of it can be brought back later: a slideshow, Spotlight and a plain
/// color end when a picture is set, and nobody could start them again.
pub fn wallpapers(all: &[Screen]) -> Option<Vec<(String, String)>> {
    let kind = crate::util::Key::open(HKEY_CURRENT_USER, r"Software\Microsoft\Windows\CurrentVersion\Explorer\Wallpapers").and_then(|k| k.dword("BackgroundType"));
    if kind.is_some_and(|k| k != 0) {
        return None;
    }
    // SAFETY: COM is running on this thread.
    unsafe {
        let d: IDesktopWallpaper = CoCreateInstance(&DesktopWallpaper, None, CLSCTX_ALL).ok()?;
        if d.GetStatus().is_ok_and(|s| s.0 & DSS_SLIDESHOW.0 != 0) {
            return None;
        }
        all.iter()
            .map(|s| {
                let p = crate::util::take(d.GetWallpaper(&hs(&s.id)).ok()?);
                std::path::Path::new(&p).is_file().then(|| (s.id.clone(), p))
            })
            .collect()
    }
}
/// Makes another display the main one. The others keep their place beside it.
pub fn set_primary(screens: &[Screen], to: &Screen) -> bool {
    // SAFETY: the new positions are written down first and then used all at once.
    unsafe {
        for s in screens {
            let mut d = DEVMODEW { dmSize: size_of::<DEVMODEW>() as u16, ..Default::default() };
            let n = hs(&s.device);
            if !EnumDisplaySettingsW(&n, ENUM_CURRENT_SETTINGS, &mut d).as_bool() {
                return false;
            }
            d.Anonymous1.Anonymous2.dmPosition = POINTL { x: s.full.x - to.full.x, y: s.full.y - to.full.y };
            d.dmFields = DM_POSITION;
            let f = CDS_UPDATEREGISTRY | CDS_NORESET | if s.id == to.id { CDS_SET_PRIMARY } else { CDS_TYPE(0) };
            if ChangeDisplaySettingsExW(&n, Some(&d), None, f, None) != DISP_CHANGE_SUCCESSFUL {
                return false;
            }
        }
        ChangeDisplaySettingsExW(None, None, None, CDS_TYPE(0), None) == DISP_CHANGE_SUCCESSFUL
    }
}
/// Waits until the next picture goes to the screen; at least a moment where DWM does not answer.
pub fn wait_frame() {
    let t = std::time::Instant::now();
    // SAFETY: no arguments.
    unsafe {
        let _ = windows::Win32::Graphics::Dwm::DwmFlush();
    }
    if t.elapsed().as_micros() < 1500 {
        std::thread::sleep(std::time::Duration::from_millis(6));
    }
}
