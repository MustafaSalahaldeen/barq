# Feature parity

Every module of Barq 0.11.0 against Dusk. **Dusk is a redesign of the desktop, not yet a replacement for all of Barq:**
of 113 modules with a feature, 33 are carried over, 18 partly, 62 not. Barq therefore stays in this repository, complete, and
can run on the same PC (with one of the two bars switched off).

"Tested" says how: *tests* are automatic ones, *Wine* means used in the running program under Wine, which is not Windows.
What was checked on real Windows is in [IMPLEMENTATION_PROGRESS.md](IMPLEMENTATION_PROGRESS.md).

## Carried over (33)

| Feature | Barq | Dusk | Tested | Limits |
|---|---|---|---|---|
| Windows, pinned and installed programs, icons | `apps.cpp` | `platform/wins.rs`, `platform/apps.rs` | Wine |  |
| Backup of all settings | `archive.cpp` | Settings, export and import | tests, Wine | Settings only, in TOML |
| Night light | `night.cpp` | `core/night.rs`, `platform/gamma.rs` | tests, Windows | Own times as well; no effect on displays whose driver refuses, or in HDR |
| Arranging by hand | `arrange.cpp` | Dock and cards by dragging, bar in the settings | Wine |  |
| Who uses the net | `conns.cpp` | Task Manager, Network and Connections | Wine | Amount per program is not measurable without an administrator |
| What takes up room, health of disks | `disks.cpp` | Task Manager, Drives and Storage | Wine |  |
| File search in Start | `files.cpp` | `start.rs` | tests, Wine |  |
| Drawing | `gfx.cpp` | `ui/gfx.rs` | Wine |  |
| Search in the settings | `lookup.cpp` | `settings.rs` | Wine |  |
| Start, host window, heartbeat | `main.cpp` | `main.rs`, `shell.rs` | Wine |  |
| Prayer times, Hijri date | `pray.cpp` | `core/prayer.rs`, `core/dates.rs` | tests, Wine | Same formulas and checks |
| Ramadan, adhkar | `day.cpp` | `core/faith.rs`, `faith.rs` | tests, Wine; the card on Windows | The same texts. Nothing is drawn over games: what is said at imsak waits until the game ends, or falls away after Fajr |
| Settings | `settings.cpp` | `settings.rs` | Wine | Own options of Dusk; adds profiles, import and export |
| Virtual desktops | `spaces.cpp` | Screen navigator | Wine | Other programs' windows cannot be moved between desktops |
| Load, sound, screens, time | `sys.cpp` | `platform/stats.rs`, `media.rs`, `screens.rs`, `session.rs` | tests, Wine |  |
| Hiding and restoring the taskbar | `taskbar.cpp` | `platform/taskbar.rs`, `apps/recovery` | tests, Wine |  |
| Task manager | `tasks.cpp` | `tasks.rs`, `tasks_more.rs` | Wine | 17 pages instead of one list |
| Settings file, https, threads | `util.cpp` | `core/config.rs`, `platform/util.rs`, `platform/net.rs` | tests, Wine | Typed, with version and backup |
| Glass from the wallpaper | `wall.cpp` | `core/blur.rs`, `ui/gfx.rs` | tests, Wine |  |
| World clocks | `cities.cpp` | `core/cities.rs`, card on the desktop | tests, Wine | The same 72 cities |
| Focus with breaks, eye breaks, switching off later | `daily.cpp` | `daily.rs` | Wine |  |
| Microphone mute from anywhere | `mic.cpp` | `Ctrl+Alt+M`, control center, Start | Wine |  |
| Currencies in Start | `money.cpp` | `core/money.rs` | tests, Wine | Off at first, because the rates come from the internet |
| New startup programs | `newcomers.cpp` | `daily.rs`; Task Manager, Startup | Wine | Looks every five minutes |
| Commands in plain words | `orders.cpp` | `core/orders.rs` | tests, Wine | Without dimming the other screens, which Dusk does not have |
| Photo cards | `photo.cpp` | `desk.rs` | Wine | One folder, a new picture every ten minutes |
| Pasting without formats | `plain.cpp` | `core/clips.rs`, `platform/paste.rs` | tests, Windows | The clipboard holds only the text afterwards |
| Reminders in plain words | `remind.cpp` | `core/remind.rs`, `daily.rs` | tests, Wine | Reminders of Barq are taken over the first time |
| End task from the dock | `stop.cpp` | Dock menu, asks first | Implemented | What Windows needs is refused |
| Timers and stopwatch | `timers.cpp` | `daily.rs` | Wine, Windows | One timer at a time |
| Wrong keyboard language | `twist.cpp` | `core/twist.rs`, `platform/paste.rs` | tests, Windows | Not in consoles |
| Units in Start | `units.cpp` | `core/units.rs` | tests, Wine |  |
| Who has the camera or microphone | `uses.cpp` | `platform/uses.rs`, upper bar | tests | Never seen with a real camera |

