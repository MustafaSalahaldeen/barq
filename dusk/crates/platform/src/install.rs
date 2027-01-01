//! Puts Dusk into the folder for programs of this user, and takes all of it away again. Never asks for an administrator.
use crate::util::{folder, hs, sz, user_value};
use crate::{session, taskbar};
use std::path::{Path, PathBuf};
use std::time::Duration;
use windows::Win32::Foundation::*;
use windows::Win32::System::Com::*;
use windows::Win32::System::Registry::*;
use windows::Win32::UI::Shell::*;
use windows::Win32::UI::WindowsAndMessaging::*;
use windows::core::{Interface, w};

const KEY: &str = r"Software\Microsoft\Windows\CurrentVersion\Uninstall\Dusk";
/// Everything that is put there. Only this is removed, so a file of the user in the folder survives.
const FILES: [&str; 14] = [
    "dusk.exe",
    "dusk-recovery.exe",
    "LICENSE.txt",
    "LUCIDE-LICENSE.txt",
    r"edge\README.md",
    r"edge\theme\manifest.json",
    r"edge\newtab\manifest.json",
    r"edge\newtab\index.html",
    r"edge\newtab\panel.html",
    r"edge\newtab\dusk.css",
    r"edge\newtab\dusk.js",
    r"edge\newtab\icons\48.png",
    r"edge\newtab\icons\128.png",
    r"edge\newtab\_locales\en\messages.json",
];
const MORE: &str = r"edge\newtab\_locales\ar\messages.json";
const DIRS: [&str; 7] = [r"edge\newtab\_locales\en", r"edge\newtab\_locales\ar", r"edge\newtab\_locales", r"edge\newtab\icons", r"edge\newtab", r"edge\theme", "edge"];

fn files() -> impl Iterator<Item = &'static str> {
    FILES.into_iter().chain([MORE])
}
pub fn place() -> Option<PathBuf> {
    Some(folder(&FOLDERID_LocalAppData)?.join("Programs").join("Dusk"))
}
fn link() -> Option<PathBuf> {
    Some(folder(&FOLDERID_Programs)?.join("Dusk.lnk"))
}
/// Asks a running Dusk to end and waits for it. True: none is running any more.
pub fn end_running() -> bool {
    for i in 0..50 {
        if session::only_one("Dusk desktop").is_some() {
            return true;
        }
        if i % 10 == 0 {
            // SAFETY: a message to a window of ours, found by its name.
            unsafe {
                if let Ok(h) = FindWindowW(None, w!("Dusk host")) {
                    let _ = PostMessageW(Some(h), WM_CLOSE, WPARAM(0), LPARAM(0));
                }
            }
        }
        std::thread::sleep(Duration::from_millis(100));
    }
    false
}
/// A program that has just ended keeps its file for a moment.
fn patient<T>(f: impl Fn() -> std::io::Result<T>) -> std::io::Result<T> {
    for _ in 0..25 {
        if let Ok(v) = f() {
            return Ok(v);
        }
        std::thread::sleep(Duration::from_millis(200));
    }
    f()
}
pub fn install(version: &str) -> Result<PathBuf, String> {
    let from = std::env::current_exe().ok().and_then(|p| p.parent().map(Path::to_path_buf)).ok_or("?")?;
    let to = place().ok_or("no folder for programs")?;
    if !from.join("dusk.exe").exists() {
        return Err("dusk.exe is not beside this program.".into());
    }
    if !end_running() {
        return Err("Dusk is still running. End it first.".into());
    }
    let same = from.canonicalize().ok() == to.canonicalize().ok() && to.exists();
    if !same {
        for f in files() {
            let (a, b) = (from.join(f), to.join(f));
            if a.exists() {
                let did = b.parent().map_or(Ok(()), std::fs::create_dir_all).and_then(|()| patient(|| std::fs::copy(&a, &b)));
                did.map_err(|e| format!("{f}: {e}"))?;
            }
        }
    }
    let exe = to.join("dusk.exe");
    shortcut(&exe, &link().ok_or("no start menu")?).map_err(|e| e.message())?;
    let text = |n: &str, v: &str| user_value(KEY, n, Some((REG_SZ, &sz(v))));
    let all = || -> windows::core::Result<()> {
        text("DisplayName", "Dusk")?;
        text("DisplayVersion", version)?;
        text("DisplayIcon", &exe.display().to_string())?;
        text("InstallLocation", &to.display().to_string())?;
        text("UninstallString", &format!("\"{}\" --uninstall", to.join("dusk-recovery.exe").display()))?;
        for n in ["NoModify", "NoRepair"] {
            user_value(KEY, n, Some((REG_DWORD, &1u32.to_le_bytes())))?;
        }
        Ok(())
    };
    all().map_err(|e| e.message())?;
    Ok(exe)
}
fn shortcut(exe: &Path, at: &Path) -> windows::core::Result<()> {
    // SAFETY: COM runs on this thread; the strings live through the calls.
    unsafe {
        let l: IShellLinkW = CoCreateInstance(&ShellLink, None, CLSCTX_ALL)?;
        l.SetPath(&hs(&exe.display().to_string()))?;
        l.SetDescription(w!("Dusk"))?;
        l.cast::<IPersistFile>()?.Save(&hs(&at.display().to_string()), true)
    }
}
/// The wallpapers from before a mode. Written down in these settings, so call it before they are put aside.
pub fn give_back(settings: &Path) {
    let Some(c) = std::fs::read_to_string(settings).ok().and_then(|s| dusk_core::config::Config::from_toml(&s)) else { return };
    for (k, v) in c.modes.was {
        if let Some(s) = k.strip_prefix("wall:") {
            let _ = crate::screens::set_wallpaper_of(s, &v);
        }
    }
}
/// The settings stay. Returns where they are.
pub fn uninstall() -> Result<PathBuf, String> {
    if !end_running() {
        return Err("Dusk is still running. End it first.".into());
    }
    taskbar::force_show();
    give_back(&crate::util::data_dir().join("dusk.toml"));
    session::set_autostart(false).map_err(|e| e.message())?;
    if let Some(l) = link().filter(|l| l.exists()) {
        std::fs::remove_file(l).map_err(|e| e.to_string())?;
    }
    // SAFETY: a key of ours.
    unsafe {
        let _ = RegDeleteTreeW(HKEY_CURRENT_USER, &hs(KEY));
    }
    let Some(dir) = place().filter(|d| d.exists()) else { return Ok(crate::util::data_dir()) };
    let me = std::env::current_exe().ok().and_then(|p| p.canonicalize().ok());
    let mut own = false;
    for f in files() {
        let p = dir.join(f);
        if p.canonicalize().ok().is_some_and(|c| Some(c) == me) {
            own = true;
        } else if p.exists() {
            patient(|| std::fs::remove_file(&p)).map_err(|e| format!("{f}: {e}"))?;
        }
    }
    for d in DIRS {
        let _ = std::fs::remove_dir(dir.join(d)); // only when it is empty
    }
    if own {
        // A program cannot delete itself. This waits until it has ended; `rd` takes the folder only if it is empty.
        use std::os::windows::process::CommandExt;
        let d = dir.display();
        let _ = std::process::Command::new("cmd.exe")
            .raw_arg(format!("/c ping -n 3 127.0.0.1 >nul & del \"{d}\\dusk-recovery.exe\" & rd \"{d}\""))
            .current_dir(std::env::temp_dir())
            .creation_flags(0x0800_0000)
            .spawn();
    } else {
        let _ = std::fs::remove_dir(&dir);
    }
    Ok(crate::util::data_dir())
}
