//! Folders, copying with a pause button, the Recycle Bin. Everything here blocks: on a thread of its own.
use crate::util::*;
use dusk_core::files::Item;
use std::path::Path;
use std::sync::atomic::{AtomicU8, AtomicU64, Ordering::*};
use std::sync::{Arc, Condvar, Mutex};
use windows::Win32::Foundation::*;
use windows::Win32::Storage::FileSystem::*;
use windows::Win32::System::Com::*;
use windows::Win32::UI::Shell::*;
use windows::core::*;

/// Paths beyond 260 letters work this way.
pub fn long(p: &str) -> String {
    if p.len() < 248 || p.starts_with("\\\\?\\") {
        p.into()
    } else if let Some(r) = p.strip_prefix("\\\\") {
        format!("\\\\?\\UNC\\{r}")
    } else {
        format!("\\\\?\\{p}")
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Trouble {
    Denied,
    Missing,
    InUse,
    Full,
    Offline,
    Exists,
    Cancelled,
    Other(u32),
}
impl Trouble {
    pub fn of(code: u32) -> Trouble {
        match WIN32_ERROR(code) {
            ERROR_ACCESS_DENIED | ERROR_WRITE_PROTECT => Trouble::Denied,
            ERROR_FILE_NOT_FOUND | ERROR_PATH_NOT_FOUND | ERROR_INVALID_DRIVE => Trouble::Missing,
            ERROR_SHARING_VIOLATION | ERROR_LOCK_VIOLATION => Trouble::InUse,
            ERROR_DISK_FULL | ERROR_HANDLE_DISK_FULL => Trouble::Full,
            ERROR_NOT_READY
            | ERROR_BAD_NETPATH
            | ERROR_NETNAME_DELETED
            | ERROR_NETWORK_UNREACHABLE
            | ERROR_BAD_NET_NAME
            | ERROR_UNEXP_NET_ERR
            | ERROR_DEVICE_NOT_CONNECTED => Trouble::Offline,
            ERROR_ALREADY_EXISTS | ERROR_FILE_EXISTS => Trouble::Exists,
            ERROR_REQUEST_ABORTED | ERROR_CANCELLED => Trouble::Cancelled,
            e => Trouble::Other(e.0),
        }
    }
    pub fn io(e: &std::io::Error) -> Trouble {
        Trouble::of(e.raw_os_error().unwrap_or(0) as u32)
    }
    pub fn words(&self) -> String {
        match self {
            Trouble::Denied => "You do not have permission for this".into(),
            Trouble::Missing => "It is not there any more".into(),
            Trouble::InUse => "Another program is using it".into(),
            Trouble::Full => "There is not enough space".into(),
            Trouble::Offline => "The drive or network is not connected".into(),
            Trouble::Exists => "There is something with this name already".into(),
            Trouble::Cancelled => "Cancelled".into(),
            Trouble::Other(c) => std::io::Error::from_raw_os_error(*c as i32).to_string(),
        }
    }
}

pub fn list(dir: &str) -> std::result::Result<Vec<Item>, Trouble> {
    let d = if dir.ends_with('\\') { dir.to_string() } else { format!("{dir}\\") };
    let mut v = vec![];
    let mut f = WIN32_FIND_DATAW::default();
    // SAFETY: the search is closed again; large blocks at a time make big folders and the network faster.
    unsafe {
        let h = match FindFirstFileExW(&hs(&long(&format!("{d}*"))), FindExInfoBasic, &mut f as *mut _ as _, FindExSearchNameMatch, None, FIND_FIRST_EX_LARGE_FETCH) {
            Ok(h) => h,
            Err(e) => {
                let c = WIN32_ERROR::from_error(&e).unwrap_or(ERROR_INVALID_FUNCTION);
                return if c == ERROR_FILE_NOT_FOUND { Ok(v) } else { Err(Trouble::of(c.0)) }; // the root of an empty drive
            }
        };
        loop {
            let name = text(&f.cFileName);
            if name != "." && name != ".." {
                let a = FILE_FLAGS_AND_ATTRIBUTES(f.dwFileAttributes);
                let is = |b: FILE_FLAGS_AND_ATTRIBUTES| a.contains(b);
                let (off, pinned) = (
                    is(FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS) || is(FILE_ATTRIBUTE_RECALL_ON_OPEN) || is(FILE_ATTRIBUTE_OFFLINE),
                    is(FILE_ATTRIBUTE_PINNED) || is(FILE_ATTRIBUTE_UNPINNED),
                );
                // A name surrogate (a junction or link) leads elsewhere; the other reparse points are files of a cloud.
                let tag = if is(FILE_ATTRIBUTE_REPARSE_POINT) { f.dwReserved0 } else { 0 };
                v.push(Item {
                    path: format!("{d}{name}"),
                    dir: is(FILE_ATTRIBUTE_DIRECTORY),
                    size: (f.nFileSizeHigh as u64) << 32 | f.nFileSizeLow as u64,
                    modified: crate::session::to_local(crate::session::filetime(f.ftLastWriteTime)),
                    hidden: is(FILE_ATTRIBUTE_HIDDEN),
                    system: is(FILE_ATTRIBUTE_SYSTEM),
                    readonly: is(FILE_ATTRIBUTE_READONLY),
                    link: tag & 0x2000_0000 != 0,
                    cloud: off || pinned || (tag & 0xffff_0fff) == 0x9000_001a,
                    offline: off,
                    origin: None,
                    name,
                });
            }
            if FindNextFileW(h, &mut f).is_err() {
                break;
            }
        }
        let _ = FindClose(h);
    }
    Ok(v)
}

/// Tells when something in a folder changes; for as long as it is kept.
pub struct Watcher(Arc<AtomicU8>);
impl Watcher {
    pub fn new(dir: &str, tell: impl Fn() + Send + 'static) -> Watcher {
        let stop = Arc::new(AtomicU8::new(0));
        let (s, d) = (stop.clone(), long(dir));
        std::thread::spawn(move || {
            use windows::Win32::System::Threading::*;
            // SAFETY: the handle is closed at the end.
            unsafe {
                let Ok(h) = FindFirstChangeNotificationW(
                    &hs(&d),
                    false,
                    FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE,
                ) else {
                    return;
                };
                while s.load(Relaxed) == 0 {
                    if WaitForSingleObject(h, 1000) == WAIT_OBJECT_0 {
                        std::thread::sleep(std::time::Duration::from_millis(150)); // many changes come together
                        if s.load(Relaxed) == 0 {
                            tell();
                        }
                        if FindNextChangeNotification(h).is_err() {
                            break;
                        }
                    }
                }
                let _ = FindCloseChangeNotification(h);
            }
        });
        Watcher(stop)
    }
}
impl Drop for Watcher {
    fn drop(&mut self) {
        self.0.store(1, Relaxed);
    }
}

// ------------------------------------------------------------------ copying and moving
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Answer {
    Replace,
    Skip,
    KeepBoth,
}
#[derive(Clone, Debug, PartialEq)]
pub enum Ask {
    /// The same name is there already: the one that comes and the one that is there.
    Exists(Item, Item),
    /// It did not work; `Replace` tries again.
    Failed(String, Trouble),
}
#[derive(Clone, Debug, Default)]
pub struct Progress {
    pub files: u32,
    pub files_done: u32,
    pub bytes: u64,
    pub done: u64,
    pub now: String,
    pub ask: Option<Ask>,
    pub finished: bool,
    pub cancelled: bool,
    pub skipped: u32,
    pub full: Option<(u64, u64)>,
    /// From where to where, for undo.
    pub moved: Vec<(String, String)>,
}
/// Shared between the thread that copies and the window that shows it.
pub struct Job {
    state: Mutex<(Progress, Option<(Answer, bool)>)>,
    wake: Condvar,
    /// 0 runs, 1 paused, 2 cancelled.
    gate: AtomicU8,
    part: AtomicU64,
    pub to: String,
    pub moving: bool,
    pub started: std::time::Instant,
}
const RUN: u8 = 0;
const PAUSE: u8 = 1;
const STOP: u8 = 2;

impl Job {
    pub fn progress(&self) -> Progress {
        let mut p = self.lock().0.clone();
        p.done += self.part.load(Relaxed);
        p
    }
    fn lock(&self) -> std::sync::MutexGuard<'_, (Progress, Option<(Answer, bool)>)> {
        self.state.lock().unwrap_or_else(|e| e.into_inner())
    }
    pub fn paused(&self) -> bool {
        self.gate.load(Relaxed) == PAUSE
    }
    pub fn pause(&self, on: bool) {
        let _ = self.gate.compare_exchange(if on { RUN } else { PAUSE }, if on { PAUSE } else { RUN }, Relaxed, Relaxed);
        self.wake.notify_all();
    }
    pub fn cancel(&self) {
        self.gate.store(STOP, Relaxed);
        self.wake.notify_all();
    }
    /// `all`: the same for every one that follows.
    pub fn answer(&self, a: Answer, all: bool) {
        let mut s = self.lock();
        s.1 = Some((a, all));
        s.0.ask = None;
        self.wake.notify_all();
    }
    fn stopped(&self) -> bool {
        self.gate.load(Relaxed) == STOP
    }
    fn hold(&self) -> bool {
        while self.gate.load(Relaxed) == PAUSE {
            let g = self.lock();
            let _ = self.wake.wait_timeout(g, std::time::Duration::from_millis(200));
        }
        !self.stopped()
    }
    fn ask(&self, q: Ask, tell: &dyn Fn()) -> Option<(Answer, bool)> {
        let mut g = self.lock();
        g.0.ask = Some(q);
        g.1 = None;
        drop(g);
        tell();
        let mut g = self.lock();
        loop {
            if self.stopped() {
                return None;
            }
            if let Some(a) = g.1.take() {
                return Some(a);
            }
            g = self.wake.wait_timeout(g, std::time::Duration::from_millis(200)).map(|x| x.0).unwrap_or_else(|e| e.into_inner().0);
        }
    }
    /// Starts at once. `tell` is called whenever there is something new to show, about 20 times a second at most.
    pub fn start(from: Vec<String>, to: String, moving: bool, tell: impl Fn() + Send + Sync + 'static) -> Arc<Job> {
        let j = Arc::new(Job {
            state: Default::default(),
            wake: Condvar::new(),
            gate: AtomicU8::new(RUN),
            part: AtomicU64::new(0),
            to,
            moving,
            started: std::time::Instant::now(),
        });
        let k = j.clone();
        std::thread::spawn(move || {
            Work { j: &k, tell: &tell, last: std::time::Instant::now(), always: None, always_failed: None }.all(&from);
            let mut g = k.lock();
            g.0.finished = true;
            g.0.cancelled = k.stopped();
            drop(g);
            tell();
        });
        j
    }
}
struct Work<'a> {
    j: &'a Job,
    tell: &'a dyn Fn(),
    last: std::time::Instant,
    always: Option<Answer>,
    always_failed: Option<Answer>,
}
struct Tick<'a> {
    j: &'a Job,
    tell: &'a dyn Fn(),
    last: std::time::Instant,
}
fn leaf(p: &str) -> String {
    Path::new(p).file_name().unwrap_or_default().to_string_lossy().into_owned()
}
pub fn item(p: &str) -> Option<Item> {
    use std::os::windows::fs::MetadataExt;
    let m = std::fs::symlink_metadata(long(p)).ok()?;
    Some(Item {
        readonly: m.permissions().readonly(),
        hidden: m.file_attributes() & FILE_ATTRIBUTE_HIDDEN.0 != 0,
        name: leaf(p),
        path: p.into(),
        dir: m.is_dir(),
        size: m.len(),
        modified: crate::session::to_local(m.last_write_time()),
        link: m.file_type().is_symlink(),
        ..Default::default()
    })
}
impl Work<'_> {
    fn all(&mut self, from: &[String]) {
        let same_drive = |p: &str| p.get(..2).is_some_and(|a| self.j.to.get(..2).is_some_and(|b| a.eq_ignore_ascii_case(b))) && !p.starts_with("\\\\");
        let quick = |p: &str| self.j.moving && same_drive(p);
        let (mut files, mut bytes) = (0, 0);
        for p in from.iter().filter(|p| !quick(p)) {
            measure(p, &mut files, &mut bytes, self.j);
        }
        let mut free = 0;
        // SAFETY: a plain number.
        unsafe {
            let _ = GetDiskFreeSpaceExW(&hs(&long(&self.j.to)), Some(&mut free), None, None);
        }
        {
            let mut g = self.j.lock();
            g.0.files = files + from.iter().filter(|p| quick(p)).count() as u32;
            g.0.bytes = bytes;
            if free > 0 && bytes > free {
                g.0.full = Some((free, bytes));
                return;
            }
        }
        (self.tell)();
        for p in from {
            if !self.j.hold() {
                return;
            }
            let to = format!("{}\\{}", self.j.to.trim_end_matches('\\'), leaf(p));
            self.one(p, to, quick(p));
        }
    }
    fn say(&mut self) {
        if self.last.elapsed().as_millis() > 50 {
            self.last = std::time::Instant::now();
            (self.tell)();
        }
    }
    fn one(&mut self, from: &str, mut to: String, quick: bool) -> bool {
        if !self.j.hold() {
            return false;
        }
        let Some(a) = item(from) else {
            return self.failed(from, Trouble::Missing, |w| w.one(from, to.clone(), quick));
        };
        self.j.lock().0.now = a.name.clone();
        let mut replace = false;
        if from.eq_ignore_ascii_case(&to) {
            if self.j.moving {
                return true;
            }
            to = beside(&to); // a copy into the same folder
        } else if let Some(b) = item(&to)
            && !(a.dir && b.dir && !a.link && !b.link)
        {
            let (size, dir) = (a.size, a.dir);
            let how = match self.always {
                Some(h) => h,
                None => {
                    let Some((h, all)) = self.j.ask(Ask::Exists(a.clone(), b.clone()), self.tell) else {
                        return false;
                    };
                    if all {
                        self.always = Some(h);
                    }
                    h
                }
            };
            match how {
                Answer::Skip => {
                    let mut g = self.j.lock();
                    g.0.skipped += 1;
                    g.0.done += if dir || quick { 0 } else { size };
                    g.0.files_done += 1;
                    return false;
                }
                Answer::KeepBoth => to = beside(&to),
                Answer::Replace if a.dir != b.dir => {
                    return self.failed(from, Trouble::Exists, |w| w.one(from, to.clone(), quick));
                }
                Answer::Replace => replace = true,
            }
        }
        let there = Path::new(&long(&to)).exists();
        if quick && !(a.dir && there) {
            // SAFETY: two strings.
            let r = unsafe { MoveFileExW(&hs(&long(from)), &hs(&long(&to)), if replace { MOVEFILE_REPLACE_EXISTING } else { MOVE_FILE_FLAGS(0) }) };
            return match r {
                Ok(()) => {
                    let mut g = self.j.lock();
                    g.0.files_done += 1;
                    if !replace {
                        g.0.moved.push((from.into(), to)); // what was replaced cannot come back, so that is not offered
                    }
                    drop(g);
                    self.say();
                    true
                }
                Err(e) => self.failed(from, code(&e), |w| w.one(from, to.clone(), quick)),
            };
        }
        if a.dir && !a.link {
            return self.folder(from, to, quick);
        }
        self.file(from, &to, replace)
    }
    fn folder(&mut self, from: &str, to: String, quick: bool) -> bool {
        if let Err(e) = std::fs::create_dir(long(&to))
            && !Path::new(&long(&to)).is_dir()
        {
            return self.failed(from, Trouble::io(&e), |w| w.folder(from, to.clone(), quick));
        }
        let v = match list(from) {
            Ok(v) => v,
            Err(t) => return self.failed(from, t, |w| w.folder(from, to.clone(), quick)),
        };
        let mut all = true;
        for i in v {
            all &= self.one(&i.path, format!("{to}\\{}", i.name), quick);
            if self.j.stopped() {
                return false;
            }
        }
        if self.j.moving && all {
            let _ = std::fs::remove_dir(long(from)); // only ever an empty one
        }
        all
    }
    fn file(&mut self, from: &str, to: &str, replace: bool) -> bool {
        unsafe extern "system" fn tick(
            _all: i64,
            done: i64,
            _: i64,
            _: i64,
            _: u32,
            _: LPPROGRESS_ROUTINE_CALLBACK_REASON,
            _: HANDLE,
            _: HANDLE,
            d: *const std::ffi::c_void,
        ) -> COPYPROGRESSROUTINE_PROGRESS {
            // SAFETY: d is the Tick below, alive during the copy; the copy runs on this thread.
            let t = unsafe { &mut *(d as *mut Tick) };
            t.j.part.store(done as u64, Relaxed);
            if t.last.elapsed().as_millis() > 50 {
                t.last = std::time::Instant::now();
                (t.tell)();
            }
            if t.j.hold() { PROGRESS_CONTINUE } else { PROGRESS_CANCEL }
        }
        let mut t = Tick { j: self.j, tell: self.tell, last: self.last };
        let size = std::fs::symlink_metadata(long(from)).map_or(0, |m| m.len());
        let flags = COPY_FILE_COPY_SYMLINK | if replace { COPYFILE_FLAGS(0) } else { COPY_FILE_FAIL_IF_EXISTS };
        // SAFETY: a file that was not finished is removed by Windows itself.
        let r = unsafe { CopyFileExW(&hs(&long(from)), &hs(&long(to)), Some(tick), Some(&mut t as *mut _ as _), None, flags) };
        self.last = t.last;
        self.j.part.store(0, Relaxed);
        if let Err(e) = r {
            return self.failed(from, code(&e), |w| w.file(from, to, replace));
        }
        if self.j.moving
            && let Err(e) = std::fs::remove_file(long(from))
        {
            return self.failed(from, Trouble::io(&e), |w| w.j.moving && std::fs::remove_file(long(from)).is_ok());
        }
        let mut g = self.j.lock();
        g.0.done += size;
        g.0.files_done += 1;
        drop(g);
        self.say();
        true
    }
    fn failed(&mut self, what: &str, t: Trouble, again: impl FnOnce(&mut Self) -> bool) -> bool {
        if t == Trouble::Cancelled || self.j.stopped() {
            return false;
        }
        let how = match self.always_failed {
            Some(h) => h,
            None => {
                let Some((h, all)) = self.j.ask(Ask::Failed(what.into(), t), self.tell) else {
                    return false;
                };
                if all && h == Answer::Skip {
                    self.always_failed = Some(h);
                }
                h
            }
        };
        if how == Answer::Skip {
            self.j.lock().0.skipped += 1;
            return false;
        }
        again(self)
    }
}
fn code(e: &Error) -> Trouble {
    Trouble::of(WIN32_ERROR::from_error(e).map_or(0, |w| w.0))
}
fn beside(to: &str) -> String {
    let (dir, name) = to.rsplit_once('\\').unwrap_or(("", to));
    format!("{dir}\\{}", dusk_core::files::free_name(name, |n| Path::new(&long(&format!("{dir}\\{n}"))).exists()))
}
fn measure(p: &str, files: &mut u32, bytes: &mut u64, j: &Job) {
    let Some(i) = item(p) else { return };
    if !i.dir || i.link {
        *files += 1;
        *bytes += i.size;
    } else if !j.stopped() {
        for c in list(p).unwrap_or_default() {
            measure(&c.path, files, bytes, j);
        }
    }
}

