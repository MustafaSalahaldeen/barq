//! File Explorer: where it is, what is chosen and what is done with it. How it looks is in `files_view`.
use crate::chrome::Chrome;
use crate::shell::{Act, Cx, Item as Entry, Slot, View, taken};
use dusk_core::config::{Pin, View as Look};
use dusk_core::edit::Edit;
use dusk_core::files::{self as core, Item, Kind, SortBy, kind};
use dusk_platform::files::{self as disk, Answer, Job, Trouble, Watcher};
use dusk_platform::input;
use dusk_ui::ui::vk;
use dusk_ui::*;
use std::collections::{BTreeSet, HashMap};
use std::sync::atomic::{AtomicBool, AtomicU8, Ordering::*};
use std::sync::{Arc, Mutex};
use std::time::Instant;

pub type Listed = Result<Vec<Item>, Trouble>;
/// One folder that is shown. "home", "gallery", "pc", "network" and "bin" are not folders but work like ones.
pub struct Pane {
    pub place: String,
    back: Vec<String>,
    next: Vec<String>,
    raw: Vec<Item>,
    pub items: Vec<Item>,
    pub bad: Option<Trouble>,
    slot: Option<Slot<Listed>>,
    pub since: Instant,
    dirty: Arc<AtomicBool>,
    watch: Option<Watcher>,
    pub sel: BTreeSet<String>,
    pub at: usize,
    pub anchor: usize,
    /// To be chosen as soon as it is there, and whether its name is to be typed.
    wanted: Option<(String, bool)>,
    pub find: Edit,
    hits: Arc<Mutex<Vec<Item>>>,
    stop: Arc<AtomicU8>,
    seen: usize,
    pub only: usize,
    pub when: usize,
    pub number: u64,
    /// Where a frame around several things began.
    pub band: Option<((f32, f32), BTreeSet<String>)>,
    pub fresh: bool,
}
pub const SPECIAL: [&str; 5] = ["home", "gallery", "pc", "network", "bin"];
impl Drop for Pane {
    fn drop(&mut self) {
        self.stop.store(1, Relaxed);
    }
}
impl Pane {
    pub fn new(place: &str, number: u64, cx: &Cx) -> Pane {
        let mut p = Pane {
            place: place.into(),
            back: vec![],
            next: vec![],
            raw: vec![],
            items: vec![],
            bad: None,
            slot: None,
            since: Instant::now(),
            dirty: Default::default(),
            watch: None,
            sel: Default::default(),
            at: 0,
            anchor: 0,
            wanted: None,
            find: Edit::default(),
            hits: Default::default(),
            stop: Arc::new(AtomicU8::new(2)),
            seen: 0,
            only: 0,
            when: 0,
            number,
            band: None,
            fresh: true,
        };
        p.enter(cx);
        p
    }
    pub fn real(&self) -> bool {
        !SPECIAL.contains(&self.place.as_str())
    }
    pub fn loading(&self) -> bool {
        self.slot.is_some() && self.fresh
    }
    pub fn looking(&self) -> bool {
        self.stop.load(Relaxed) == 0
    }
    pub fn searching(&self) -> bool {
        !self.find.text().trim().is_empty()
    }
    fn enter(&mut self, cx: &Cx) {
        self.stop.store(2, Relaxed);
        self.find = Edit::default();
        (self.sel, self.at, self.anchor, self.band) = (Default::default(), 0, 0, None);
        (self.raw, self.items, self.bad, self.only, self.when) = (vec![], vec![], None, 0, 0);
        self.fresh = true;
        self.dirty = Default::default();
        self.watch = self.real().then(|| {
            let (d, tell) = (self.dirty.clone(), cx.work.nudge("files"));
            Watcher::new(&self.place, move || {
                d.store(true, Relaxed);
                tell();
            })
        });
        self.load(cx);
    }
    pub fn load(&mut self, cx: &Cx) {
        self.since = Instant::now();
        let p = self.place.clone();
        let recent = cx.recent.clone();
        self.slot = Some(cx.work.slot("files", move || match p.as_str() {
            "home" => Ok(recent.iter().filter_map(|r| disk::item(&r.0)).collect()),
            "pc" | "network" => Ok(vec![]),
            "bin" => Ok(disk::recycle_bin()),
            "gallery" => {
                let mut v = vec![];
                if let Some(d) = disk::known().into_iter().find(|k| k.0 == "Pictures") {
                    disk::search(&d.1, "", &AtomicU8::new(0), &mut |i| {
                        if matches!(kind(&i.name, i.dir), Kind::Image | Kind::Video) && !i.hidden && core::ext(&i.name) != "ico" {
                            v.push(i);
                        }
                        v.len() < 5000
                    });
                }
                Ok(v)
            }
            p => disk::list(p),
        }));
    }
    /// What other threads brought. True: a name is to be typed now.
    fn poll(&mut self, cx: &Cx) -> Option<String> {
        if let Some(s) = &self.slot
            && let Some(r) = taken(s)
        {
            self.slot = None;
            self.fresh = false;
            match r {
                Ok(v) => (self.raw, self.bad) = (v, None),
                Err(t) => (self.raw, self.bad) = (vec![], Some(t)),
            }
            self.arrange(cx);
        }
        if self.slot.is_none() && self.dirty.swap(false, Relaxed) {
            self.load(cx);
        }
        let n = self.hits.lock().unwrap_or_else(|e| e.into_inner()).len();
        if self.searching() && n != self.seen {
            self.seen = n;
            self.arrange(cx);
        }
        if let Some((p, edit)) = &self.wanted
            && let Some(i) = self.items.iter().position(|i| i.path.eq_ignore_ascii_case(p))
        {
            let (p, edit) = (self.items[i].path.clone(), *edit);
            (self.sel, self.at, self.anchor, self.wanted) = ([p.clone()].into(), i, i, None);
            return edit.then_some(p);
        }
        None
    }
    pub fn arrange(&mut self, cx: &Cx) {
        let c = &cx.cfg.files;
        let mut v = if self.searching() { self.hits.lock().unwrap_or_else(|e| e.into_inner()).clone() } else { self.raw.clone() };
        v.retain(|i| self.place == "bin" || c.hidden || !(i.hidden || i.system));
        if self.searching() {
            let today = dusk_core::dates::number(cx.now.day);
            v.retain(|i| {
                let k = kind(&i.name, i.dir);
                let what = match self.only {
                    1 => k == Kind::Image,
                    2 => matches!(k, Kind::Doc | Kind::Pdf | Kind::Sheet | Kind::Text),
                    3 => i.dir,
                    _ => true,
                };
                let age = today - dusk_core::dates::number(dusk_core::dates::from_filetime(i.modified).day);
                what && match self.when {
                    1 => age <= 0,
                    2 => age < 7,
                    3 => age < 31,
                    _ => true,
                }
            });
        }
        match self.place.as_str() {
            "home" if !self.searching() => {} // newest first already
            "gallery" if !self.searching() => core::sort(&mut v, SortBy::Modified, true),
            _ => core::sort(&mut v, c.sort, c.down),
        }
        let keep = self.items.get(self.at).map(|i| i.path.clone());
        self.items = v;
        let there: BTreeSet<&String> = self.items.iter().map(|i| &i.path).collect();
        self.sel.retain(|p| there.contains(p));
        self.at = keep.and_then(|k| self.items.iter().position(|i| i.path == k)).unwrap_or(0);
        self.anchor = self.anchor.min(self.items.len().saturating_sub(1));
    }
    pub fn look(&mut self, cx: &Cx, everywhere: bool) {
        self.stop.store(1, Relaxed);
        self.hits = Default::default();
        self.seen = 0;
        self.sel.clear();
        let q = self.find.text().trim().to_string();
        if q.is_empty() {
            self.stop.store(2, Relaxed);
            return self.arrange(cx);
        }
        self.items.clear();
        let stop = Arc::new(AtomicU8::new(0));
        self.stop = stop.clone();
        let (out, place, tell) = (self.hits.clone(), self.place.clone(), cx.work.nudge("files"));
        let drives: Vec<String> = cx.drives.iter().filter(|d| d.total > 0).map(|d| format!("{}\\", d.letter.trim_end_matches('\\'))).collect();
        cx.work.run(
            move || {
                std::thread::sleep(std::time::Duration::from_millis(160)); // somebody is still typing
                let real = !SPECIAL.contains(&place.as_str());
                let dirs = if everywhere || place == "pc" {
                    drives
                } else if real {
                    vec![place]
                } else {
                    disk::known().into_iter().filter(|k| place != "gallery" || k.0 == "Pictures").map(|k| k.1).collect()
                };
                let mut last = Instant::now();
                for d in dirs {
                    disk::search(&d, &q, &stop, &mut |i| {
                        let mut v = out.lock().unwrap_or_else(|e| e.into_inner());
                        v.push(i);
                        if last.elapsed().as_millis() > 200 {
                            last = Instant::now();
                            tell();
                        }
                        v.len() < 5000
                    });
                }
                let _ = stop.compare_exchange(0, 2, Relaxed, Relaxed);
            },
            |_, cx, _| {
                cx.redraw.insert("files");
            },
        );
    }
    pub fn chosen(&self) -> Vec<Item> {
        self.items.iter().filter(|i| self.sel.contains(&i.path)).cloned().collect()
    }
    pub fn pick(&mut self, i: usize, ctrl: bool, shift: bool) {
        let Some(p) = self.items.get(i).map(|i| i.path.clone()) else { return };
        if shift {
            let (a, b) = (self.anchor.min(i), self.anchor.max(i));
            if !ctrl {
                self.sel.clear();
            }
            self.sel.extend(self.items[a.min(self.items.len())..=b.min(self.items.len() - 1)].iter().map(|i| i.path.clone()));
        } else {
            if ctrl {
                if !self.sel.remove(&p) {
                    self.sel.insert(p);
                }
            } else {
                self.sel = [p].into();
            }
            self.anchor = i;
        }
        self.at = i;
    }
}
pub struct Tab {
    pub a: Pane,
    pub b: Option<Pane>,
    pub right: bool,
}
impl Tab {
    pub fn pane(&mut self) -> &mut Pane {
        match &mut self.b {
            Some(b) if self.right => b,
            _ => &mut self.a,
        }
    }
}
pub struct Props {
    pub item: Item,
    pub count: usize,
    pub readonly: bool,
    pub size: Option<(u64, u64)>,
    pub size_slot: Slot<(u64, u64)>,
    pub stop: Arc<AtomicU8>,
    pub dims: Slot<Option<(u32, u32)>>,
    pub dim: Option<(u32, u32)>,
}
impl Drop for Props {
    fn drop(&mut self) {
        self.stop.store(1, Relaxed);
    }
}
pub enum Ask {
    Delete(Vec<Item>, bool),
    EmptyBin,
    Props(Box<Props>),
    Pick { from: Vec<String>, moving: bool, at: String, slot: Option<Slot<Listed>>, dirs: Vec<(String, String)>, sel: Option<String> },
    Extract(String, Edit),
    Share(Vec<Item>),
}
pub struct Run {
    pub job: Arc<Job>,
    pub from: Vec<String>,
    told: bool,
}
enum Done {
    Nothing,
    Renamed(String, String),
    Made(String),
}
/// What the preview knows about one file.
#[derive(Default)]
pub struct Peek {
    pub path: String,
    pub dims: Option<(u32, u32)>,
    pub text: String,
    slot: Option<Slot<(Option<(u32, u32)>, String)>>,
}
pub struct Files {
    pub chrome: Chrome,
    pub tabs: Vec<Tab>,
    pub tab: usize,
    count: u64,
    pub known: Vec<(&'static str, String)>,
    pub counts: HashMap<String, u64>,
    count_slot: Option<Slot<Vec<(String, u64)>>>,
    counted: Option<Instant>,
    pub cloud: Option<String>,
    pub address: Option<Edit>,
    pub rename: Option<(String, Edit)>,
    pub ask: Option<Ask>,
    pub runs: Vec<Run>,
    pub show: bool,
    pub apply_all: bool,
    ops: Vec<Slot<Result<Done, String>>>,
    undo: Vec<Vec<(String, String)>>,
    pub drag: Option<Vec<String>>,
    pub targets: Vec<(Rect, String)>,
    pub peek: Peek,
    /// Lists of the folders above, for the columns.
    pub above: HashMap<String, (Option<Slot<Listed>>, Vec<Item>)>,
    typed: (String, Option<Instant>),
    pub menu_for: Vec<Item>,
    pub menu_side: Option<String>,
    /// The pane whose chosen thing has to be seen.
    pub show_at: Option<u64>,
}
pub fn known_name<'a>(cx: &Cx, n: &'a str) -> &'a str {
    match (cx.ar(), n) {
        (false, _) => n,
        (_, "Desktop") => "سطح المكتب",
        (_, "Downloads") => "التنزيلات",
        (_, "Documents") => "المستندات",
        (_, "Pictures") => "الصور",
        (_, "Music") => "الموسيقى",
        (_, "Videos") => "الفيديو",
        _ => n,
    }
}
pub fn words(cx: &Cx, t: Trouble) -> String {
    match t {
        Trouble::Denied => cx.t("You do not have permission for this", "ليس لديك إذن لذلك").into(),
        Trouble::Missing => cx.t("It is not there any more", "لم يعد موجودًا").into(),
        Trouble::InUse => cx.t("Another program is using it", "يستخدمه برنامج آخر").into(),
        Trouble::Full => cx.t("There is not enough space", "المساحة غير كافية").into(),
        Trouble::Offline => cx.t("The drive or network is not connected", "القرص أو الشبكة غير متصل").into(),
        Trouble::Exists => cx.t("There is something with this name already", "يوجد شيء بهذا الاسم").into(),
        Trouble::Cancelled => cx.t("Cancelled", "أُلغي").into(),
        t => t.words(),
    }
}
/// A folder written by hand, in any of the usual ways; where a program or file was given, the folder around it.
fn place_of(arg: &str) -> String {
    let a = arg.trim().trim_matches('"').replace('/', "\\");
    let a = a.strip_suffix(':').filter(|b| SPECIAL.contains(b)).unwrap_or(&a);
    if a.is_empty() {
        return "home".into();
    }
    if SPECIAL.contains(&a) {
        return a.into();
    }
    if a.len() == 2 && a.ends_with(':') {
        return format!("{a}\\");
    }
    if std::path::Path::new(a).is_file() { core::parent(a).unwrap_or_else(|| a.into()) } else { a.into() }
}

