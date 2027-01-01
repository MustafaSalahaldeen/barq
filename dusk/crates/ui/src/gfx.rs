//! Direct2D and DirectWrite: shapes, text, icons, pictures, glass. One target for all windows; it draws into the
//! memory of whichever window is bound. Everything that is costly to make is kept and has a limit.
use crate::icons_data::ICONS;
use dusk_core::geom::{PxRect, Rect, rect};
use dusk_core::{blur, svg};
use dusk_platform::apps::Image;
use std::collections::HashMap;
use std::hash::{Hash, Hasher};
use windows::Win32::Foundation::*;
use windows::Win32::Graphics::Direct2D::Common::*;
use windows::Win32::Graphics::Direct2D::*;
use windows::Win32::Graphics::DirectWrite::*;
use windows::Win32::Graphics::Dxgi::Common::*;
use windows::Win32::Graphics::Gdi::HDC;
use windows::Win32::System::LibraryLoader::{GetModuleHandleW, GetProcAddress};
use windows::core::*;
use windows_numerics::{Matrix3x2, Vector2};

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct C {
    pub r: f32,
    pub g: f32,
    pub b: f32,
    pub a: f32,
}
impl C {
    pub const fn hex(v: u32) -> C {
        C { r: (v >> 16 & 255) as f32 / 255.0, g: (v >> 8 & 255) as f32 / 255.0, b: (v & 255) as f32 / 255.0, a: 1.0 }
    }
    /// With this alpha.
    pub const fn a(self, a: f32) -> C {
        C { a, ..self }
    }
    /// With this much of its alpha.
    pub fn fade(self, k: f32) -> C {
        C { a: self.a * k, ..self }
    }
    pub fn mix(self, o: C, k: f32) -> C {
        let f = |a: f32, b: f32| a + (b - a) * k;
        C { r: f(self.r, o.r), g: f(self.g, o.g), b: f(self.b, o.b), a: f(self.a, o.a) }
    }
    fn d(self) -> D2D1_COLOR_F {
        D2D1_COLOR_F { r: self.r, g: self.g, b: self.b, a: self.a }
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Hash)]
pub enum Align {
    #[default]
    Start,
    Center,
    End,
}
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Style {
    pub size: f32,
    pub weight: i32,
    pub color: C,
    pub align: Align,
    /// Every digit is equally wide, so that changing numbers do not dance.
    pub tab: bool,
    /// Several lines.
    pub wrap: bool,
}
impl Style {
    pub const fn new(size: f32, color: C) -> Style {
        Style { size, weight: 400, color, align: Align::Start, tab: false, wrap: false }
    }
    pub const fn weight(self, weight: i32) -> Style {
        Style { weight, ..self }
    }
    pub const fn size(self, size: f32) -> Style {
        Style { size, ..self }
    }
    pub const fn color(self, color: C) -> Style {
        Style { color, ..self }
    }
    pub const fn center(self) -> Style {
        Style { align: Align::Center, ..self }
    }
    pub const fn end(self) -> Style {
        Style { align: Align::End, ..self }
    }
    pub const fn tab(self) -> Style {
        Style { tab: true, ..self }
    }
    pub const fn wrap(self) -> Style {
        Style { wrap: true, ..self }
    }
}

struct Pane {
    bitmap: ID2D1Bitmap,
    full: PxRect,
    /// Pixels of the screen for one of the bitmap.
    k: f32,
    /// How bright the wallpaper is there, 0 to 1.
    pub light: f32,
}
pub struct Gfx {
    f: ID2D1Factory,
    dw: IDWriteFactory,
    rt: ID2D1DCRenderTarget,
    brush: ID2D1SolidColorBrush,
    round: ID2D1StrokeStyle,
    family: Vec<u16>,
    display: Vec<u16>,
    numbers: Option<IDWriteTypography>,
    layouts: HashMap<u64, (IDWriteTextLayout, f32, f32, u32)>,
    ellipsis: HashMap<(u32, i32), IDWriteInlineObject>,
    icons: HashMap<&'static str, ID2D1PathGeometry>,
    images: HashMap<String, (ID2D1Bitmap, u32)>,
    shadows: HashMap<(i32, i32), (ID2D1Bitmap, f32)>,
    panes: HashMap<isize, Pane>,
    gradients: HashMap<[u32; 4], ID2D1GradientStopCollection>,
    frame: u32,
    /// Where the part that is drawn begins in the bitmap, in pixels.
    corner: (f32, f32),
    wine: bool,
    pub scale: f32,
    /// Where the window that is drawn lies on the desktop, and on which screen: glass has to know.
    pub origin: (i32, i32),
    pub screen: isize,
}