pub fn create_folder(dir: &str, name: &str) -> std::result::Result<String, Trouble> {
    let p = format!("{}\\{name}", dir.trim_end_matches('\\'));
    std::fs::create_dir(long(&p)).map(|_| p).map_err(|e| Trouble::io(&e))
}
pub fn create_file(dir: &str, name: &str) -> std::result::Result<String, Trouble> {
    let p = format!("{}\\{name}", dir.trim_end_matches('\\'));
    std::fs::File::create_new(long(&p)).map(|_| p).map_err(|e| Trouble::io(&e))
}
/// Never over something else.
pub fn rename(path: &str, name: &str) -> std::result::Result<String, Trouble> {
    let to = format!("{}\\{name}", path.rsplit_once('\\').map_or("", |p| p.0));
    // SAFETY: two strings.
    unsafe { MoveFileExW(&hs(&long(path)), &hs(&long(&to)), MOVE_FILE_FLAGS(0)).map(|_| to).map_err(|e| code(&e)) }
}
pub fn set_readonly(path: &str, on: bool) -> std::result::Result<(), Trouble> {
    let f = || -> std::io::Result<()> {
        let mut p = std::fs::metadata(long(path))?.permissions();
        p.set_readonly(on);
        std::fs::set_permissions(long(path), p)
    };
    f().map_err(|e| Trouble::io(&e))
}

