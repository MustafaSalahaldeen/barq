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
