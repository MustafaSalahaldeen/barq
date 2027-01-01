//! How bright the displays are, over the cable (DDC/CI). Slow, so never on the thread that draws; displays that do not
//! answer are left alone.
use std::sync::Mutex;
use windows::Win32::Devices::Display::*;
use windows::Win32::Foundation::HANDLE;
use windows::Win32::Graphics::Gdi::HMONITOR;

static ONE: Mutex<()> = Mutex::new(());

fn each(screens: &[isize], mut f: impl FnMut(HANDLE)) {
    let _one = ONE.lock().unwrap_or_else(|e| e.into_inner());
    for s in screens {
        let m = HMONITOR(*s as _);
        let mut n = 0;
        // SAFETY: the list has as many places as Windows asked for, and is given back.
        unsafe {
            if GetNumberOfPhysicalMonitorsFromHMONITOR(m, &mut n).is_err() || n == 0 {
                continue;
            }
            let mut v = vec![PHYSICAL_MONITOR::default(); n as usize];
            if GetPhysicalMonitorsFromHMONITOR(m, &mut v).is_ok() {
                v.iter().for_each(|p| f(p.hPhysicalMonitor));
                let _ = DestroyPhysicalMonitors(&v);
            }
        }
    }
}
fn range(h: HANDLE) -> Option<(u32, u32, u32)> {
    let (mut lo, mut at, mut hi) = (0, 0, 0);
    // SAFETY: three numbers, written only on success.
    (unsafe { GetMonitorBrightness(h, &mut lo, &mut at, &mut hi) } != 0 && hi > lo).then_some((lo, at, hi))
}
/// Of the first display that answers, 0 to 1.
pub fn get(screens: &[isize]) -> Option<f32> {
    let mut v = None;
    each(screens, |h| {
        if v.is_none() {
            v = range(h).map(|(lo, at, hi)| (at.saturating_sub(lo)) as f32 / (hi - lo) as f32);
        }
    });
    v
}
/// All displays that answer. False: none did.
pub fn set(screens: &[isize], v: f32) -> bool {
    let mut did = false;
    each(screens, |h| {
        if let Some((lo, _, hi)) = range(h) {
            // SAFETY: a value within the range the display named.
            did |= unsafe { SetMonitorBrightness(h, lo + (v.clamp(0.0, 1.0) * (hi - lo) as f32).round() as u32) } != 0;
        }
    });
    did
}
