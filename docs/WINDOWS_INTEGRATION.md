# Dusk and Windows

Dusk runs beside Explorer as an ordinary program of the user. No administrator rights, no service, no driver, no hook into
other processes, no changed system file.

| What | How | Undone by |
|---|---|---|
| Room for the bar | App bar (`SHAppBarMessage`), as every toolbar | ending Dusk |
| Hiding the taskbar (off at first) | `ShowWindow` and the auto-hide flag; the old state is written to a file first | ending Dusk, the guard, `dusk-recovery.exe` |
| Start with Windows (off at first) | `HKCU\…\Run` | switch in the settings, uninstalling |
| Shortcuts | `RegisterHotKey`; one that another program has is reported | ending Dusk |
| Zones | `SetWinEventHook` out of process, `SetWindowPos` | nothing to undo |
| Clipboard history | `AddClipboardFormatListener`; text only, in memory only; what is marked as private is left out | switch in the settings, ending Dusk |
| Pasting, wrong keyboard | `Ctrl+C` and `Ctrl+V` are sent to the window in front, only when asked by a shortcut or a click | nothing to undo |
| Hot corners (off at first) | A window of two dots in each chosen corner. A click exactly there reaches Dusk, not what is below | switch in the settings |
| Night light (off at first) | The color table of each display (`SetDeviceGammaRamp`). What was there is written to `night.txt` first. Nothing is drawn over the screen; a game gets its real colors | ending Dusk, the guard after a crash, the next start, `dusk-recovery.exe` |
| Modes | Volume (`IAudioEndpointVolume`), wallpaper (`IDesktopWallpaper`), places of windows (`SetWindowPos`), only on a click. How it was is saved first. A slideshow, Spotlight or plain color is left alone, because nothing could bring it back | the same mode again; the wallpaper also by uninstalling |
| Brightness | DDC/CI, as the buttons of the display | nothing to undo |
| Camera and microphone in use | Reads what Windows notes for its privacy page (`ConsentStore` in `HKCU`) | nothing to undo |
| Windows dark or light, by a command | The two values behind the switch of Windows in `HKCU\…\Themes\Personalize` | the same command, or Windows' settings |
| Window previews | DWM thumbnails | nothing to undo |
| Installing | `%LOCALAPPDATA%\Programs\Dusk`, a Start menu entry, an uninstall entry in `HKCU` | `dusk-recovery.exe --uninstall`, or Installed apps in Windows |
| Edge | Theme and extension that the user adds | Remove in `edge://extensions` |

## What needs more than an ordinary program may do

| Wanted | Why not | Instead |
|---|---|---|
| Replacing the title bars of other programs | Needs code inside them | Dusk's own windows have the designed bar; for others there are zones, the window navigator and the dock menu |
| The `Win` key opening Dusk's Start | Belongs to Explorer; taking it needs a keyboard hook for everything typed | `Ctrl+Alt+Space`, can be changed |
| Restyling the frame of Edge | Needs a patched browser | Theme and new tab page |
| Ending or changing system processes | Protected; would bring Windows down | Critical ones are marked and refused; others need Windows' own administrator question |
| Network use per program | Event tracing needs an administrator | Connections per program are shown; the amount is only shown per adapter |
| History of 30 days per app | The database belongs to the system account | Measured since Dusk's Task Manager was opened, and labeled so |
| CPU package power, case fans | Needs a kernel driver | Said on the page; only values that Windows or the graphics driver report are shown, never as power at the wall |
| Moving windows between virtual desktops | No documented call for windows of others | Desktops are shown; switching uses the shortcut of Windows |

## Network

Dusk connects only when weather is switched on or a town is looked up (Open-Meteo, over HTTPS, with the coordinates or the
name of the town), and when currencies are switched on (one table of rates a day from open.er-api.com; neither amounts nor
what is typed are sent). Searching the web from Start opens the browser with a Google address. There is no account, telemetry or update check.
