# The architecture of Dusk

```
dusk/
  crates/core       no Windows in it: geometry, springs, blur, dates, prayer times, calculator, search, zones, settings
  crates/platform   the only crate that talks to Windows: windows, files, processes, sensors, sound, displays, session
  crates/ui         drawing (Direct2D, DirectWrite), real windows, one frame of interface, widgets, theme, icons
  apps/dusk         bar, dock, desktop cards, Start, navigators, zones, Task Manager, File Explorer, settings
  apps/recovery     guard, recovery, installer. Small, no drawing
  edge/             theme and new tab page for Microsoft Edge
  tools/            packaging and the check on a live PC
```

`core` ← `platform` ← `ui` ← `apps`; never the other way round. `core` is tested on any system.

## The interface framework

| | Looked at | Result |
|---|---|---|
| GPUI | No layered, click-through or no-activate windows on Windows without patching it | no |
| Slint | Glass, magnifying dock and per-window alpha need a renderer of one's own beside it | no |
| Iced / wgpu | A graphics device for a bar that stands still; well above the memory target | no |
| `windows` + Direct2D + DirectWrite | Arabic shaping, color fonts and ClearType-free text from Windows itself; small; full control over windows | **chosen** |

Interface code is immediate: `ui.button(...)` draws and answers in the same call. State that outlives a frame (springs, scroll
positions, focus) lives in `Mem`, by id. Mirroring for Arabic happens in one place (`Ui::m`).

## From an event to the screen

1. `window::wait` sleeps in `GetMessage`. At rest nothing runs but one timer a second.
2. Messages become `Ev` values for the surface they belong to.
3. `Shell::frame` draws the surfaces that changed. Small changes redraw only their rectangle.
4. The bitmap goes to Windows with `UpdateLayeredWindow`. Fading and sliding of a whole window only changes its opacity and
   place; it is not drawn again.
5. As long as a spring moves, the loop waits for the next refresh of the display and continues. After that it sleeps again.

Views do not act on each other. They return `Act` values, and `Shell::run` carries them out.

## Threads

The interface thread never waits for a disk, the network or another program. `Worker::run` does the work elsewhere and brings
back a closure for the interface thread. Measuring runs on a thread of its own, and only what an open page needs. Copying
files is a `Job` with its own thread, which can be paused, cancelled and asked questions.

## When something goes wrong

| | |
|---|---|
| Dusk crashes | `dusk-recovery.exe --guard` waits for the process to end and shows the taskbar again |
| It crashes four times in a row at the start | The next start is in safe mode: taskbar untouched, no zones, default look, nothing saved |
| The drawing target is lost | It is made anew and everything is redrawn |
| The settings are damaged | The file is set aside, and the last good copy is used |
| The recovery program is missing | Dusk refuses to hide the taskbar at all |

## Unsafe code

Calls to Windows are `unsafe` and are kept in `platform` and in three files of `ui`. Each block says why it is sound. `core` has none.

## Not done: DirectComposition

Surfaces are bitmaps in memory. This needs about 4 bytes per pixel of every open window, and works without a graphics
driver. DirectComposition would move that to the graphics card; `Window::draw` and `Window::present` are the only places that
would change.
