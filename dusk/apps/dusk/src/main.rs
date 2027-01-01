//! Dusk: a glass desktop that lives beside Explorer.
#![windows_subsystem = "windows"]
mod bar;
mod chrome;
mod clips;
mod daily;
mod desk;
mod displays;
mod dock;
mod faith;
mod files;
mod files_view;
mod menu;
mod modes;
mod panels;
mod settings;
mod shell;
#[cfg(feature = "shots")]
mod shots;
mod start;
mod switcher;
mod table;
mod tasks;
mod tasks_more;
mod work;
mod zones;

use dusk_platform::{screens, session, taskbar, util};
use dusk_ui::window;
use shell::Shell;
use std::cell::RefCell;

thread_local!(static APP: RefCell<Option<Shell>> = const { RefCell::new(None) });

fn with<R>(f: impl FnOnce(&mut Shell) -> R) -> Option<R> {
    APP.with(|a| a.try_borrow_mut().ok()?.as_mut().map(f))
}
/// Called while Windows runs a loop of its own, as it does when one of our windows is dragged.
fn meanwhile() {
    with(|s| {
        s.pump();
        s.zone_timer();
        s.frame();
    });
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let _com = util::Com::window();
    #[cfg(feature = "shots")]
    if args.first().is_some_and(|a| a == "--shot") {
        shots::run(&args[1..]);
        return;
    }
    let has = |s: &str| args.iter().any(|a| a == s);
    if has("--restarted") {
        // The one before is still tidying up.
        std::thread::sleep(std::time::Duration::from_millis(900));
    }
    let Some(_one) = session::only_one("Dusk desktop") else { return };
    std::panic::set_hook(Box::new(|i| {
        util::log(&format!("stopped by a fault: {i}"));
        // Whatever happens to us, the taskbar of Windows and the colors come back. The guard does the same should this fail.
        if std::thread::current().name() == Some("main") {
            taskbar::put_back();
        }
    }));
    let dir = util::data_dir();
    let _ = std::fs::create_dir_all(&dir);
    // Left over from a day on which neither we nor the guard could tidy up.
    taskbar::put_back();
    let safe = has("--safe") || taskbar::crashes(&dir, 1) > 3;
    let mut s = match Shell::new(None) {
        Ok(s) => s,
        Err(e) => {
            util::log(&format!("could not start: {e}"));
            return;
        }
    };
    if safe {
        util::log("safe mode");
        s.safe_mode();
    }
    s.start();
    for (flag, what) in [("--files", "files"), ("--tasks", "tasks"), ("--settings", "settings")] {
        if let Some(i) = args.iter().position(|a| a == flag) {
            s.app(what, args.get(i + 1).filter(|a| !a.starts_with("--")).map_or("", |s| s));
        }
    }
    APP.set(Some(s));
    window::set_pump(meanwhile);
    let began = std::time::Instant::now();
    let mut fine = false;
    loop {
        let busy = with(|s| s.frame()).unwrap_or(false);
        if with(|s| s.quit).unwrap_or(true) {
            break;
        }
        if busy {
            screens::wait_frame();
        }
        if !window::wait(!busy) {
            break;
        }
        with(|s| s.pump());
        if !fine && began.elapsed().as_secs() > 20 {
            fine = true;
            taskbar::crashes(&dir, 0);
        }
    }
    taskbar::crashes(&dir, 0);
    let again = with(|s| s.restart).unwrap_or(false);
    // Windows, the strip at the top and the shortcuts go with it.
    APP.set(None);
    dusk_platform::gamma::end();
    taskbar::restore();
    if again && let Ok(e) = std::env::current_exe() {
        let _ = std::process::Command::new(e).arg("--restarted").spawn();
    }
}