impl Files {
    pub fn new(arg: &str, cx: &mut Cx) -> Files {
        if cx.recent.is_empty() {
            cx.fetch_recent();
        }
        let p = Pane::new(&place_of(arg), 0, cx);
        Files {
            chrome: Chrome::default(),
            tabs: vec![Tab { a: p, b: None, right: false }],
            tab: 0,
            count: 1,
            known: disk::known(),
            counts: Default::default(),
            count_slot: None,
            counted: None,
            cloud: disk::cloud(),
            address: None,
            rename: None,
            ask: None,
            runs: vec![],
            show: true,
            apply_all: false,
            ops: vec![],
            undo: vec![],
            drag: None,
            targets: vec![],
            peek: Peek::default(),
            above: Default::default(),
            typed: Default::default(),
            menu_for: vec![],
            menu_side: None,
            show_at: None,
        }
    }
    pub fn pane(&mut self) -> &mut Pane {
        let t = self.tab.min(self.tabs.len() - 1);
        self.tabs[t].pane()
    }
    pub fn number(&mut self) -> u64 {
        self.count += 1;
        self.count
    }
    pub fn go(&mut self, cx: &Cx, to: &str) {
        let to = if to.eq_ignore_ascii_case(self.cloud.as_deref().unwrap_or("?")) { to.to_string() } else { place_of(to) };
        let p = self.pane();
        if p.place != to {
            let old = std::mem::replace(&mut p.place, to);
            p.back.push(old);
            p.next.clear();
        }
        p.enter(cx);
        (self.rename, self.address) = (None, None);
    }
    pub fn can(&mut self) -> (bool, bool, bool) {
        let p = self.pane();
        (!p.back.is_empty(), !p.next.is_empty(), p.real())
    }
    pub fn step(&mut self, cx: &Cx, forward: bool) {
        let p = self.pane();
        if p.searching() && !forward {
            p.find = Edit::default();
            p.look(cx, false);
            return;
        }
        let Some(to) = (if forward { p.next.pop() } else { p.back.pop() }) else { return };
        let old = std::mem::replace(&mut p.place, to);
        if forward {
            p.back.push(old.clone())
        } else {
            p.next.push(old.clone())
        }
        p.enter(cx);
        p.wanted = Some((old, false));
        (self.rename, self.address) = (None, None);
    }
    pub fn up(&mut self, cx: &Cx) {
        let p = self.pane();
        if p.real() {
            let old = p.place.clone();
            self.go(cx, &core::parent(&old).unwrap_or_else(|| "pc".into()));
            self.pane().wanted = Some((old.trim_end_matches('\\').into(), false));
        }
    }
    pub fn new_tab(&mut self, cx: &Cx, to: &str) {
        let n = self.number();
        self.tabs.push(Tab { a: Pane::new(&place_of(to), n, cx), b: None, right: false });
        self.tab = self.tabs.len() - 1;
    }
    pub fn close_tab(&mut self, cx: &mut Cx, i: usize) {
        if self.tabs.len() == 1 {
            return cx.act(Act::CloseMe);
        }
        self.tabs.remove(i);
        if self.tab >= i && self.tab > 0 {
            self.tab -= 1;
        }
    }
    pub fn split(&mut self, cx: &Cx, to: Option<&str>) {
        let n = self.number();
        let t = self.tab;
        let place = self.pane().place.clone();
        let t = &mut self.tabs[t];
        if t.b.is_some() && to.is_none() {
            let b = t.b.take();
            if t.right
                && let Some(b) = b
            {
                t.a = b; // the side that was used stays
            }
            t.right = false;
        } else {
            t.b = Some(Pane::new(to.unwrap_or(&place), n, cx));
            t.right = true;
        }
    }
    pub fn open_item(&mut self, cx: &mut Cx, i: &Item) {
        if self.pane().place == "bin" {
            return self.props(cx, std::slice::from_ref(i));
        }
        if i.dir {
            self.go(cx, &i.path);
        } else {
            let p = Pin { name: i.name.clone(), target: i.path.clone(), args: String::new() };
            cx.act(Act::Open(p));
        }
    }
    pub fn open_chosen(&mut self, cx: &mut Cx) {
        let v = self.pane().chosen();
        if let [one] = &v[..] {
            self.open_item(cx, &one.clone());
        } else {
            for i in v.iter().filter(|i| !i.dir).take(15) {
                cx.act(Act::Open(Pin { name: i.name.clone(), target: i.path.clone(), args: String::new() }));
            }
        }
    }

