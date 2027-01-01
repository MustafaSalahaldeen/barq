//! Time, the user, switching off, single instance, start with Windows.
use crate::util::*;
use dusk_core::dates::{Day, Now};
use windows::Win32::Foundation::*;
use windows::Win32::Globalization::*;
use windows::Win32::Security::Authentication::Identity::*;
use windows::Win32::Security::{Authorization, *};
use windows::Win32::System::Power::*;
use windows::Win32::System::Registry::*;
use windows::Win32::System::RemoteDesktop::*;
use windows::Win32::System::Shutdown::*;
use windows::Win32::System::SystemInformation::*;
use windows::Win32::System::Threading::*;
use windows::Win32::System::Time::*;
use windows::core::*;

pub fn now() -> Now {
    // SAFETY: returns by value.
    let t = unsafe { GetLocalTime() };
    Now { day: Day::new(t.wYear as i32, t.wMonth as i32, t.wDay as i32), sec: t.wHour as i32 * 3600 + t.wMinute as i32 * 60 + t.wSecond as i32 }
}
fn noon(d: Day) -> SYSTEMTIME {
    SYSTEMTIME { wYear: d.y as u16, wMonth: d.m as u16, wDay: d.d as u16, wHour: 12, ..Default::default() }
}
/// Hours from UTC on that day, summer time included.
pub fn zone_hours(d: Day) -> f64 {
    let (l, mut u) = (noon(d), SYSTEMTIME::default());
    let (mut a, mut b) = (FILETIME::default(), FILETIME::default());
    // SAFETY: plain structs.
    unsafe {
        if TzSpecificLocalTimeToSystemTime(None, &l, &mut u).is_err() || SystemTimeToFileTime(&l, &mut a).is_err() || SystemTimeToFileTime(&u, &mut b).is_err() {
            return 0.0;
        }
    }
    (filetime(a) as i64 - filetime(b) as i64) as f64 / 36e9
}
pub fn filetime(f: FILETIME) -> u64 {
    (f.dwHighDateTime as u64) << 32 | f.dwLowDateTime as u64
}
/// A time of a file as it is on the clock here.
pub fn to_local(utc: u64) -> u64 {
    let f = FILETIME { dwLowDateTime: utc as u32, dwHighDateTime: (utc >> 32) as u32 };
    let (mut s, mut l, mut o) = (SYSTEMTIME::default(), SYSTEMTIME::default(), FILETIME::default());
    // SAFETY: plain structs.
    unsafe {
        let fine = FileTimeToSystemTime(&f, &mut s).is_ok() && SystemTimeToTzSpecificLocalTime(None, &s, &mut l).is_ok() && SystemTimeToFileTime(&l, &mut o).is_ok();
        if fine { filetime(o) } else { utc }
    }
}
/// The clock in another time zone of Windows, and how many minutes it is ahead of ours. Asks the registry, so once a
/// minute is enough.
pub fn clock_in(zone: &str) -> Option<(Now, i64)> {
    let mut z = DYNAMIC_TIME_ZONE_INFORMATION::default();
    // SAFETY: plain structs; the list ends with an error.
    unsafe {
        (0..).map_while(|i| (EnumDynamicTimeZoneInformation(i, &mut z) == 0).then(|| text(&z.TimeZoneKeyName) == zone)).find(|found| *found)?;
        let (mut u, mut l) = (GetSystemTime(), SYSTEMTIME::default());
        u.wMilliseconds = 0;
        let mut y = TIME_ZONE_INFORMATION::default(); // with the summer time of this year
        GetTimeZoneInformationForYear(u.wYear, Some(&z), &mut y).ok()?;
        SystemTimeToTzSpecificLocalTime(Some(&y), &u, &mut l).ok()?;
        let there = Now { day: Day::new(l.wYear as i32, l.wMonth as i32, l.wDay as i32), sec: l.wHour as i32 * 3600 + l.wMinute as i32 * 60 + l.wSecond as i32 };
        let here = now();
        let min = |n: Now| dusk_core::dates::number(n.day) * 1440 + n.sec as i64 / 60;
        // The two clocks were read one after the other; zones differ by quarters of an hour.
        Some((there, ((min(there) - min(here)) as f64 / 15.0).round() as i64 * 15))
    }
}
pub fn zone_name() -> String {
    let mut z = DYNAMIC_TIME_ZONE_INFORMATION::default();
    // SAFETY: plain struct.
    unsafe { GetDynamicTimeZoneInformation(&mut z) };
    text(&z.TimeZoneKeyName)
}
/// Windows knows the calendar of Umm al-Qura; where it does not, the rule of arithmetic is used.
pub fn hijri(d: Day) -> Day {
    for flag in [0, DATE_USE_ALT_CALENDAR.0] {
        let mut b = [0u16; 32];
        // SAFETY: the buffer's length goes along.
        let n = unsafe { GetDateFormatEx(w!("ar-SA"), ENUM_DATE_FORMATS_FLAGS(flag), Some(&noon(d)), w!("yyyy-M-d"), Some(&mut b), None) };
        if n > 0 {
            let v: Vec<i32> =
                text(&b).split('-').filter_map(|p| p.chars().map(dusk_core::calc::western).filter(char::is_ascii_digit).collect::<String>().parse().ok()).collect();
            if let [y, m, day] = v[..]
                && y < 1700
            {
                return Day::new(y, m, day);
            }
        }
    }
    dusk_core::dates::hijri_by_rule(d)
}
pub fn uptime() -> u64 {
    // SAFETY: no arguments.
    unsafe { GetTickCount64() / 1000 }
}