## Partly (18)

| Feature | Barq | Dusk | Tested | Limits |
|---|---|---|---|---|
| Cards, calm screen, glass behind others, monitor over games | `extras.cpp` | `desk.rs` | Wine | Cards only. Nothing is drawn over games, as Dusk's brief asks |
| Installed games in one place | `games.cpp` | They appear among all apps | Wine | Not grouped, no launchers |
| Tells when a program eats the PC | `heavy.cpp` | Alerts for memory, processor, drive | Wine | Only while the Task Manager or control center measures |
| Before a game: close what costs much | `helper.cpp` | Gaming mode: Dusk itself steps aside | Wine | Does not close programs |
| Shortcuts for anything | `keys.cpp` | Settings, Shortcuts | tests, Wine | Eleven fixed actions |
| Recent files of a program in its menu | `lately.cpp` | Recent files in Start and File Explorer | Wine | Not per program |
| Uninstalling programs | `leave.cpp` | Link to Installed apps in Windows | Wine |  |
| Start, quick settings, home, clipboard history | `panels.cpp` | `start.rs`, `panels.rs` | Wine | No list of background apps; clipboard history holds text only |
| Time machine for windows | `past.cpp` | "Bring lost windows back" | Wine | No history of arrangements |
| First page of a PDF | `pdf.cpp` | Thumbnail from Windows, where it has one | Wine |  |
| Space shows the selected file | `peekfile.cpp` | Preview in File Explorer | Wine | Pictures and text inside Dusk's Explorer |
| Windows as live pictures | `pip.cpp` | Window navigator | Wine | Not as floating pictures |
| WinRT: music, Wi-Fi, Bluetooth | `rt.cpp` | `platform/media.rs` | Wine | Bluetooth and Wi-Fi open the settings of Windows |
| Bar, dock and island | `shell.cpp` | `bar.rs`, `dock.rs` | Wine | The island is the time in the bar: it shows volume, song, language and microphone for a moment |
| Looks | `themes.cpp` | Dark, light, accents, profiles | Wine | No exchange of looks with others |
| Cleaning, quieter Windows, startup, installing | `tools.cpp` | Startup in Task Manager, `dusk-recovery.exe --install` | Wine | No cleaning: Dusk never deletes by itself |
| Modes (work, study, play) | `modes.cpp` | `core/modes.rs`, `modes.rs` | tests, Windows | No moving wallpaper, no change of the sound output (Windows has no documented way); programs of Barq's modes are not taken over |
| Zones, always in front, corners | `wintools.cpp` | `zones.rs`, title bar and navigator menus | Wine | No see-through windows |

## Not carried over (62)