    // ------------------------------------------------------------------ doing things
    fn op(&mut self, cx: &Cx, f: impl FnOnce() -> Result<Done, String> + Send + 'static) {
        self.ops.push(cx.work.slot("files", f));
    }
    pub fn transfer(&mut self, cx: &mut Cx, from: Vec<String>, to: String, moving: bool) {
        if from.is_empty() || SPECIAL.contains(&to.as_str()) {
            return;
        }
        if let Some(p) = from.iter().find(|p| std::path::Path::new(p).is_dir() && core::into_itself(p, &to)) {
            return cx.say(format!("{}: {}", p.rsplit('\\').next().unwrap_or(p), cx.t("a folder cannot go into itself", "لا يمكن وضع المجلد داخل نفسه")));
        }
        let job = Job::start(from.clone(), to, moving, cx.work.nudge("files"));
        self.runs.push(Run { job, from, told: false });
        self.show = true;
        self.apply_all = false;
    }
    /// Dropping moves on the same drive and copies to another; Ctrl copies and Shift moves in any case.
    pub fn drop_on(&mut self, cx: &mut Cx, from: Vec<String>, to: &str) {
        if to == "bin" {
            let v = from.iter().filter_map(|p| disk::item(p)).collect();
            return self.delete(cx, v, false);
        }
        let moving =
            if input::down_ctrl() { false } else { input::down_shift() || from.iter().all(|p| p.get(..2).map(str::to_lowercase) == to.get(..2).map(str::to_lowercase)) };
        let from: Vec<String> = from
            .into_iter()
            .filter(|p| {
                !p.eq_ignore_ascii_case(to) && (!moving || !core::parent(p).is_some_and(|d| d.trim_end_matches('\\').eq_ignore_ascii_case(to.trim_end_matches('\\'))))
            })
            .collect();
        self.transfer(cx, from, to.into(), moving);
    }
    pub fn copy(&mut self, cx: &mut Cx, cut: bool) {
        let v: Vec<String> = self.pane().chosen().into_iter().map(|i| i.path).collect();
        if v.is_empty() || self.pane().place == "bin" {
            return;
        }
        if !input::set_clipboard_files(&v, cut) {
            cx.say(cx.t("Another program holds the clipboard", "برنامج آخر يشغل الحافظة").to_string());
        }
    }
    pub fn paste(&mut self, cx: &mut Cx, to: Option<String>) {
        let to = to.unwrap_or_else(|| self.pane().place.clone());
        if let Some((v, cut)) = input::clipboard_files() {
            self.transfer(cx, v, to, cut);
            if cut {
                input::clear_clipboard();
            }
        }
    }
    pub fn delete(&mut self, cx: &mut Cx, v: Vec<Item>, forever: bool) {
        if v.is_empty() {
            return;
        }
        if cx.cfg.files.confirm_delete || forever {
            self.ask = Some(Ask::Delete(v, forever));
        } else {
            self.delete_now(cx, v, false);
        }
    }
    pub fn delete_now(&mut self, cx: &mut Cx, v: Vec<Item>, forever: bool) {
        let bin = self.pane().place == "bin";
        let none = cx
            .t(
                "There is no Recycle Bin here, or it is switched off. Nothing was deleted. Shift+Delete removes for good.",
                "لا توجد سلة محذوفات هنا أو أنها معطلة. لم يُحذف شيء. Shift+Delete يحذف نهائيًا.",
            )
            .to_string();
        let ar = cx.ar();
        self.op(cx, move || {
            let r = if bin { v.iter().try_for_each(disk::erase) } else { disk::delete(&v.iter().map(|i| i.path.clone()).collect::<Vec<_>>(), forever) };
            r.map(|()| Done::Nothing).map_err(|t| if !forever && matches!(t, Trouble::Other(_) | Trouble::Cancelled) { none } else { told(ar, t) })
        });
    }
    pub fn rename_start(&mut self, ui: &mut Ui, i: &Item) {
        let mut e = Edit::new(&i.name);
        if i.dir {
            e.select_all();
        } else {
            e.select_stem();
        }
        self.rename = Some((i.path.clone(), e));
        ui.focus(id("rename", 0));
    }
    pub fn rename_end(&mut self, cx: &mut Cx) {
        let Some((path, e)) = self.rename.take() else { return };
        let name = e.text().trim().to_string();
        if path.ends_with(&format!("\\{name}")) {
            return;
        }
        if let Some(w) = core::name_problem(&name) {
            return cx.say(w);
        }
        let ar = cx.ar();
        self.op(cx, move || disk::rename(&path, &name).map(|n| Done::Renamed(path, n)).map_err(|t| told(ar, t)));
    }
    pub fn make(&mut self, cx: &mut Cx, folder: bool) {
        let p = self.pane();
        if !p.real() {
            return;
        }
        let taken: Vec<String> = p.raw.iter().map(|i| i.name.to_lowercase()).collect();
        let name = if folder { cx.t("New folder", "مجلد جديد") } else { cx.t("New text document.txt", "مستند نصي جديد.txt") };
        let name = core::free_name(name, |n| taken.contains(&n.to_lowercase()));
        let (dir, ar) = (p.place.clone(), cx.ar());
        self.op(cx, move || if folder { disk::create_folder(&dir, &name) } else { disk::create_file(&dir, &name) }.map(Done::Made).map_err(|t| told(ar, t)));
    }
    pub fn undo(&mut self, cx: &mut Cx) {
        let Some(v) = self.undo.pop() else { return cx.say(cx.t("Nothing to undo", "لا شيء للتراجع عنه").to_string()) };
        let ar = cx.ar();
        self.op(cx, move || disk::move_back(&v).map(|()| Done::Nothing).map_err(|t| told(ar, t)));
    }
    pub fn restore(&mut self, cx: &mut Cx, v: Vec<Item>) {
        let ar = cx.ar();
        self.op(cx, move || v.iter().try_for_each(disk::unrecycle).map(|()| Done::Nothing).map_err(|t| told(ar, t)));
    }
    pub fn empty_bin(&mut self, cx: &mut Cx) {
        let bad = cx.t("The Recycle Bin could not be emptied", "تعذّر إفراغ سلة المحذوفات").to_string();
        self.op(cx, move || if disk::empty_bin() { Ok(Done::Nothing) } else { Err(bad) });
    }
    fn compress(&mut self, cx: &mut Cx, v: Vec<Item>) {
        let p = self.pane();
        if !p.real() || p.searching() || v.is_empty() {
            return cx.say(cx.t("Open the folder of these files first", "افتح مجلد هذه الملفات أولًا").to_string());
        }
        let stem =
            if v.len() == 1 { v[0].name.rsplit_once('.').filter(|_| !v[0].dir).map_or(v[0].name.clone(), |n| n.0.into()) } else { cx.t("Archive", "أرشيف").into() };
        let taken: Vec<String> = p.raw.iter().map(|i| i.name.to_lowercase()).collect();
        let name = core::free_name(&format!("{stem}.zip"), |n| taken.contains(&n.to_lowercase()));
        let dir = p.place.clone();
        cx.say(cx.t("Compressing…", "جارٍ الضغط…").to_string());
        self.op(cx, move || {
            let zip = format!("{}\\{name}", dir.trim_end_matches('\\'));
            disk::archive(false, &zip, &dir, &v.into_iter().map(|i| i.name).collect::<Vec<_>>()).map(|()| Done::Made(zip))
        });
    }
    pub fn extract(&mut self, cx: &mut Cx, zip: String, name: String) {
        if let Some(w) = core::name_problem(&name) {
            return cx.say(w);
        }
        let ar = cx.ar();
        self.op(cx, move || {
            let d = core::parent(&zip).unwrap_or_default();
            // A folder of its own, always new: nothing that is there can be written over.
            let n = core::free_name(&name, |n| std::path::Path::new(&d).join(n).exists());
            let to = disk::create_folder(&d, &n).map_err(|t| told(ar, t))?;
            disk::archive(true, &zip, &to, &[]).map(|()| Done::Made(to))
        });
    }
    pub fn share(&mut self, cx: &mut Cx, v: Vec<Item>) {
        let (w, title) = (cx.me, v.first().map(|i| i.name.clone()).unwrap_or_default());
        let paths: Vec<String> = v.into_iter().map(|i| i.path).collect();
        let bad = cx.t("Windows could not open its share window", "تعذّر على ويندوز فتح نافذة المشاركة").to_string();
        cx.work.run(
            move || disk::shared(&paths),
            move |s, cx, _| {
                if !s.is_some_and(|s| disk::share(w, &title, s)) {
                    cx.say(bad);
                }
            },
        );
    }
    pub fn props(&mut self, cx: &mut Cx, v: &[Item]) {
        let Some(first) = v.first().cloned() else { return };
        let stop = Arc::new(AtomicU8::new(0));
        let (s, all) = (stop.clone(), v.to_vec());
        let size_slot = cx.work.slot("files", move || {
            all.iter().fold((0, 0), |a, i| {
                let b = if i.dir { disk::folder_size(&i.path, &s) } else { (i.size, 1) };
                (a.0 + b.0, a.1 + b.1)
            })
        });
        let p = first.path.clone();
        let image = kind(&first.name, first.dir) == Kind::Image;
        let dims = cx.work.slot("files", move || if image { dusk_platform::apps::picture_size(&p) } else { None });
        self.ask = Some(Ask::Props(Box::new(Props { readonly: first.readonly, item: first, count: v.len(), size: None, size_slot, stop, dims, dim: None })));
    }
    pub fn pick_folder(&mut self, cx: &Cx, from: Vec<String>, moving: bool) {
        let mut a = Ask::Pick { from, moving, at: String::new(), slot: None, dirs: vec![], sel: None };
        self.pick_go(cx, &mut a, String::new());
        self.ask = Some(a);
    }
    pub fn pick_go(&self, cx: &Cx, a: &mut Ask, to: String) {
        let Ask::Pick { at, slot, dirs, sel, .. } = a else { return };
        *sel = (!to.is_empty()).then(|| to.clone());
        *dirs = vec![];
        if to.is_empty() {
            dirs.extend(self.known.iter().map(|k| (known_name(cx, k.0).to_string(), k.1.clone())));
            dirs.extend(cx.drives.iter().filter(|d| d.total > 0).map(|d| (d.title(), format!("{}\\", d.letter.trim_end_matches('\\')))));
        } else {
            let p = to.clone();
            *slot = Some(cx.work.slot("files", move || {
                disk::list(&p).map(|mut v| {
                    v.retain(|i| i.dir && !i.hidden && !i.system);
                    core::sort(&mut v, SortBy::Name, false);
                    v
                })
            }));
        }
        *at = to;
    }
    /// Asks for the numbers under the folders on the first page, now and then.
    pub fn count(&mut self, cx: &Cx) {
        if let Some(s) = &self.count_slot
            && let Some(v) = taken(s)
        {
            self.counts = v.into_iter().collect();
            self.count_slot = None;
        }
        if self.count_slot.is_none() && self.counted.is_none_or(|t| t.elapsed().as_secs() > 20) {
            self.counted = Some(Instant::now());
            let k: Vec<String> = self.known.iter().map(|k| k.1.clone()).collect();
            self.count_slot = Some(cx.work.slot("files", move || {
                k.into_iter().map(|p| (p.clone(), disk::list(&p).map_or(0, |v| v.iter().filter(|i| !i.hidden && !i.system).count() as u64))).collect()
            }));
        }
    }
    pub fn peek_at(&mut self, cx: &Cx, i: &Item) {
        if self.peek.path != i.path {
            let (p, k, small) = (i.path.clone(), kind(&i.name, i.dir), i.size < 4 << 20 && !i.offline);
            let slot = cx.work.slot("files", move || {
                let text = if small && matches!(k, Kind::Text | Kind::Code) {
                    use std::io::Read;
                    let mut b = vec![];
                    let _ = std::fs::File::open(disk::long(&p)).and_then(|f| f.take(3000).read_to_end(&mut b));
                    String::from_utf8_lossy(&b).replace(['\r', '\u{feff}'], "").replace('\t', "  ")
                } else {
                    String::new()
                };
                (if k == Kind::Image { dusk_platform::apps::picture_size(&p) } else { None }, text)
            });
            self.peek = Peek { path: i.path.clone(), slot: Some(slot), ..Default::default() };
        }
        if let Some(s) = &self.peek.slot
            && let Some(v) = taken(s)
        {
            (self.peek.dims, self.peek.text) = v;
            self.peek.slot = None;
        }
    }
    /// The folders above, one list each.
    pub fn above(&mut self, cx: &Cx, dir: &str) -> Vec<Item> {
        if self.above.len() > 40 {
            self.above.clear();
        }
        let e = self.above.entry(dir.into()).or_insert_with(|| {
            let d = dir.to_string();
            (Some(cx.work.slot("files", move || disk::list(&d))), vec![])
        });
        if let Some(s) = &e.0
            && let Some(r) = taken(s)
        {
            let mut v = r.unwrap_or_default();
            v.retain(|i| i.dir && !i.hidden && !i.system);
            core::sort(&mut v, SortBy::Name, false);
            *e = (None, v);
        }
        e.1.clone()
    }
    /// What threads have finished since the last frame.
    pub fn collect(&mut self, ui: &mut Ui, cx: &mut Cx) {
        for t in &mut self.tabs {
            for p in [Some(&mut t.a), t.b.as_mut()].into_iter().flatten() {
                if let Some(path) = p.poll(cx)
                    && let Some(i) = p.items.iter().find(|i| i.path == path).cloned()
                {
                    let mut e = Edit::new(&i.name);
                    e.select_stem();
                    if i.dir {
                        e.select_all();
                    }
                    self.rename = Some((path, e));
                    ui.focus(id("rename", 0));
                }
            }
        }
        let mut changed = false;
        for s in std::mem::take(&mut self.ops) {
            match taken(&s) {
                None => self.ops.push(s),
                Some(Err(e)) => {
                    changed = true;
                    cx.say(e);
                }
                Some(Ok(d)) => {
                    changed = true;
                    match d {
                        Done::Nothing => {}
                        Done::Renamed(a, b) => {
                            self.pane().wanted = Some((b.clone(), false));
                            self.undo.push(vec![(a, b)]);
                        }
                        Done::Made(p) => self.pane().wanted = Some((p, true)),
                    }
                }
            }
        }
        for r in &mut self.runs {
            let p = r.job.progress();
            if p.finished && !r.told {
                r.told = true;
                changed = true;
                if !p.moved.is_empty() {
                    self.undo.push(p.moved.clone());
                }
                if p.cancelled || (r.job.started.elapsed().as_millis() < 700 && p.full.is_none() && p.skipped == 0) {
                    r.from.clear(); // nobody saw it begin; nobody has to close it
                }
            }
        }
        self.runs.retain(|r| !(r.told && r.from.is_empty()));
        if changed {
            self.counted = None;
            let cx: &Cx = cx;
            for t in &mut self.tabs {
                t.a.load(cx);
                if let Some(b) = &mut t.b {
                    b.load(cx);
                }
            }
        }
    }

