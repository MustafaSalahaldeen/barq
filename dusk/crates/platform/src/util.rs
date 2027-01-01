//! Strings, the registry, known folders, closing handles.
use std::path::PathBuf;
use windows::Win32::Foundation::*;
use windows::Win32::System::Com::*;
use windows::Win32::System::Registry::*;
use windows::Win32::UI::Shell::*;
use windows::core::*;

/// With the zero at the end that Windows wants.
pub fn wide(s: &str) -> Vec<u16> {
    s.encode_utf16().chain([0]).collect()
}
/// Up to the first zero.
pub fn text(w: &[u16]) -> String {
    String::from_utf16_lossy(&w[..w.iter().position(|c| *c == 0).unwrap_or(w.len())])
}
pub fn hs(s: &str) -> HSTRING {
    HSTRING::from(s)
}
/// Takes over a string that COM gave away.
pub fn take(p: PWSTR) -> String {
    if p.is_null() {
        return String::new();
    }
    // SAFETY: COM hands out a string that ends with zero and is ours to free.
    unsafe {
        let s = p.to_string().unwrap_or_default();
        CoTaskMemFree(Some(p.0 as _));
        s
    }
}

/// A kernel handle that is closed when it goes.
pub struct Handle(pub HANDLE);
impl Handle {
    pub fn new(h: HANDLE) -> Option<Self> {
        (!h.is_invalid() && !h.0.is_null()).then_some(Self(h))
    }
}
impl Drop for Handle {
    fn drop(&mut self) {
        // SAFETY: nobody else closes it.
        unsafe {
            let _ = CloseHandle(self.0);
        }
    }
}

/// COM for a thread of its own.
pub struct Com;
impl Com {
    pub fn start() -> Self {
        // SAFETY: matched by the one in drop.
        unsafe {
            let _ = CoInitializeEx(None, COINIT_MULTITHREADED);
        }
        Com
    }
}
impl Drop for Com {
    fn drop(&mut self) {
        // SAFETY: see start.
        unsafe { CoUninitialize() }
    }
}

