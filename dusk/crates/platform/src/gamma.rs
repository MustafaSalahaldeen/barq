//! Warmer colors, through the color tables of the graphics card. Nothing is drawn over anything, and no program is
//! touched. What the displays had is written into `night.txt` first; it goes back when Dusk ends, by the guard after a
//! crash, or at the next start. All of this waits for the driver, so it is meant for a thread of its own.
use crate::screens::Screen;
use crate::util::*;
use dusk_core::night::{self, Old, Ramp, STEPS};
use std::path::PathBuf;
use std::sync::{Mutex, MutexGuard};
use std::time::Duration;
use windows::Win32::Graphics::Gdi::*;
use windows::Win32::System::Threading::GetCurrentProcessId;
use windows::Win32::UI::ColorSystem::*;
use windows::core::PCWSTR;

fn file() -> PathBuf {
    data_dir().join("night.txt")
}
struct Dc(HDC);
impl Dc {
    fn new(device: &str) -> Option<Dc> {
        let d = hs(device);
        // SAFETY: deleted in drop.
        let h = unsafe { CreateDCW(&d, PCWSTR::null(), PCWSTR::null(), None) };
        (!h.is_invalid()).then_some(Dc(h))
    }
    fn get(&self) -> Option<Ramp> {
        let mut r = vec![0u16; STEPS];
        // SAFETY: the table has the 3 * 256 numbers that Windows writes.
        unsafe { GetDeviceGammaRamp(self.0, r.as_mut_ptr() as _).as_bool() }.then_some(r)
    }
    fn put(&self, r: &[u16]) -> bool {
        // Some drivers blink when they are told the same again.
        // SAFETY: Windows reads 3 * 256 numbers; the length is checked.
        r.len() == STEPS && (self.get().as_deref() == Some(r) || unsafe { SetDeviceGammaRamp(self.0, r.as_ptr() as _).as_bool() })
    }
}
impl Drop for Dc {
    fn drop(&mut self) {
        // SAFETY: made by us.
        unsafe {
            let _ = DeleteDC(self.0);
        }
    }
}

/// Puts back what is written down. `by`: only if this process wrote it.
pub fn restore(by: Option<u32>) -> bool {
    let Ok(s) = std::fs::read_to_string(file()) else { return false };
    let (pid, v) = night::from_text(&s);
    if by.is_some_and(|b| b != pid) {
        return false;
    }
    for o in v {
        if let Some(d) = Dc::new(&o.device) {
            d.put(&o.ramp);
        }
    }
    let _ = std::fs::remove_file(file());
    true
}

struct Lamp {
    want: f32,
    now: f32,
    busy: bool,
    over: bool,
    old: Vec<Old>,
    screens: Vec<(String, String)>,
}
static LAMP: Mutex<Lamp> = Mutex::new(Lamp { want: 0.0, now: 0.0, busy: false, over: false, old: vec![], screens: vec![] });
fn lamp() -> MutexGuard<'static, Lamp> {
    LAMP.lock().unwrap_or_else(|e| e.into_inner())
}
impl Lamp {
    /// How many displays obey.
    fn apply(&mut self) -> usize {
        if self.now < 0.002 {
            for o in std::mem::take(&mut self.old) {
                if let Some(d) = Dc::new(&o.device) {
                    d.put(&o.ramp);
                }
            }
            let _ = std::fs::remove_file(file());
            return self.screens.len();
        }
        let t = night::tone(self.now);
        // A monitor that is gone, or stands behind another name now, begins anew.
        self.old.retain(|o| self.screens.iter().any(|s| *s == (o.device.clone(), o.id.clone())));
        let mut n = 0;
        for (device, id) in &self.screens {
            let Some(d) = Dc::new(device) else { continue };
            let at = match self.old.iter().position(|o| o.device == *device) {
                Some(i) => i,
                None => {
                    let Some(ramp) = d.get() else { continue };
                    self.old.push(Old { device: device.clone(), id: id.clone(), ramp });
                    self.old.len() - 1
                }
            };
            // First written down and guarded, then changed.
            // SAFETY: no arguments.
            let text = night::to_text(unsafe { GetCurrentProcessId() }, &self.old);
            let kept = std::fs::read_to_string(file()).is_ok_and(|s| s == text) || std::fs::write(file(), &text).is_ok();
            if !kept || !crate::taskbar::guarded() {
                self.old.remove(at);
                continue;
            }
            n += d.put(&night::warm(&self.old[at].ramp, t)) as usize;
        }
        n
    }
}
/// Goes to this warmth in about a second, or at once. Returns how many displays obeyed; `None` if another call is on
/// its way and takes the new wish along.
pub fn to(want: f32, at_once: bool, screens: &[Screen]) -> Option<usize> {
    {
        let mut l = lamp();
        l.want = want;
        l.screens = screens.iter().map(|s| (s.device.clone(), s.id.clone())).collect();
        if at_once {
            l.now = want;
        }
        if std::mem::replace(&mut l.busy, true) {
            return None;
        }
    }
    loop {
        {
            let mut l = lamp();
            if l.over {
                return None;
            }
            let d = l.want - l.now;
            l.now = if d.abs() <= 0.04 { l.want } else { l.now + 0.04 * d.signum() };
            let n = l.apply();
            if l.now == l.want || n == 0 {
                l.now = l.want;
                l.busy = false;
                return Some(n);
            }
        }
        std::thread::sleep(Duration::from_millis(40));
    }
}
/// Dusk ends: everything as it was, and no thread changes it any more.
pub fn end() {
    let mut l = lamp();
    (l.over, l.now) = (true, 0.0);
    l.apply();
}