/// Into the Recycle Bin, or away for good.
pub fn delete(paths: &[String], forever: bool) -> std::result::Result<(), Trouble> {
    // SAFETY: COM is running on this thread.
    unsafe {
        let run = || -> Result<()> {
            let o: IFileOperation = CoCreateInstance(&FileOperation, None, CLSCTX_ALL)?;
            // Where there is no Recycle Bin (a stick, the network) nothing is deleted silently: it fails instead.
            let f = FOF_NOCONFIRMATION
                | FOF_SILENT
                | FOF_NOERRORUI
                | if forever { FILEOPERATION_FLAGS(0) } else { FILEOPERATION_FLAGS(FOFX_RECYCLEONDELETE.0 | FOFX_EARLYFAILURE.0) | FOF_ALLOWUNDO | FOF_WANTNUKEWARNING };
            o.SetOperationFlags(f)?;
            for p in paths {
                o.DeleteItem(&SHCreateItemFromParsingName::<_, _, IShellItem>(&hs(p), None)?, None)?;
            }
            o.PerformOperations()?;
            if o.GetAnyOperationsAborted()?.as_bool() { Err(E_ABORT.into()) } else { Ok(()) }
        };
        run().map_err(|e| code(&e))
    }
}
fn bin() -> Result<IShellFolder2> {
    // SAFETY: COM is running on this thread.
    unsafe {
        let i: IShellItem = SHCreateItemFromParsingName(w!("shell:RecycleBinFolder"), None)?;
        i.BindToHandler(None, &BHID_SFObject)
    }
}
/// What lies in the Recycle Bin. `path` is where it is kept now, `origin` where it was.
pub fn recycle_bin() -> Vec<Item> {
    // SAFETY: every list and string is freed again.
    let read = || -> Result<Vec<Item>> {
        unsafe {
            let f = bin()?;
            let mut e = None;
            f.EnumObjects(HWND::default(), (SHCONTF_FOLDERS.0 | SHCONTF_NONFOLDERS.0) as u32, &mut e).ok()?;
            let Some(e) = e else { return Ok(vec![]) };
            let mut v = vec![];
            loop {
                let mut p = [std::ptr::null_mut()];
                if e.Next(&mut p, None) != S_OK || p[0].is_null() {
                    break;
                }
                let i: Result<IShellItem2> = SHCreateItemWithParent(None, &f, p[0]);
                if let Ok(i) = i {
                    let from = take(i.GetString(&PKEY_Recycle_DeletedFrom).unwrap_or(PWSTR::null()));
                    let when = i.GetFileTime(&PKEY_Recycle_DateDeleted).map_or(0, crate::session::filetime);
                    let path = take(i.GetDisplayName(SIGDN_FILESYSPATH).unwrap_or(PWSTR::null()));
                    let dir = Path::new(&path).is_dir();
                    v.push(Item {
                        name: take(i.GetDisplayName(SIGDN_NORMALDISPLAY).unwrap_or(PWSTR::null())),
                        size: i.GetUInt64(&PKEY_Size).unwrap_or(0),
                        modified: crate::session::to_local(when),
                        dir,
                        path,
                        origin: Some(from),
                        ..Default::default()
                    });
                }
                CoTaskMemFree(Some(p[0] as _));
            }
            Ok(v)
        }
    };
    read().unwrap_or_default()
}
const PKEY_Recycle_DeletedFrom: PROPERTYKEY = PROPERTYKEY { fmtid: GUID::from_u128(0x9B174B33_40FF_11D2_A27E_00C04FC30871), pid: 2 };
const PKEY_Recycle_DateDeleted: PROPERTYKEY = PROPERTYKEY { fmtid: GUID::from_u128(0x9B174B33_40FF_11D2_A27E_00C04FC30871), pid: 3 };
const PKEY_Size: PROPERTYKEY = PROPERTYKEY { fmtid: GUID::from_u128(0xB725F130_47EF_101A_A5F1_02608C9EEBAC), pid: 12 };
/// Back to where it was. Never over something that is there now: then it gets a name beside it.
pub fn unrecycle(i: &Item) -> std::result::Result<(), Trouble> {
    let Some(dir) = &i.origin else {
        return Err(Trouble::Missing);
    };
    let _ = std::fs::create_dir_all(long(dir));
    let ext = dusk_core::files::ext(&i.path);
    let name = if !i.dir && !ext.is_empty() && dusk_core::files::ext(&i.name) != ext { format!("{}.{ext}", i.name) } else { i.name.clone() }; // the shell may leave out endings
    let to = beside(&format!("{}\\{name}", dir.trim_end_matches('\\')));
    // SAFETY: two strings.
    unsafe { MoveFileExW(&hs(&long(&i.path)), &hs(&long(&to)), MOVEFILE_COPY_ALLOWED).map_err(|e| code(&e))? };
    // The small file beside it ($I...) is what told where it came from.
    if let Some((d, n)) = i.path.rsplit_once('\\')
        && let Some(r) = n.strip_prefix("$R")
    {
        let _ = std::fs::remove_file(format!("{d}\\$I{r}"));
    }
    Ok(())
}
/// Deletes one thing from the Recycle Bin for good, with the small file that describes it.
pub fn erase(i: &Item) -> std::result::Result<(), Trouble> {
    delete(std::slice::from_ref(&i.path), true)?;
    if let Some((d, n)) = i.path.rsplit_once('\\')
        && let Some(r) = n.strip_prefix("$R")
    {
        let _ = std::fs::remove_file(format!("{d}\\$I{r}"));
    }
    Ok(())
}
pub fn bin_count() -> u64 {
    let mut i = SHQUERYRBINFO { cbSize: size_of::<SHQUERYRBINFO>() as u32, ..Default::default() };
    // SAFETY: the struct says how large it is.
    unsafe {
        let _ = SHQueryRecycleBinW(None, &mut i);
    }
    i.i64NumItems as u64
}
pub fn empty_bin() -> bool {
    // SAFETY: the question was asked before.
    unsafe { SHEmptyRecycleBinW(None, None, SHERB_NOCONFIRMATION | SHERB_NOPROGRESSUI | SHERB_NOSOUND).is_ok() }
}

