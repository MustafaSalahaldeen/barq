# Progress of Dusk

Statuses: Not started, In progress, Implemented, Tested, Verified, Blocked.

- **Implemented:** written and compiled without warnings.
- **Tested:** automatic tests, or used in the running program under Wine, with pictures compared to the references.
- **Verified:** seen working on real Windows by the workflow `dusk` (Windows Server 2025, which has the desktop of Windows 11,
  one display of 1024×768, no sound, no graphics card).

**Nobody has used Dusk on a real Windows 11 PC with several displays yet.** That is the most important open step.

| Phase | Part | Status | Notes |
|---|---|---|---|
| 0 | Analysis and documents | Verified | `docs/` |
| 1 | Workspace, settings, log, single instance | Verified | |
| 1 | Windows, drawing, event loop | Verified | |
| 2 | Theme, glass, springs, English and Arabic | Verified | Pictures of both languages, dark and light |
| 3 | Displays: several, portrait, negative coordinates | Tested | Three displays simulated; plugging in and out never tried on hardware |
| 3 | Refresh rate per display (180 Hz) | Implemented | No such display was available |
| 4 | Upper bar, control center, calendar, prayer, weather | Verified | Sound, Wi-Fi and battery: Implemented only, the test PCs have none |
| 4 | Dock: pinned, running, magnified, hiding | Tested | Always at the bottom; no preview when hovering |
| 5 | Window navigator | Verified | Live previews of Paint and Character Map |
| 5 | Screen navigator | Tested | |
| 6 | Zones, snapping with the keys | Verified | Moved a window of Paint |
| 6 | Zone editor, snapping with the mouse | Tested | |
| 7 | Task Manager, 17 pages | Verified | Opened with real processes. Graphics, temperatures and drive health depend on hardware: Implemented |
| 8 | File Explorer | Tested | Copying, conflicts, cancelling, undo, zip and search have tests that also run on Windows |
| 8 | Recycle Bin, sharing, dragging out to other programs | Implemented | Wine cannot show it |
| 9 | Start: programs, files, settings, calculator | Verified | Programs and icons of a real PC; the file index of Windows not tried |
| 10 | Edge: theme and new tab page | Tested | The page in Chromium; neither in Edge itself |
| 11 | Desktop cards, widget gallery | Verified | |
| 12 | Settings, search, displays, shortcuts | Tested | |
| 12 | Profiles, search for a town | Tested | |
| 12 | Import and export of settings | Implemented | The file window of Windows was never used |
| 13 | Installing and removing | Verified | |
| 13 | Taskbar hidden, Dusk killed, taskbar back | Verified | |
| 13 | Safe mode, recovery window | Tested | |
| 15 | Start: units, currencies, plain-word commands, reminders | Tested | Barq's own example sentences are the tests |
| 15 | Timer | Verified | |
| 15 | Focus, stopwatch, reminders, switching off later | Tested | The PC was never really switched off by it |
| 15 | Clipboard history, plain paste, wrong keyboard, hot corners | Verified | In the text box of another program |
| 15 | World clocks, photo card, changes shown in the bar | Tested | |
| 15 | Brightness, camera and microphone in use, End task, new startup programs, sound | Implemented | The test PCs have no such display, camera or sound |
| 16 | Modes: programs at their places, wallpaper, look, and back | Verified | One program and one display |
| 16 | Modes: quiet, bringing moved windows back | Implemented | Quiet was only seen to switch under Wine |
| 16 | Modes: volume | Implemented | The test PCs have no sound |
| 16 | Night light, and the colors back after a crash | Verified | The color table of one display was read; nobody has looked at it yet. Maghrib to Fajr is covered by tests |
| 17 | Ramadan: countdown to iftar and imsak, notices for imsak and tarawih | Tested | Under Wine with shifted times; a real Ramadan has not come yet |
| 17 | Adhkar: card, counting, moving it | Verified | Opened from Start; coming by itself at its time was seen under Wine |
| 14 | Daily use on the three-display PC | Not started | Needs that PC |

## Measured

On the Windows machine of the workflow, portable release build, one small display:

| | Target | Measured |
|---|---|---|
| Processor at rest | below 0.5 % | 0.00–0.02 % |
| Memory | below 150 MB | 49 MB working set, 19 MB private |
| Size of the program | | 2.9 MB and 0.5 MB |

Every display and every open window adds memory (about 4 bytes per pixel): expect clearly more with three displays. Frame
rates, start time and battery use were not measured.

## Known limits

- No UI Automation: a screen reader cannot read Dusk. Keyboard focus is visible and reaches everything.
- Glass shows the wallpaper, not the windows behind (see [DESIGN_SYSTEM.md](DESIGN_SYSTEM.md)).
- The dock stands at the bottom only, and shows no previews when the mouse rests on it.
- File Explorer lists mapped drives and opens `\\server\folder`, but does not look for computers in the network.
- Task Manager: no network amount per program, no 30-day history, no effect of startup programs, no processor wattage or case
  fans, no graphics benchmark. Each of these needs an administrator, a driver or an undocumented source.
- Edge: no glass frame and no sidebar of Dusk inside it; Dusk offers a theme and a new tab page.
- What needs more than an ordinary program may do is in [WINDOWS_INTEGRATION.md](WINDOWS_INTEGRATION.md).

## To go on from here

1. Use it on the three-display PC; write down what is wrong here.
2. Then, by wish: screenshots to draw on, shelf for files and the rest of [FEATURE_PARITY.md](FEATURE_PARITY.md).
3. Then UI Automation, hover previews in the dock, DirectComposition.
