# Feature inventory of Barq 0.11.0

What each module does, in the words of its own source. How much of it Dusk has is in [FEATURE_PARITY.md](FEATURE_PARITY.md).

| Module | What it does |
|---|---|
| `across.cpp` | The mouse from one screen to the next at the same real height. Windows only knows pixels: between screens of different size the pointer jumps up or down. |
| `again.cpp` | What was open the last time the PC was used. After the next sign-in Barq asks whether to open it again, all at once and at the same places. |
| `also.cpp` | The one place that the rest of Barq talks to about large clocks, occasions, timers, cities, voice notes and the week. |
| `apps.cpp` | Open windows, pinned programs, installed programs and their icons. |
| `archive.cpp` | All settings in one file (.barqbackup), and back out of it. Only what is on the lists below ever goes in or comes out, so neither a secret nor something of this one PC can slip through, and a file from somebody else can not switch on anything it should not: |
| `arrange.cpp` | Arranging by hand: whatever is on the bar, in the dock and on the desktop is taken with the mouse and put where it belongs. |
| `badges.cpp` | Small marks for things that were really done. They come quietly, count from the day they are switched on, and stay on this PC. |
| `board.cpp` | A quick whiteboard (barq:board): a calm page to draw on with a pen, a marker, lines, arrows, boxes and text. Several pages, kept in one small file as strokes, not as pictures. |
| `check.cpp` | Look at a file before opening it: who signed it, where it came from, its checksum, and what the Defender of this PC says. |
| `cities.cpp` | What time it is in other cities. Windows knows the zones and when their summer time begins; which city lies in which zone stands here, so nothing is asked from the internet. |
| `clocks.cpp` | Large clocks for the desktop: with hands, with thin digits, in two bold rows, the time in Arabic words, and a quiet one with both dates. |
| `conns.cpp` | Who uses the net: a page of the task manager. Without administrator rights the counters of the single connections stay shut, but Windows keeps a sum of bytes for each program (the one its own "data usage" page shows) and hands that out. |
| `craft.cpp` | The one place that more.cpp talks to about the workshop for wallpapers, characters that dance, and groups of windows. |
| `daily.cpp` | Small things for the day: work and rest in turns, a break for the eyes, switching off after a while, habits, the daily portion of the Quran, and the weather hour by hour. |
| `dance.cpp` | The characters move to the song that plays. Nothing is listened to: Windows keeps one number, how loud it is just now, and the beat is found from how that number jumps. |
| `day.cpp` | The day of a Muslim beside the prayer times: Ramadan, and the adhkar of the morning and the evening. |
| `deeds.cpp` | What was really done, once and for all: the growing character and the badges both read it from here. deeds.txt: |
| `desk.cpp` | The one place that more.cpp talks to about pictures that float above everything, reading QR codes, the backup of the settings and game sessions. |
| `disks.cpp` | What takes up the room on a disk, and how the disks are doing. It only looks and shows: nothing is deleted here. |
| `dockdirs.cpp` | Folders in the dock: a click shows what is in them, right above the dock. They are kept among the pinned programs. |
| `downloads.cpp` | What is being downloaded, in the island: Windows tells when something changes in the folder, nothing is asked while nothing loads. |
| `eleven.cpp` | The one place that more.cpp talks to about what came with 0.11: windows as small live pictures, programs at their home, copying one after another, the last files of a program, updates of programs. |
| `extras.cpp` | Cards on the desktop, the calm screen, glass behind other programs, the monitor over games. |
| `files.cpp` | Files in Start's search. Windows keeps an index of names already, so it is only asked; Barq keeps no list of its own. |
| `filetools.cpp` | Three windows for files: smaller pictures, new names for many files, and order in Downloads. Nothing here deletes or overwrites. |
| `film.cpp` | A film as wallpaper, and how loud it is right now. Only the process of the wallpapers uses this, and the parts of Windows that read films are loaded when there is one. |
| `five.cpp` | The one place that the rest of Barq talks to about text inside screenshots, Start by the hour, cards of one's own, the whiteboard and voice commands. |
| `floats.cpp` | Pictures that stay above all windows: a part of a screenshot, what is in the clipboard, or a file. Drag moves one, the wheel sizes it, Ctrl and the wheel make it see-through. |
| `fresh.cpp` | Programs that have a newer version, and bringing them up to date. The work is done by winget, which Microsoft ships with Windows 11: |
| `fun.cpp` | What the little characters say and when, what falls on the screen as it does outside, and the shortcuts of drawing on the screen and of the GIF recorder. |
| `games.cpp` | The installed games of all launchers in one place. Everything comes from the files and registry keys that the launchers leave on this PC: |
| `gfx.cpp` | Painting. Direct2D in software into small bitmaps: no graphics driver is loaded into the process, which alone saves some 50 MB, and nothing is painted while nothing changes. |
| `gif.cpp` | A short film of a part of the screen as an animated GIF. Every picture holds only what has changed since the one before, with colours of its own, and goes to the file at once: |
| `groups.cpp` | Groups of windows as tabs. Two or more windows share one place, and a small strip of ours above the front one says who is there. |
| `grow.cpp` | A character that grows: from an egg to a big one, with the work, the habits and the daily portion somebody finishes. |
| `halo.cpp` | A soft light around the edges of the screen when a timer is over, at the call to prayer and for reminders. Clicks go through it, and it goes by itself. |
| `handy.cpp` | Small helpers: text and colours from the screen, places of windows, batteries, time in games. |
| `hear.cpp` | The ears of the voice commands: a process of its own (Barq.exe --hear) that lives only while somebody speaks. It opens the microphone, listens for at most eight seconds against a fixed list of commands, says which one it was and is gone, with all the memory it took. |
| `heavy.cpp` | Tells when a program keeps eating the PC: much of the processor for minutes, very much memory, or more and more of it. |
| `helper.cpp` | Before a game: which open programs take a lot, and may be closed. Nothing is closed without a click, except what the user said should always go. |
| `hum.cpp` | Sounds to work by: rain, waves, fire, wind, a stream, crickets and brown noise, mixed as one likes. Every sample is calculated while it plays: |
| `ink.cpp` | Drawing on the screen itself: a see-through layer over the screen the mouse is on, with a pen, a marker, arrows and boxes. |
| `joy.cpp` | The one place that more.cpp talks to about the growing character, the good-morning screen, the seasons, the small games and the badges. |
| `keys.cpp` | Shortcuts of their own: any combination of keys opens a program, a folder, a website or something Barq does. Also the window where one presses the keys and picks what they open; the quick wheel uses it as well. |
| `lan.cpp` | ---------------------------------------------------------------- which network |
| `lately.cpp` | The files a program had open last, for its menu in the dock. Windows keeps that list (the one a right click on its own taskbar shows); Barq asks for it at the moment of the click and keeps nothing. |
| `leave.cpp` | Taking a program off this PC. The list is the one Windows keeps, the work is done by the uninstaller of the program itself, and afterwards Barq shows what stayed behind and why it thinks so. |
| `line.cpp` | Copy several things one after another, then paste them one after another, in the same order. While it is on, Ctrl+V belongs to Barq: |
| `live.cpp` | The process the moving wallpapers and the little characters live in: Barq.exe --live. It is one of its own for two reasons. |
| `lock.cpp` | A PIN in front of a program. A window of Barq lies over the program until the PIN is typed. That keeps curious eyes away, nothing more: |
| `lookup.cpp` | The search of the settings. Nobody keeps a list for it: the pages are gone through once without painting, in both languages, and whatever they would have shown is what can be found. |
| `made.cpp` | A wallpaper of layers. What stands still is painted once, each run of such layers onto a picture of its own; what moves is drawn once in each of its poses and then only copied, dot onto dot. |
| `main.cpp` | Start, the hidden window everything reports to, and the one slow heartbeat. |
| `mic.cpp` | The microphone: muted and heard again from anywhere. Windows does the muting, so it holds for every program; Barq only asks for it and shows it. |
| `mine.cpp` | Cards of one's own: lines made of blocks (text, clock, weather, a button, a picture...), put together in a window with a live picture of the card. |
| `minis.cpp` | Small games for a short break: 2048, snake, mines, pairs and a new board of lights every day. The rules are plain structs without a window. |
| `modes.cpp` | Modes: work, study, play and your own. One click opens programs at their places, changes the moving wallpaper, the sound and whether Barq keeps quiet; another click brings all of that back. |
| `money.cpp` | "50 دولار", "20 usd to jod": currencies, for the search in Start. The rates come once a day from open.er-api.com, as one table that is the same for everybody: |
| `more.cpp` | The one place that main.cpp talks to about themes, locks, who listens, ping, games, headphones and plain text. |
| `morning.cpp` | Good morning: one calm card on the main screen the first time somebody sits down on a day. It is there once, goes away with any key, click or by itself, and never comes over a game or a film. |
| `near.cpp` | The one place that the rest of Barq talks to about the phone remote, files to another PC, rules and the time machine for windows. |
| `nest.cpp` | Every program at its home: a place and a screen chosen once, and its first window goes there whenever it opens. |
| `newcomers.cpp` | Tells when a program has added itself to what starts with Windows, and offers to switch it off, in the same way as the page "Startup programs". |
| `news.cpp` | The notifications of Windows, told by the island. Off until the user wants it, because messages pass through here: |
| `night.cpp` | Night light: the screens get warmer after Maghrib and go back before the morning. It works with the colour tables of the graphics card, so it costs nothing while it is on. |
| `occasion.cpp` | Occasions of one's own, with a sign and a colour each, birthdays that come back every year, and a large card that counts down to one of them. |
| `often.cpp` | Start that learns by the hour: which programs are usually opened at this time of this day. Off until somebody switches it on. |
| `oled.cpp` | OLED screens keep a trace of what stands still for a long time. What Barq shows all day therefore walks a few dots to and fro, gets faint while nobody is there, and the calm screen becomes black with a clock that wanders. |
| `online.cpp` | Tells when a program goes online that never did before. Now and then it looks at the list of open connections that Windows keeps, and remembers only which programs there were: |
| `orders.cpp` | Commands in Start, in plain words: "shut down in an hour", "volume 30", "طفّي بعد ساعة", "اكتم". Only what is a command to its last word counts; everything else stays a search. |
| `outs.cpp` | Headphones that take the sound by themselves when they are connected. The device says so (the notifications of the sound code), nothing is asked. |
| `pals.cpp` | Four more little characters: a dinosaur, a penguin, a ghost, and what turns the little guy into a ninja. Drawn as those in pets.cpp: |
| `panels.cpp` | What opens from the bar: Start, quick settings, home, clipboard, background apps. A panel exists only while it is open. |
| `past.cpp` | A time machine for windows: Barq remembers the last arrangements by itself, and one click brings the windows back to where they stood. |
| `pdf.cpp` | The first page of a PDF, drawn by Windows. It happens in a process of its own that is gone afterwards: the part of Windows that reads PDFs is large, and a broken file can not take Barq with it. |
| `peekfile.cpp` | The space bar shows the file that is selected in Explorer or on the desktop, large. Space or Esc closes it, the arrows go on to the next one. |
| `pets.cpp` | The little characters that walk about on the screen. They stand on the dock, on the floor and on the upper edges of windows, can be picked up and thrown, and cost next to nothing while they rest. |
| `photo.cpp` | A photo on the desktop, or the photos of a folder one after the other. Only a copy as large as the card is kept, made while reading the file, so a photo of a camera costs no more than a small one. |
| `ping.cpp` | How good the line is: to the router, which is at home, and to an address on the internet, which is not. It asks only while somebody looks at it, or where it was switched on: |
| `pip.cpp` | Any window as a small live picture that stays above the others. Windows itself (DWM) keeps the picture fresh, as in Alt+Tab: |
| `plain.cpp` | The text of the clipboard without colours, sizes and links, into the window in front. For a moment the clipboard holds only the text; as soon as the program has taken it, what was there before comes back. |
| `plays.cpp` | How the time in games was spent: sessions, the longest one, the last one, and four weeks at a glance. The time itself is counted in handy.cpp; both share played.txt: |
| `pray.cpp` | Prayer times, the Hijri date, words of remembrance, days that are coming, and the colours of the sky. All of it is worked out here from the place of the town: |
| `qr.cpp` | QR codes made here, without any service: bytes, error correction M, every size there is. And the window that shows one. |
| `qrread.cpp` | Reads QR codes from a picture of the screen, with nothing but what is here: every size, every correction level, turned, mirrored, a little tilted or blurred, light on dark. |
| `remind.cpp` | Reminders in plain words, in English and Arabic: "remind me in an hour to call", "ذكرني بكرا الساعة 5 اجتماع". They are kept in reminders.txt on this PC. |
| `remote.cpp` | The phone as a remote on the same Wi-Fi: a very small web server of our own with one page (remotepage.cpp).  Who could do harm, and what stands against it: |
| `remotepage.cpp` | The one page that the phone sees (remote.cpp hands it out). Nothing in it comes from elsewhere, it works without internet. |
| `rt.cpp` | The parts of Windows that are only reachable through WinRT: what is playing, Wi-Fi and Bluetooth switches, reading text from a picture, and a JSON reader for the weather. |
| `rules.cpp` | Rules: "when this happens, do that". There are none until somebody makes one. What happens comes from what Barq watches anyway. |
| `scenes.cpp` | The moving wallpapers. Each one is a still picture with a few things on it that move, so that only small parts of the screen are painted again. |
| `season.cpp` | The seasons: a few small things that hang under the bar and stand on the dock for as long as one lasts, and are gone by themselves afterwards. |
| `seek.cpp` | Text inside screenshots. Off until somebody switches it on, because it reads pictures: Windows itself recognises the text, on this PC, one picture at a time and only when nobody plays and the PC is not on battery. |
| `send.cpp` | Files to another PC with Barq on the same home network, straight from one to the other.  Who could do harm, and what stands against it: |
| `settings.cpp` | The settings window. Every option is one row, every change shows on the screen at once. |
| `shelf.cpp` | The shelf in the island: files dropped onto it stay at hand until they are dragged to where they belong. Only their places are kept. |
| `shell.cpp` | The bar at the top, the dock at the bottom and the island between them, on every screen. |
| `shot.cpp` | A screenshot to draw on: the screens are frozen into one picture (as in handy.cpp), a part is chosen, arrows, boxes, a pen, text and blurred places go on top, then it is copied or saved. |
| `side.cpp` | A screen that has nothing to do becomes a board: a large clock, the prayers, the weather, what is playing, what is to be done. |
| `snow.cpp` | Snow or rain in front of everything, clicks go through it. It lives in the process of the characters. One picture as large as the screen would have to go to Windows for every step. |
| `spaces.cpp` | The virtual desktops of Windows as dots in the bar. Which ones there are and which one is seen is read from the registry, where Explorer writes it down; going there is done with the keys that Windows has for it. |
| `speak.cpp` | Voice commands: a few short English sentences, understood on this PC. The microphone is open only while the keys are held or after a click on the microphone in the island, for eight seconds at most, and the island is red for exactly that long. |
| `stop.cpp` | "End task" from the dock and the bar, as the task manager does it: the program is gone at once, whether it answers or not. |
| `strokes.cpp` | Strokes with the mouse: the right button is held, the mouse goes up, down, left or right (or round one corner), and something happens. |
| `sys.cpp` | What the PC says about itself: load, sound, screens, time, clipboard. Sound tells us when it changes; nothing here asks more often than once in two seconds. |
| `taskbar.cpp` | Everything that touches the taskbar of Windows. Each change is written down first, so that a second, tiny process (the guard) can undo it should Barq ever end without doing so itself. |
| `tasks.cpp` | The task manager in the look of Barq: what runs, what it costs, and how to end it. One question to Windows every two seconds, and only while the window is open. |
| `ten.cpp` | The one place that more.cpp talks to about what came with 0.10: care for OLED screens, letters in the wrong language, strokes with the mouse, the glow around the screen, the board on a screen of its own, currencies, files that are there twice. |
| `themes.cpp` | Ready looks, looks of your own, and looks from other people. A theme is a small text file. It may come from anybody, so only the keys in this table are read from it, each with its own check. |
| `timers.cpp` | Several timers with names beside the one of the island, a stopwatch with laps, and the window for both and for the time in other cities. |
| `tones.cpp` | Soft sounds, calculated here: no files, nothing of anybody else. A few bells and a drop, each with a switch of its own. |
| `tools.cpp` | Cleaning, quieter Windows, startup programs, and installing Barq itself. |
| `trio.cpp` | The one place that the rest of Barq talks to about sounds to focus by, removing programs, and who goes online for the first time. |
| `twins.cpp` | Files that are there more than once, with exactly the same content. Nothing is chosen by itself, one of each always stays, and what is chosen goes to the Recycle Bin, after it was compared byte by byte with the one that stays. |
| `twist.cpp` | "اثممخ" was meant to be "hello": what was typed with the keyboard in the wrong language is taken out, pressed once more key by key in the other language, and put back. |
| `units.cpp` | "5 kg", "30 inch to cm", "100 f", "5 كيلو", "30 انش كم سم": units, for the search in Start. |
| `update.cpp` | New releases. Once a day Barq asks GitHub which one is the latest and says so in the island. Nothing about the user or the PC is sent. |
| `usage.cpp` | Screen time: how long each program was in front, by day and week. Only names and seconds, no titles of windows and nothing typed, in one small file on this PC. |
| `uses.cpp` | Which program has the camera or the microphone open. Windows writes it down for its own privacy page, and tells when it changes; it is only read here. |
| `util.cpp` | Settings file, strings, files, https, threads. |
| `voice.cpp` | Voice notes. The microphone is opened by a click and by nothing else, the island is red for as long as it listens, and it is let go before anything else happens at the end. |
| `wall.cpp` | The glass: a small, strongly blurred copy of each screen's wallpaper (240 pixels wide, about 130 KB) and the colour that stands out in it. |
| `waves.cpp` | What the music does to Barq: bars in the island that move with how loud it is, and the accent in the colours of the cover. |
| `week.cpp` | The report of the week: what Barq has kept on this PC, where it was switched on, beside the week before. Screen time, games and habits have their own files. |
| `wheel.cpp` | The quick wheel: a shortcut shows up to eight places around the mouse. One chooses by the direction the mouse goes, with letting go of the keys or with a click. |
| `wintools.cpp` | Tools for windows: always in front, see-through, zones to drop them into, corners of the screen that do something, Alt+Tab with pictures, the other screens dimmed, and one key that puts everything away. |
| `workshop.cpp` | The workshop for moving wallpapers (barq:workshop): layers on one side, on the other a small picture of it that is alive. |
