//! Installed programs, opening them, and their icons. The list and the icons are slow: ask on a thread of their own.
use crate::util::*;
use windows::Win32::Foundation::*;
use windows::Win32::Graphics::Gdi::*;
use windows::Win32::Storage::FileSystem::WIN32_FIND_DATAW;
use windows::Win32::System::Com::*;
use windows::Win32::UI::Shell::*;
use windows::Win32::UI::WindowsAndMessaging::*;
use windows::core::*;

#[derive(Clone, Debug, Default, PartialEq)]
pub struct App {
    pub name: String,
    /// What `open` takes: a path, or "shell:AppsFolder\..." for everything Windows lists itself.
    pub target: String,
}

/// From the list behind "All apps" of Windows, which has store apps as well; otherwise from the Start menu folders.
pub fn installed() -> Vec<App> {
    let mut v = from_shell().unwrap_or_default();
    if v.is_empty() {
        for f in [&FOLDERID_CommonPrograms, &FOLDERID_Programs] {
            if let Some(d) = folder(f) {
                links(&d, 0, &mut v);
            }
        }
    }
    v.sort_by(|a, b| dusk_core::files::natural(&a.name, &b.name));
    v.dedup_by(|a, b| a.name == b.name);
    v
}
fn from_shell() -> Result<Vec<App>> {
    // SAFETY: COM is running on this thread; take() frees the names.
    unsafe {
        let root: IShellItem = SHCreateItemFromParsingName(w!("shell:AppsFolder"), None)?;
        let e: IEnumShellItems = root.BindToHandler(None, &BHID_EnumItems)?;
        let mut v = vec![];
        loop {
            let mut i = [None];
            if e.Next(&mut i, None).is_err() {
                break;
            }
            let Some(i) = i[0].take() else { break };
            let name = take(i.GetDisplayName(SIGDN_NORMALDISPLAY)?);
            let id = take(i.GetDisplayName(SIGDN_PARENTRELATIVEPARSING)?);
            let low = name.to_lowercase();
            if !name.is_empty() && !id.starts_with("http") && !low.starts_with("uninstall") {
                v.push(App {
                    name,
                    target: format!("shell:AppsFolder\\{id}"),
                });
            }
        }
        Ok(v)
    }
}
fn links(d: &std::path::Path, deep: u32, v: &mut Vec<App>) {
    let Ok(r) = std::fs::read_dir(d) else { return };
    for e in r.flatten() {
        let p = e.path();
        if p.is_dir() && deep < 4 {
            links(&p, deep + 1, v);
        } else if p.extension().is_some_and(|x| x.eq_ignore_ascii_case("lnk")) {
            let name = p
                .file_stem()
                .unwrap_or_default()
                .to_string_lossy()
                .into_owned();
            if !name.to_lowercase().starts_with("uninstall") {
                v.push(App {
                    name,
                    target: p.to_string_lossy().into_owned(),
                });
            }
        }
    }
}
/// The program a shortcut leads to.
pub fn resolve_link(lnk: &str) -> Option<String> {
    // SAFETY: COM is running on this thread; buffers know their length.
    unsafe {
        let l: IShellLinkW = CoCreateInstance(&ShellLink, None, CLSCTX_INPROC_SERVER).ok()?;
        l.cast::<IPersistFile>()
            .ok()?
            .Load(&hs(lnk), STGM_READ)
            .ok()?;
        let mut b = [0u16; 1024];
        l.GetPath(&mut b, &mut WIN32_FIND_DATAW::default(), 0)
            .ok()?;
        Some(text(&b)).filter(|s| !s.is_empty())
    }
}

