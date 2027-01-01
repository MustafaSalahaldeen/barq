//! Which program has the camera or the microphone open. Windows writes it down for its own privacy page; here it is
//! only read.
use crate::util::*;
use windows::Win32::System::Diagnostics::ToolHelp::*;
use windows::Win32::System::Registry::*;

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Use {
    pub camera: bool,
    /// Path of the program, or the name of its package.
    pub who: String,
}
const STORE: &str = r"Software\Microsoft\Windows\CurrentVersion\CapabilityAccessManager\ConsentStore";

fn runs(file: &str) -> bool {
    // SAFETY: the handle is closed by its guard, the struct knows its size.
    unsafe {
        let Some(s) = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0).ok().and_then(Handle::new) else { return true };
        let mut p = PROCESSENTRY32W { dwSize: size_of::<PROCESSENTRY32W>() as u32, ..Default::default() };
        let mut ok = Process32FirstW(s.0, &mut p).is_ok();
        while ok {
            if text(&p.szExeFile).eq_ignore_ascii_case(file) {
                return true;
            }
            ok = Process32NextW(s.0, &mut p).is_ok();
        }
        false
    }
}
pub fn now() -> Vec<Use> {
    let mut v = vec![];
    // "Still in use" also stays there after a crash or when the power failed.
    let boot = now_filetime().saturating_sub(crate::session::uptime() * 10_000_000);
    for (camera, what) in [(true, "webcam"), (false, "microphone")] {
        for (sub, files) in [("", false), (r"\NonPackaged", true)] {
            let at = format!(r"{STORE}\{what}{sub}");
            let Some(k) = Key::open(HKEY_CURRENT_USER, &at) else { continue };
            for n in k.children().into_iter().filter(|n| n != "NonPackaged") {
                let Some(u) = Key::open(HKEY_CURRENT_USER, &format!(r"{at}\{n}")) else { continue };
                if u.qword("LastUsedTimeStop") != Some(0) || u.qword("LastUsedTimeStart").is_none_or(|t| t < boot) {
                    continue;
                }
                // "C:#Program Files#x.exe"
                let who = if files { n.replace('#', "\\") } else { n };
                if !files || runs(who.rsplit('\\').next().unwrap_or("")) {
                    v.push(Use { camera, who });
                }
            }
        }
    }
    v
}
fn now_filetime() -> u64 {
    // SAFETY: returns by value.
    crate::session::filetime(unsafe { windows::Win32::System::SystemInformation::GetSystemTimeAsFileTime() })
}

#[cfg(test)]
mod tests {
    #[test]
    fn only_programs_that_run() {
        assert!(super::runs(std::env::current_exe().unwrap().file_name().unwrap().to_str().unwrap()));
        assert!(!super::runs("no such program.exe"));
        super::now();
    }
}
