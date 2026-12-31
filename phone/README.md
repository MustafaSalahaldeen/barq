# PC: switch the computer on from the phone

A small Android app (about 30 KB) that sends the Wake on LAN signal as soon as it is opened. That is what makes it work by voice: "OK Google, turn on PC".

- **By voice, set up once**: Google Home app, Automations, add one. Starter: a voice command, `turn on PC`. Action: Notify, with the message `turn on PC`. In the settings of this app allow it to see notices: it looks only at those of Google Home and Google, and wakes the computer when it finds these words.
- Without that, "OK Google, open PC" opens the app, which does the same.
- The app can be called PC, Computer, My PC or Barq: Settings in the app.
- There is a tile for the quick settings of the phone as well.
- The phone has to be on the Wi-Fi of the computer, unless your router passes the signal on.
- It asks for nothing but the network, and for notices if you want the voice. It has no account, and talks to nobody except your computer.

Build it with `.\build.ps1`: only the Android SDK and Java are needed, nothing is downloaded. `-Mine` puts the address of this computer into the copy; keep that one to yourself.