/// Opens a program, file, folder, or address, as a double click does. `verb` is "runas" for administrator rights:
/// Windows asks the user itself.
pub fn open_with(target: &str, args: &str, verb: &str) -> bool {
    let (t, a, v) = (hs(target), hs(args), hs(verb));
    let dir = std::path::Path::new(target)
        .parent()
        .filter(|d| d.is_absolute())
        .map(|d| hs(&d.to_string_lossy()));
    let mut i = SHELLEXECUTEINFOW {
        cbSize: size_of::<SHELLEXECUTEINFOW>() as u32,
        fMask: SEE_MASK_FLAG_NO_UI
            | if verb == "properties" {
                SEE_MASK_INVOKEIDLIST
            } else {
                0
            },
        lpVerb: if verb.is_empty() {
            PCWSTR::null()
        } else {
            PCWSTR(v.as_ptr())
        },
        lpFile: PCWSTR(t.as_ptr()),
        lpParameters: PCWSTR(a.as_ptr()),
        lpDirectory: dir.as_ref().map_or(PCWSTR::null(), |d| PCWSTR(d.as_ptr())),
        nShow: SW_SHOWNORMAL.0,
        ..Default::default()
    };
    // SAFETY: the strings live until the call is over.
    unsafe { ShellExecuteExW(&mut i).is_ok() }
}
pub fn open(target: &str) -> bool {
    open_with(target, "", "")
}
/// Opens the folder of a file in the Explorer of Windows, with the file chosen.
pub fn reveal(path: &str) -> bool {
    // SAFETY: the list is freed again.
    unsafe {
        let p = ILCreateFromPathW(&hs(path));
        if p.is_null() {
            return false;
        }
        let ok = SHOpenFolderAndSelectItems(p, None, 0).is_ok();
        ILFree(Some(p));
        ok
    }
}

/// A picture, BGRA with the alpha multiplied in.
#[derive(Clone, Debug, Default)]
pub struct Image {
    pub w: u32,
    pub h: u32,
    pub px: Vec<u32>,
}

/// The icon of a program or file, or the thumbnail of a picture.
pub fn icon(target: &str, size: i32, thumbnail: bool) -> Option<Image> {
    // SAFETY: COM is running on this thread; the bitmap is freed again.
    unsafe {
        let f: IShellItemImageFactory = SHCreateItemFromParsingName(&hs(target), None).ok()?;
        let flags = if thumbnail {
            SIIGBF_RESIZETOFIT
        } else {
            SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK
        };
        if let Ok(b) = f.GetImage(SIZE { cx: size, cy: size }, flags) {
            let i = pixels(b);
            let _ = DeleteObject(b.into());
            if i.is_some() {
                return i;
            }
        }
        let mut i = SHFILEINFOW::default();
        SHGetFileInfoW(
            &hs(target),
            Default::default(),
            Some(&mut i),
            size_of::<SHFILEINFOW>() as u32,
            SHGFI_ICON | SHGFI_LARGEICON,
        );
        from_hicon(i.hIcon)
    }
}
unsafe fn from_hicon(ic: HICON) -> Option<Image> {
    if ic.is_invalid() {
        return None;
    }
    // SAFETY: everything Windows made for us is freed.
    unsafe {
        let mut i = ICONINFO::default();
        let r = GetIconInfo(ic, &mut i)
            .ok()
            .and_then(|_| pixels(i.hbmColor));
        let _ = DeleteObject(i.hbmColor.into());
        let _ = DeleteObject(i.hbmMask.into());
        let _ = DestroyIcon(ic);
        r
    }
}
unsafe fn pixels(b: HBITMAP) -> Option<Image> {
    // SAFETY: the buffer has room for every row that is asked for.
    unsafe {
        let mut m = BITMAP::default();
        if GetObjectW(
            b.into(),
            size_of::<BITMAP>() as i32,
            Some(&mut m as *mut _ as _),
        ) == 0
            || m.bmWidth <= 0
            || m.bmHeight <= 0
        {
            return None;
        }
        let (w, h) = (m.bmWidth, m.bmHeight);
        let mut bi = BITMAPINFO {
            bmiHeader: BITMAPINFOHEADER {
                biSize: size_of::<BITMAPINFOHEADER>() as u32,
                biWidth: w,
                biHeight: -h,
                biPlanes: 1,
                biBitCount: 32,
                ..Default::default()
            },
            ..Default::default()
        };
        let mut px = vec![0u32; (w * h) as usize];
        let dc = GetDC(None);
        let n = GetDIBits(
            dc,
            b,
            0,
            h as u32,
            Some(px.as_mut_ptr() as _),
            &mut bi,
            DIB_RGB_COLORS,
        );
        ReleaseDC(None, dc);
        if n == 0 {
            return None;
        }
        if px.iter().all(|p| p >> 24 == 0) {
            px.iter_mut().for_each(|p| *p |= 0xff00_0000); // old bitmaps know no alpha
        }
        premultiply(&mut px);
        Some(Image {
            w: w as u32,
            h: h as u32,
            px,
        })
    }
}
fn premultiply(px: &mut [u32]) {
    // Most thumbnails come multiplied already; a colour brighter than its alpha says that this one is not.
    let straight = px.iter().any(|p| {
        let a = p >> 24;
        (p >> 16 & 255) > a || (p >> 8 & 255) > a || (p & 255) > a
    });
    if straight {
        for p in px {
            let a = *p >> 24;
            let f = |c: u32| (c & 255) * a / 255;
            *p = a << 24 | f(*p >> 16) << 16 | f(*p >> 8) << 8 | f(*p);
        }
    }
}

