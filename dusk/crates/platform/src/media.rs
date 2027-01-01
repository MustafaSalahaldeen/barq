//! Sound, and what is playing. Both are asked on the worker thread.
use windows::Media::Control::*;
use windows::Storage::Streams::*;
use windows::Win32::Media::Audio::Endpoints::*;
use windows::Win32::Media::Audio::*;
use windows::Win32::System::Com::*;
use windows::core::*;

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Volume {
    /// 0 to 1.
    pub level: f32,
    pub mute: bool,
}
fn endpoint(flow: EDataFlow) -> Result<IAudioEndpointVolume> {
    // SAFETY: COM is running on this thread.
    unsafe {
        let e: IMMDeviceEnumerator = CoCreateInstance(&MMDeviceEnumerator, None, CLSCTX_ALL)?;
        e.GetDefaultAudioEndpoint(flow, eMultimedia)?.Activate(CLSCTX_ALL, None)
    }
}
fn read(flow: EDataFlow) -> Option<Volume> {
    // SAFETY: plain questions.
    unsafe {
        let v = endpoint(flow).ok()?;
        Some(Volume { level: v.GetMasterVolumeLevelScalar().ok()?, mute: v.GetMute().ok()?.as_bool() })
    }
}
/// `None`: there is no such device.
pub fn volume() -> Option<Volume> {
    read(eRender)
}
pub fn microphone() -> Option<Volume> {
    read(eCapture)
}
pub fn set_volume(level: f32) {
    // SAFETY: the value is kept inside its range.
    unsafe {
        if let Ok(v) = endpoint(eRender) {
            let _ = v.SetMasterVolumeLevelScalar(level.clamp(0.0, 1.0), std::ptr::null());
        }
    }
}
/// The speakers in use, by their stable name, and how loud they are.
pub fn speakers() -> Option<(String, f32)> {
    // SAFETY: COM is running on this thread; the name is freed by `take`.
    unsafe {
        let e: IMMDeviceEnumerator = CoCreateInstance(&MMDeviceEnumerator, None, CLSCTX_ALL).ok()?;
        let id = crate::util::take(e.GetDefaultAudioEndpoint(eRender, eMultimedia).ok()?.GetId().ok()?);
        Some((id, volume()?.level))
    }
}
/// Of speakers that need not be the ones in use.
pub fn set_volume_of(id: &str, level: f32) -> Result<()> {
    // SAFETY: COM is running on this thread; the value is kept inside its range.
    unsafe {
        let e: IMMDeviceEnumerator = CoCreateInstance(&MMDeviceEnumerator, None, CLSCTX_ALL)?;
        let v: IAudioEndpointVolume = e.GetDevice(&HSTRING::from(id))?.Activate(CLSCTX_ALL, None)?;
        v.SetMasterVolumeLevelScalar(level.clamp(0.0, 1.0), std::ptr::null())
    }
}
pub fn set_mute(microphone: bool, on: bool) {
    // SAFETY: a plain switch.
    unsafe {
        if let Ok(v) = endpoint(if microphone { eCapture } else { eRender }) {
            let _ = v.SetMute(on, std::ptr::null());
        }
    }
}

/// Called by Windows on a thread of its own whenever somebody changes the volume, the keys of the keyboard included.
#[implement(IAudioEndpointVolumeCallback)]
struct Heard(Box<dyn Fn() + Send + Sync>);
impl IAudioEndpointVolumeCallback_Impl for Heard_Impl {
    fn OnNotify(&self, _: *mut AUDIO_VOLUME_NOTIFICATION_DATA) -> Result<()> {
        (self.0)();
        Ok(())
    }
}
/// As long as it lives, `tell` hears of every change of the speakers that were the chosen ones when it was made.
pub struct Ear(IAudioEndpointVolume, IAudioEndpointVolumeCallback);
impl Ear {
    pub fn new(tell: impl Fn() + Send + Sync + 'static) -> Option<Ear> {
        let (v, c) = (endpoint(eRender).ok()?, IAudioEndpointVolumeCallback::from(Heard(Box::new(tell))));
        // SAFETY: both live as long as the connection, which drop ends.
        unsafe { v.RegisterControlChangeNotify(&c).ok()? };
        Some(Ear(v, c))
    }
}
impl Drop for Ear {
    fn drop(&mut self) {
        // SAFETY: registered in new.
        unsafe {
            let _ = self.0.UnregisterControlChangeNotify(&self.1);
        }
    }
}
/// The sound Windows has for reminders, as loud as Windows is.
pub fn chime() {
    // SAFETY: a name of Windows; it plays on a thread of its own.
    unsafe {
        let _ = PlaySoundW(w!("Notification.Reminder"), None, SND_ALIAS | SND_ASYNC | SND_SYSTEM);
    }
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Track {
    pub title: String,
    pub artist: String,
    pub app: String,
    pub playing: bool,
    /// Seconds.
    pub at: f64,
    pub length: f64,
}
pub struct Player(GlobalSystemMediaTransportControlsSessionManager);
impl Player {
    pub fn new() -> Option<Player> {
        GlobalSystemMediaTransportControlsSessionManager::RequestAsync().ok()?.join().ok().map(Player)
    }
    fn session(&self) -> Option<GlobalSystemMediaTransportControlsSession> {
        self.0.GetCurrentSession().ok()
    }
    pub fn now(&self) -> Option<Track> {
        let s = self.session()?;
        let p = s.TryGetMediaPropertiesAsync().ok()?.join().ok()?;
        let t = s.GetTimelineProperties().ok();
        let sec = |v: Option<windows::Foundation::TimeSpan>| v.map_or(0.0, |t| t.duration as f64 / 1e7);
        let title = p.Title().ok()?.to_string_lossy();
        (!title.is_empty()).then(|| Track {
            title,
            artist: p.Artist().map(|a| a.to_string_lossy()).unwrap_or_default(),
            app: s.SourceAppUserModelId().map(|a| a.to_string_lossy()).unwrap_or_default(),
            playing: s.GetPlaybackInfo().and_then(|i| i.PlaybackStatus()).is_ok_and(|s| s == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing),
            at: sec(t.as_ref().and_then(|t| t.Position().ok())),
            length: sec(t.as_ref().and_then(|t| t.EndTime().ok())),
        })
    }
    /// The bytes of the cover, a PNG or JPEG.
    pub fn cover(&self) -> Option<Vec<u8>> {
        let r = self.session()?.TryGetMediaPropertiesAsync().ok()?.join().ok()?.Thumbnail().ok()?.OpenReadAsync().ok()?.join().ok()?;
        let n = r.Size().ok()?.min(8 << 20) as u32;
        let d = DataReader::CreateDataReader(&r).ok()?;
        d.LoadAsync(n).ok()?.join().ok()?;
        let mut b = vec![0u8; n as usize];
        d.ReadBytes(&mut b).ok()?;
        Some(b)
    }
    /// -1 back, 0 play or pause, 1 next.
    pub fn go(&self, what: i32) {
        if let Some(s) = self.session() {
            let _ = match what {
                -1 => s.TrySkipPreviousAsync(),
                0 => s.TryTogglePlayPauseAsync(),
                _ => s.TrySkipNextAsync(),
            };
        }
    }
}
