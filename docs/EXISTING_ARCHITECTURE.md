# The existing application (Barq 0.11.0)

What the C++ program is and how it works, read from its source before Dusk was written. The source stays in `src/` and is
still what `build.ps1` and the release workflow build.

| | |
|---|---|
| Language | C++20, about 47,000 lines in 129 files, no third-party library |
| Build | `build.ps1` with MSVC, one `Barq.exe` of about 6 MB, `--selftest` runs its checks |
| Process | One process with one interface thread. Helpers of the same file: `--live` (moving wallpapers, characters), `--hear` (voice commands), `--guard` (brings the taskbar back) |
| Drawing | Direct2D in software into bitmaps, shown as layered windows (`UpdateLayeredWindow`). Glass is a small blurred copy of the wallpaper |
| Loop | A hidden host window receives everything. One heartbeat a second, everything else waits for an event |
| Slow work | Short-lived threads that post their result to the host window |
| Settings | One flat file, `%APPDATA%\Barq\barq.ini` (`key=value`); also `todo.txt`, `restore.txt`, and `portable.flag` beside the program |
| Windows | Changes to Windows are written to `restore.txt` first, and undone at the end or by the guard |
| Languages | English and Arabic, in pairs in the code (`T("en", "ar")`), mirrored right to left |
| Other parts | `phone/`, an Android app that talks to the "phone remote" of Barq |

`core.h` declares everything that modules share. Files such as `more.cpp`, `near.cpp`, `five.cpp` and `eleven.cpp` are
switchboards: each connects the modules of one release with the rest.

## What was worth keeping

- Waiting for events instead of polling; measuring only while somebody looks.
- Glass from the wallpaper: it costs nothing while nothing changes, and needs no undocumented call.
- Every change to Windows noted first and undone by a second process.
- The prayer times and the Hijri date, including their checks.

## What was changed, and why

- Modules reach into each other through one large header. Dusk has crates with one direction of dependency.
- Settings are untyped strings. Dusk has types, defaults, limits, a version and a backup copy.
- The interface is painted by hand per window, with places worked out twice (painting and clicking). Dusk draws and asks in
  one step, so a button cannot be in another place than it seems.
