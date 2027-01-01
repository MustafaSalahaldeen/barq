//! Running programs, what they use, and ending them. `Watch` remembers the last time so that it can say how much now.
use crate::util::*;
use std::collections::HashMap;
use windows::Win32::Foundation::*;
use windows::Win32::System::Diagnostics::ToolHelp::*;
use windows::Win32::System::ProcessStatus::*;
use windows::Win32::System::SystemInformation::*;
use windows::Win32::System::Threading::*;
use windows::core::*;

#[derive(Clone, Debug, Default)]
pub struct Proc {
    pub pid: u32,
    pub parent: u32,
    /// "msedge.exe"
    pub exe: String,
    pub path: String,
    /// "Microsoft Edge"
    pub name: String,
    pub user: String,
    pub threads: u32,
    pub handles: u32,
    /// Percent of the whole processor; `None` where Windows does not let us look.
    pub cpu: Option<f32>,
    pub cpu_time: f64,
    pub mem: u64,
    /// Bytes per second.
    pub disk: f64,
    pub arch: &'static str,
    pub efficiency: bool,
    pub priority: u32,
    pub session: u32,
    pub has_window: bool,
    /// Ending it ends Windows.
    pub critical: bool,
}
#[derive(Clone, Default)]
struct Fixed {
    path: String,
    name: String,
    user: String,
    arch: &'static str,
    born: u64,
    session: u32,
    critical: bool,
}
#[derive(Default)]
pub struct Watch {
    last: HashMap<u32, (u64, u64)>,
    fixed: HashMap<u32, Fixed>,
    names: HashMap<String, String>,
    at: Option<std::time::Instant>,
}

const NEVER: [&str; 12] = [
    "system",
    "registry",
    "smss.exe",
    "csrss.exe",
    "wininit.exe",
    "winlogon.exe",
    "services.exe",
    "lsass.exe",
    "lsaiso.exe",
    "memory compression",
    "[system process]",
    "secure system",
];