| Feature | Barq | Note |
|---|---|---|
| Mouse between screens of different density | `across.cpp` |  |
| Open again what was open | `again.cpp` |  |
| Badges | `badges.cpp` |  |
| Whiteboard | `board.cpp` |  |
| Signature, origin and Defender for a file | `check.cpp` |  |
| Large desktop clocks | `clocks.cpp` |  |
| Dancing characters | `dance.cpp` |  |
| Folders in the dock | `dockdirs.cpp` |  |
| Downloads in the island | `downloads.cpp` |  |
| Smaller pictures, mass rename, tidy Downloads | `filetools.cpp` |  |
| Film as wallpaper | `film.cpp` |  |
| Pictures above all windows | `floats.cpp` |  |
| Updating programs with winget | `fresh.cpp` |  |
| Screen to GIF | `gif.cpp` |  |
| Windows as tabs | `groups.cpp` |  |
| Growing character | `grow.cpp` |  |
| Light around the screen | `halo.cpp` |  |
| Text and colors from the screen, time in games | `handy.cpp` |  |
| Voice commands (listening) | `hear.cpp` |  |
| Sounds to work by | `hum.cpp` |  |
| Drawing on the screen | `ink.cpp` |  |
| Copying several things in a row | `line.cpp` |  |
| Process for moving wallpapers | `live.cpp` |  |
| PIN for programs | `lock.cpp` |  |
| Layered wallpapers | `made.cpp` |  |
| Cards of one's own | `mine.cpp` |  |
| Small games | `minis.cpp` |  |
| Good morning card | `morning.cpp` |  |
| A home for every program | `nest.cpp` | Dusk remembers only its own windows |
| Notifications of Windows in the island | `news.cpp` |  |
| Occasions and birthdays | `occasion.cpp` |  |
| Start that learns by the hour | `often.cpp` |  |
| Care for OLED screens | `oled.cpp` |  |
| Program goes online for the first time | `online.cpp` |  |
| Headphones take the sound | `outs.cpp` |  |
| Characters | `pals.cpp` |  |
| Characters | `pets.cpp` |  |
| Quality of the line | `ping.cpp` |  |
| History of games | `plays.cpp` |  |
| Making QR codes | `qr.cpp` |  |
| Reading QR codes | `qrread.cpp` |  |
| Phone remote | `remote.cpp` |  |
| Rules | `rules.cpp` |  |
| Moving wallpapers | `scenes.cpp` |  |
| Seasons | `season.cpp` |  |
| Text in screenshots | `seek.cpp` |  |
| Files to another PC | `send.cpp` |  |
| Shelf for files | `shelf.cpp` |  |
| Screenshots to draw on | `shot.cpp` |  |
| Idle screen as a board | `side.cpp` |  |
| Snow and rain | `snow.cpp` |  |
| Voice commands | `speak.cpp` |  |
| Mouse strokes | `strokes.cpp` |  |
| Sounds | `tones.cpp` |  |
| Duplicate files | `twins.cpp` |  |
| New releases | `update.cpp` | Dusk does not ask the internet |
| Screen time | `usage.cpp` |  |
| Voice notes | `voice.cpp` |  |
| Bars that move with the music | `waves.cpp` |  |
| Weekly report | `week.cpp` |  |
| Quick wheel | `wheel.cpp` |  |
| Workshop for wallpapers | `workshop.cpp` |  |

Modules without a feature of their own (they connect others): `lan.cpp`, `also.cpp`, `craft.cpp`, `deeds.cpp`, `desk.cpp`, `eleven.cpp`, `five.cpp`, `fun.cpp`, `joy.cpp`, `more.cpp`, `near.cpp`, `remotepage.cpp`, `ten.cpp`, `trio.cpp`. The Android app in `phone/` belongs to the phone remote and is not touched.

## New in Dusk

File Explorer with tabs, split view, four views, search, previews, transfers with pause and conflicts, Recycle Bin and undo; window and screen navigator; zone editor; benchmark and flight recorder; profiles; settings for each display; portrait displays; theme and new tab page for Edge; recovery program and safe mode.
