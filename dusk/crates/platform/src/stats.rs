//! How busy the PC is. `Meter` lives on the thread that measures; it only exists while somebody looks.
use crate::util::*;
use windows::Win32::Foundation::*;
use windows::Win32::NetworkManagement::IpHelper::*;
use windows::Win32::Storage::FileSystem::*;
use windows::Win32::System::Performance::*;
use windows::Win32::System::ProcessStatus::*;
use windows::Win32::System::SystemInformation::*;
use windows::Win32::System::Threading::*;

#[derive(Clone, Debug, Default)]
pub struct Stats {
    /// Percent.
    pub cpu: f32,
    pub cores: Vec<f32>,
    pub mhz: Option<f32>,
    pub mem_used: u64,
    pub mem_total: u64,
    pub commit: u64,
    pub commit_limit: u64,
    pub cached: u64,
    pub paged: u64,
    pub nonpaged: u64,
    pub processes: u32,
    pub threads: u32,
    pub handles: u32,
    pub disk: Option<f32>,
    pub disk_read: f64,
    pub disk_write: f64,
    /// Seconds an access takes.
    pub disk_wait: Option<f64>,
    pub down: f64,
    pub up: f64,
    /// 3D, as Task Manager shows it.
    pub gpu: Option<f32>,
    pub gpu_copy: f32,
    pub gpu_encode: f32,
    pub gpu_decode: f32,
    pub gpu_mem: Option<u64>,
    /// By process id, percent.
    pub gpu_by: Vec<(u32, f32)>,
    pub nv: Option<Nvidia>,
}
#[derive(Clone, Copy, Debug, Default)]
pub struct Nvidia {
    pub temp: Option<u32>,
    pub watt: Option<f32>,
    pub watt_limit: Option<f32>,
    pub mhz: Option<u32>,
    pub mem_mhz: Option<u32>,
    pub used: u64,
    pub total: u64,
    pub fan: Option<u32>,
}

struct Pdh {
    q: PDH_HQUERY,
    c: Vec<Option<PDH_HCOUNTER>>,
}
impl Pdh {
    fn new(paths: &[&str]) -> Option<Pdh> {
        let mut q = PDH_HQUERY::default();
        // SAFETY: closed in drop. English names work in every language.
        unsafe {
            if PdhOpenQueryW(None, 0, &mut q) != 0 {
                return None;
            }
            let c = paths
                .iter()
                .map(|p| {
                    let mut h = PDH_HCOUNTER::default();
                    (PdhAddEnglishCounterW(q, &hs(p), 0, &mut h) == 0).then_some(h)
                })
                .collect();
            PdhCollectQueryData(q);
            Some(Pdh { q, c })
        }
    }
    fn collect(&self) {
        // SAFETY: open.
        unsafe { PdhCollectQueryData(self.q) };
    }
    fn one(&self, i: usize) -> Option<f64> {
        let mut v = PDH_FMT_COUNTERVALUE::default();
        // SAFETY: asked for a double, so a double is read.
        unsafe {
            (PdhGetFormattedCounterValue(self.c[i]?, PDH_FMT_DOUBLE, None, &mut v) == 0
                && v.CStatus == 0)
                .then(|| v.Anonymous.doubleValue)
        }
    }
    /// Of a counter with a star: every instance with its name.
    fn all(&self, i: usize) -> Vec<(String, f64)> {
        let Some(c) = self.c[i] else { return vec![] };
        let (mut len, mut n) = (0, 0);
        // SAFETY: the buffer is aligned for the items, which point to names further back in it.
        unsafe {
            PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &mut len, &mut n, None);
            if len == 0 {
                return vec![];
            }
            let mut b = vec![0u64; len as usize / 8 + 1];
            let p = b.as_mut_ptr() as *mut PDH_FMT_COUNTERVALUE_ITEM_W;
            if PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &mut len, &mut n, Some(p)) != 0 {
                return vec![];
            }
            std::slice::from_raw_parts(p, n as usize)
                .iter()
                .filter(|x| x.FmtValue.CStatus == 0)
                .map(|x| {
                    (
                        x.szName.to_string().unwrap_or_default(),
                        x.FmtValue.Anonymous.doubleValue,
                    )
                })
                .collect()
        }
    }
}
impl Drop for Pdh {
    fn drop(&mut self) {
        // SAFETY: opened by us.
        unsafe { PdhCloseQuery(self.q) };
    }
}