impl Watch {
    pub fn read(&mut self) -> Vec<Proc> {
        let now = std::time::Instant::now();
        let dt = self.at.map(|t| now.duration_since(t).as_secs_f64());
        self.at = Some(now);
        let cpus = std::thread::available_parallelism().map_or(1, |n| n.get()) as f64;
        let windows: std::collections::HashSet<u32> =
            crate::wins::all().iter().map(|w| w.pid).collect();
        let mut out = vec![];
        let mut last = HashMap::new();
        // SAFETY: the snapshot is closed by its guard; structs say how large they are.
        unsafe {
            let Some(s) = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
                .ok()
                .and_then(Handle::new)
            else {
                return out;
            };
            let mut e = PROCESSENTRY32W {
                dwSize: size_of::<PROCESSENTRY32W>() as u32,
                ..Default::default()
            };
            let mut ok = Process32FirstW(s.0, &mut e).is_ok();
            while ok {
                let pid = e.th32ProcessID;
                let exe = text(&e.szExeFile);
                let mut p = Proc {
                    pid,
                    parent: e.th32ParentProcessID,
                    threads: e.cntThreads,
                    has_window: windows.contains(&pid),
                    ..Default::default()
                };
                let low = exe.to_lowercase();
                p.critical = pid <= 4 || NEVER.contains(&low.as_str());
                let h = if pid > 4 {
                    OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, false, pid)
                        .ok()
                        .and_then(Handle::new)
                } else {
                    None
                };
                if let Some(h) = &h {
                    self.measure(h.0, &mut p, dt, cpus, &mut last);
                }
                if p.name.is_empty() {
                    p.name = exe.strip_suffix(".exe").unwrap_or(&exe).to_string();
                }
                p.exe = exe;
                if pid != 0 {
                    out.push(p);
                }
                ok = Process32NextW(s.0, &mut e).is_ok();
            }
        }
        self.fixed.retain(|k, _| last.contains_key(k));
        self.last = last;
        out
    }
    unsafe fn measure(
        &mut self,
        h: HANDLE,
        p: &mut Proc,
        dt: Option<f64>,
        cpus: f64,
        last: &mut HashMap<u32, (u64, u64)>,
    ) {
        let ft = crate::session::filetime;
        let (mut c, mut x, mut k, mut u) = (
            FILETIME::default(),
            FILETIME::default(),
            FILETIME::default(),
            FILETIME::default(),
        );
        let mut m = PROCESS_MEMORY_COUNTERS_EX::default();
        let mut io = IO_COUNTERS::default();
        // SAFETY: the handle is open; every struct says how large it is.
        unsafe {
            let _ = GetProcessTimes(h, &mut c, &mut x, &mut k, &mut u);
            let _ = GetProcessMemoryInfo(
                h,
                &mut m as *mut _ as _,
                size_of::<PROCESS_MEMORY_COUNTERS_EX>() as u32,
            );
            let _ = GetProcessIoCounters(h, &mut io);
            let _ = GetProcessHandleCount(h, &mut p.handles);
            p.priority = GetPriorityClass(h);
            let mut t = PROCESS_POWER_THROTTLING_STATE {
                Version: PROCESS_POWER_THROTTLING_CURRENT_VERSION,
                ..Default::default()
            };
            if GetProcessInformation(
                h,
                ProcessPowerThrottling,
                &mut t as *mut _ as _,
                size_of_val(&t) as u32,
            )
            .is_ok()
            {
                p.efficiency = t.StateMask & PROCESS_POWER_THROTTLING_EXECUTION_SPEED != 0;
            }
            let (busy, bytes, born) = (
                ft(k) + ft(u),
                io.ReadTransferCount + io.WriteTransferCount,
                ft(c),
            );
            p.cpu_time = busy as f64 / 1e7;
            p.mem = m.WorkingSetSize as u64;
            if self.fixed.get(&p.pid).is_none_or(|f| f.born != born) {
                let mut f = Fixed {
                    born,
                    user: crate::session::owner_of(h).unwrap_or_default(),
                    arch: arch(h),
                    ..Default::default()
                };
                let _ = windows::Win32::System::RemoteDesktop::ProcessIdToSessionId(
                    p.pid,
                    &mut f.session,
                );
                let mut b = BOOL(0);
                f.critical = IsProcessCritical(h, &mut b).is_ok() && b.as_bool();
                let (mut w, mut n) = ([0u16; 1024], 1024);
                if QueryFullProcessImageNameW(h, PROCESS_NAME_WIN32, PWSTR(w.as_mut_ptr()), &mut n)
                    .is_ok()
                {
                    f.path = text(&w);
                    f.name = self
                        .names
                        .entry(f.path.clone())
                        .or_insert_with_key(|k| crate::apps::program_name(k))
                        .clone();
                }
                self.fixed.insert(p.pid, f);
                self.last.remove(&p.pid);
            }
            if let (Some(dt), Some((a, b))) = (dt.filter(|d| *d > 0.05), self.last.get(&p.pid)) {
                p.cpu = Some(
                    (busy.saturating_sub(*a) as f64 / 1e5 / dt / cpus).clamp(0.0, 100.0) as f32,
                );
                p.disk = bytes.saturating_sub(*b) as f64 / dt;
            }
            last.insert(p.pid, (busy, bytes));
        }
        let f = &self.fixed[&p.pid];
        (p.path, p.name, p.user, p.arch, p.session) = (
            f.path.clone(),
            f.name.clone(),
            f.user.clone(),
            f.arch,
            f.session,
        );
        p.critical |= f.critical;
    }
}
fn arch(h: HANDLE) -> &'static str {
    let (mut p, mut n) = (IMAGE_FILE_MACHINE::default(), IMAGE_FILE_MACHINE::default());
    // SAFETY: plain numbers.
    unsafe {
        if IsWow64Process2(h, &mut p, Some(&mut n)).is_err() {
            return "";
        }
    }
    match if p == IMAGE_FILE_MACHINE_UNKNOWN {
        n
    } else {
        p
    } {
        IMAGE_FILE_MACHINE_AMD64 => "x64",
        IMAGE_FILE_MACHINE_I386 => "x86",
        IMAGE_FILE_MACHINE_ARM64 => "ARM64",
        _ => "",
    }
}
/// The newest first, so that children end before their parents.
pub fn tree(all: &[Proc], root: u32) -> Vec<u32> {
    let mut v = vec![root];
    let mut i = 0;
    while i < v.len() {
        v.extend(
            all.iter()
                .filter(|p| p.parent == v[i] && p.pid != p.parent && !v.contains(&p.pid))
                .map(|p| p.pid)
                .collect::<Vec<_>>(),
        );
        i += 1;
    }
    v.reverse();
    v
}
/// Ends it at once. What Windows needs is refused here as well, whoever asks.
pub fn end(p: &Proc) -> std::result::Result<(), String> {
    if p.critical {
        return Err(format!("{} is part of Windows and cannot be ended", p.exe));
    }
    // SAFETY: the handle is closed by its guard.
    unsafe {
        let h = OpenProcess(PROCESS_TERMINATE, false, p.pid).map_err(|e| e.message())?;
        let h = Handle(h);
        TerminateProcess(h.0, 1).map_err(|e| e.message())
    }
}
/// Slower clock and lower priority, as the leaf in Task Manager.
pub fn set_efficiency(pid: u32, on: bool) -> std::result::Result<(), String> {
    let e = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    let t = PROCESS_POWER_THROTTLING_STATE {
        Version: PROCESS_POWER_THROTTLING_CURRENT_VERSION,
        ControlMask: if on { e } else { 0 },
        StateMask: if on { e } else { 0 },
    };
    // SAFETY: the handle is closed by its guard.
    unsafe {
        let h = Handle(OpenProcess(PROCESS_SET_INFORMATION, false, pid).map_err(|e| e.message())?);
        SetPriorityClass(
            h.0,
            if on {
                IDLE_PRIORITY_CLASS
            } else {
                NORMAL_PRIORITY_CLASS
            },
        )
        .map_err(|e| e.message())?;
        SetProcessInformation(
            h.0,
            ProcessPowerThrottling,
            &t as *const _ as _,
            size_of_val(&t) as u32,
        )
        .map_err(|e| e.message())
    }
}
pub fn set_priority(pid: u32, class: PROCESS_CREATION_FLAGS) -> std::result::Result<(), String> {
    // SAFETY: the handle is closed by its guard.
    unsafe {
        let h = Handle(OpenProcess(PROCESS_SET_INFORMATION, false, pid).map_err(|e| e.message())?);
        SetPriorityClass(h.0, class).map_err(|e| e.message())
    }
}
pub fn priority_name(c: u32) -> &'static str {
    match PROCESS_CREATION_FLAGS(c) {
        IDLE_PRIORITY_CLASS => "Low",
        BELOW_NORMAL_PRIORITY_CLASS => "Below normal",
        NORMAL_PRIORITY_CLASS => "Normal",
        ABOVE_NORMAL_PRIORITY_CLASS => "Above normal",
        HIGH_PRIORITY_CLASS => "High",
        REALTIME_PRIORITY_CLASS => "Realtime",
        _ => "—",
    }
}