/// Reads a picture file and cuts it so that it fills `w` x `h`.
pub fn picture(file: &str, w: u32, h: u32) -> Option<Image> {
    use windows::Win32::Graphics::Imaging::*;
    // SAFETY: COM is running on this thread; WIC checks the length of the buffer.
    unsafe {
        let f: IWICImagingFactory =
            CoCreateInstance(&CLSID_WICImagingFactory, None, CLSCTX_INPROC_SERVER).ok()?;
        let d = f
            .CreateDecoderFromFilename(
                &hs(file),
                None,
                GENERIC_READ,
                WICDecodeMetadataCacheOnDemand,
            )
            .ok()?;
        let fr = d.GetFrame(0).ok()?;
        let (mut iw, mut ih) = (0, 0);
        fr.GetSize(&mut iw, &mut ih).ok()?;
        let k = (w as f64 / iw.max(1) as f64).max(h as f64 / ih.max(1) as f64);
        let (sw, sh) = (
            ((iw as f64 * k).round() as u32).max(w),
            ((ih as f64 * k).round() as u32).max(h),
        );
        let s = f.CreateBitmapScaler().ok()?;
        s.Initialize(&fr, sw, sh, WICBitmapInterpolationModeFant)
            .ok()?;
        let c = f.CreateFormatConverter().ok()?;
        c.Initialize(
            &s,
            &GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone,
            None,
            0.0,
            WICBitmapPaletteTypeCustom,
        )
        .ok()?;
        let mut px = vec![0u32; (w * h) as usize];
        let bytes = std::slice::from_raw_parts_mut(px.as_mut_ptr() as *mut u8, px.len() * 4);
        c.CopyPixels(
            &WICRect {
                X: ((sw - w) / 2) as i32,
                Y: ((sh - h) / 2) as i32,
                Width: w as i32,
                Height: h as i32,
            },
            w * 4,
            bytes,
        )
        .ok()?;
        Some(Image { w, h, px })
    }
}
pub fn picture_size(file: &str) -> Option<(u32, u32)> {
    use windows::Win32::Graphics::Imaging::*;
    // SAFETY: COM is running on this thread.
    unsafe {
        let f: IWICImagingFactory =
            CoCreateInstance(&CLSID_WICImagingFactory, None, CLSCTX_INPROC_SERVER).ok()?;
        let fr = f
            .CreateDecoderFromFilename(
                &hs(file),
                None,
                GENERIC_READ,
                WICDecodeMetadataCacheOnDemand,
            )
            .ok()?
            .GetFrame(0)
            .ok()?;
        let (mut w, mut h) = (0, 0);
        fr.GetSize(&mut w, &mut h).ok()?;
        Some((w, h))
    }
}
pub fn save_png(file: &std::path::Path, i: &Image) -> Result<()> {
    use windows::Win32::Graphics::Imaging::*;
    // SAFETY: COM is running on this thread; the slice covers exactly the picture.
    unsafe {
        let f: IWICImagingFactory =
            CoCreateInstance(&CLSID_WICImagingFactory, None, CLSCTX_INPROC_SERVER)?;
        let s = f.CreateStream()?;
        s.InitializeFromFilename(&hs(&file.to_string_lossy()), GENERIC_WRITE.0)?;
        let e = f.CreateEncoder(&GUID_ContainerFormatPng, std::ptr::null())?;
        e.Initialize(&s, WICBitmapEncoderNoCache)?;
        let mut fr = None;
        e.CreateNewFrame(&mut fr, std::ptr::null_mut())?;
        let fr = fr.ok_or(Error::from(E_FAIL))?;
        fr.Initialize(None)?;
        fr.SetSize(i.w, i.h)?;
        let mut p = GUID_WICPixelFormat32bppBGRA;
        fr.SetPixelFormat(&mut p)?;
        fr.WritePixels(
            i.h,
            i.w * 4,
            std::slice::from_raw_parts(i.px.as_ptr() as *const u8, i.px.len() * 4),
        )?;
        fr.Commit()?;
        e.Commit()
    }
}

