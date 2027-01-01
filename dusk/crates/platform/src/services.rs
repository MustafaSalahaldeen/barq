//! Services, what starts with Windows, installed programs.
use crate::util::*;
use windows::Win32::System::Registry::*;
use windows::Win32::System::Services::*;
use windows::Win32::UI::Shell::*;
use windows::core::*;

#[derive(Clone, Debug, Default)]
pub struct Service {
    pub name: String,
    pub title: String,
    pub pid: u32,
    pub state: u32,
    pub group: String,
    pub start: &'static str,
}
impl Service {
    pub fn running(&self) -> bool {
        self.state == SERVICE_RUNNING.0
    }
    pub fn state_name(&self) -> &'static str {
        match SERVICE_STATUS_CURRENT_STATE(self.state) {
            SERVICE_RUNNING => "Running",
            SERVICE_STOPPED => "Stopped",
            SERVICE_START_PENDING => "Starting",
            SERVICE_STOP_PENDING => "Stopping",
            SERVICE_PAUSED => "Paused",
            _ => "Pending",
        }
    }
}
struct Sc(SC_HANDLE);
impl Drop for Sc {
    fn drop(&mut self) {
        // SAFETY: opened by us.
        unsafe {
            let _ = CloseServiceHandle(self.0);
        }
    }
}
pub fn services() -> Vec<Service> {
    // SAFETY: buffers are aligned and as long as told; strings in them are read before they go.
    unsafe {
        let Ok(m) = OpenSCManagerW(
            None,
            None,
            SC_MANAGER_ENUMERATE_SERVICE | SC_MANAGER_CONNECT,
        )
        .map(Sc) else {
            return vec![];
        };
        let (mut need, mut n) = (0, 0);
        let _ = EnumServicesStatusExW(
            m.0,
            SC_ENUM_PROCESS_INFO,
            SERVICE_WIN32,
            SERVICE_STATE_ALL,
            None,
            &mut need,
            &mut n,
            None,
            None,
        );
        let mut b = vec![0u64; need as usize / 8 + 512];
        let bytes = std::slice::from_raw_parts_mut(b.as_mut_ptr() as *mut u8, b.len() * 8);
        if EnumServicesStatusExW(
            m.0,
            SC_ENUM_PROCESS_INFO,
            SERVICE_WIN32,
            SERVICE_STATE_ALL,
            Some(bytes),
            &mut need,
            &mut n,
            None,
            None,
        )
        .is_err()
        {
            return vec![];
        }
        let mut v: Vec<Service> = std::slice::from_raw_parts(
            b.as_ptr() as *const ENUM_SERVICE_STATUS_PROCESSW,
            n as usize,
        )
        .iter()
        .map(|e| {
            let mut s = Service {
                name: e.lpServiceName.to_string().unwrap_or_default(),
                title: e.lpDisplayName.to_string().unwrap_or_default(),
                pid: e.ServiceStatusProcess.dwProcessId,
                state: e.ServiceStatusProcess.dwCurrentState.0,
                ..Default::default()
            };
            if let Ok(h) =
                OpenServiceW(m.0, PCWSTR(e.lpServiceName.0), SERVICE_QUERY_CONFIG).map(Sc)
            {
                let mut c = vec![0u64; 1024];
                let p = c.as_mut_ptr() as *mut QUERY_SERVICE_CONFIGW;
                if QueryServiceConfigW(h.0, Some(p), 8192, &mut need).is_ok() {
                    let who = (*p).lpServiceStartName.to_string().unwrap_or_default();
                    s.group = who.rsplit('\\').next().unwrap_or("").to_string();
                    s.start = match (*p).dwStartType {
                        SERVICE_AUTO_START => "Automatic",
                        SERVICE_DEMAND_START => "Manual",
                        SERVICE_DISABLED => "Disabled",
                        _ => "Boot",
                    };
                }
            }
            s
        })
        .collect();
        v.sort_by_key(|s| s.name.to_lowercase());
        v
    }
}
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Do {
    Start,
    Stop,
    Restart,
}
/// Waits for the service, so not on the UI thread. Without the rights for it, `elevate` is the way.
pub fn control(name: &str, what: Do) -> Result<()> {
    // SAFETY: handles are closed by their guards.
    unsafe {
        let m = Sc(OpenSCManagerW(None, None, SC_MANAGER_CONNECT)?);
        let s = Sc(OpenServiceW(
            m.0,
            &hs(name),
            SERVICE_START | SERVICE_STOP | SERVICE_QUERY_STATUS,
        )?);
        if what != Do::Start {
            let mut st = SERVICE_STATUS::default();
            ControlService(s.0, SERVICE_CONTROL_STOP, &mut st)?;
            for _ in 0..60 {
                QueryServiceStatus(s.0, &mut st)?;
                if st.dwCurrentState == SERVICE_STOPPED {
                    break;
                }
                std::thread::sleep(std::time::Duration::from_millis(250));
            }
        }
        if what != Do::Stop {
            StartServiceW(s.0, None)?;
        }
        Ok(())
    }
}
/// The same through `sc.exe` with administrator rights; Windows asks the user.
pub fn control_elevated(name: &str, what: Do) -> bool {
    if !name
        .chars()
        .all(|c| c.is_alphanumeric() || "_-. $".contains(c))
    {
        return false; // it goes onto a command line
    }
    let a = match what {
        Do::Start => format!("/c sc start \"{name}\""),
        Do::Stop => format!("/c sc stop \"{name}\""),
        Do::Restart => format!("/c net stop \"{name}\" /y & net start \"{name}\""),
    };
    crate::apps::open_with("cmd.exe", &a, "runas")
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Startup {
    pub name: String,
    pub command: String,
    pub publisher: String,
    pub on: bool,
    /// For everybody on this PC: changing it needs administrator rights.
    pub machine: bool,
    /// Under which key of StartupApproved Windows keeps whether it is on.
    approved: &'static str,
    value: String,
}
const APPROVED: &str = r"Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\";
pub fn startups() -> Vec<Startup> {
    let mut v = vec![];
    let is_on = |root, sub: &str, name: &str| {
        Key::open(root, &format!("{APPROVED}{sub}"))
            .and_then(|k| k.bytes(name))
            .is_none_or(|b| b.first().is_none_or(|x| x & 1 == 0))
    };
    for (root, path, sub) in [
        (
            HKEY_CURRENT_USER,
            r"Software\Microsoft\Windows\CurrentVersion\Run",
            "Run",
        ),
        (
            HKEY_LOCAL_MACHINE,
            r"Software\Microsoft\Windows\CurrentVersion\Run",
            "Run",
        ),
        (
            HKEY_LOCAL_MACHINE,
            r"Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Run",
            "Run32",
        ),
    ] {
        let Some(k) = Key::open(root, path) else {
            continue;
        };
        for value in k.values().into_iter().filter(|n| !n.is_empty()) {
            let command = k.str(&value).unwrap_or_default();
            v.push(Startup {
                on: is_on(root, sub, &value),
                machine: root == HKEY_LOCAL_MACHINE,
                approved: sub,
                command,
                name: value.clone(),
                value,
                ..Default::default()
            });
        }
    }
    for (f, root) in [
        (&FOLDERID_Startup, HKEY_CURRENT_USER),
        (&FOLDERID_CommonStartup, HKEY_LOCAL_MACHINE),
    ] {
        for e in folder(f)
            .and_then(|d| std::fs::read_dir(d).ok())
            .into_iter()
            .flatten()
            .flatten()
        {
            let value = e.file_name().to_string_lossy().into_owned();
            if value.eq_ignore_ascii_case("desktop.ini") {
                continue;
            }
            let p = e.path();
            v.push(Startup {
                on: is_on(root, "StartupFolder", &value),
                machine: root == HKEY_LOCAL_MACHINE,
                approved: "StartupFolder",
                name: p.file_stem().unwrap_or_default().to_string_lossy().into(),
                command: crate::apps::resolve_link(&p.to_string_lossy())
                    .unwrap_or_else(|| p.to_string_lossy().into()),
                value,
                ..Default::default()
            });
        }
    }
    for s in &mut v {
        s.publisher = exe_of(&s.command)
            .map(|p| version_text(&p, "CompanyName"))
            .unwrap_or_default();
    }
    v
}
/// The program in a command line, with or without quotes.
pub fn exe_of(c: &str) -> Option<String> {
    let c = c.trim();
    if let Some(r) = c.strip_prefix('"') {
        return r.split('"').next().map(String::from);
    }
    let low = c.to_lowercase();
    low.find(".exe")
        .and_then(|i| c.get(..i + 4))
        .map(String::from)
}
fn version_text(path: &str, what: &str) -> String {
    use windows::Win32::Storage::FileSystem::*;
    let p = hs(path);
    // SAFETY: as in apps::program_name.
    unsafe {
        let n = GetFileVersionInfoSizeW(&p, None);
        let mut b = vec![0u8; n as usize];
        let (mut q, mut l) = (std::ptr::null_mut(), 0);
        if n == 0
            || GetFileVersionInfoW(&p, None, n, b.as_mut_ptr() as _).is_err()
            || !VerQueryValueW(
                b.as_ptr() as _,
                w!("\\VarFileInfo\\Translation"),
                &mut q,
                &mut l,
            )
            .as_bool()
            || l < 4
        {
            return String::new();
        }
        let t = *(q as *const [u16; 2]);
        let k = hs(&format!(
            "\\StringFileInfo\\{:04x}{:04x}\\{what}",
            t[0], t[1]
        ));
        if VerQueryValueW(b.as_ptr() as _, &k, &mut q, &mut l).as_bool() {
            text(std::slice::from_raw_parts(q as *const u16, l as usize))
        } else {
            String::new()
        }
    }
}
/// In the same way as Task Manager, so that both always agree. The entry itself is never touched.
pub fn set_startup(s: &Startup, on: bool) -> Result<()> {
    let mut b = [0u8; 12];
    b[0] = if on { 2 } else { 3 };
    if s.machine {
        // SAFETY: fails with "access denied" unless we are an administrator, and that is told.
        return unsafe {
            RegSetKeyValueW(
                HKEY_LOCAL_MACHINE,
                &hs(&format!("{APPROVED}{}", s.approved)),
                &hs(&s.value),
                REG_BINARY.0,
                Some(b.as_ptr() as _),
                12,
            )
            .ok()
        };
    }
    user_value(
        &format!("{APPROVED}{}", s.approved),
        &s.value,
        Some((REG_BINARY, &b)),
    )
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Program {
    pub name: String,
    pub version: String,
    pub publisher: String,
    pub size: u64,
    /// "20261208"
    pub date: String,
    pub dir: String,
    pub icon: String,
    pub uninstall: String,
    pub modify: String,
}
pub fn programs() -> Vec<Program> {
    let mut v: Vec<Program> = vec![];
    for (root, path) in [
        (
            HKEY_LOCAL_MACHINE,
            r"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall",
        ),
        (
            HKEY_LOCAL_MACHINE,
            r"SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall",
        ),
        (
            HKEY_CURRENT_USER,
            r"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall",
        ),
    ] {
        let Some(k) = Key::open(root, path) else {
            continue;
        };
        for c in k.children() {
            let Some(a) = Key::open(root, &format!("{path}\\{c}")) else {
                continue;
            };
            let g = |n: &str| a.str(n).unwrap_or_default();
            let name = g("DisplayName");
            if name.is_empty()
                || a.dword("SystemComponent") == Some(1)
                || a.str("ParentKeyName").is_some()
            {
                continue;
            }
            v.push(Program {
                name,
                version: g("DisplayVersion"),
                publisher: g("Publisher"),
                size: a.dword("EstimatedSize").unwrap_or(0) as u64 * 1024,
                date: g("InstallDate"),
                dir: g("InstallLocation"),
                icon: g("DisplayIcon")
                    .trim_matches('"')
                    .split(',')
                    .next()
                    .unwrap_or("")
                    .into(),
                uninstall: g("UninstallString"),
                modify: g("ModifyPath"),
            });
        }
    }
    v.sort_by(|a, b| dusk_core::files::natural(&a.name, &b.name));
    v.dedup_by(|a, b| a.name == b.name && a.version == b.version);
    v
}
/// Starts the uninstaller (or the setup) that the program brought along.
pub fn run_command(c: &str) -> bool {
    let Some(exe) = exe_of(c) else { return false };
    let args = c
        .trim()
        .trim_start_matches('"')
        .get(exe.len()..)
        .unwrap_or("")
        .trim_start_matches('"')
        .trim();
    crate::apps::open_with(&exe, args, "")
}
