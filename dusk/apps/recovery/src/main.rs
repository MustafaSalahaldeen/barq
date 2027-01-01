//! Brings the desktop of Windows back, whatever state Dusk is in. Small on purpose: no drawing, no settings.
//!
//! Without arguments: shows the taskbar again and asks what to do next.
//! `--guard <pid>`: waits for Dusk to end and undoes what it left behind. Dusk starts this itself.
//! `--install`, `--uninstall`: for this user only; add `--quiet` for no questions.
//! `--taskbar`: only brings the taskbar back. `--safe`: starts Dusk in safe mode. `--reset`: the settings begin anew.
#![windows_subsystem = "windows"]
use dusk_platform::{install, session, taskbar, util};
use windows::Win32::UI::WindowsAndMessaging::*;
use windows::core::HSTRING;

fn ask(text: &str, kind: MESSAGEBOX_STYLE) -> MESSAGEBOX_RESULT {
    // SAFETY: both strings live until it returns.
    unsafe { MessageBoxW(None, &HSTRING::from(text), &HSTRING::from("Dusk recovery"), kind | MB_TOPMOST | MB_SETFOREGROUND) }
}
fn start(args: &[&str]) -> bool {
    let Some(e) = std::env::current_exe().ok().and_then(|e| Some(e.parent()?.join("dusk.exe"))) else { return false };
    std::process::Command::new(e).args(args).spawn().is_ok()
}
/// The old file is kept beside the new one.
fn reset() -> std::io::Result<()> {
    let d = util::data_dir();
    let f = d.join("dusk.toml");
    if f.exists() {
        let _com = util::Com::window();
        install::give_back(&f);
        std::fs::rename(&f, d.join("dusk.before-reset.toml"))?;
    }
    Ok(())
}
fn main() {
    let a: Vec<String> = std::env::args().skip(1).collect();
    match a.first().map(String::as_str) {
        Some("--guard") => {
            if let Some(p) = a.get(1).and_then(|p| p.parse().ok()) {
                taskbar::watch(p);
            }
        }
        Some("--taskbar") => taskbar::force_show(),
        Some("--safe") => drop(start(&["--safe"])),
        Some("--reset") => {
            if let Err(e) = reset() {
                ask(&format!("The settings could not be moved: {e}"), MB_ICONERROR);
            }
        }
        Some("--install") => {
            let _com = util::Com::window();
            let quiet = a.iter().any(|x| x == "--quiet");
            match install::install(env!("CARGO_PKG_VERSION")) {
                Ok(exe) if quiet || ask("Dusk is installed for your account. Start it now?", MB_YESNO | MB_ICONINFORMATION) == IDYES => {
                    if !quiet {
                        let _ = std::process::Command::new(exe).spawn();
                    }
                }
                Ok(_) => {}
                Err(e) if quiet => {
                    util::log(&format!("not installed: {e}"));
                    std::process::exit(1);
                }
                Err(e) => drop(ask(&format!("Dusk could not be installed: {e}"), MB_ICONERROR)),
            }
        }
        Some("--uninstall") => {
            let quiet = a.iter().any(|x| x == "--quiet");
            if !quiet
                && ask(
                    "Remove Dusk? The Windows taskbar is shown again and nothing else in Windows stays changed. Your settings are kept.",
                    MB_OKCANCEL | MB_ICONQUESTION,
                ) != IDOK
            {
                return;
            }
            match install::uninstall() {
                Ok(_) if quiet => {}
                Ok(d) => drop(ask(&format!("Dusk is removed. Your settings are still in\n{}", d.display()), MB_ICONINFORMATION)),
                Err(_) if quiet => std::process::exit(1),
                Err(e) => drop(ask(&format!("Dusk could not be removed completely: {e}"), MB_ICONERROR)),
            }
        }
        _ => {
            taskbar::force_show();
            let running = session::only_one("Dusk desktop").is_none();
            let s = if running {
                "The Windows taskbar is back.\n\nDusk is still running. To end it, right-click its bar and choose Quit, or end dusk.exe in Task Manager."
            } else {
                "The Windows taskbar is back.\n\nStart Dusk in safe mode? It then leaves the taskbar alone and uses no glass, no motion and no zones.\n\nYes: safe mode\nNo: put the settings aside and begin anew\nCancel: do nothing more"
            };
            if running {
                ask(s, MB_ICONINFORMATION);
                return;
            }
            match ask(s, MB_YESNOCANCEL | MB_ICONINFORMATION) {
                IDYES if !start(&["--safe"]) => drop(ask("dusk.exe is not beside this program.", MB_ICONERROR)),
                IDNO => match reset() {
                    Ok(()) => drop(ask("Done. The old settings are kept as dusk.before-reset.toml.", MB_ICONINFORMATION)),
                    Err(e) => drop(ask(&format!("The settings could not be moved: {e}"), MB_ICONERROR)),
                },
                _ => {}
            }
        }
    }
}