/// "Microsoft Edge" for msedge.exe, from the version information; the file name otherwise.
pub fn program_name(path: &str) -> String {
    use windows::Win32::Storage::FileSystem::*;
    let stem = std::path::Path::new(path)
        .file_stem()
        .unwrap_or_default()
        .to_string_lossy()
        .into_owned();
    let p = hs(path);
    // SAFETY: the block is as large as Windows said; what is found in it is read before it goes.
    let found = unsafe {
        let n = GetFileVersionInfoSizeW(&p, None);
        let mut b = vec![0u8; n as usize];
        if n == 0 || GetFileVersionInfoW(&p, None, n, b.as_mut_ptr() as _).is_err() {
            return stem;
        }
        let (mut q, mut l) = (std::ptr::null_mut(), 0);
        if !VerQueryValueW(
            b.as_ptr() as _,
            w!("\\VarFileInfo\\Translation"),
            &mut q,
            &mut l,
        )
        .as_bool()
            || l < 4
        {
            return stem;
        }
        let t = *(q as *const [u16; 2]);
        let k = hs(&format!(
            "\\StringFileInfo\\{:04x}{:04x}\\FileDescription",
            t[0], t[1]
        ));
        VerQueryValueW(b.as_ptr() as _, &k, &mut q, &mut l)
            .as_bool()
            .then(|| text(std::slice::from_raw_parts(q as *const u16, l as usize)))
    };
    found
        .map(|s| s.trim().to_string())
        .filter(|s| !s.is_empty() && s.len() < 60)
        .unwrap_or(stem)
}

/// What Windows opened last, newest first: (path, when). Links in the folder "Recent".
pub fn recent(most: usize) -> Vec<(String, u64)> {
    use std::os::windows::fs::MetadataExt;
    let Some(d) = folder(&FOLDERID_Recent) else {
        return vec![];
    };
    let Ok(r) = std::fs::read_dir(d) else {
        return vec![];
    };
    let mut v: Vec<(u64, std::path::PathBuf)> = r
        .flatten()
        .filter(|e| e.path().extension().is_some_and(|x| x == "lnk"))
        .filter_map(|e| Some((e.metadata().ok()?.last_write_time(), e.path())))
        .collect();
    v.sort_by(|a, b| b.0.cmp(&a.0));
    let mut out: Vec<(String, u64)> = vec![];
    for (t, p) in v.into_iter().take(60) {
        if let Some(f) = resolve_link(&p.to_string_lossy())
            && !f.starts_with("\\\\")
            && std::path::Path::new(&f).is_file()
            && !out.iter().any(|o| o.0 == f)
        {
            out.push((f, crate::session::to_local(t)));
            if out.len() >= most {
                break;
            }
        }
    }
    out
}
