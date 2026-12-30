<p align="center"><img src="res/barq.png" width="96" alt=""></p>
<h1 align="center">Barq · برق</h1>
<p align="center">A new face for Windows 11: a bar, a dock, an island, panels, desktop cards and a handful of tools.<br>One file of 0.9 MB. No browser inside, no account, no tracking, free.</p>
<p align="center"><a href="../../releases/latest">Download</a> · <a href="#بالعربي">بالعربي</a></p>

![Desktop](docs/desktop.png)

## What it does

| | |
|---|---|
| **Bar** | Window in front, music, network speed, processor, memory, disk, weather, language, sound, background apps. Three shapes, on every screen or only some. |
| **Dock** | Your programs with magnification, live previews and unread marks. Each screen shows its own windows. Hides never, always, or only when a window needs the room. |
| **Island** | The time in a pill that grows for a song, the volume, a timer, the keyboard language. |
| **Panels** | Start with search and a calculator, quick settings, a home panel with player, to-dos and calendar, and a clipboard history. |
| **Desktop** | Cards you drag where you like, blurred glass behind the programs you choose, and a calm screen while you are away. |
| **Tools** | Cleaner, 17 switches for a quieter Windows, startup programs, and a monitor on top of games. |

Everything can be added, removed, sorted and changed in the settings, in English and in Arabic. Changes show at once.

![Panels](docs/panels.png)

| Neon | Light |
|---|---|
| ![Neon](docs/neon.png) | ![Light](docs/light.png) |

## How light it is

Measured on a Ryzen 5 3600 with three screens, the bar and dock on all of them and two cards, in the first minutes after the start:

| | |
|---|---|
| Memory (private working set) | 8 to 11 MB, plus 0.1 MB for the guard |
| Committed memory | about 34 MB |
| Processor | 0.08 to 0.14 % |
| Program | 0.9 MB, one file |

That was in everyday use, with a game running and browser, chat and file windows open. On an empty desktop it is about 6 MB and 0.03 %. An open panel takes up to about 30 MB, which is given back when it closes, and while you move sliders or run the mouse along the dock it works harder for that moment.

It stays light because it only paints when something changes, lets the processor draw so that no graphics driver is loaded, and blurs the wallpaper once instead of all the time.

## Install

Get **Barq-Setup.exe** from the [latest release](../../releases/latest) and open it. No administrator needed. Or take **Barq.exe** and run it from any folder.

Windows may warn about an unknown publisher, because the program is not signed. You can check the file against `SHA256SUMS.txt`, or build it yourself.

| | |
|---|---|
| `Ctrl+Alt+B` | Windows taskbar back, and away again |
| `Ctrl+Alt+O` | Monitor over games |
| `Barq.exe --try` | Beside the Windows taskbar, hides nothing |
| `Barq.exe --open start` | Also `quick`, `home`, `clip`, `tray`: for shortcuts of your own |
| `Barq.exe --quit` | Ends it and brings everything back |
| `Barq.exe --restore` | Brings the taskbar and desktop icons back by hand |

## What it touches

You should not have to trust a program that replaces your taskbar. So:

- **The taskbar** is hidden, not removed. What was changed is written to a file first, and a second tiny process waits: should Barq crash, it brings the taskbar back.
- **The network** is used for the weather only ([open-meteo.com](https://open-meteo.com)). It gets the position of the town you chose, and the name you type when you look for a town. Searching the web opens your own browser.
- **The keyboard**: Barq needs to notice the Windows key, and `Win+V`. It looks at nothing else and keeps nothing. One switch turns it off.
- **The clipboard** stays in memory, and what password managers mark as secret is left out.
- **The cleaner** empties a fixed list of cache folders, follows no links, shows the sizes first and asks twice.
- **The Windows switches** remember the value from before and put exactly that back.
- **Settings** are one readable file in `%APPDATA%\Barq`. With an empty file `portable.flag` beside the program they stay in its own folder.

## Build it

Visual Studio 2022 with "Desktop development with C++", then:

```powershell
.\build.ps1
```

Nothing is downloaded: Barq uses only what comes with Windows. The script also runs the checks. Every release is built by [GitHub Actions](.github/workflows/build.yml) from the source you see here.

## Known limits

- Windows 11, 64 bit.
- The monitor shows graphics load and temperature for NVIDIA cards only, and appears over games in a borderless window, not in exclusive full screen.
- Brightness needs a laptop screen or a monitor that allows it over the cable (DDC/CI).
- Windows of programs that run as administrator can't get glass.

The idea came from [Windows All-in-One Utility](https://github.com/rafatahmed210907/desktopsoftware-claude). Barq is written from scratch and shares no code or pictures with it.

---

<div dir="rtl">

## بالعربي

برق بيعطي ويندوز 11 شكل جديد: بار فوق، دوك تحت، جزيرة بالنص، لوحات، كروت على سطح المكتب، وشوية أدوات. ملف واحد حجمه 0.9 ميجا، مجاني، بدون حساب وبدون تتبع.

![اللوحات](docs/panels-ar.png)

**كل إشي بتقدر تضيفه وتشيله وترتبه وتعدله** من الإعدادات، والتغيير بيبيّن فوراً.

![الإعدادات](docs/settings-ar.png)

- **خفيف:** 8 إلى 11 ميجا رام و 0.08 إلى 0.14% معالج، على 3 شاشات ولعبة شغالة ونوافذ مفتوحة.
- **التثبيت:** نزّل **Barq-Setup.exe** من [آخر إصدار](../../releases/latest) وافتحه. ما بده صلاحية مسؤول.
- **بدك تجرّب بس؟** شغّل <code dir="ltr">Barq.exe --try</code>، بيشتغل جنب شريط الويندوز وما بخبي إشي.
- **بدك ترجع لشريط الويندوز؟** <code dir="ltr">Ctrl+Alt+B</code> بأي وقت. ولو البرنامج وقع، في عملية صغيرة بترجّعه لحالها.
- **النت:** للطقس بس. **الحافظة:** بالذاكرة بس. **الكيبورد:** بيشوف زر الويندوز و <code dir="ltr">Win+V</code>، وما بيحفظ إشي.
- **التحذير من ناشر غير معروف** طبيعي لأن البرنامج مش موقّع (الشهادة بمصاري). الملف بيبنيه GitHub من نفس الكود اللي قدامك.

</div>

## License

[MIT](LICENSE)