/// Names below a folder that have the words in them. `found` returns false to stop.
pub fn search(dir: &str, query: &str, stop: &AtomicU8, found: &mut dyn FnMut(Item) -> bool) {
    let q = dusk_core::search::normal(query.trim());
    let words: Vec<&str> = q.split_whitespace().collect();
    let mut todo = std::collections::VecDeque::from([dir.to_string()]);
    while let Some(d) = todo.pop_front() {
        for i in list(&d).unwrap_or_default() {
            if stop.load(Relaxed) != 0 {
                return;
            }
            if i.dir && !i.link && !i.system {
                todo.push_back(i.path.clone());
            }
            let n = dusk_core::search::normal(&i.name);
            if words.iter().all(|w| n.contains(w)) && !found(i) {
                return;
            }
        }
    }
}
/// What the index of Windows, Dusk or nobody else has to know: how much is in a folder, one level at a time.
pub fn folder_size(dir: &str, stop: &AtomicU8) -> (u64, u64) {
    let (mut bytes, mut files) = (0, 0);
    let mut todo = vec![dir.to_string()];
    while let Some(d) = todo.pop() {
        if stop.load(Relaxed) != 0 {
            break;
        }
        for i in list(&d).unwrap_or_default() {
            if i.dir && !i.link {
                todo.push(i.path);
            } else if !i.link && !i.offline {
                bytes += i.size;
                files += 1;
            }
        }
    }
    (bytes, files)
}
pub fn known() -> Vec<(&'static str, String)> {
    [
        ("Desktop", &FOLDERID_Desktop),
        ("Downloads", &FOLDERID_Downloads),
        ("Documents", &FOLDERID_Documents),
        ("Pictures", &FOLDERID_Pictures),
        ("Music", &FOLDERID_Music),
        ("Videos", &FOLDERID_Videos),
    ]
    .into_iter()
    .filter_map(|(n, f)| Some((n, folder(f)?.to_string_lossy().into_owned())))
    .collect()
}
/// The folder of OneDrive, if somebody is signed in there.
pub fn cloud() -> Option<String> {
    std::env::var("OneDrive").ok().filter(|p| Path::new(p).is_dir())
}
/// Back from where it was moved to; never over something.
pub fn move_back(v: &[(String, String)]) -> std::result::Result<(), Trouble> {
    for (from, to) in v.iter().rev() {
        // SAFETY: two strings.
        unsafe { MoveFileExW(&hs(&long(to)), &hs(&long(from)), MOVEFILE_COPY_ALLOWED).map_err(|e| code(&e))? };
    }
    Ok(())
}
/// Hands files to other programs while the mouse button is still held. Comes back when it is let go. Needs the thread
/// that owns the window, with OLE running.
pub fn drag_out(w: isize, paths: &[String]) {
    use windows::Win32::System::Ole::{DROPEFFECT_COPY, DROPEFFECT_LINK, DROPEFFECT_MOVE};
    // SAFETY: the lists are freed again.
    unsafe {
        let ids: Vec<_> = paths.iter().map(|p| ILCreateFromPathW(&hs(p))).filter(|p| !p.is_null()).collect();
        let c: Vec<_> = ids.iter().map(|p| *p as *const _).collect();
        if let Ok(a) = SHCreateShellItemArrayFromIDLists(&c)
            && let Ok(d) = a.BindToHandler::<_, IDataObject>(None, &BHID_DataObject)
        {
            let _ = SHDoDragDrop(Some(HWND(w as _)), &d, None, DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK);
        }
        ids.iter().for_each(|p| ILFree(Some(*p as *const _)));
    }
}