fn rf(r: Rect) -> D2D_RECT_F {
    D2D_RECT_F { left: r.x, top: r.y, right: r.r(), bottom: r.b() }
}
fn v2(x: f32, y: f32) -> Vector2 {
    Vector2 { x, y }
}
fn target(f: &ID2D1Factory, gpu: bool) -> Result<ID2D1DCRenderTarget> {
    let p = D2D1_RENDER_TARGET_PROPERTIES {
        r#type: if gpu { D2D1_RENDER_TARGET_TYPE_DEFAULT } else { D2D1_RENDER_TARGET_TYPE_SOFTWARE },
        pixelFormat: D2D1_PIXEL_FORMAT { format: DXGI_FORMAT_B8G8R8A8_UNORM, alphaMode: D2D1_ALPHA_MODE_PREMULTIPLIED },
        dpiX: 96.0,
        dpiY: 96.0,
        ..Default::default()
    };
    // SAFETY: the struct outlives the call.
    unsafe { f.CreateDCRenderTarget(&p) }
}

impl Gfx {
    pub fn new(gpu: bool) -> Result<Gfx> {
        // SAFETY: COM interfaces count their users; all of this stays on one thread.
        unsafe {
            let f: ID2D1Factory = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, None)?;
            let dw: IDWriteFactory = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED)?;
            let rt = target(&f, gpu).or_else(|_| target(&f, false))?;
            rt.SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            rt.SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
            let brush = rt.CreateSolidColorBrush(&C::hex(0).d(), None)?;
            let round = f.CreateStrokeStyle(
                &D2D1_STROKE_STYLE_PROPERTIES {
                    startCap: D2D1_CAP_STYLE_ROUND,
                    endCap: D2D1_CAP_STYLE_ROUND,
                    dashCap: D2D1_CAP_STYLE_ROUND,
                    lineJoin: D2D1_LINE_JOIN_ROUND,
                    miterLimit: 4.0,
                    ..Default::default()
                },
                None,
            )?;
            let mut fonts = None;
            dw.GetSystemFontCollection(&mut fonts, false)?;
            let pick = |names: &[&str]| {
                let has = |n: &str| {
                    let (mut i, mut ok) = (0, BOOL(0));
                    fonts.as_ref().is_some_and(|c| c.FindFamilyName(&HSTRING::from(n), &mut i, &mut ok).is_ok() && ok.as_bool())
                };
                dusk_platform::util::wide(names.iter().find(|n| has(n)).unwrap_or(&"Segoe UI"))
            };
            let numbers =
                dw.CreateTypography().ok().filter(|t| t.AddFontFeature(DWRITE_FONT_FEATURE { nameTag: DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, parameter: 1 }).is_ok());
            Ok(Gfx {
                family: pick(&["Segoe UI Variable Text", "Segoe UI Variable", "Segoe UI", "Inter"]),
                display: pick(&["Segoe UI Variable Display", "Segoe UI Variable", "Segoe UI", "Inter"]),
                numbers,
                f,
                dw,
                rt,
                brush,
                round,
                layouts: Default::default(),
                ellipsis: Default::default(),
                icons: Default::default(),
                images: Default::default(),
                shadows: Default::default(),
                panes: Default::default(),
                gradients: Default::default(),
                frame: 0,
                corner: (0.0, 0.0),
                wine: GetModuleHandleW(w!("ntdll.dll")).is_ok_and(|m| GetProcAddress(m, s!("wine_get_version")).is_some()),
                scale: 1.0,
                origin: (0, 0),
                screen: 0,
            })
        }
    }

    pub fn begin(&mut self, dc: HDC, w: i32, h: i32, scale: f32, clip: Option<Rect>) -> bool {
        self.scale = scale;
        self.frame = self.frame.wrapping_add(1);
        // SAFETY: the bitmap inside the DC is at least w x h.
        unsafe {
            // Whether a target keeps what was in the bitmap is not written anywhere, so only the part that is drawn
            // anew is bound at all. On whole pixels, so that nothing is drawn over its own edge again and again.
            let c = clip.unwrap_or(rect(0.0, 0.0, 1e5, 1e5));
            let p = |v: f32, up: bool, most: i32| (if up { (v * scale).ceil() } else { (v * scale).floor() }).clamp(0.0, most as f32) as i32;
            let mut b = RECT { left: p(c.x, false, w), top: p(c.y, false, h), right: p(c.r(), true, w), bottom: p(c.b(), true, h) };
            if b.right <= b.left || b.bottom <= b.top {
                b = RECT { left: 0, top: 0, right: 1, bottom: 1 }; // what changed lies outside
            }
            self.corner = (b.left as f32, b.top as f32);
            if self.rt.BindDC(dc, &b).is_err() {
                return false;
            }
            self.rt.BeginDraw();
            self.rt.SetTransform(&Matrix3x2 { m11: scale, m12: 0.0, m21: 0.0, m22: scale, m31: -b.left as f32, m32: -b.top as f32 });
            let (x, y) = (b.left as f32 / scale, b.top as f32 / scale);
            self.rt.PushAxisAlignedClip(&D2D_RECT_F { left: x, top: y, right: b.right as f32 / scale, bottom: b.bottom as f32 / scale }, D2D1_ANTIALIAS_MODE_ALIASED);
            self.rt.Clear(None);
        }
        true
    }
    /// False: the target was lost; everything has to be made and drawn again.
    pub fn end(&mut self) -> bool {
        // SAFETY: matches begin.
        let ok = unsafe {
            self.rt.PopAxisAlignedClip();
            self.rt.EndDraw(None, None).is_ok()
        };
        let old = |used: u32, n: u32| self.frame.wrapping_sub(used) > n;
        if self.layouts.len() > 700 {
            let f: Vec<u64> = self.layouts.iter().filter(|(_, v)| old(v.3, 3)).map(|(k, _)| *k).collect();
            f.iter().for_each(|k| {
                self.layouts.remove(k);
            });
        }
        if self.images.len() > 260 {
            let f: Vec<String> = self.images.iter().filter(|(_, v)| old(v.1, 200)).map(|(k, _)| k.clone()).collect();
            f.iter().for_each(|k| {
                self.images.remove(k);
            });
        }
        ok
    }

    // ------------------------------------------------------------- shapes
    fn solid(&self, c: C) -> &ID2D1SolidColorBrush {
        // SAFETY: plain setter.
        unsafe { self.brush.SetColor(&c.d()) };
        &self.brush
    }
    fn gradient(&mut self, a: C, b: C, r: Rect, slant: bool) -> Option<ID2D1LinearGradientBrush> {
        let pack = |c: C| ((c.r * 255.0) as u32) << 24 | ((c.g * 255.0) as u32) << 16 | ((c.b * 255.0) as u32) << 8 | (c.a * 255.0) as u32;
        let key = [pack(a), pack(b), 0, 0];
        if self.gradients.len() > 200 {
            self.gradients.clear();
        }
        // SAFETY: the stops outlive the call.
        unsafe {
            if !self.gradients.contains_key(&key) {
                // Wine forgets to multiply the colours of gradients with their opacity.
                let d = |c: C| if self.wine { C { r: c.r * c.a, g: c.g * c.a, b: c.b * c.a, a: c.a }.d() } else { c.d() };
                let s = [D2D1_GRADIENT_STOP { position: 0.0, color: d(a) }, D2D1_GRADIENT_STOP { position: 1.0, color: d(b) }];
                self.gradients.insert(key, self.rt.CreateGradientStopCollection(&s, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP).ok()?);
            }
            let p = D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES { startPoint: v2(r.x, r.y), endPoint: if slant { v2(r.r(), r.b()) } else { v2(r.x, r.b()) } };
            self.rt.CreateLinearGradientBrush(&p, None, &self.gradients[&key]).ok()
        }
    }
    fn rr(r: Rect, radius: f32) -> D2D1_ROUNDED_RECT {
        let q = radius.min(r.w / 2.0).min(r.h / 2.0);
        D2D1_ROUNDED_RECT { rect: rf(r), radiusX: q, radiusY: q }
    }
    pub fn fill(&mut self, r: Rect, radius: f32, c: C) {
        if c.a <= 0.001 || r.w <= 0.0 || r.h <= 0.0 {
            return;
        }
        // SAFETY: structs outlive the calls; the same for all drawing below.
        unsafe { if radius <= 0.0 { self.rt.FillRectangle(&rf(r), self.solid(c)) } else { self.rt.FillRoundedRectangle(&Self::rr(r, radius), self.solid(c)) } }
    }
    pub fn fill_gradient(&mut self, r: Rect, radius: f32, a: C, b: C, slant: bool) {
        if let Some(g) = self.gradient(a, b, r, slant) {
            unsafe { self.rt.FillRoundedRectangle(&Self::rr(r, radius), &g) }
        }
    }
    pub fn stroke(&mut self, r: Rect, radius: f32, c: C, width: f32) {
        if c.a > 0.001 {
            unsafe { self.rt.DrawRoundedRectangle(&Self::rr(r.inset(width / 2.0, width / 2.0), radius - width / 2.0), self.solid(c), width, None) }
        }
    }
    pub fn stroke_gradient(&mut self, r: Rect, radius: f32, a: C, b: C, width: f32) {
        if let Some(g) = self.gradient(a, b, r, false) {
            unsafe { self.rt.DrawRoundedRectangle(&Self::rr(r.inset(width / 2.0, width / 2.0), radius - width / 2.0), &g, width, None) }
        }
    }
    pub fn circle(&mut self, x: f32, y: f32, r: f32, c: C) {
        unsafe { self.rt.FillEllipse(&D2D1_ELLIPSE { point: v2(x, y), radiusX: r, radiusY: r }, self.solid(c)) }
    }
    pub fn line(&mut self, x1: f32, y1: f32, x2: f32, y2: f32, c: C, width: f32) {
        unsafe { self.rt.DrawLine(v2(x1, y1), v2(x2, y2), self.solid(c), width, &self.round) }
    }
    fn path(&self, build: impl FnOnce(&ID2D1GeometrySink)) -> Option<ID2D1PathGeometry> {
        unsafe {
            let p = self.f.CreatePathGeometry().ok()?;
            let s = p.Open().ok()?;
            build(&s);
            s.Close().ok()?;
            Some(p)
        }
    }
    /// A rectangle with its own radius at each corner, clockwise from the top left.
    fn corners(&self, r: Rect, c: [f32; 4]) -> Option<ID2D1PathGeometry> {
        self.path(|s| unsafe {
            // Quarters of a circle as curves: how far the handles stay away from the corner.
            let h = 1.0 - 0.5523;
            let curve = |a: Vector2, b: Vector2, to: Vector2| s.AddBezier(&D2D1_BEZIER_SEGMENT { point1: a, point2: b, point3: to });
            s.BeginFigure(v2(r.x + c[0], r.y), D2D1_FIGURE_BEGIN_FILLED);
            s.AddLine(v2(r.r() - c[1], r.y));
            curve(v2(r.r() - c[1] * h, r.y), v2(r.r(), r.y + c[1] * h), v2(r.r(), r.y + c[1]));
            s.AddLine(v2(r.r(), r.b() - c[2]));
            curve(v2(r.r(), r.b() - c[2] * h), v2(r.r() - c[2] * h, r.b()), v2(r.r() - c[2], r.b()));
            s.AddLine(v2(r.x + c[3], r.b()));
            curve(v2(r.x + c[3] * h, r.b()), v2(r.x, r.b() - c[3] * h), v2(r.x, r.b() - c[3]));
            s.AddLine(v2(r.x, r.y + c[0]));
            curve(v2(r.x, r.y + c[0] * h), v2(r.x + c[0] * h, r.y), v2(r.x + c[0], r.y));
            s.EndFigure(D2D1_FIGURE_END_CLOSED);
        })
    }
    pub fn fill_corners(&mut self, r: Rect, c: [f32; 4], a: C, b: C) {
        if let (Some(p), Some(g)) = (self.corners(r, c), self.gradient(a, b, r, false)) {
            unsafe { self.rt.FillGeometry(&p, &g, None) }
        }
    }
    /// A line through points, and the area below it down to `base`.
    pub fn graph(&mut self, pts: &[(f32, f32)], base: f32, c: C, width: f32, area: f32) {
        if pts.len() < 2 {
            return;
        }
        let run = |s: &ID2D1GeometrySink| unsafe {
            let v: Vec<Vector2> = pts[1..].iter().map(|p| v2(p.0, p.1)).collect();
            s.AddLines(&v);
        };
        if area > 0.0 {
            let p = self.path(|s| unsafe {
                s.BeginFigure(v2(pts[0].0, pts[0].1), D2D1_FIGURE_BEGIN_FILLED);
                run(s);
                s.AddLine(v2(pts[pts.len() - 1].0, base));
                s.AddLine(v2(pts[0].0, base));
                s.EndFigure(D2D1_FIGURE_END_CLOSED);
            });
            let top = pts.iter().fold(base, |m, p| m.min(p.1));
            if let (Some(p), Some(g)) = (p, self.gradient(c.a(area), c.a(area * 0.08), rect(0.0, top, 1.0, (base - top).max(1.0)), false)) {
                unsafe { self.rt.FillGeometry(&p, &g, None) }
            }
        }
        let p = self.path(|s| unsafe {
            s.BeginFigure(v2(pts[0].0, pts[0].1), D2D1_FIGURE_BEGIN_HOLLOW);
            run(s);
            s.EndFigure(D2D1_FIGURE_END_OPEN);
        });
        if let Some(p) = p {
            unsafe { self.rt.DrawGeometry(&p, self.solid(c), width, &self.round) }
        }
    }
    /// Part of a ring, clockwise from the top; both from 0 to 1.
    pub fn arc(&mut self, x: f32, y: f32, r: f32, from: f32, to: f32, c: C, width: f32) {
        let n = ((to - from).abs() * 96.0).ceil().max(2.0) as i32;
        let v: Vec<(f32, f32)> = (0..=n)
            .map(|i| {
                let t = (from + (to - from) * i as f32 / n as f32) * std::f32::consts::TAU;
                (x + r * t.sin(), y - r * t.cos())
            })
            .collect();
        self.graph(&v, 0.0, c, width, 0.0);
    }
    /// A piece of a ring with straight ends, clockwise from the top; both from 0 to 1.
    #[allow(clippy::too_many_arguments)]
    pub fn ring(&mut self, x: f32, y: f32, out: f32, inner: f32, from: f32, to: f32, c: C) {
        let n = ((to - from).abs() * 120.0).ceil().max(2.0) as i32;
        let at = |r: f32, i: i32| {
            let t = (from + (to - from) * i as f32 / n as f32) * std::f32::consts::TAU;
            v2(x + r * t.sin(), y - r * t.cos())
        };
        let v: Vec<Vector2> = (1..=n).map(|i| at(out, i)).chain((0..=n).rev().map(|i| at(inner, i))).collect();
        let p = self.path(|s| unsafe {
            s.BeginFigure(at(out, 0), D2D1_FIGURE_BEGIN_FILLED);
            s.AddLines(&v);
            s.EndFigure(D2D1_FIGURE_END_CLOSED);
        });
        if let Some(p) = p {
            unsafe { self.rt.FillGeometry(&p, self.solid(c), None) }
        }
    }
    pub fn clip(&mut self, r: Rect) {
        unsafe { self.rt.PushAxisAlignedClip(&rf(r), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE) }
    }
    pub fn unclip(&mut self) {
        unsafe { self.rt.PopAxisAlignedClip() }
    }

    // ------------------------------------------------------------- icons
    pub fn icon(&mut self, name: &str, r: Rect, c: C, width: f32) {
        let Some((key, d)) = ICONS.iter().find(|i| i.0 == name) else { return };
        if !self.icons.contains_key(key) {
            let segs = svg::parse(d);
            let p = self.path(|s| unsafe {
                let mut open = false;
                for g in &segs {
                    match *g {
                        svg::Seg::Move(x, y) => {
                            if open {
                                s.EndFigure(D2D1_FIGURE_END_OPEN);
                            }
                            s.BeginFigure(v2(x, y), D2D1_FIGURE_BEGIN_HOLLOW);
                            open = true;
                        }
                        svg::Seg::Line(x, y) => s.AddLine(v2(x, y)),
                        svg::Seg::Cubic([a, b, c, d, x, y]) => s.AddBezier(&D2D1_BEZIER_SEGMENT { point1: v2(a, b), point2: v2(c, d), point3: v2(x, y) }),
                        svg::Seg::Close => {
                            if open {
                                s.EndFigure(D2D1_FIGURE_END_CLOSED);
                            }
                            open = false;
                        }
                    }
                }
                if open {
                    s.EndFigure(D2D1_FIGURE_END_OPEN);
                }
            });
            let Some(p) = p else { return };
            self.icons.insert(key, p);
        }
        let k = r.w / 24.0;
        let s = self.scale;
        unsafe {
            self.rt.SetTransform(&Matrix3x2 { m11: s * k, m12: 0.0, m21: 0.0, m22: s * k, m31: r.x * s - self.corner.0, m32: r.y * s - self.corner.1 });
            self.rt.DrawGeometry(&self.icons[key], self.solid(c), width / k, &self.round);
            self.rt.SetTransform(&Matrix3x2 { m11: s, m12: 0.0, m21: 0.0, m22: s, m31: -self.corner.0, m32: -self.corner.1 });
        }
    }

    // ------------------------------------------------------------- text
    /// Width and height as well. `w`: as wide as it may get; after that "…", or the next line.
    fn layout(&mut self, t: &str, s: &Style, w: f32) -> Option<(IDWriteTextLayout, f32, f32)> {
        let w = (w * 2.0).round() / 2.0;
        let mut h = std::collections::hash_map::DefaultHasher::new();
        (t, s.size.to_bits(), s.weight, s.align, s.tab, s.wrap, w.to_bits()).hash(&mut h);
        let key = h.finish();
        if let Some(l) = self.layouts.get_mut(&key) {
            l.3 = self.frame;
            return Some((l.0.clone(), l.1, l.2));
        }
        unsafe {
            let family = if s.size >= 20.0 { &self.display } else { &self.family };
            let f = self
                .dw
                .CreateTextFormat(PCWSTR(family.as_ptr()), None, DWRITE_FONT_WEIGHT(s.weight), DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, s.size, w!("en-us"))
                .ok()?;
            let u: Vec<u16> = t.encode_utf16().collect();
            let l = self.dw.CreateTextLayout(&u, &f, w.max(1.0), 1e4).ok()?;
            if dusk_core::text::is_rtl(t) {
                let _ = l.SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
            }
            if s.wrap {
                let _ = l.SetWordWrapping(DWRITE_WORD_WRAPPING_EMERGENCY_BREAK);
            } else {
                let _ = l.SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                let e = (s.size.to_bits(), s.weight);
                if !self.ellipsis.contains_key(&e) {
                    self.ellipsis.insert(e, self.dw.CreateEllipsisTrimmingSign(&f).ok()?);
                }
                let _ = l.SetTrimming(&DWRITE_TRIMMING { granularity: DWRITE_TRIMMING_GRANULARITY_CHARACTER, delimiter: 0, delimiterCount: 0 }, &self.ellipsis[&e]);
            }
            if s.tab
                && let Some(n) = &self.numbers
            {
                let _ = l.SetTypography(n, DWRITE_TEXT_RANGE { startPosition: 0, length: u.len() as u32 });
            }
            let mut m = DWRITE_TEXT_METRICS::default();
            l.GetMetrics(&mut m).ok()?;
            self.layouts.insert(key, (l.clone(), m.widthIncludingTrailingWhitespace, m.height, self.frame));
            Some((l, m.widthIncludingTrailingWhitespace, m.height))
        }
    }
    pub fn measure(&mut self, t: &str, s: &Style, w: f32) -> (f32, f32) {
        if t.is_empty() {
            return (0.0, s.size * 1.3);
        }
        self.layout(t, s, w).map_or((0.0, 0.0), |l| (l.1, l.2))
    }
    /// In the middle of the height of `r`; text with several lines begins at its top. `right`: "start" is on the right.
    pub fn text(&mut self, r: Rect, t: &str, s: &Style, right: bool) -> f32 {
        if t.is_empty() || r.w < 1.0 {
            return 0.0;
        }
        let Some((l, w, h)) = self.layout(t, s, r.w) else { return 0.0 };
        let to_right = match s.align {
            Align::Start => right,
            Align::End => !right,
            Align::Center => false,
        };
        unsafe {
            let own = dusk_core::text::is_rtl(t);
            let _ = l.SetTextAlignment(if s.align == Align::Center {
                DWRITE_TEXT_ALIGNMENT_CENTER
            } else if to_right != own {
                DWRITE_TEXT_ALIGNMENT_TRAILING
            } else {
                DWRITE_TEXT_ALIGNMENT_LEADING
            });
            let y = if s.wrap { r.y } else { r.y + (r.h - h) / 2.0 };
            // On whole pixels small text is sharper.
            let y = (y * self.scale).round() / self.scale;
            self.rt.DrawTextLayout(v2(r.x, y), &l, self.solid(s.color), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        }
        w
    }
    /// Left edge of a letter.
    pub fn caret_x(&mut self, t: &str, s: &Style, i: usize) -> f32 {
        if t.is_empty() {
            return 0.0;
        }
        let Some((l, w, _)) = self.layout(t, s, 1e4) else { return 0.0 };
        let (mut x, mut y, mut m) = (0.0, 0.0, DWRITE_HIT_TEST_METRICS::default());
        let ok = unsafe {
            let _ = l.SetTextAlignment(if dusk_core::text::is_rtl(t) { DWRITE_TEXT_ALIGNMENT_TRAILING } else { DWRITE_TEXT_ALIGNMENT_LEADING });
            l.HitTestTextPosition(i as u32, false, &mut x, &mut y, &mut m).is_ok()
        };
        if ok {
            return x;
        }
        // Wine cannot tell. The text before it is as wide as it is, as long as there is one direction.
        let before: String = String::from_utf16_lossy(&t.encode_utf16().take(i).collect::<Vec<_>>());
        let b = if before.is_empty() { 0.0 } else { self.layout(&before, s, 1e4).map_or(0.0, |l| l.1) };
        if dusk_core::text::is_rtl(t) { w - b } else { b }
    }
    /// Which letter is there.
    pub fn letter_at(&mut self, t: &str, s: &Style, x: f32) -> usize {
        if t.is_empty() {
            return 0;
        }
        let Some((l, ..)) = self.layout(t, s, 1e4) else { return 0 };
        let (mut after, mut inside, mut m) = (BOOL(0), BOOL(0), DWRITE_HIT_TEST_METRICS::default());
        let ok = unsafe {
            let _ = l.SetTextAlignment(if dusk_core::text::is_rtl(t) { DWRITE_TEXT_ALIGNMENT_TRAILING } else { DWRITE_TEXT_ALIGNMENT_LEADING });
            l.HitTestPoint(x, s.size / 2.0, &mut after, &mut inside, &mut m).is_ok()
        };
        if !ok {
            let n = t.encode_utf16().count();
            return (0..=n).min_by_key(|i| ((self.caret_x(t, s, *i) - x).abs() * 10.0) as i32).unwrap_or(0);
        }
        m.textPosition as usize + if after.as_bool() { m.length as usize } else { 0 }
    }

    // ------------------------------------------------------------- pictures
    fn bitmap(&self, px: &[u32], w: u32, h: u32) -> Option<ID2D1Bitmap> {
        if px.len() < (w * h) as usize || w == 0 || h == 0 {
            return None;
        }
        let p = D2D1_BITMAP_PROPERTIES {
            pixelFormat: D2D1_PIXEL_FORMAT { format: DXGI_FORMAT_B8G8R8A8_UNORM, alphaMode: D2D1_ALPHA_MODE_PREMULTIPLIED },
            dpiX: 96.0,
            dpiY: 96.0,
        };
        unsafe { self.rt.CreateBitmap(D2D_SIZE_U { width: w, height: h }, Some(px.as_ptr() as _), w * 4, &p).ok() }
    }
    pub fn put_image(&mut self, key: &str, i: &Image) {
        if let Some(b) = self.bitmap(&i.px, i.w, i.h) {
            self.images.insert(key.into(), (b, self.frame));
        }
    }
    pub fn has_image(&self, key: &str) -> bool {
        self.images.contains_key(key)
    }
    pub fn forget_image(&mut self, key: &str) {
        self.images.remove(key);
    }
    pub fn image_size(&self, key: &str) -> Option<(f32, f32)> {
        let s = unsafe { self.images.get(key)?.0.GetSize() };
        Some((s.width, s.height))
    }
    /// Fills `r` and cuts off what is too much.
    pub fn image(&mut self, key: &str, r: Rect, radius: f32, opacity: f32) -> bool {
        let Some((b, used)) = self.images.get_mut(key) else { return false };
        *used = self.frame;
        unsafe {
            let s = b.GetSize();
            let k = (r.w / s.width).max(r.h / s.height);
            let t = Matrix3x2 { m11: k, m12: 0.0, m21: 0.0, m22: k, m31: r.cx() - s.width * k / 2.0, m32: r.cy() - s.height * k / 2.0 };
            let Ok(br) = self.rt.CreateBitmapBrush(
                &*b,
                Some(&D2D1_BITMAP_BRUSH_PROPERTIES {
                    extendModeX: D2D1_EXTEND_MODE_CLAMP,
                    extendModeY: D2D1_EXTEND_MODE_CLAMP,
                    interpolationMode: D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                }),
                Some(&D2D1_BRUSH_PROPERTIES { opacity, transform: t }),
            ) else {
                return false;
            };
            self.rt.FillRoundedRectangle(&Self::rr(r, radius), &br);
        }
        true
    }

    // ------------------------------------------------------------- glass
    /// The wallpaper of a screen: made small, blurred once, and used by every pane on that screen.
    pub fn set_wallpaper(&mut self, screen: isize, full: PxRect, small: Image, blur_radius: f32, saturation: f32) {
        let mut px = small.px;
        let (w, h) = (small.w as usize, small.h as usize);
        if px.len() < w * h || w == 0 {
            return;
        }
        let k = full.w as f32 / w as f32;
        if blur_radius > 0.0 {
            blur::blur(&mut px, w, h, ((blur_radius * 1.6 / k).round() as usize).max(1));
        }
        blur::saturate(&mut px, saturation);
        let (r, g, b) = blur::average(&px);
        if let Some(bitmap) = self.bitmap(&px, small.w, small.h) {
            self.panes.insert(screen, Pane { bitmap, full, k, light: 0.3 * r + 0.59 * g + 0.11 * b });
        }
    }
    pub fn forget_wallpapers(&mut self) {
        self.panes.clear();
    }
    pub fn brightness(&self, screen: isize) -> f32 {
        self.panes.get(&screen).map_or(0.0, |p| p.light)
    }
    /// The blurred wallpaper as it lies behind this place. False: there is none, and a solid colour has to do.
    fn backdrop(&mut self) -> Option<ID2D1BitmapBrush> {
        let p = self.panes.get(&self.screen)?;
        let k = p.k / self.scale;
        let t =
            Matrix3x2 { m11: k, m12: 0.0, m21: 0.0, m22: k, m31: (p.full.x - self.origin.0) as f32 / self.scale, m32: (p.full.y - self.origin.1) as f32 / self.scale };
        unsafe {
            self.rt
                .CreateBitmapBrush(
                    &p.bitmap,
                    Some(&D2D1_BITMAP_BRUSH_PROPERTIES {
                        extendModeX: D2D1_EXTEND_MODE_CLAMP,
                        extendModeY: D2D1_EXTEND_MODE_CLAMP,
                        interpolationMode: D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                    }),
                    Some(&D2D1_BRUSH_PROPERTIES { opacity: 1.0, transform: t }),
                )
                .ok()
        }
    }
    pub fn glass(&mut self, r: Rect, c: [f32; 4], top: C, bottom: C, solid: bool) {
        if let Some(p) = self.corners(r, c) {
            let back = if solid { None } else { self.backdrop() };
            let (a, b) = if back.is_some() { (top, bottom) } else { (top.a(1.0), bottom.a(1.0)) };
            unsafe {
                if let Some(k) = back {
                    self.rt.FillGeometry(&p, &k, None);
                }
                if let Some(g) = self.gradient(a, b, r, false) {
                    self.rt.FillGeometry(&p, &g, None);
                }
            }
        }
    }
    /// Soft shadow around a rounded rectangle, from one small picture stretched in its middle.
    pub fn shadow(&mut self, r: Rect, radius: f32, spread: f32, opacity: f32) {
        let s = self.scale;
        let (q, b) = ((radius * s) as i32, (spread * s) as i32);
        let size = (q * 2 + b * 3 + 6).max(8) / 2 * 2;
        if !self.shadows.contains_key(&(q, b)) {
            let px = blur::shadow(size as usize, q as f32, b as usize);
            let Some(m) = self.bitmap(&px, size as u32, size as u32) else { return };
            self.shadows.insert((q, b), (m, size as f32));
        }
        let (m, size) = &self.shadows[&(q, b)];
        let cut = (*size / 2.0 - 1.0).floor(); // everything but the two pixels in the middle
        let o = b as f32 * 1.5 / s;
        let (x, y) = ([r.x - o, r.x - o + cut / s, r.r() + o - cut / s, r.r() + o], [r.y - o, r.y - o + cut / s, r.b() + o - cut / s, r.b() + o]);
        let t = [0.0, cut, size - cut, *size];
        for i in 0..3 {
            for j in 0..3 {
                if (i, j) == (1, 1) || x[i + 1] <= x[i] || y[j + 1] <= y[j] {
                    continue;
                }
                let (d, f) =
                    (D2D_RECT_F { left: x[i], top: y[j], right: x[i + 1], bottom: y[j + 1] }, D2D_RECT_F { left: t[i], top: t[j], right: t[i + 1], bottom: t[j + 1] });
                unsafe { self.rt.DrawBitmap(m, Some(&d), opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, Some(&f)) }
            }
        }
    }
}
