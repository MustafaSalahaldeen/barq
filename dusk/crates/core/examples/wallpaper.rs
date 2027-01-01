//! Writes the Dusk wallpaper as a plain PPM picture: `cargo run -r --example wallpaper 2560 1440 out.ppm`
use std::io::Write;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let n = |i: usize, d: usize| a.get(i).and_then(|s| s.parse().ok()).unwrap_or(d);
    let (w, h) = (n(1, 1280), n(2, 720));
    let px = dusk_core::scene::dusk(w, h);
    let mut o = format!("P6 {w} {h} 255\n").into_bytes();
    o.extend(
        px.iter()
            .flat_map(|p| [(p >> 16) as u8, (p >> 8) as u8, *p as u8]),
    );
    let file = a.get(3).map_or("dusk.ppm", |s| s.as_str());
    if let Err(e) = std::fs::File::create(file).and_then(|mut f| f.write_all(&o)) {
        eprintln!("{file}: {e}");
    }
}