type Shareable = windows::Storage::IStorageItem;
/// A list in the form WinRT wants it.
#[implement(windows_collections::IIterable<Shareable>)]
struct Few(Vec<AgileReference<Shareable>>);
impl windows_collections::IIterable_Impl<Shareable> for Few_Impl {
    fn First(&self) -> Result<windows_collections::IIterator<Shareable>> {
        Ok(Walk(self.0.clone(), Default::default()).into())
    }
}
#[implement(windows_collections::IIterator<Shareable>)]
struct Walk(Vec<AgileReference<Shareable>>, std::sync::atomic::AtomicUsize);
impl windows_collections::IIterator_Impl<Shareable> for Walk_Impl {
    fn Current(&self) -> Result<Shareable> {
        self.0.get(self.1.load(Relaxed)).ok_or_else(|| Error::from(E_BOUNDS))?.resolve()
    }
    fn HasCurrent(&self) -> Result<bool> {
        Ok(self.1.load(Relaxed) < self.0.len())
    }
    fn MoveNext(&self) -> Result<bool> {
        self.1.fetch_add(1, Relaxed);
        self.HasCurrent()
    }
    fn GetMany(&self, out: &mut [Option<Shareable>]) -> Result<u32> {
        let mut n = 0;
        for o in out.iter_mut() {
            let Some(i) = self.0.get(self.1.load(Relaxed)) else { break };
            *o = Some(i.resolve()?);
            self.1.fetch_add(1, Relaxed);
            n += 1;
        }
        Ok(n)
    }
}
/// Files, ready for the share window of Windows. Looked up away from the thread that draws.
pub struct Shared(Vec<AgileReference<windows::Storage::IStorageItem>>);
pub fn shared(paths: &[String]) -> Option<Shared> {
    use windows::Storage::{StorageFile, StorageFolder};
    let get = |p: &String| {
        let p_ = HSTRING::from(p);
        let i: windows::Storage::IStorageItem =
            if Path::new(p).is_dir() { StorageFolder::GetFolderFromPathAsync(&p_)?.join()?.cast()? } else { StorageFile::GetFileFromPathAsync(&p_)?.join()?.cast()? };
        AgileReference::new(&i)
    };
    paths.iter().map(get).collect::<Result<Vec<_>>>().ok().map(Shared)
}
pub fn share(w: isize, title: &str, files: Shared) -> bool {
    use windows::ApplicationModel::DataTransfer::{DataRequestedEventArgs, DataTransferManager};
    use windows::Foundation::TypedEventHandler;
    let title = HSTRING::from(title);
    let run = || -> Result<()> {
        // SAFETY: a window of this thread.
        unsafe {
            let f: IDataTransferManagerInterop = windows::core::factory::<DataTransferManager, IDataTransferManagerInterop>()?;
            let m: DataTransferManager = f.GetForWindow(HWND(w as _))?;
            let once = Mutex::new(Some(files.0));
            m.DataRequested(&TypedEventHandler::new(move |_, a: Ref<DataRequestedEventArgs>| {
                if let (Some(a), Some(v)) = (a.as_ref(), once.lock().unwrap_or_else(|e| e.into_inner()).take()) {
                    let d = a.Request()?.Data()?;
                    d.Properties()?.SetTitle(&title)?;
                    let v: windows_collections::IIterable<Shareable> = Few(v).into();
                    d.SetStorageItemsReadOnly(&v)?;
                }
                Ok(())
            }))?;
            f.ShowShareUIForWindow(HWND(w as _))
        }
    };
    run().is_ok()
}
/// The `tar` of Windows itself. The one that comes first in the search path may be another, which knows no zip files.
fn tar() -> std::path::PathBuf {
    let mut b = [0u16; 260];
    // SAFETY: the buffer's length goes along.
    let n = unsafe { windows::Win32::System::SystemInformation::GetSystemDirectoryW(Some(&mut b)) } as usize;
    std::path::PathBuf::from(String::from_utf16_lossy(&b[..n.min(b.len())])).join("tar.exe")
}
/// Zip files with the `tar` that Windows 11 ships.
pub fn archive(extract: bool, zip: &str, dir: &str, names: &[String]) -> std::result::Result<(), String> {
    use std::os::windows::process::CommandExt;
    let mut c = std::process::Command::new(tar());
    if extract {
        c.args(["-xf", zip, "-C", dir]);
    } else {
        c.args(["-a", "-cf", zip, "-C", dir, "--"]).args(names.iter().map(|n| format!("./{n}"))); // "@name" alone would mean something else
    }
    let o = c.creation_flags(0x0800_0000).output().map_err(|e| e.to_string())?;
    if o.status.success() { Ok(()) } else { Err(String::from_utf8_lossy(&o.stderr).lines().next().unwrap_or("The archive could not be read").to_string()) }
}

