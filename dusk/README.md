# Dusk

A glass desktop for Windows 11 in Rust: upper bar, dock, desktop cards, Start, window and screen navigator, zones, Task
Manager and File Explorer, in English and Arabic. It runs beside Explorer and replaces nothing in Windows.

It is the redesign of [Barq](../README.md), which stays in this repository. What Dusk does not have yet is in
[FEATURE_PARITY.md](../docs/FEATURE_PARITY.md), what was tested and how in
[IMPLEMENTATION_PROGRESS.md](../docs/IMPLEMENTATION_PROGRESS.md).

## Build

Rust (stable, MSVC) and the Windows SDK are needed.

```powershell
./tools/package.ps1     # dist/Dusk: dusk.exe, dusk-recovery.exe, the Edge files, licences
```

## Use

- **Try it:** put an empty file `portable.flag` beside `dusk.exe` and start it. Settings stay in `data` beside it.
- **Install:** `dusk-recovery.exe --install`, for this account only, without administrator rights.
- **Remove:** Installed apps in Windows, or `dusk-recovery.exe --uninstall`. Settings in `%APPDATA%\Dusk` stay.

The taskbar of Windows stays visible until "Hide the taskbar of Windows" is switched on in Settings, General.

| Keys | |
|---|---|
| `Ctrl+Alt+Space` | Start |
| `Ctrl+Alt+W` | Windows |
| `Ctrl+Alt+D` | Displays |
| `Ctrl+Alt+E` | File Explorer |
| `Ctrl+Shift+Alt+T` | Task Manager |
| `Ctrl+Alt+arrow` | Window in front to the next zone |
| `Ctrl+Alt+Shift+R` | Bring lost windows back |
| `Ctrl+Alt+V` | Clipboard: choose what was copied before |
| `Ctrl+Alt+Shift+V` | Paste as plain text |
| `Ctrl+Alt+K` | Selected text was typed with the wrong keyboard language |
| `Ctrl+Alt+M` | Microphone on or off |
| `Ctrl+Alt+1` to `9` | Mode on; once more: back to how it was |

Start also answers sentences: `5 kg in pounds`, `50 usd to jod`, `timer 10 minutes`, `remind me tomorrow at 5 to call`,
`shut down in 20 minutes`, `volume 30`, and the same in Arabic. Options are in Settings, Daily helpers.
`work mode`, `normal mode`, `night light` and `adhkar` work as well; what a mode does is chosen in Settings, Modes and night light.

All shortcuts can be seen and changed in Settings, Shortcuts.

## When something is wrong

`dusk-recovery.exe` shows the taskbar again, starts Dusk in safe mode, or sets everything back. If Dusk ends by itself while
the taskbar is hidden, that happens without being asked.

## Checks

```powershell
cargo fmt --all -- --check
cargo clippy --workspace --all-targets -- -D warnings
cargo test --workspace
./tools/live.ps1        # starts the packaged program on this PC for about a minute
```

`.github/workflows/dusk.yml` runs all of them on Windows for every push that changes `dusk/`.