pub struct Meter {
    times: (u64, u64),
    net: Option<(u64, u64, std::time::Instant)>,
    pdh: Option<Pdh>,
    nv: Option<nvml::Nvml>,
    base_mhz: f32,
}
impl Meter {
    /// `deep`: also disk, graphics, and single cores, which cost a little more.
    pub fn new(deep: bool) -> Meter {
        let paths = [
            r"\PhysicalDisk(_Total)\% Idle Time",
            r"\PhysicalDisk(_Total)\Disk Read Bytes/sec",
            r"\PhysicalDisk(_Total)\Disk Write Bytes/sec",
            r"\PhysicalDisk(_Total)\Avg. Disk sec/Transfer",
            r"\GPU Engine(*)\Utilization Percentage",
            r"\GPU Adapter Memory(*)\Dedicated Usage",
            r"\Processor Information(*)\% Processor Time",
            r"\Processor Information(_Total)\% Processor Performance",
        ];
        Meter {
            times: cpu_times(),
            net: None,
            pdh: if deep { Pdh::new(&paths) } else { None },
            nv: if deep { nvml::Nvml::load() } else { None },
            base_mhz: crate::hardware::cpu_mhz().unwrap_or(0) as f32,
        }
    }
    pub fn read(&mut self) -> Stats {
        let mut s = Stats::default();
        let (idle, all) = cpu_times();
        let (di, da) = (
            idle.saturating_sub(self.times.0),
            all.saturating_sub(self.times.1),
        );
        s.cpu = if da > 0 {
            (100.0 * (1.0 - di as f64 / da as f64)).clamp(0.0, 100.0) as f32
        } else {
            0.0
        };
        self.times = (idle, all);
        let mut m = MEMORYSTATUSEX {
            dwLength: size_of::<MEMORYSTATUSEX>() as u32,
            ..Default::default()
        };
        let mut p = PERFORMANCE_INFORMATION::default();
        // SAFETY: both structs say how large they are.
        unsafe {
            let _ = GlobalMemoryStatusEx(&mut m);
            let _ = GetPerformanceInfo(&mut p, size_of::<PERFORMANCE_INFORMATION>() as u32);
        }
        let page = p.PageSize as u64;
        s.mem_total = m.ullTotalPhys;
        s.mem_used = m.ullTotalPhys.saturating_sub(m.ullAvailPhys);
        (s.commit, s.commit_limit) = (p.CommitTotal as u64 * page, p.CommitLimit as u64 * page);
        (s.cached, s.paged, s.nonpaged) = (
            p.SystemCache as u64 * page,
            p.KernelPaged as u64 * page,
            p.KernelNonpaged as u64 * page,
        );
        (s.processes, s.threads, s.handles) = (p.ProcessCount, p.ThreadCount, p.HandleCount);
        let now = std::time::Instant::now();
        let (down, up) = net_bytes();
        if let Some((a, b, t)) = self.net {
            let dt = now.duration_since(t).as_secs_f64().max(0.05);
            s.down = down.saturating_sub(a) as f64 / dt;
            s.up = up.saturating_sub(b) as f64 / dt;
        }
        self.net = Some((down, up, now));
        if let Some(q) = &self.pdh {
            q.collect();
            s.disk = q.one(0).map(|v| (100.0 - v).clamp(0.0, 100.0) as f32);
            s.disk_read = q.one(1).unwrap_or(0.0);
            s.disk_write = q.one(2).unwrap_or(0.0);
            s.disk_wait = q.one(3);
            gpu(&q.all(4), &mut s);
            let mem = q.all(5);
            s.gpu_mem = mem.iter().map(|x| x.1 as u64).max();
            let mut c: Vec<(u32, u32, f32)> = q
                .all(6)
                .iter()
                .filter_map(|(n, v)| {
                    n.split_once(',')
                        .and_then(|(a, b)| Some((a.parse().ok()?, b.parse().ok()?, *v as f32)))
                })
                .collect();
            c.sort_by_key(|x| (x.0, x.1));
            s.cores = c.into_iter().map(|x| x.2.clamp(0.0, 100.0)).collect();
            s.mhz = q
                .one(7)
                .map(|v| v as f32 / 100.0 * self.base_mhz)
                .filter(|v| *v > 1.0);
        }
        s.nv = self.nv.as_ref().map(|n| n.read());
        s
    }
}
// "pid_1234_luid_0x0_0x1_phys_0_eng_3_engtype_3D": one engine is as busy as all programs on it together.
fn gpu(v: &[(String, f64)], s: &mut Stats) {
    use std::collections::HashMap;
    let (mut engines, mut by): (HashMap<&str, f64>, HashMap<u32, f64>) = Default::default();
    for (n, x) in v {
        let Some((pid, rest)) = n.strip_prefix("pid_").and_then(|r| r.split_once('_')) else {
            continue;
        };
        *engines.entry(rest).or_default() += x;
        if let Ok(p) = pid.parse() {
            let e = by.entry(p).or_default();
            *e = e.max(*x);
        }
    }
    let most = |t: &str| {
        engines
            .iter()
            .filter(|(k, _)| k.ends_with(t))
            .map(|(_, v)| *v)
            .fold(0.0, f64::max)
            .min(100.0) as f32
    };
    if !v.is_empty() {
        s.gpu = Some(most("engtype_3D"));
        (s.gpu_copy, s.gpu_encode, s.gpu_decode) = (
            most("engtype_Copy"),
            most("engtype_VideoEncode"),
            most("engtype_VideoDecode"),
        );
    }
    s.gpu_by = by
        .into_iter()
        .filter(|x| x.1 > 0.0)
        .map(|(p, v)| (p, v.min(100.0) as f32))
        .collect();
}
fn cpu_times() -> (u64, u64) {
    let (mut i, mut k, mut u) = (
        FILETIME::default(),
        FILETIME::default(),
        FILETIME::default(),
    );
    // SAFETY: plain structs. The time of the kernel has the idle time in it.
    unsafe {
        let _ = GetSystemTimes(Some(&mut i), Some(&mut k), Some(&mut u));
    }
    let f = crate::session::filetime;
    (f(i), f(k) + f(u))
}
/// Received and sent since the PC was started, over adapters that are real.
fn net_bytes() -> (u64, u64) {
    // SAFETY: the table is freed again.
    unsafe {
        let mut t = std::ptr::null_mut();
        if GetIfTable2(&mut t).is_err() || t.is_null() {
            return (0, 0);
        }
        let v = std::slice::from_raw_parts((*t).Table.as_ptr(), (*t).NumEntries as usize);
        let real = |r: &&MIB_IF_ROW2| {
            r.InterfaceAndOperStatusFlags._bitfield & 1 != 0
                || (r.Type == IF_TYPE_ETHERNET_CSMACD
                    && r.PhysicalAddressLength > 0
                    && r.InterfaceAndOperStatusFlags._bitfield & 2 == 0)
        };
        let o = v.iter().filter(real).fold((0u64, 0u64), |a, r| {
            (a.0.wrapping_add(r.InOctets), a.1.wrapping_add(r.OutOctets))
        });
        FreeMibTable(t as _);
        o
    }
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Drive {
    /// "C:"
    pub letter: String,
    pub label: String,
    pub system: String,
    pub free: u64,
    pub total: u64,
    pub kind: DriveKind,
}
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum DriveKind {
    #[default]
    Fixed,
    Removable,
    Network,
    Disc,
}
impl Drive {
    pub fn title(&self) -> String {
        if self.label.is_empty() {
            format!(
                "{} ({})",
                if self.letter == "C:" {
                    "Windows"
                } else {
                    "Local disk"
                },
                self.letter
            )
        } else {
            format!("{} ({})", self.label, self.letter)
        }
    }
    pub fn used(&self) -> f32 {
        if self.total == 0 {
            0.0
        } else {
            1.0 - self.free as f32 / self.total as f32
        }
    }
}
/// A drive on the network can take seconds to answer: not on the UI thread.
pub fn drives() -> Vec<Drive> {
    // SAFETY: buffers know their length.
    unsafe {
        let mask = GetLogicalDrives();
        (0..26u8)
            .filter(|i| mask >> i & 1 == 1)
            .filter_map(|i| {
                let letter = format!("{}:", (b'A' + i) as char);
                let root = hs(&format!("{letter}\\"));
                let kind = match GetDriveTypeW(&root) {
                    2 => DriveKind::Removable,
                    3 | 6 => DriveKind::Fixed,
                    4 => DriveKind::Network,
                    5 => DriveKind::Disc,
                    _ => return None,
                };
                let (mut l, mut f) = ([0u16; 64], [0u16; 32]);
                let _ = GetVolumeInformationW(&root, Some(&mut l), None, None, None, Some(&mut f));
                let (mut free, mut total) = (0, 0);
                let _ = GetDiskFreeSpaceExW(&root, Some(&mut free), Some(&mut total), None);
                (total > 0).then(|| Drive {
                    letter,
                    label: text(&l),
                    system: text(&f),
                    free,
                    total,
                    kind,
                })
            })
            .collect()
    }
}
/// What a program of ours uses: private bytes and the seconds of processor time so far.
pub fn own_cost() -> (u64, f64) {
    let mut m = PROCESS_MEMORY_COUNTERS_EX::default();
    let (mut a, mut b, mut k, mut u) = (
        FILETIME::default(),
        FILETIME::default(),
        FILETIME::default(),
        FILETIME::default(),
    );
    // SAFETY: the larger struct is told by its size.
    unsafe {
        let _ = GetProcessMemoryInfo(
            GetCurrentProcess(),
            &mut m as *mut _ as _,
            size_of::<PROCESS_MEMORY_COUNTERS_EX>() as u32,
        );
        let _ = GetProcessTimes(GetCurrentProcess(), &mut a, &mut b, &mut k, &mut u);
    }
    let f = crate::session::filetime;
    (m.PrivateUsage as u64, (f(k) + f(u)) as f64 / 1e7)
}

/// NVIDIA's own library, which comes with its driver. Without it there is nothing to read.
mod nvml {
    use super::Nvidia;
    use std::ffi::c_void;
    use windows::Win32::Foundation::*;
    use windows::Win32::System::LibraryLoader::*;
    use windows::core::*;
    type Dev = *mut c_void;
    type Get = unsafe extern "C" fn(Dev, *mut u32) -> i32;
    type Get2 = unsafe extern "C" fn(Dev, u32, *mut u32) -> i32;
    pub struct Nvml {
        lib: HMODULE,
        dev: Dev,
    }
    impl Nvml {
        fn f(&self, name: &str) -> Option<unsafe extern "system" fn() -> isize> {
            let n = std::ffi::CString::new(name).ok()?;
            // SAFETY: the library stays loaded as long as self.
            unsafe { GetProcAddress(self.lib, PCSTR(n.as_ptr() as _)) }
        }
        pub fn load() -> Option<Nvml> {
            // SAFETY: only from System32, where the driver puts it; types as in nvml.h.
            unsafe {
                let lib =
                    LoadLibraryExW(w!("nvml.dll"), None, LOAD_LIBRARY_SEARCH_SYSTEM32).ok()?;
                let mut n = Nvml {
                    lib,
                    dev: std::ptr::null_mut(),
                };
                let init: unsafe extern "C" fn() -> i32 = std::mem::transmute(n.f("nvmlInit_v2")?);
                let dev: unsafe extern "C" fn(u32, *mut Dev) -> i32 =
                    std::mem::transmute(n.f("nvmlDeviceGetHandleByIndex_v2")?);
                (init() == 0 && dev(0, &mut n.dev) == 0).then_some(n)
            }
        }
        fn get(&self, name: &str) -> Option<u32> {
            let mut v = 0;
            // SAFETY: all of these have the same shape.
            unsafe {
                (std::mem::transmute::<_, Get>(self.f(name)?)(self.dev, &mut v) == 0).then_some(v)
            }
        }
        fn get2(&self, name: &str, what: u32) -> Option<u32> {
            let mut v = 0;
            // SAFETY: all of these have the same shape.
            unsafe {
                (std::mem::transmute::<_, Get2>(self.f(name)?)(self.dev, what, &mut v) == 0)
                    .then_some(v)
            }
        }
        pub fn read(&self) -> Nvidia {
            let mut m = [0u64; 3]; // total, free, used
            if let Some(f) = self.f("nvmlDeviceGetMemoryInfo") {
                // SAFETY: the struct is three numbers of 64 bits.
                unsafe {
                    std::mem::transmute::<_, unsafe extern "C" fn(Dev, *mut u64) -> i32>(f)(
                        self.dev,
                        m.as_mut_ptr(),
                    )
                };
            }
            Nvidia {
                temp: self.get2("nvmlDeviceGetTemperature", 0),
                watt: self
                    .get("nvmlDeviceGetPowerUsage")
                    .map(|v| v as f32 / 1000.0),
                watt_limit: self
                    .get("nvmlDeviceGetEnforcedPowerLimit")
                    .map(|v| v as f32 / 1000.0),
                mhz: self.get2("nvmlDeviceGetClockInfo", 0),
                mem_mhz: self.get2("nvmlDeviceGetClockInfo", 2),
                used: m[2],
                total: m[0],
                fan: self.get("nvmlDeviceGetFanSpeed"),
            }
        }
    }
    impl Drop for Nvml {
        fn drop(&mut self) {
            // SAFETY: nothing of it is used afterwards.
            unsafe {
                if let Some(f) = self.f("nvmlShutdown") {
                    f();
                }
                let _ = FreeLibrary(self.lib);
            }
        }
    }
}
