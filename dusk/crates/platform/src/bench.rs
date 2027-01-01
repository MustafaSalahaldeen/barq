//! Small measurements of this PC. The numbers are only good for comparing with each other: the same work, timed.
use crate::util::*;
use std::hint::black_box;
use std::sync::atomic::{AtomicU32, Ordering::*};
use std::time::{Duration, Instant};
use windows::Win32::Foundation::*;
use windows::Win32::Storage::FileSystem::*;
use windows::Win32::System::Memory::*;
use windows::core::*;

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Bench {
    /// Rounds in a second, one core and all of them; a thousand rounds are a point.
    pub single: f64,
    pub multi: f64,
    /// Bytes in a second.
    pub memory: f64,
    pub disk: Option<f64>,
    /// Seconds for 4 KB from anywhere in the file.
    pub wait: Option<f64>,
    pub took: f64,
}
/// A mix of whole numbers, fractions and memory that stays in the cache.
fn round(t: &mut [u64; 512], x: &mut u64) -> f64 {
    let mut f = 1.0f64;
    for i in 0..512 {
        *x ^= *x << 13;
        *x ^= *x >> 7;
        *x ^= *x << 17;
        let k = (*x as usize) & 511;
        t[i] = t[k].wrapping_mul(0x9E37_79B9_7F4A_7C15).rotate_left((i & 63) as u32) ^ *x;
        f = (f + (t[i] >> 40) as f64).sqrt();
    }
    f
}
fn rounds(time: Duration, seed: u64) -> f64 {
    let (mut t, mut x) = ([seed; 512], seed | 1);
    let (s, mut n) = (Instant::now(), 0u64);
    while s.elapsed() < time {
        for _ in 0..200 {
            black_box(round(&mut t, &mut x));
        }
        n += 200;
    }
    n as f64 / s.elapsed().as_secs_f64()
}
/// `step` tells which part runs: 0 one core, 1 all cores, 2 memory, 3 disk.
pub fn run(step: &AtomicU32) -> Bench {
    let began = Instant::now();
    step.store(0, Relaxed);
    let single = rounds(Duration::from_secs(2), 7);
    step.store(1, Relaxed);
    let n = std::thread::available_parallelism().map_or(1, |n| n.get());
    let multi = std::thread::scope(|s| {
        let v: Vec<_> = (0..n).map(|i| s.spawn(move || rounds(Duration::from_secs(3), i as u64 * 977 + 3))).collect();
        v.into_iter().map(|t| t.join().unwrap_or(0.0)).sum()
    });
    step.store(2, Relaxed);
    let memory = {
        let a = vec![0x5Au8; 128 << 20]; // far more than any cache
        let (s, mut n, mut sum) = (Instant::now(), 0usize, 0u64);
        while s.elapsed() < Duration::from_secs(2) {
            for c in a.chunks_exact(8) {
                sum = sum.wrapping_add(u64::from_ne_bytes([c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7]]));
            }
            black_box(sum);
            n += a.len();
        }
        n as f64 / s.elapsed().as_secs_f64()
    };
    step.store(3, Relaxed);
    let d = disk();
    Bench { single, multi, memory, disk: d.map(|d| d.0), wait: d.map(|d| d.1), took: began.elapsed().as_secs_f64() }
}
/// Reads a file of its own past the cache of Windows, and removes it again.
fn disk() -> Option<(f64, f64)> {
    const SIZE: usize = 256 << 20;
    const PART: usize = 4 << 20;
    let f = std::env::temp_dir().join(format!("dusk-benchmark-{}.tmp", std::process::id()));
    let name = wide(&f.to_string_lossy());
    // SAFETY: the buffer is page aligned, as reading without the cache asks for; the file removes itself when closed.
    unsafe {
        let buf = VirtualAlloc(None, PART, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if buf.is_null() {
            return None;
        }
        let bytes = std::slice::from_raw_parts_mut(buf as *mut u8, PART);
        let mut x = 88172645463325252u64;
        for c in bytes.chunks_exact_mut(8) {
            x ^= x << 13;
            x ^= x >> 7;
            x ^= x << 17;
            c.copy_from_slice(&x.to_ne_bytes()); // not to be packed by the drive
        }
        let r = (|| {
            let h = CreateFileW(
                PCWSTR(name.as_ptr()),
                (GENERIC_READ | GENERIC_WRITE).0 | DELETE.0,
                FILE_SHARE_NONE,
                None,
                CREATE_NEW,
                FILE_FLAG_NO_BUFFERING | FILE_FLAG_WRITE_THROUGH | FILE_FLAG_DELETE_ON_CLOSE,
                None,
            )
            .ok()
            .and_then(Handle::new)?;
            for _ in 0..SIZE / PART {
                let mut n = 0;
                WriteFile(h.0, Some(bytes), Some(&mut n), None).ok().filter(|_| n as usize == PART)?;
            }
            SetFilePointerEx(h.0, 0, None, FILE_BEGIN).ok()?;
            let s = Instant::now();
            for _ in 0..SIZE / PART {
                let mut n = 0;
                ReadFile(h.0, Some(bytes), Some(&mut n), None).ok()?;
            }
            let speed = SIZE as f64 / s.elapsed().as_secs_f64();
            let (s, count) = (Instant::now(), 1500);
            for _ in 0..count {
                x ^= x << 13;
                x ^= x >> 7;
                x ^= x << 17;
                SetFilePointerEx(h.0, ((x as usize % (SIZE / 4096)) * 4096) as i64, None, FILE_BEGIN).ok()?;
                let mut n = 0;
                ReadFile(h.0, Some(&mut bytes[..4096]), Some(&mut n), None).ok()?;
            }
            Some((speed, s.elapsed().as_secs_f64() / count as f64))
        })();
        let _ = VirtualFree(buf, 0, MEM_RELEASE);
        r
    }
}