pub struct Key(HKEY);
impl Key {
    pub fn open(root: HKEY, path: &str) -> Option<Key> {
        let mut k = HKEY::default();
        // SAFETY: k is written only on success.
        unsafe {
            RegOpenKeyExW(root, &hs(path), None, KEY_READ, &mut k)
                .is_ok()
                .then_some(Key(k))
        }
    }
    pub fn raw(&self) -> HKEY {
        self.0
    }
    pub fn str(&self, name: &str) -> Option<String> {
        let n = hs(name);
        let mut len = 0u32;
        // SAFETY: asked twice, first for the length; the buffer is that long.
        unsafe {
            RegGetValueW(
                self.0,
                None,
                &n,
                RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ,
                None,
                None,
                Some(&mut len),
            )
            .ok()
            .ok()?;
            let mut b = vec![0u16; len as usize / 2 + 1];
            len = b.len() as u32 * 2;
            RegGetValueW(
                self.0,
                None,
                &n,
                RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ,
                None,
                Some(b.as_mut_ptr() as _),
                Some(&mut len),
            )
            .ok()
            .ok()?;
            Some(text(&b))
        }
    }
    pub fn dword(&self, name: &str) -> Option<u32> {
        let (mut v, mut len) = (0u32, 4u32);
        // SAFETY: four bytes, as told.
        unsafe {
            RegGetValueW(
                self.0,
                None,
                &hs(name),
                RRF_RT_REG_DWORD,
                None,
                Some(&mut v as *mut _ as _),
                Some(&mut len),
            )
            .is_ok()
            .then_some(v)
        }
    }
    pub fn bytes(&self, name: &str) -> Option<Vec<u8>> {
        let mut b = vec![0u8; 4096];
        let mut len = b.len() as u32;
        // SAFETY: the buffer is as long as told.
        unsafe {
            RegGetValueW(
                self.0,
                None,
                &hs(name),
                RRF_RT_REG_BINARY,
                None,
                Some(b.as_mut_ptr() as _),
                Some(&mut len),
            )
            .ok()
            .ok()?
        };
        b.truncate(len as usize);
        Some(b)
    }
    pub fn children(&self) -> Vec<String> {
        (0..)
            .map_while(|i| {
                let mut b = [0u16; 256];
                let mut n = 256;
                // SAFETY: names of keys have at most 255 letters.
                unsafe {
                    RegEnumKeyExW(
                        self.0,
                        i,
                        Some(PWSTR(b.as_mut_ptr())),
                        &mut n,
                        None,
                        None,
                        None,
                        None,
                    )
                    .is_ok()
                    .then(|| text(&b))
                }
            })
            .collect()
    }
    pub fn values(&self) -> Vec<String> {
        (0..)
            .map_while(|i| {
                let mut b = vec![0u16; 16384];
                let mut n = b.len() as u32;
                // SAFETY: names of values have at most 16383 letters.
                unsafe {
                    RegEnumValueW(
                        self.0,
                        i,
                        Some(PWSTR(b.as_mut_ptr())),
                        &mut n,
                        None,
                        None,
                        None,
                        None,
                    )
                    .is_ok()
                    .then(|| text(&b))
                }
            })
            .collect()
    }
}
impl Drop for Key {
    fn drop(&mut self) {
        // SAFETY: opened by us.
        unsafe {
            let _ = RegCloseKey(self.0);
        }
    }
}
/// Writes one value under HKEY_CURRENT_USER. `None` removes it.
pub fn user_value(path: &str, name: &str, data: Option<(REG_VALUE_TYPE, &[u8])>) -> Result<()> {
    // SAFETY: plain calls with our own buffers.
    unsafe {
        match data {
            Some((t, d)) => RegSetKeyValueW(
                HKEY_CURRENT_USER,
                &hs(path),
                &hs(name),
                t.0,
                Some(d.as_ptr() as _),
                d.len() as u32,
            )
            .ok(),
            None => match RegDeleteKeyValueW(HKEY_CURRENT_USER, &hs(path), &hs(name)) {
                ERROR_FILE_NOT_FOUND => Ok(()),
                e => e.ok(),
            },
        }
    }
}
pub fn sz(s: &str) -> Vec<u8> {
    wide(s).iter().flat_map(|c| c.to_le_bytes()).collect()
}

pub fn folder(id: &GUID) -> Option<PathBuf> {
    // SAFETY: take() frees what comes back.
    unsafe {
        SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, None)
            .ok()
            .map(|p| PathBuf::from(take(p)))
    }
}
/// Where Dusk keeps its files: beside the program if there is a `portable.flag`, otherwise in AppData.
pub fn data_dir() -> PathBuf {
    let here = std::env::current_exe()
        .ok()
        .and_then(|p| p.parent().map(PathBuf::from))
        .unwrap_or_default();
    if here.join("portable.flag").exists() {
        return here.join("data");
    }
    folder(&FOLDERID_RoamingAppData)
        .unwrap_or(here)
        .join("Dusk")
}

/// One line with the time into `dusk.log`; a file above 1 MB begins anew, the last one is kept.
pub fn log(what: &str) {
    use std::io::Write;
    static LOCK: std::sync::Mutex<()> = std::sync::Mutex::new(());
    let _g = LOCK.lock();
    let (dir, n) = (data_dir(), crate::session::now());
    let f = dir.join("dusk.log");
    let _ = std::fs::create_dir_all(&dir);
    if std::fs::metadata(&f).is_ok_and(|m| m.len() > 1 << 20) {
        let _ = std::fs::rename(&f, dir.join("dusk.old.log"));
    }
    if let Ok(mut o) = std::fs::OpenOptions::new()
        .append(true)
        .create(true)
        .open(f)
    {
        let _ = writeln!(
            o,
            "{:04}-{:02}-{:02} {} {what}",
            n.day.y,
            n.day.m,
            n.day.d,
            dusk_core::text::duration(n.sec as u64)
        );
    }
}
