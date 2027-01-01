//! Every colour, radius and size of text in one place. Views name what a thing is, never how it looks.
use crate::gfx::{C, Style};
use dusk_core::config::{Appearance, Mode};

/// How much of the wallpaper comes through, from the most to the least.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub enum Glass {
    /// The bar, the dock.
    Shell,
    /// Cards on the desktop.
    Widget,
    /// The side of a window.
    Nav,
    /// Panels that open from the bar, the Start menu.
    Panel,
    /// Where one reads and works.
    Content,
    /// Menus and questions above everything else.
    Float,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Theme {
    pub dark: bool,
    pub solid: bool,
    pub contrast: bool,
    pub motion: bool,
    pub tint: f32,
    pub text: C,
    pub text2: C,
    pub text3: C,
    pub line: C,
    /// A card or field on top of glass.
    pub fill: C,
    pub hover: C,
    pub press: C,
    pub accent: C,
    pub accent2: C,
    pub on_accent: C,
    pub ok: C,
    pub warn: C,
    pub bad: C,
    pub purple: C,
    pub blue: C,
}
pub mod radius {
    pub const CONTROL: f32 = 9.0;
    pub const BUTTON: f32 = 11.0;
    pub const CARD: f32 = 15.0;
    pub const MENU: f32 = 16.0;
    pub const PANEL: f32 = 20.0;
    pub const WIDGET: f32 = 22.0;
    pub const WINDOW: f32 = 24.0;
    pub const DOCK: f32 = 24.0;
    pub const BAR: f32 = 18.0;
}

impl Theme {
    pub fn new(a: &Appearance, windows_dark: bool) -> Theme {
        let dark = match a.mode {
            Mode::Dark => true,
            Mode::Light => false,
            Mode::System => windows_dark,
        };
        let accent = C::hex(a.accent);
        let mut t = if dark {
            Theme {
                dark,
                solid: a.reduce_transparency || a.high_contrast,
                contrast: a.high_contrast,
                motion: !a.reduce_motion,
                tint: a.tint,
                text: C::hex(0xF5F8FF),
                text2: C::hex(0xB8C6DA),
                text3: C::hex(0x8B9AB4),
                line: C::hex(0xFFFFFF).a(0.10),
                fill: C::hex(0xA9C4FF).a(0.065),
                hover: C::hex(0xC4D8FF).a(0.10),
                press: C::hex(0xC4D8FF).a(0.17),
                accent,
                accent2: accent.mix(C::hex(0xFFFFFF), 0.38),
                on_accent: C::hex(0xFFFFFF),
                ok: C::hex(0x65E2B8),
                warn: C::hex(0xFFC478),
                bad: C::hex(0xFF6577),
                purple: C::hex(0xAC91FF),
                blue: C::hex(0x7CC4FF),
            }
        } else {
            Theme {
                dark,
                solid: a.reduce_transparency || a.high_contrast,
                contrast: a.high_contrast,
                motion: !a.reduce_motion,
                tint: a.tint,
                text: C::hex(0x101B30),
                text2: C::hex(0x41506B),
                text3: C::hex(0x66758F),
                line: C::hex(0x17305C).a(0.13),
                fill: C::hex(0xFFFFFF).a(0.45),
                hover: C::hex(0x2A57A5).a(0.09),
                press: C::hex(0x2A57A5).a(0.16),
                accent: accent.mix(C::hex(0x000000), 0.16),
                accent2: accent.mix(C::hex(0x000000), 0.28),
                on_accent: C::hex(0xFFFFFF),
                ok: C::hex(0x0E8A62),
                warn: C::hex(0xA9660B),
                bad: C::hex(0xC92F45),
                purple: C::hex(0x6A4BD8),
                blue: C::hex(0x1B76C9),
            }
        };
        if a.high_contrast {
            let (fg, soft) = if dark { (C::hex(0xFFFFFF), C::hex(0xE4ECFA)) } else { (C::hex(0x000000), C::hex(0x1C2536)) };
            (t.text, t.text2, t.text3, t.line) = (fg, soft, soft, fg.a(0.55));
        }
        t
    }
    /// Colour at the top and at the bottom of a pane of glass, over the blurred wallpaper.
    pub fn glass(&self, g: Glass) -> (C, C) {
        let (top, bottom, a, b) = if self.dark {
            match g {
                Glass::Shell => (0x31426B, 0x14203A, 0.52, 0.62),
                Glass::Widget => (0x2C3A60, 0x131D36, 0.50, 0.62),
                Glass::Nav => (0x4A5A8A, 0x27375F, 0.62, 0.66),
                Glass::Panel => (0x31426A, 0x17233E, 0.74, 0.80),
                Glass::Content => (0x17233F, 0x0D162A, 0.86, 0.89),
                Glass::Float => (0x273757, 0x17233D, 0.91, 0.94),
            }
        } else {
            match g {
                Glass::Shell => (0xFFFFFF, 0xE3ECFB, 0.58, 0.62),
                Glass::Widget => (0xFFFFFF, 0xE6EEFB, 0.60, 0.66),
                Glass::Nav => (0xEAF1FD, 0xD5E2F7, 0.72, 0.76),
                Glass::Panel => (0xFAFCFF, 0xE8EFFB, 0.82, 0.86),
                Glass::Content => (0xFCFDFF, 0xF0F5FD, 0.90, 0.92),
                Glass::Float => (0xFFFFFF, 0xF3F7FE, 0.95, 0.96),
            }
        };
        let k = |x: f32| if self.solid { 1.0 } else { (x + (self.tint - 0.5) * 0.9 * (1.0 - x).max(0.12) * if self.tint > 0.5 { 2.0 } else { 1.6 }).clamp(0.15, 1.0) };
        (C::hex(top).a(k(a)), C::hex(bottom).a(k(b)))
    }
    /// The bright line that light makes on the rim.
    pub fn rim(&self) -> (C, C) {
        if self.contrast {
            (self.text, self.text)
        } else if self.dark {
            (C::hex(0xCFE0FF).a(0.34), C::hex(0xCFE0FF).a(0.15))
        } else {
            (C::hex(0xFFFFFF).a(0.95), C::hex(0x7F97C4).a(0.35))
        }
    }