#[derive(Clone, Debug, Default)]
pub struct User {
    pub name: String,
    pub account: String,
    pub picture: Option<String>,
}
pub fn user() -> User {
    let ask = |f: EXTENDED_NAME_FORMAT| {
        let mut b = [0u16; 256];
        let mut n = 256;
        // SAFETY: the buffer's length goes along.
        unsafe { GetUserNameExW(f, Some(PWSTR(b.as_mut_ptr())), &mut n) != 0 }.then(|| text(&b)).filter(|s| !s.is_empty())
    };
    let account = ask(NameSamCompatible).unwrap_or_default();
    let short = account.rsplit('\\').next().unwrap_or("").to_string();
    let env = std::env::var("USERNAME").unwrap_or_default();
    let name = ask(NameDisplay).unwrap_or(if short.is_empty() { env } else { short });
    let picture = sid().and_then(|s| {
        let k = Key::open(HKEY_LOCAL_MACHINE, &format!(r"SOFTWARE\Microsoft\Windows\CurrentVersion\AccountPicture\Users\{s}"))?;
        ["Image192", "Image240", "Image448", "Image96"].iter().filter_map(|n| k.str(n)).find(|p| std::path::Path::new(p).exists())
    });
    User { name, account, picture }
}
fn token_user(t: HANDLE) -> Option<Vec<u8>> {
    let mut n = 0;
    // SAFETY: asked for the size first.
    unsafe {
        let _ = GetTokenInformation(t, TokenUser, None, 0, &mut n);
        let mut b = vec![0u8; n.max(64) as usize];
        GetTokenInformation(t, TokenUser, Some(b.as_mut_ptr() as _), b.len() as u32, &mut n).ok()?;
        Some(b)
    }
}
fn sid() -> Option<String> {
    let mut t = HANDLE::default();
    // SAFETY: the SID points into b, which lives until the string is made.
    unsafe {
        OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &mut t).ok()?;
        let t = Handle::new(t)?;
        let b = token_user(t.0)?;
        let u = (b.as_ptr() as *const TOKEN_USER).read_unaligned();
        let mut s = PWSTR::null();
        Authorization::ConvertSidToStringSidW(u.User.Sid, &mut s).ok()?;
        let r = s.to_string().ok();
        let _ = LocalFree(Some(HLOCAL(s.0 as _)));
        r
    }
}
/// Who runs a process; `None` where Windows does not say.
pub fn owner_of(process: HANDLE) -> Option<String> {
    let mut t = HANDLE::default();
    // SAFETY: as in sid().
    unsafe {
        OpenProcessToken(process, TOKEN_QUERY, &mut t).ok()?;
        let t = Handle::new(t)?;
        let b = token_user(t.0)?;
        let u = (b.as_ptr() as *const TOKEN_USER).read_unaligned();
        let (mut n, mut d, mut nl, mut dl, mut kind) = ([0u16; 256], [0u16; 256], 256, 256, SID_NAME_USE::default());
        LookupAccountSidW(None, u.User.Sid, Some(PWSTR(n.as_mut_ptr())), &mut nl, Some(PWSTR(d.as_mut_ptr())), &mut dl, &mut kind).ok()?;
        Some(text(&n))
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Power {
    Lock,
    Sleep,
    Restart,
    ShutDown,
    SignOut,
    SwitchUser,
}
pub fn power(p: Power) -> Result<()> {
    // SAFETY: the privilege is only switched on for ourselves.
    unsafe {
        if matches!(p, Power::Restart | Power::ShutDown | Power::Sleep) {
            let mut t = HANDLE::default();
            OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &mut t)?;
            let _t = Handle::new(t);
            let mut tp = TOKEN_PRIVILEGES { PrivilegeCount: 1, ..Default::default() };
            tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
            LookupPrivilegeValueW(None, SE_SHUTDOWN_NAME, &mut tp.Privileges[0].Luid)?;
            AdjustTokenPrivileges(t, false, Some(&tp), 0, None, None)?;
        }
        let why = SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_FLAG_PLANNED;
        match p {
            Power::Lock => LockWorkStation(),
            Power::Sleep => {
                if SetSuspendState(0, 0, 0) != 0 {
                    Ok(())
                } else {
                    Err(Error::from_thread())
                }
            }
            Power::Restart => ExitWindowsEx(EWX_REBOOT, why),
            Power::ShutDown => ExitWindowsEx(EWX_POWEROFF | EXIT_WINDOWS_FLAGS(EWX_HYBRID_SHUTDOWN.0), why),
            Power::SignOut => ExitWindowsEx(EWX_LOGOFF, why),
            Power::SwitchUser => WTSDisconnectSession(None, WTS_CURRENT_SESSION, false),
        }
    }
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Battery {
    pub percent: u8,
    pub charging: bool,
}
pub fn battery() -> Option<Battery> {
    let mut s = SYSTEM_POWER_STATUS::default();
    // SAFETY: plain struct.
    unsafe { GetSystemPowerStatus(&mut s).ok()? };
    (s.BatteryFlag & 128 == 0 && s.BatteryLifePercent <= 100).then_some(Battery { percent: s.BatteryLifePercent, charging: s.ACLineStatus == 1 })
}

#[derive(Clone, Debug, Default)]
pub struct Login {
    pub id: u32,
    pub user: String,
    pub station: String,
    pub active: bool,
}
pub fn logins() -> Vec<Login> {
    let (mut p, mut n) = (std::ptr::null_mut(), 0);
    // SAFETY: Windows allocates the list and its strings; both are freed here.
    unsafe {
        if WTSEnumerateSessionsW(None, 0, 1, &mut p, &mut n).is_err() {
            return vec![];
        }
        let v = std::slice::from_raw_parts(p, n as usize)
            .iter()
            .filter_map(|s| {
                let (mut b, mut len) = (PWSTR::null(), 0);
                WTSQuerySessionInformationW(None, s.SessionId, WTSUserName, &mut b, &mut len).ok()?;
                let user = b.to_string().unwrap_or_default();
                WTSFreeMemory(b.0 as _);
                (!user.is_empty()).then(|| Login { id: s.SessionId, user, station: s.pWinStationName.to_string().unwrap_or_default(), active: s.State == WTSActive })
            })
            .collect();
        WTSFreeMemory(p as _);
        v
    }
}

/// Only one Dusk per session. Keep what comes back for as long as the program runs.
pub fn only_one(name: &str) -> Option<Handle> {
    // SAFETY: the last error is read right after the call.
    unsafe {
        let h = CreateMutexW(None, true, &hs(name)).ok()?;
        let there = GetLastError() == ERROR_ALREADY_EXISTS;
        let h = Handle::new(h)?;
        (!there).then_some(h)
    }
}

const RUN: &str = r"Software\Microsoft\Windows\CurrentVersion\Run";
pub fn autostart() -> bool {
    Key::open(HKEY_CURRENT_USER, RUN).and_then(|k| k.str("Dusk")).is_some()
}
pub fn set_autostart(on: bool) -> Result<()> {
    let exe = std::env::current_exe().unwrap_or_default();
    let v = sz(&format!("\"{}\"", exe.display()));
    user_value(RUN, "Dusk", on.then_some((REG_SZ, &v[..])))
}
/// What the switch in the settings of Windows does, for its own parts and for programs.
pub fn set_windows_dark(dark: bool) -> Result<()> {
    use windows::Win32::UI::WindowsAndMessaging::*;
    let v = (!dark as u32).to_le_bytes();
    for n in ["AppsUseLightTheme", "SystemUsesLightTheme"] {
        user_value(r"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize", n, Some((REG_DWORD, &v)))?;
    }
    // SAFETY: the text outlives the call; windows that hang are not waited for.
    unsafe { SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, WPARAM(0), LPARAM(w!("ImmersiveColorSet").as_ptr() as isize), SMTO_ABORTIFHUNG, 200, None) };
    Ok(())
}
/// Dark or light, as chosen in Windows.
pub fn windows_is_dark() -> bool {
    Key::open(HKEY_CURRENT_USER, r"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize").and_then(|k| k.dword("AppsUseLightTheme")) == Some(0)
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn clocks_elsewhere() {
        for c in dusk_core::cities::CITIES {
            let (_, min) = clock_in(c.4).unwrap_or_else(|| panic!("Windows has no zone {}", c.4));
            assert!(min.abs() <= 26 * 60, "{} {min}", c.0);
        }
        let of = |z| clock_in(z).unwrap().1;
        assert_eq!(of("Arabian Standard Time") - of("UTC"), 240);
    }
}
