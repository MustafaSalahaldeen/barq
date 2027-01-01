//! What a drive tells about itself to everybody, without being an administrator.
use crate::util::*;
use windows::Win32::Foundation::*;
use windows::Win32::Storage::FileSystem::*;
use windows::Win32::System::IO::DeviceIoControl;
use windows::Win32::System::Ioctl::*;
use windows::core::*;

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Disk {
    pub model: String,
    /// "NVMe SSD", "SATA SSD", "HDD", "USB" ...
    pub kind: String,
    /// Only if the drive and its driver answer; never guessed.
    pub temp: Option<i32>,
}
fn ask(h: HANDLE, what: STORAGE_PROPERTY_ID) -> Option<Vec<u8>> {
    let q = STORAGE_PROPERTY_QUERY { PropertyId: what, QueryType: PropertyStandardQuery, ..Default::default() };
    let (mut b, mut n) = (vec![0u8; 1024], 0);
    // SAFETY: both buffers are as large as said.
    unsafe {
        DeviceIoControl(
            h,
            IOCTL_STORAGE_QUERY_PROPERTY,
            Some(&q as *const _ as _),
            size_of_val(&q) as u32,
            Some(b.as_mut_ptr() as _),
            b.len() as u32,
            Some(&mut n),
            None,
        )
        .ok()?;
    }
    b.truncate(n as usize);
    Some(b)
}
fn read<T: Copy>(b: &[u8]) -> Option<T> {
    // SAFETY: only for plain structs of Windows, and only if all of it is there.
    (b.len() >= size_of::<T>()).then(|| unsafe { std::ptr::read_unaligned(b.as_ptr() as *const T) })
}
pub fn disk(letter: &str) -> Disk {
    let mut d = Disk::default();
    let name = wide(&format!("\\\\.\\{}", letter.trim_end_matches('\\')));
    // SAFETY: opened without any right, which is enough for questions.
    let Some(h) =
        unsafe { CreateFileW(PCWSTR(name.as_ptr()), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, None, OPEN_EXISTING, Default::default(), None) }.ok().and_then(Handle::new)
    else {
        return d;
    };
    let spins = ask(h.0, StorageDeviceSeekPenaltyProperty).and_then(|b| read::<DEVICE_SEEK_PENALTY_DESCRIPTOR>(&b)).map(|p| p.IncursSeekPenalty);
    if let Some(b) = ask(h.0, StorageDeviceProperty)
        && let Some(s) = read::<STORAGE_DEVICE_DESCRIPTOR>(&b)
    {
        let at = s.ProductIdOffset as usize;
        if at > 0 && at < b.len() {
            d.model = b[at..].iter().take_while(|c| **c != 0).map(|c| *c as char).collect::<String>().trim().to_string();
        }
        let ssd = match spins {
            Some(0) => " SSD",
            Some(_) => " HDD",
            None => "",
        };
        d.kind = match s.BusType {
            BusTypeNvme => "NVMe SSD".into(),
            BusTypeSata | BusTypeAta => format!("SATA{ssd}"),
            BusTypeUsb => format!("USB{ssd}"),
            BusTypeSd | BusTypeMmc => "SD".into(),
            BusTypeVirtual | BusTypeFileBackedVirtual => "Virtual".into(),
            BusTypeRAID | BusTypeSpaces => format!("RAID{ssd}"),
            _ => ssd.trim().into(),
        };
    }
    d.temp = ask(h.0, StorageDeviceTemperatureProperty)
        .and_then(|b| read::<STORAGE_TEMPERATURE_DATA_DESCRIPTOR>(&b))
        .filter(|t| t.InfoCount > 0)
        .map(|t| t.TemperatureInfo[0].Temperature as i32)
        .filter(|t| (1..120).contains(t));
    d
}
