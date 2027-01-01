//! What is built into this PC. Read once.
use crate::util::*;
use windows::Win32::Graphics::Dxgi::*;
use windows::Win32::System::Registry::*;
use windows::Win32::System::SystemInformation::*;

#[derive(Clone, Debug, Default)]
pub struct Gpu {
    pub name: String,
    pub memory: u64,
}
#[derive(Clone, Debug, Default)]
pub struct Hardware {
    pub cpu: String,
    pub mhz: u32,
    pub cores: u32,
    pub logical: u32,
    /// Bytes of each level.
    pub cache: [u64; 3],
    pub gpus: Vec<Gpu>,
    pub memory: u64,
    /// MT/s and the size of each module, from the tables of the firmware.
    pub mem_speed: u32,
    pub mem_kind: &'static str,
    pub modules: Vec<u64>,
    pub slots: u32,
    pub board: String,
    pub maker: String,
    pub bios: String,
    pub windows: String,
    pub build: String,
}
const CPU: &str = r"HARDWARE\DESCRIPTION\System\CentralProcessor\0";
pub fn cpu_mhz() -> Option<u32> {
    Key::open(HKEY_LOCAL_MACHINE, CPU)?.dword("~MHz")
}
pub fn read() -> Hardware {
    let mut h = Hardware::default();
    if let Some(k) = Key::open(HKEY_LOCAL_MACHINE, CPU) {
        h.cpu = k
            .str("ProcessorNameString")
            .unwrap_or_default()
            .replace("(R)", "")
            .replace("(TM)", "")
            .split(" @ ")
            .next()
            .unwrap_or("")
            .split_whitespace()
            .collect::<Vec<_>>()
            .join(" ");
        h.mhz = k.dword("~MHz").unwrap_or(0);
    }
    if let Some(k) = Key::open(HKEY_LOCAL_MACHINE, r"HARDWARE\DESCRIPTION\System\BIOS") {
        let g = |n| k.str(n).unwrap_or_default();
        (h.board, h.maker, h.bios) = (
            g("BaseBoardProduct"),
            g("BaseBoardManufacturer"),
            format!("{} {}", g("BIOSVersion"), g("BIOSReleaseDate")),
        );
    }
    if let Some(k) = Key::open(
        HKEY_LOCAL_MACHINE,
        r"SOFTWARE\Microsoft\Windows NT\CurrentVersion",
    ) {
        let n: u32 = k
            .str("CurrentBuildNumber")
            .and_then(|s| s.parse().ok())
            .unwrap_or(0);
        let name = k.str("ProductName").unwrap_or_else(|| "Windows".into());
        h.windows = if n >= 22000 {
            name.replace("Windows 10", "Windows 11")
        } else {
            name
        }; // Microsoft never changed that name
        h.build = format!(
            "{} · {}.{}",
            k.str("DisplayVersion").unwrap_or_default(),
            n,
            k.dword("UBR").unwrap_or(0)
        );
    }
    let mut m = MEMORYSTATUSEX {
        dwLength: size_of::<MEMORYSTATUSEX>() as u32,
        ..Default::default()
    };
    let mut kb = 0;
    // SAFETY: plain structs.
    unsafe {
        let _ = GlobalMemoryStatusEx(&mut m);
        let _ = GetPhysicallyInstalledSystemMemory(&mut kb);
    }
    h.memory = if kb > 0 { kb * 1024 } else { m.ullTotalPhys };
    h.logical = std::thread::available_parallelism().map_or(1, |n| n.get()) as u32;
    cores(&mut h);
    memory(&mut h);
    h.gpus = gpus();
    h
}
fn gpus() -> Vec<Gpu> {
    let mut v: Vec<Gpu> = vec![];
    // SAFETY: plain questions.
    unsafe {
        let Ok(f) = CreateDXGIFactory1::<IDXGIFactory1>() else {
            return v;
        };
        let mut i = 0;
        while let Ok(a) = f.EnumAdapters1(i) {
            i += 1;
            if let Ok(d) = a.GetDesc1()
                && d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE.0 as u32 == 0
            {
                let g = Gpu {
                    name: text(&d.Description),
                    memory: d.DedicatedVideoMemory as u64,
                };
                if !v.iter().any(|x| x.name == g.name && x.memory == g.memory) {
                    v.push(g);
                }
            }
        }
    }
    v
}
fn cores(h: &mut Hardware) {
    let mut n = 0;
    // SAFETY: the records follow each other, each says how long it is, and none is read beyond the buffer.
    unsafe {
        let _ = GetLogicalProcessorInformationEx(RelationAll, None, &mut n);
        let mut b = vec![0u64; n as usize / 8 + 1];
        if GetLogicalProcessorInformationEx(RelationAll, Some(b.as_mut_ptr() as _), &mut n).is_err()
        {
            return;
        }
        let (base, mut at) = (b.as_ptr() as *const u8, 0usize);
        while at + 8 <= n as usize {
            let p = base.add(at) as *const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX;
            let size = (*p).Size as usize;
            if size == 0 || at + size > n as usize {
                break;
            }
            match (*p).Relationship {
                RelationProcessorCore => h.cores += 1,
                RelationCache => {
                    let c = (*p).Anonymous.Cache;
                    if (1..=3).contains(&c.Level) {
                        h.cache[c.Level as usize - 1] += c.CacheSize as u64;
                    }
                }
                _ => {}
            }
            at += size;
        }
    }
}
/// SMBIOS: one record of type 17 for each place where memory can be put.
fn memory(h: &mut Hardware) {
    // SAFETY: asked for the size first.
    let b = unsafe {
        let n = GetSystemFirmwareTable(RSMB, 0, None);
        let mut b = vec![0u8; n as usize];
        GetSystemFirmwareTable(RSMB, 0, Some(&mut b));
        b
    };
    let mut at = 8;
    while let Some(r) = b.get(at..).filter(|r| r.len() > 4) {
        let len = r[1] as usize;
        if len < 4 || r.len() < len {
            break;
        }
        let w = |i: usize| {
            if i + 1 < len {
                u16::from_le_bytes([r[i], r[i + 1]])
            } else {
                0
            }
        };
        if r[0] == 17 {
            h.slots += 1;
            let mb = match w(12) {
                0 | 0xffff => 0,
                0x7fff if len > 31 => u32::from_le_bytes([r[28], r[29], r[30], r[31]]) as u64,
                v if v & 0x8000 != 0 => (v & 0x7fff) as u64 / 1024,
                v => v as u64,
            };
            if mb > 0 {
                h.modules.push(mb << 20);
                h.mem_speed = h
                    .mem_speed
                    .max(if w(32) > 0 { w(32) } else { w(21) } as u32);
                h.mem_kind = match r.get(18) {
                    Some(0x18) => "DDR3",
                    Some(0x1a) => "DDR4",
                    Some(0x1e) => "LPDDR4",
                    Some(0x22) => "DDR5",
                    Some(0x23) => "LPDDR5",
                    _ => "",
                };
            }
        }
        let Some(end) = r[len..].windows(2).position(|x| x == [0, 0]) else {
            break;
        };
        at += len + end + 2;
    }
}
