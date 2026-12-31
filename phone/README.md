# PC: switch the computer on from the phone

A small Android app (about 30 KB) that sends the Wake on LAN signal as soon as it is opened. That is what makes it work by voice: "OK Google, turn on PC".

- **By voice**: "OK Google, open PC" works at once. To say "turn on PC" on a Samsung phone: in Google Home an automation with the voice command `turn on PC` and the action Notify, and in Modes and Routines of the phone "when a notification of Google Home with `turn on PC` arrives, open PC".
- The app can be called PC, Computer, My PC or Barq: Settings in the app.
- There is a tile for the quick settings of the phone as well.
- The phone has to be on the Wi-Fi of the computer, unless your router passes the signal on.
- It asks for nothing but the network, has no account, and talks to nobody except your computer.

Build it with `.\build.ps1`: only the Android SDK and Java are needed, nothing is downloaded. `-Mine` puts the address of this computer into the copy; keep that one to yourself.