/// The window of Windows that asks for a file. Blocks, so it belongs on a thread of its own. `kinds`: "*.jpg;*.png".
pub fn ask_file(owner: isize, save: bool, name: &str, kinds: &str) -> Option<String> {
    use windows::Win32::UI::Shell::Common::COMDLG_FILTERSPEC;
    let (name, kinds) = (name.to_string(), kinds.to_string());
    std::thread::spawn(move || {
        let _com = crate::util::Com::window();
        let (n, k) = (hs(&name), hs(&kinds));
        // SAFETY: the texts live until the window has closed.
        unsafe {
            let id = if save { FileSaveDialog } else { FileOpenDialog };
            let d: IFileDialog = CoCreateInstance(&id, None, CLSCTX_ALL).ok()?;
            let f = COMDLG_FILTERSPEC { pszName: PCWSTR(k.as_ptr()), pszSpec: PCWSTR(k.as_ptr()) };
            d.SetFileTypes(&[f]).ok()?;
            d.SetOptions(d.GetOptions().ok()? | FOS_FORCEFILESYSTEM).ok()?;
            if save {
                d.SetFileName(PCWSTR(n.as_ptr())).ok()?;
                let e = hs(kinds.trim_start_matches("*."));
                d.SetDefaultExtension(PCWSTR(e.as_ptr())).ok()?;
            }
            d.Show(Some(HWND(owner as _))).ok()?;
            let p = d.GetResult().ok()?.GetDisplayName(SIGDN_FILESYSPATH).ok()?;
            let s = p.to_string().ok();
            CoTaskMemFree(Some(p.0 as _));
            s
        }
    })
    .join()
    .ok()?
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs;
    use std::time::{Duration, Instant};

    /// A folder of its own, gone again at the end.
    struct Dir(String);
    impl Dir {
        fn new(n: &str) -> Dir {
            let d = std::env::temp_dir().join(format!("dusk-{n}-{}", std::process::id()));
            let _ = fs::remove_dir_all(&d);
            fs::create_dir_all(d.join("from")).unwrap();
            fs::create_dir_all(d.join("to")).unwrap();
            Dir(d.to_string_lossy().trim_end_matches('\\').to_string())
        }
        fn p(&self, s: &str) -> String {
            format!("{}\\{s}", self.0)
        }
        fn put(&self, s: &str, what: &str) -> String {
            fs::write(self.p(s), what).unwrap();
            self.p(s)
        }
        fn read(&self, s: &str) -> String {
            fs::read_to_string(self.p(s)).unwrap_or_else(|e| format!("<{e}>"))
        }
        fn has(&self, s: &str) -> bool {
            Path::new(&self.p(s)).exists()
        }
    }
    impl Drop for Dir {
        fn drop(&mut self) {
            let _ = fs::remove_dir_all(&self.0);
        }
    }
    /// Until it has ended, answering every question the same way.
    fn run(from: Vec<String>, to: String, moving: bool, a: Answer) -> Progress {
        let j = Job::start(from, to, moving, || {});
        let t = Instant::now();
        loop {
            let p = j.progress();
            if p.finished {
                return p;
            }
            if p.ask.is_some() {
                j.answer(a, false);
            }
            assert!(t.elapsed() < Duration::from_secs(20), "it hangs");
            std::thread::sleep(Duration::from_millis(5));
        }
    }

    #[test]
    fn copies_folders_and_leaves_the_source() {
        let d = Dir::new("copy");
        fs::create_dir_all(d.p("from\\a\\b")).unwrap();
        d.put("from\\a\\b\\ملف.txt", "one");
        d.put("from\\a\\empty", "");
        let p = run(vec![d.p("from\\a")], d.p("to"), false, Answer::Skip);
        assert_eq!((d.read("to\\a\\b\\ملف.txt").as_str(), d.has("to\\a\\empty"), d.has("from\\a\\b\\ملف.txt")), ("one", true, true));
        assert_eq!((p.skipped, p.cancelled, p.files_done), (0, false, 2));
    }
    #[test]
    fn a_conflict_never_loses_a_file_unasked() {
        for (a, old, moved, gone) in [(Answer::Skip, "old", false, false), (Answer::Replace, "new", true, true), (Answer::KeepBoth, "old", true, true)] {
            let d = Dir::new("conflict");
            let f = d.put("from\\x.txt", "new");
            d.put("to\\x.txt", "old");
            run(vec![f], d.p("to"), true, a);
            assert_eq!(d.read("to\\x.txt"), old);
            assert_eq!(!d.has("from\\x.txt"), gone);
            let n = fs::read_dir(d.p("to")).unwrap().filter(|e| fs::read_to_string(e.as_ref().unwrap().path()).unwrap() == "new").count();
            assert_eq!(n, moved as usize);
        }
    }
    #[test]
    fn a_folder_does_not_go_into_itself() {
        let d = Dir::new("self");
        fs::create_dir_all(d.p("from\\in")).unwrap();
        d.put("from\\x.txt", "x");
        run(vec![d.p("from")], d.p("from\\in"), true, Answer::Skip);
        assert_eq!(d.read("from\\x.txt"), "x");
        assert!(!d.has("from\\in\\from\\in\\from"));
    }
    #[test]
    fn cancelled_copies_leave_no_half_file() {
        let d = Dir::new("cancel");
        fs::write(d.p("from\\big"), vec![7u8; 96 << 20]).unwrap();
        let j = Job::start(vec![d.p("from\\big")], d.p("to"), false, || {});
        while j.progress().done == 0 && !j.progress().finished {
            std::thread::yield_now();
        }
        j.cancel();
        let t = Instant::now();
        while !j.progress().finished {
            assert!(t.elapsed() < Duration::from_secs(20));
            std::thread::sleep(Duration::from_millis(5));
        }
        // Either it was quicker than we were, or nothing is there.
        let n = fs::metadata(d.p("to\\big")).map_or(0, |m| m.len());
        assert!(n == 0 || n == 96 << 20, "{n} bytes are left");
        assert!(d.has("from\\big"));
    }
    #[test]
    fn names_and_undo() {
        let d = Dir::new("names");
        create_folder(&d.p("to"), "New").unwrap();
        assert_eq!(create_folder(&d.p("to"), "New").err(), Some(Trouble::Exists));
        let f = create_file(&d.p("to"), "a.txt").unwrap();
        fs::write(&f, "kept").unwrap();
        assert!(create_file(&d.p("to"), "a.txt").is_err());
        assert_eq!(d.read("to\\a.txt"), "kept");
        let f = d.put("from\\a.txt", "a");
        d.put("from\\b.txt", "b");
        assert!(rename(&f, "b.txt").is_err(), "must not replace another file");
        assert_eq!(d.read("from\\b.txt"), "b");
        let c = rename(&f, "c.txt").unwrap();
        move_back(&[(f.clone(), c)]).unwrap();
        assert_eq!(d.read("from\\a.txt"), "a");
        set_readonly(&f, true).unwrap();
        assert!(item(&f).unwrap().readonly);
        set_readonly(&f, false).unwrap();
    }
    #[test]
    fn lists_and_finds() {
        let d = Dir::new("find");
        fs::create_dir_all(d.p("from\\deep")).unwrap();
        d.put("from\\deep\\Report.txt", "12345");
        let (n, never) = (std::cell::Cell::new(0), AtomicU8::new(0));
        search(&d.p("from"), "report", &never, &mut |i| {
            assert_eq!((i.name.as_str(), i.size), ("Report.txt", 5));
            n.set(n.get() + 1);
            true
        });
        assert_eq!((n.get(), folder_size(&d.p("from"), &never)), (1, (5, 1)));
        assert_eq!(list(&d.p("nowhere")).err(), Some(Trouble::Missing));
    }
    #[test]
    fn packs_and_unpacks() {
        if !tar().exists() {
            return eprintln!("no tar.exe here (Wine): not tested");
        }
        let d = Dir::new("zip");
        d.put("from\\a b.txt", "one");
        d.put("from\\@at.txt", "two");
        let zip = d.p("x.zip");
        archive(false, &zip, &d.p("from"), &["a b.txt".into(), "@at.txt".into()]).unwrap();
        assert_eq!(&fs::read(&zip).unwrap()[..2], b"PK");
        archive(true, &zip, &d.p("to"), &[]).unwrap();
        assert_eq!((d.read("to\\a b.txt"), d.read("to\\@at.txt")), ("one".into(), "two".into()));
        d.put("bad.zip", "nothing");
        assert!(archive(true, &d.p("bad.zip"), &d.p("to"), &[]).is_err());
    }
}