    // ------------------------------------------------------------------ menus
    pub fn menu(&mut self, ui: &Ui, cx: &mut Cx) {
        let v = self.pane().chosen();
        let at = cx.px(ui, ui.mouse().0, ui.mouse().1);
        let t = |a, b| cx.t(a, b).to_string();
        let tell = Act::Tell;
        let paste = input::clipboard_files().is_some();
        let (bin, real) = (self.pane().place == "bin", self.pane().real());
        let mut m;
        if v.is_empty() && bin {
            m = vec![Entry::new("undo-2", t("Restore everything", "استعادة الكل"), tell(41)), Entry::new("trash-2", t("Empty bin", "إفراغ السلة"), tell(42)).danger()];
        } else if v.is_empty() {
            m = vec![
                Entry::new("folder-plus", t("New folder", "مجلد جديد"), tell(1)).hint("Ctrl+Shift+N").off(!real),
                Entry::new("file-text", t("New text document", "مستند نصي جديد"), tell(2)).off(!real),
                Entry::line(),
                Entry::new("clipboard", t("Paste", "لصق"), tell(3)).hint("Ctrl+V").off(!paste || !real),
                Entry::new("undo-2", t("Undo", "تراجع"), tell(4)).hint("Ctrl+Z").off(self.undo.is_empty()),
                Entry::new("check", t("Select all", "تحديد الكل"), tell(5)).hint("Ctrl+A"),
                Entry::line(),
                Entry::new("rotate-cw", t("Refresh", "تحديث"), tell(6)).hint("F5"),
                Entry::new("terminal", t("Open Terminal here", "فتح الطرفية هنا"), tell(7)).off(!real),
                Entry::new("external-link", t("Open in Windows Explorer", "فتح في مستكشف ويندوز"), tell(8)),
                Entry::new("info", t("Properties", "الخصائص"), tell(9)).off(!real),
            ];
        } else if bin {
            m = vec![
                Entry::new("undo-2", t("Restore", "استعادة"), tell(40)),
                Entry::new("trash-2", t("Delete permanently", "حذف نهائي"), tell(26)).danger(),
                Entry::line(),
                Entry::new("info", t("Properties", "الخصائص"), tell(33)),
            ];
        } else {
            let (one, dir) = (v.len() == 1, v[0].dir);
            let zip = one && matches!(core::ext(&v[0].name).as_str(), "zip" | "tar" | "gz" | "7z" | "rar");
            m = vec![Entry::new("arrow-up-right", t("Open", "فتح"), tell(20)).hint("Enter")];
            if one && dir {
                m.push(Entry::new("plus", t("Open in new tab", "فتح في تبويب جديد"), tell(21)));
                m.push(Entry::new("panel-right", t("Open on the other side", "فتح في الجانب الآخر"), tell(22)));
                let pinned = cx.cfg.files.pins.contains(&v[0].path);
                m.push(Entry::new("pin", if pinned { t("Remove from sidebar", "إزالة من الشريط") } else { t("Pin to sidebar", "تثبيت في الشريط") }, tell(23)));
            } else if one {
                m.push(Entry::new("app-window", t("Open with…", "فتح باستخدام…"), tell(24)));
            }
            m.push(Entry::line());
            m.push(Entry::new("scissors", t("Cut", "قص"), tell(10)).hint("Ctrl+X"));
            m.push(Entry::new("copy", t("Copy", "نسخ"), tell(11)).hint("Ctrl+C"));
            if one && dir {
                m.push(Entry::new("clipboard", t("Paste into it", "لصق بداخله"), tell(12)).off(!paste));
            }
            m.push(Entry::new("pencil", t("Rename", "إعادة التسمية"), tell(13)).hint("F2").off(!one));
            m.push(Entry::new("trash-2", t("Delete", "حذف"), tell(25)).hint("Del").danger());
            m.push(Entry::line());
            m.push(Entry::new("folder-open", t("Move to…", "نقل إلى…"), tell(27)));
            m.push(Entry::new("copy", t("Copy to…", "نسخ إلى…"), tell(28)));
            if zip {
                m.push(Entry::new("file-archive", t("Extract…", "استخراج…"), tell(29)));
            } else {
                m.push(Entry::new("file-archive", t("Compress to ZIP", "ضغط إلى ZIP"), tell(30)));
            }
            m.push(Entry::new("share", t("Share", "مشاركة"), tell(31)).off(v.iter().any(|i| i.dir)));
            m.push(Entry::new("clipboard", t("Copy path", "نسخ المسار"), tell(32)));
            m.push(Entry::new("info", t("Properties", "الخصائص"), tell(33)).hint("Alt+Enter"));
        }
        self.menu_for = v;
        cx.act(Act::Menu(m, at));
    }
    pub fn sort_menu(&mut self, ui: &Ui, cx: &mut Cx, x: f32, y: f32) {
        let c = &cx.cfg.files;
        let t = |a, b| cx.t(a, b).to_string();
        let s = |k| c.sort == k;
        let m = vec![
            Entry::new("type", t("Name", "الاسم"), Act::Tell(50)).checked(s(SortBy::Name)),
            Entry::new("calendar", t("Date modified", "تاريخ التعديل"), Act::Tell(51)).checked(s(SortBy::Modified)),
            Entry::new("file", t("Type", "النوع"), Act::Tell(52)).checked(s(SortBy::Type)),
            Entry::new("hard-drive", t("Size", "الحجم"), Act::Tell(53)).checked(s(SortBy::Size)),
            Entry::line(),
            Entry::new("arrow-up", t("Ascending", "تصاعدي"), Act::Tell(54)).checked(!c.down),
            Entry::new("arrow-down", t("Descending", "تنازلي"), Act::Tell(55)).checked(c.down),
            Entry::line(),
            Entry::new("list", t("Details", "تفاصيل"), Act::Tell(56)).checked(c.view == Look::Details),
            Entry::new("grid-2x2", t("Large icons", "أيقونات كبيرة"), Act::Tell(57)).checked(c.view == Look::Grid),
            Entry::new("layout-grid", t("List", "قائمة"), Act::Tell(58)).checked(c.view == Look::List),
            Entry::new("columns-3", t("Columns", "أعمدة"), Act::Tell(59)).checked(c.view == Look::Columns),
        ];
        let at = cx.px(ui, x, y);
        cx.act(Act::Menu(m, at));
    }
    pub fn more_menu(&mut self, ui: &Ui, cx: &mut Cx, x: f32, y: f32) {
        let t = |a, b| cx.t(a, b).to_string();
        let split = self.tabs[self.tab].b.is_some();
        let m = vec![
            Entry::new("plus", t("New tab", "تبويب جديد"), Act::Tell(60)).hint("Ctrl+T"),
            Entry::new("panel-right", t("Split view", "عرض مقسوم"), Act::Tell(61)).checked(split),
            Entry::new("eye", t("Hidden files", "الملفات المخفية"), Act::Tell(62)).checked(cx.cfg.files.hidden),
            Entry::new("circle-alert", t("Ask before deleting", "السؤال قبل الحذف"), Act::Tell(63)).checked(cx.cfg.files.confirm_delete),
            Entry::line(),
            Entry::new("check", t("Select all", "تحديد الكل"), Act::Tell(5)).hint("Ctrl+A"),
            Entry::new("circle", t("Invert selection", "عكس التحديد"), Act::Tell(64)),
            Entry::new("undo-2", t("Undo", "تراجع"), Act::Tell(4)).hint("Ctrl+Z").off(self.undo.is_empty()),
            Entry::new("rotate-cw", t("Refresh", "تحديث"), Act::Tell(6)).hint("F5"),
            Entry::line(),
            Entry::new("external-link", t("Open in Windows Explorer", "فتح في مستكشف ويندوز"), Act::Tell(8)),
        ];
        self.menu_for = vec![];
        let at = cx.px(ui, x, y);
        cx.act(Act::Menu(m, at));
    }
    /// The keyboard, when nothing is being written.
    pub fn keys(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let c = |ui: &mut Ui, k: u16| ui.inp.combo(k, true, false, false);
        if c(ui, 0x54) {
            self.new_tab(cx, "home");
        }
        if c(ui, 0x4c) || ui.inp.combo(0x44, false, false, true) {
            self.edit_address(ui);
        }
        if c(ui, 0x46) {
            ui.focus(id("find", 0));
        }
        if ui.inp.combo(9, true, false, false) {
            self.tab = (self.tab + 1) % self.tabs.len();
        }
        if ui.inp.combo(vk::LEFT, false, false, true) || ui.inp.key(vk::BACK) {
            self.step(cx, false);
        }
        if ui.inp.combo(vk::RIGHT, false, false, true) {
            self.step(cx, true);
        }
        if ui.inp.combo(vk::UP, false, false, true) {
            self.up(cx);
        }
        if ui.inp.combo(0x4e, true, true, false) {
            self.make(cx, true);
        }
        if c(ui, 0xdc) {
            self.split(cx, None);
        }
        for (k, code) in [(0x41, 5), (0x5a, 4)] {
            if c(ui, k) {
                self.tell(code, cx);
            }
        }
        if c(ui, 0x58) {
            self.copy(cx, true);
        }
        if c(ui, 0x43) {
            self.copy(cx, false);
        }
        if c(ui, 0x56) {
            self.paste(cx, None);
        }
        if ui.inp.key(vk::F5) {
            self.tell(6, cx);
        }
        let v = self.pane().chosen();
        if ui.inp.combo(vk::ENTER, false, false, true) && !v.is_empty() {
            self.props(cx, &v);
        }
        if ui.inp.key(vk::F2)
            && let [one] = &v[..]
            && self.pane().place != "bin"
        {
            self.rename_start(ui, one);
        }
        if ui.inp.key(vk::DEL) {
            let bin = self.pane().place == "bin";
            self.delete(cx, v, bin);
        } else if ui.inp.combo(vk::DEL, false, true, false) {
            self.delete(cx, v, true);
        }
        if ui.inp.key(vk::ENTER) {
            self.open_chosen(cx);
        }
        if ui.inp.key(vk::ESC) {
            let p = self.pane();
            if p.searching() {
                p.find = Edit::default();
                p.look(cx, false);
            } else {
                p.sel.clear();
            }
        }
        // Typing goes to the first name that begins so.
        let s: String = std::mem::take(&mut ui.inp.chars).chars().filter(|c| !c.is_control()).collect();
        if !s.trim().is_empty() || (!s.is_empty() && !self.typed.0.is_empty()) {
            if self.typed.1.is_none_or(|t| t.elapsed().as_millis() > 900) {
                self.typed.0.clear();
            }
            self.typed.0 += &s;
            self.typed.1 = Some(Instant::now());
            let q = dusk_core::search::normal(&self.typed.0);
            let p = self.pane();
            if let Some(i) = p.items.iter().position(|i| dusk_core::search::normal(&i.name).starts_with(&q)) {
                p.pick(i, false, false);
                p.fresh = false;
                self.reveal(ui);
            }
        }
    }
    /// The chosen thing is scrolled into view with the next frame.
    fn reveal(&mut self, ui: &mut Ui) {
        ui.again();
        self.pane().band = None;
        let n = self.pane().number;
        self.show_at = Some(n);
    }
    pub fn edit_address(&mut self, ui: &mut Ui) {
        let p = self.pane();
        let mut e = Edit::new(if p.real() { &p.place } else { "" });
        e.select_all();
        self.address = Some(e);
        ui.focus(id("address", 0));
    }
}
fn told(ar: bool, t: Trouble) -> String {
    match (ar, t) {
        (false, t) => t.words(),
        (_, Trouble::Denied) => "ليس لديك إذن لذلك".into(),
        (_, Trouble::Missing) => "لم يعد موجودًا".into(),
        (_, Trouble::InUse) => "يستخدمه برنامج آخر".into(),
        (_, Trouble::Full) => "المساحة غير كافية".into(),
        (_, Trouble::Offline) => "القرص أو الشبكة غير متصل".into(),
        (_, Trouble::Exists) => "يوجد شيء بهذا الاسم".into(),
        (_, t) => t.words(),
    }
}
impl View for Files {
    fn open(&mut self, arg: &str, cx: &mut Cx) {
        if !arg.is_empty() {
            self.new_tab(cx, arg);
        }
    }
    fn tick(&mut self, _: &mut Cx) -> bool {
        self.runs.iter().any(|r| !r.job.progress().finished) || self.pane().loading() || self.pane().looking()
    }
    fn may_close(&mut self, cx: &mut Cx) -> bool {
        if self.runs.iter().any(|r| !r.job.progress().finished) {
            self.show = true;
            cx.say(cx.t("Files are still being copied. Cancel that first, or minimize this window.", "ما زال النسخ جاريًا. ألغه أولًا أو صغّر النافذة.").to_string());
            return false;
        }
        true
    }
    fn dropped(&mut self, files: Vec<String>, cx: &mut Cx) {
        let to = self.pane().place.clone();
        if self.pane().real() {
            self.drop_on(cx, files, &to);
        }
    }
    fn tell(&mut self, code: u32, cx: &mut Cx) {
        if let Some(p) = self.menu_side.take() {
            if code == 70 {
                cx.cfg.files.pins.retain(|x| *x != p);
                cx.save();
            } else if code == 71 {
                self.new_tab(cx, &p);
            }
            return;
        }
        let v = if self.menu_for.is_empty() { self.pane().chosen() } else { std::mem::take(&mut self.menu_for) };
        let paths: Vec<String> = v.iter().map(|i| i.path.clone()).collect();
        let place = self.pane().place.clone();
        match code {
            1 | 2 => self.make(cx, code == 1),
            3 => self.paste(cx, None),
            4 => self.undo(cx),
            5 => {
                let p = self.pane();
                p.sel = p.items.iter().map(|i| i.path.clone()).collect();
            }
            6 => {
                self.counted = None;
                self.above.clear();
                cx.fetch_apps(); // the drives come with it
                self.pane().load(cx);
            }
            7 => cx.act(Act::Open(Pin { name: "Terminal".into(), target: "wt.exe".into(), args: format!("-d \"{}\"", place.trim_end_matches('\\')) })),
            8 => {
                let t = match place.as_str() {
                    "bin" => "shell:RecycleBinFolder".into(),
                    "network" => "shell:NetworkPlacesFolder".into(),
                    "home" => "shell:Personal".into(),
                    "pc" => "shell:MyComputerFolder".into(),
                    "gallery" => "shell:My Pictures".into(),
                    p => format!("\"{p}\""),
                };
                cx.act(Act::Open(Pin { name: "explorer".into(), target: "explorer.exe".into(), args: t }));
            }
            9 => {
                if let Some(i) = disk::item(&place) {
                    self.props(cx, &[i]);
                }
            }
            10 | 11 => self.copy(cx, code == 10),
            12 => self.paste(cx, paths.first().cloned()),
            13 => {
                if let Some(i) = v.first() {
                    self.pane().wanted = Some((i.path.clone(), true));
                }
            }
            20 => self.open_chosen(cx),
            21 => self.new_tab(cx, paths.first().map_or("", String::as_str)),
            22 => {
                let p = paths.first().cloned().unwrap_or_default();
                self.split(cx, Some(&p));
            }
            23 => {
                let p = paths.first().cloned().unwrap_or_default();
                let k = &mut cx.cfg.files.pins;
                if k.contains(&p) {
                    k.retain(|x| *x != p)
                } else {
                    k.push(p)
                }
                cx.save();
            }
            24 => {
                let p = paths.first().cloned().unwrap_or_default();
                cx.work.run(move || dusk_platform::apps::open_with(&p, "", "openas"), |_, _, _| {});
            }
            25 => self.delete(cx, v, false),
            26 => self.delete(cx, v, true),
            27 | 28 => self.pick_folder(cx, paths, code == 27),
            29 => {
                if let Some(i) = v.first() {
                    let mut e = Edit::new(i.name.rsplit_once('.').map_or(&i.name, |n| n.0));
                    e.select_all();
                    self.ask = Some(Ask::Extract(i.path.clone(), e));
                }
            }
            30 => self.compress(cx, v),
            31 => self.ask = Some(Ask::Share(v)),
            32 => cx.act(Act::Copy(paths.join("\r\n"))),
            33 => self.props(cx, &v),
            40 => self.restore(cx, v),
            41 => {
                let all = self.pane().items.clone();
                self.restore(cx, all);
            }
            42 => self.ask = Some(Ask::EmptyBin),
            50..60 => {
                let c = &mut cx.cfg.files;
                match code {
                    50..54 => c.sort = [SortBy::Name, SortBy::Modified, SortBy::Type, SortBy::Size][code as usize - 50],
                    54 | 55 => c.down = code == 55,
                    _ => c.view = [Look::Details, Look::Grid, Look::List, Look::Columns][code as usize - 56],
                }
                cx.save();
                self.arrange(cx);
            }
            60 => self.new_tab(cx, "home"),
            61 => self.split(cx, None),
            62 | 63 => {
                let c = &mut cx.cfg.files;
                let b = if code == 62 { &mut c.hidden } else { &mut c.confirm_delete };
                *b = !*b;
                cx.save();
                self.arrange(cx);
            }
            64 => {
                let p = self.pane();
                p.sel = p.items.iter().filter(|i| !p.sel.contains(&i.path)).map(|i| i.path.clone()).collect();
            }
            80..90 => {
                let p = self.pane();
                if code < 84 {
                    p.only = code as usize - 80
                } else {
                    p.when = code as usize - 84
                }
                p.arrange(cx);
            }
            _ => {}
        }
    }
    fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) {
        self.paint(ui, cx);
    }
}
impl Files {
    pub fn arrange(&mut self, cx: &Cx) {
        for t in &mut self.tabs {
            t.a.arrange(cx);
            if let Some(b) = &mut t.b {
                b.arrange(cx);
            }
        }
    }
    pub fn answer(&mut self, a: Answer) {
        let all = self.apply_all;
        if let Some(r) = self.runs.iter().find(|r| r.job.progress().ask.is_some()) {
            r.job.answer(a, all);
        }
    }
}
