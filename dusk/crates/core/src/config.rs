//! Every setting, with a type and a default. One TOML file; a broken or newer file is set aside, never lost.
use crate::files::SortBy;
use crate::prayer::Place;
use crate::zones::{self, Layout};
use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;
use std::io::Write;
use std::path::{Path, PathBuf};

pub const VERSION: u32 = 1;

macro_rules! settings {
    ($(#[$m:meta])* $name:ident { $($(#[$fm:meta])* $f:ident : $t:ty = $d:expr),* $(,)? }) => {
        $(#[$m])*
        #[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
        #[serde(default)]
        pub struct $name { $($(#[$fm])* pub $f: $t),* }
        impl Default for $name { fn default() -> Self { Self { $($f: $d),* } } }
    };
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
pub enum Mode {
    #[default]
    Dark,
    Light,
    System,
}
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
pub enum Hide {
    #[default]
    Never,
    /// Only while a window needs the room.
    Smart,
    Always,
}
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
pub enum View {
    #[default]
    Details,
    Grid,
    List,
    Columns,
}

settings!(General {
    arabic: bool = false,
    clock_24h: bool = true,
    /// Hides the taskbar of Windows while Dusk runs. Off at first: Dusk starts beside it.
    hide_taskbar: bool = false,
    autostart: bool = false,
    gaming_mode: bool = true,
});
settings!(Appearance {
    mode: Mode = Mode::Dark,
    accent: u32 = 0x409CFF,
    /// On top of the size that follows from the screen.
    scale: f32 = 1.0,
    /// 0 is clear glass, 1 is solid.
    tint: f32 = 0.5,
    blur: f32 = 18.0,
    saturation: f32 = 1.15,
    reduce_transparency: bool = false,
    reduce_motion: bool = false,
    high_contrast: bool = false,
    /// Lets Direct2D use the graphics card for drawing. Needs a restart of Dusk.
    gpu: bool = false,
});
settings!(Bar {
    on: bool = true,
    all_screens: bool = true,
    reserve: bool = true,
    left: Vec<String> = ["app", "media", "prayer"].map(String::from).to_vec(),
    right: Vec<String> = ["search", "displays", "|", "network", "volume", "language", "control", "profile"].map(String::from).to_vec(),
    seconds: bool = false,
});
settings!(Dock { on: bool = true, all_screens: bool = false, icon: f32 = 45.0, magnify: f32 = 0.28, hide: Hide = Hide::Smart, show_running: bool = true });
settings!(
    #[derive(Eq)]
    Pin {
        name: String = String::new(),
        /// "dusk:files" for parts of Dusk, otherwise what Windows opens.
        target: String = String::new(),
        args: String = String::new(),
    }
);
settings!(Widget {
    kind: String = String::new(),
    /// Which display, by its stable name; empty is the main one.
    display: String = String::new(),
    /// From the right and the top of the free area when `right`, otherwise from the left.
    right: bool = true,
    x: f32 = 0.0,
    y: f32 = 0.0,
    locked: bool = false,
});
settings!(Prayer {
    place: Place = Place::default(),
    /// Empty: what is usual in the time zone of this PC.
    method: String = String::new(),
    hanafi: bool = false,
    adjust: [i32; 6] = [0; 6],
    notify_before: i32 = 10,
    hijri_shift: i32 = 0,
});
settings!(Ramadan {
    /// "auto" goes by the Hijri date, "on" and "off" do not ask it.
    mode: String = "auto".into(),
    /// The countdown in the bar: "all" day, "near" (the last hour) or "off".
    bar: String = "all".into(),
    /// Minutes before Fajr.
    imsak: i32 = 10,
    tell: bool = true,
    /// Minutes after Isha; 0 is none.
    tarawih: i32 = 20,
});
settings!(
    /// A card at their time. Off until it is wanted, as in Barq.
    Adhkar {
        on: bool = false,
        morning: bool = true,
        evening: bool = true,
        /// Minutes.
        after_fajr: i32 = 20,
        after_asr: i32 = 20,
        /// The middle of the card on the desktop, once it was moved.
        at: Option<[i32; 2]> = None,
    }
);
settings!(Weather { on: bool = false, fahrenheit: bool = false });
settings!(Zones {
    on: bool = true,
    /// Dragging shows the zones while this key is held: "shift", "ctrl" or "alt".
    key: String = "shift".into(),
    gap: i32 = 18,
    margin: i32 = 16,
    numbers: bool = true,
    layouts: Vec<Layout> = zones::defaults(),
    /// Which layout on which display.
    active: BTreeMap<String, String> = BTreeMap::new(),
});
settings!(Files {
    view: View = View::Details,
    sort: SortBy = SortBy::Name,
    down: bool = false,
    hidden: bool = false,
    preview: bool = false,
    compact_sidebar: bool = false,
    confirm_delete: bool = true,
    /// Folders of the user in the sidebar.
    pins: Vec<String> = vec![],
});
settings!(Tasks { first: String = "overview".into(), interval_ms: u32 = 1000, on_top: bool = false, compact: bool = false, alerts: bool = true });
settings!(
    /// Currencies in Start. Off at first: the rates come from the internet.
    Money { on: bool = false, home: String = "JOD".into(), second: String = "USD".into() }
);
settings!(Clipboard {
    on: bool = true,
    most: usize = 25,
    /// What is chosen goes into the window in front at once.
    paste: bool = true,
});
settings!(Daily {
    /// Plain words that do something, in Start.
    orders: bool = true,
    /// The time in the bar makes room for what just changed.
    island: bool = true,
    sound: bool = true,
    focus_min: u32 = 25,
    break_min: u32 = 5,
    /// Every 20 minutes: look away for a moment.
    eyes: bool = false,
    /// Shows in the bar who has the camera or the microphone.
    uses: bool = true,
    /// Tells when a program adds itself to what starts with Windows.
    newcomers: bool = true,
    /// Top left, top right, bottom left, bottom right: what resting the mouse there does.
    corners: [String; 4] = Default::default(),
    cities: Vec<String> = ["amman", "london", "newyork"].map(String::from).to_vec(),
    /// Folder for the photo card.
    photos: String = String::new(),
});
settings!(
    /// Warmer displays in the evening. Off at first.
    Night {
        on: bool = false,
        /// 0 to 1.
        warm: f32 = 0.5,
        /// From Maghrib to Fajr, once the town is known; otherwise between the two times below.
        sun: bool = true,
        /// Minutes after midnight.
        from: i32 = 19 * 60,
        to: i32 = 6 * 60,
        /// Minutes from one to the other.
        slow: i32 = 45,
        /// A game gets its real colors.
        games: bool = true,
    }
);
settings!(
    /// Where a window stood, in thousandths of the free area of its display.
    Spot { display: String = String::new(), at: [i32; 4] = [0; 4], max: bool = false }
);
settings!(ModeApp {
    name: String = String::new(),
    /// The program itself: by this its windows are known.
    path: String = String::new(),
    /// What starts it, if that is something else, as with apps from the Store.
    target: String = String::new(),
    args: String = String::new(),
    spots: Vec<Spot> = vec![],
});
settings!(ModeSet {
    id: String = String::new(),
    /// Empty: the name it has from the start, in the language of Dusk.
    name: String = String::new(),
    icon: String = String::new(),
    /// Percent; below 0 the sound stays as it is.
    volume: i32 = -1,
    /// "dark", "light" or nothing.
    look: String = String::new(),
    /// A picture for all displays.
    wall: String = String::new(),
    quiet: bool = false,
    apps: Vec<ModeApp> = vec![],
});
settings!(Modes {
    /// Ctrl+Alt+1 and so on.
    keys: bool = true,
    /// Windows go to where they stood.
    place: bool = true,
    now: String = String::new(),
    /// How things were before the first mode: the way back.
    was: BTreeMap<String, String> = BTreeMap::new(),
    list: Vec<ModeSet> = default_modes(),
});
settings!(Keys {
    start: String = "Ctrl+Alt+Space".into(),
    windows: String = "Ctrl+Alt+W".into(),
    displays: String = "Ctrl+Alt+D".into(),
    tasks: String = "Ctrl+Shift+Alt+T".into(),
    files: String = "Ctrl+Alt+E".into(),
    recover: String = "Ctrl+Alt+Shift+R".into(),
    clips: String = "Ctrl+Alt+V".into(),
    /// Pastes without colors, sizes and links.
    plain: String = "Ctrl+Alt+Shift+V".into(),
    mic: String = "Ctrl+Alt+M".into(),
    /// Turns the selected text into the other keyboard language.
    twist: String = "Ctrl+Alt+K".into(),
    /// With an arrow: the window in front goes to the next zone. Empty switches it off.
    snap: String = "Ctrl+Alt".into(),
});
#[derive(Clone, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(default)]
pub struct Note {
    pub text: String,
    pub done: bool,
}

settings!(
    /// What one display has for itself.
    Display { scale: f32 = 1.0, bar: bool = true, dock: bool = true }
);
settings!(Config {
    version: u32 = VERSION,
    /// What was taken over from Barq already.
    imported: bool = false,
    general: General = General::default(),
    appearance: Appearance = Appearance::default(),
    bar: Bar = Bar::default(),
    dock: Dock = Dock::default(),
    prayer: Prayer = Prayer::default(),
    weather: Weather = Weather::default(),
    zones: Zones = Zones::default(),
    files: Files = Files::default(),
    tasks: Tasks = Tasks::default(),
    keys: Keys = Keys::default(),
    money: Money = Money::default(),
    clipboard: Clipboard = Clipboard::default(),
    daily: Daily = Daily::default(),
    /// No songs, hints and offers; what was asked for (timers, reminders, prayers) still comes.
    quiet: bool = false,
    night: Night = Night::default(),
    ramadan: Ramadan = Ramadan::default(),
    adhkar: Adhkar = Adhkar::default(),
    modes: Modes = Modes::default(),
    /// By the stable name of the display, so they come back with it.
    displays: BTreeMap<String, Display> = BTreeMap::new(),
    pins: Vec<Pin> = default_pins(),
    start_pins: Vec<Pin> = vec![],
    widgets: Vec<Widget> = ["clock", "prayer", "notes"].iter().enumerate()
        .map(|(i, k)| Widget { kind: k.to_string(), x: 44.0, y: 50.0 + [0.0, 162.0, 334.0][i], ..Default::default() }).collect(),
    notes: Vec<Note> = vec![],
    /// Where windows of Dusk were last.
    places: BTreeMap<String, crate::geom::PxRect> = BTreeMap::new(),
});

pub fn default_modes() -> Vec<ModeSet> {
    [("work", "briefcase"), ("study", "book-open"), ("play", "gamepad-2")]
        .map(|(id, icon)| ModeSet { id: id.into(), icon: icon.into(), quiet: id == "study", ..Default::default() })
        .to_vec()
}
pub fn default_pins() -> Vec<Pin> {
    [("File Explorer", "dusk:files"), ("Task Manager", "dusk:tasks"), ("Settings", "dusk:settings")]
        .map(|(a, b)| Pin { name: a.into(), target: b.into(), args: String::new() })
        .to_vec()
}

#[derive(Debug, PartialEq)]
pub enum Loaded {
    Fine,
    New,
    /// It could not be read; it lies beside as this file, and the last good copy was used if there is one.
    Broken(PathBuf),
}

impl Config {
    pub fn load(path: &Path) -> (Config, Loaded) {
        let read = |p: &Path| std::fs::read_to_string(p).ok().map(|s| s.parse::<toml::Table>().ok().and_then(migrate));
        match read(path) {
            None => (Config::default(), Loaded::New),
            Some(Some(c)) => (c, Loaded::Fine),
            Some(None) => {
                let aside = path.with_extension("broken.toml");
                let _ = std::fs::copy(path, &aside);
                (read(&path.with_extension("backup.toml")).flatten().unwrap_or_default(), Loaded::Broken(aside))
            }
        }
    }
    pub fn to_toml(&self) -> Result<String, String> {
        toml::to_string_pretty(self).map_err(|e| e.to_string())
    }
    pub fn from_toml(s: &str) -> Option<Config> {
        s.parse::<toml::Table>().ok().and_then(migrate)
    }
    /// Written beside and then swapped in, so that a power cut leaves the old or the new file, never half of one.
    pub fn save(&self, path: &Path) -> Result<(), String> {
        let text = self.to_toml()?;
        if let Some(d) = path.parent() {
            std::fs::create_dir_all(d).map_err(|e| e.to_string())?;
        }
        if path.exists() {
            let _ = std::fs::copy(path, path.with_extension("backup.toml"));
        }
        let tmp = path.with_extension("tmp");
        let write = || -> std::io::Result<()> {
            let mut f = std::fs::File::create(&tmp)?;
            f.write_all(text.as_bytes())?;
            f.sync_all()?;
            std::fs::rename(&tmp, path)
        };
        write().map_err(|e| e.to_string())
    }
    /// Values out of their range come from a file edited by hand.
    fn tidy(mut self) -> Config {
        let a = &mut self.appearance;
        let num = |v: f32, lo: f32, hi: f32, def: f32| if v.is_finite() { v.clamp(lo, hi) } else { def };
        a.scale = num(a.scale, 0.6, 1.6, 1.0);
        a.tint = num(a.tint, 0.0, 1.0, 0.5);
        a.blur = num(a.blur, 0.0, 60.0, 18.0);
        a.saturation = num(a.saturation, 0.0, 2.0, 1.15);
        self.displays.values_mut().for_each(|d| d.scale = num(d.scale, 0.6, 1.6, 1.0));
        self.dock.icon = num(self.dock.icon, 24.0, 80.0, 45.0);
        self.dock.magnify = num(self.dock.magnify, 0.0, 1.0, 0.28);
        self.tasks.interval_ms = self.tasks.interval_ms.clamp(250, 10_000);
        self.clipboard.most = self.clipboard.most.clamp(5, 200);
        self.daily.focus_min = self.daily.focus_min.clamp(5, 180);
        self.daily.break_min = self.daily.break_min.clamp(1, 60);
        self.daily.cities.retain(|c| crate::cities::by_id(c).is_some());
        let n = &mut self.night;
        n.warm = num(n.warm, 0.05, 1.0, 0.5);
        (n.from, n.to, n.slow) = (n.from.rem_euclid(1440), n.to.rem_euclid(1440), n.slow.clamp(0, 120));
        (self.ramadan.imsak, self.ramadan.tarawih) = (self.ramadan.imsak.clamp(0, 30), self.ramadan.tarawih.clamp(0, 120));
        (self.adhkar.after_fajr, self.adhkar.after_asr) = (self.adhkar.after_fajr.clamp(0, 120), self.adhkar.after_asr.clamp(0, 120));
        self.modes.list.retain(|m| !m.id.is_empty());
        self.modes.list.truncate(9);
        self.zones.gap = self.zones.gap.clamp(0, 80);
        self.zones.margin = self.zones.margin.clamp(0, 80);
        self.zones.layouts.retain(Layout::valid);
        if self.zones.layouts.is_empty() {
            self.zones.layouts = zones::defaults();
        }
        self
    }
    pub fn display(&self, id: &str) -> Display {
        self.displays.get(id).cloned().unwrap_or_default()
    }
    pub fn layout_for(&self, display: &str, portrait: bool) -> &Layout {
        let l = &self.zones.layouts;
        let want = self.zones.active.get(display).map(String::as_str).unwrap_or(if portrait { "Rows" } else { "Focus" });
        l.iter().find(|x| x.name == want).unwrap_or(&l[0])
    }
}

/// Older files are brought up step by step; a file from a newer Dusk is not touched.
fn migrate(t: toml::Table) -> Option<Config> {
    let v = t.get("version").and_then(|v| v.as_integer()).unwrap_or(1);
    if v > VERSION as i64 {
        return None;
    }
    // Version 1 is the first. The next one changes `t` here.
    let mut c: Config = t.try_into().ok()?;
    c.version = VERSION;
    Some(c.tidy())
}

#[cfg(test)]
mod tests {
    use super::*;
    fn dir(n: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("dusk-test-{n}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        d
    }
    #[test]
    fn round_trip_and_defaults() {
        let p = dir("rt").join("dusk.toml");
        assert_eq!(Config::load(&p), (Config::default(), Loaded::New));
        let mut c = Config::default();
        c.notes.push(Note { text: "ملاحظة \"1\"".into(), done: true });
        c.zones.active.insert("DISPLAY\\X".into(), "Rows".into());
        c.save(&p).unwrap();
        assert_eq!(Config::load(&p), (c, Loaded::Fine));
    }
    #[test]
    fn broken_file_is_kept_and_the_backup_used() {
        let p = dir("broken").join("dusk.toml");
        let mut c = Config::default();
        c.general.arabic = true;
        c.save(&p).unwrap();
        c.save(&p).unwrap();
        std::fs::write(&p, "version = [[").unwrap();
        let (got, how) = Config::load(&p);
        assert!(got.general.arabic);
        let Loaded::Broken(aside) = how else { panic!() };
        assert_eq!(std::fs::read_to_string(aside).unwrap(), "version = [[");
    }
    #[test]
    fn parts_and_wild_values() {
        let c = Config::from_toml("[appearance]\nscale = 99\nblur = nan\n[tasks]\ninterval_ms = 1\n[zones]\nlayouts = []").unwrap();
        assert_eq!((c.appearance.scale, c.appearance.blur, c.tasks.interval_ms), (1.6, 18.0, 250));
        assert!(!c.zones.layouts.is_empty() && c.dock.on);
        assert!(Config::from_toml("version = 99").is_none());
    }
}