    pub fn body(&self) -> Style {
        Style::new(14.5, self.text)
    }
    pub fn small(&self) -> Style {
        Style::new(13.0, self.text2)
    }
    pub fn strong(&self) -> Style {
        Style::new(14.5, self.text).weight(550)
    }
    pub fn head(&self) -> Style {
        Style::new(18.0, self.text).weight(550)
    }
    pub fn title(&self) -> Style {
        Style::new(30.0, self.text).weight(550)
    }
}

/// Dusk's own parts and kinds of files have drawn icons: two colours and a sign.
pub fn tile(name: &str) -> Option<(u32, u32, &'static str)> {
    Some(match name {
        "start" => (0x4FB0FF, 0x2F6BF0, "layout-grid"),
        "files" | "folder" => (0xFFC65C, 0xF29A2E, "folder"),
        "tasks" => (0x2FC7B6, 0x17776F, "activity"),
        "settings" => (0x8E9DBB, 0x55627F, "settings"),
        "bin" => (0xB7C9E0, 0x7389A8, "trash-2"),
        "zones" => (0x9C86FF, 0x5E4BD6, "layout-panel-left"),
        "windows" => (0x5AA9FF, 0x3459D8, "app-window"),
        "displays" => (0x58B7F5, 0x2C66C9, "monitor"),
        "clips" => (0x6FC3E8, 0x2E7FB8, "clipboard-list"),
        "timers" => (0xFF9F6B, 0xE0553D, "alarm-clock"),
        "notes" => (0xFFCB5E, 0xF5A02F, "notebook-pen"),
        "image" => (0xF27FA8, 0x8C52D6, "image"),
        "video" => (0x9A7BFF, 0x5B3FD0, "film"),
        "audio" => (0xFF7A9A, 0xE93F6B, "music"),
        "pdf" => (0xFF8484, 0xE44A55, "file-text"),
        "document" => (0x6FB2FF, 0x2F6FE4, "file-text"),
        "sheet" => (0x52CFA0, 0x1F9468, "file-spreadsheet"),
        "archive" => (0xF5B878, 0xCF7F3A, "file-archive"),
        "code" => (0x3BA0F5, 0x2457C5, "code"),
        "program" => (0x7E8FB0, 0x475472, "app-window"),
        "file" => (0x8FA3C4, 0x5B6C8D, "file"),
        "terminal" => (0x343B4C, 0x12161F, "terminal"),
        _ => return None,
    })
}
/// Which of them a file has.
pub fn tile_of(k: dusk_core::files::Kind) -> &'static str {
    use dusk_core::files::Kind::*;
    match k {
        Folder => "folder",
        Image => "image",
        Video => "video",
        Audio => "audio",
        Pdf => "pdf",
        Doc | Text => "document",
        Sheet => "sheet",
        Archive => "archive",
        Code => "code",
        Program => "program",
        Other => "file",
    }
}
