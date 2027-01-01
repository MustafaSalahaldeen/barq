# Runs the finished Dusk on this PC for about a minute: does it start, what does it use at rest, does it clean up after
# itself, and does it install and remove without leaving anything? Meant for a build server; it uses a folder of its own.
param([string]$Dir = (Join-Path (Split-Path $PSScriptRoot) 'dist\Dusk'), [string]$Out = (Join-Path (Split-Path $PSScriptRoot) 'dist\report'))
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $Out | Out-Null
$lines = @()
function Say($s) { $script:lines += $s; Write-Host $s }
function Check($name, $ok) { Say ("{0}  {1}" -f $(if ($ok) { 'ok    ' } else { 'FAILED' }), $name); if (-not $ok) { $script:bad = $true } }
function Running { @(Get-Process dusk -ErrorAction SilentlyContinue).Count -gt 0 }
Add-Type -AssemblyName System.Drawing, System.Windows.Forms
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class W {
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindow(string c, string t);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
  [DllImport("user32.dll")] static extern void keybd_event(byte k, byte s, uint f, IntPtr x);
  public struct R { public int l, t, r, b; }
  public static void Keys(params byte[] k) {
    foreach (byte b in k) keybd_event(b, 0, 0, IntPtr.Zero);
    Array.Reverse(k); foreach (byte b in k) keybd_event(b, 0, 2, IntPtr.Zero);
  }
  public static string Place(IntPtr h) { R r; GetWindowRect(h, out r); return r.l + "," + r.t + " " + (r.r - r.l) + "x" + (r.b - r.t); }
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] static extern void mouse_event(uint f, int x, int y, uint d, IntPtr e);
  public static void Button(bool down) { mouse_event(down ? 2u : 4u, 0, 0, 0, IntPtr.Zero); }
  public static void Nudge() { mouse_event(1, 1, 1, 0, IntPtr.Zero); mouse_event(1, -3, -3, 0, IntPtr.Zero); }
  [DllImport("gdi32.dll", CharSet = CharSet.Unicode)] static extern IntPtr CreateDC(string d, string n, string o, IntPtr i);
  [DllImport("gdi32.dll")] static extern bool DeleteDC(IntPtr h);
  [DllImport("gdi32.dll")] static extern bool GetDeviceGammaRamp(IntPtr h, [Out] ushort[] r);
  [DllImport("gdi32.dll")] static extern bool SetDeviceGammaRamp(IntPtr h, ushort[] r);
  static T With<T>(string d, Func<IntPtr, T> f) { IntPtr h = CreateDC(d, null, null, IntPtr.Zero); try { return f(h); } finally { DeleteDC(h); } }
  // White in red, green and blue; whether this display takes a warmer table at all.
  public static string White(string d) { return With(d, h => { var r = new ushort[768]; return GetDeviceGammaRamp(h, r) ? (r[255] >> 8) + " " + (r[511] >> 8) + " " + (r[767] >> 8) : "none"; }); }
  public static bool Obeys(string d) { return With(d, h => { var r = new ushort[768]; if (!GetDeviceGammaRamp(h, r)) return false; var q = (ushort[])r.Clone();
    for (int i = 512; i < 768; i++) q[i] = (ushort)(q[i] * 0.8); bool ok = SetDeviceGammaRamp(h, q); var s = new ushort[768]; ok = ok && GetDeviceGammaRamp(h, s) && s[767] != r[767]; SetDeviceGammaRamp(h, r); return ok; }); }
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern bool SystemParametersInfo(uint a, uint n, System.Text.StringBuilder s, uint f);
  public static string Wall() { var s = new System.Text.StringBuilder(1024); SystemParametersInfo(0x73, 1024, s, 0); return s.ToString(); }
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
}
'@
function Shot($name) {
    $b = [System.Windows.Forms.SystemInformation]::VirtualScreen
    $i = New-Object System.Drawing.Bitmap $b.Width, $b.Height
    $g = [System.Drawing.Graphics]::FromImage($i)
    $g.CopyFromScreen($b.X, $b.Y, 0, 0, $i.Size)
    $i.Save((Join-Path $Out "$name.png")); $g.Dispose(); $i.Dispose()
}
# ---- portable, so that no setting of this account is touched
$tmp = Join-Path $env:TEMP 'dusk-live'
if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }
Copy-Item $Dir $tmp -Recurse
New-Item (Join-Path $tmp 'portable.flag') | Out-Null
New-Item -ItemType Directory (Join-Path $tmp 'data') | Out-Null
$pic = Join-Path $tmp 'mode.png'
$i = New-Object System.Drawing.Bitmap 64, 64; $g = [System.Drawing.Graphics]::FromImage($i); $g.Clear([System.Drawing.Color]::DarkGreen); $i.Save($pic); $g.Dispose(); $i.Dispose()
$modes = "[modes]`n[[modes.list]]`nid = 'work'`nicon = 'briefcase'`nlook = 'light'`nquiet = true`nwall = '$pic'`n[[modes.list.apps]]`nname = 'Character Map'`npath = '$env:SystemRoot\System32\charmap.exe'`n[[modes.list.apps.spots]]`nat = [100, 200, 400, 500]`n"
"$modes[ramadan]`nmode = 'on'`n[prayer.place]`nname = 'Amman'`nlat = 31.95`nlon = 35.93`n[daily]`ncorners = ['start', '', '', '']`nsound = false" | Set-Content (Join-Path $tmp 'data\dusk.toml') -Encoding utf8NoBOM
$p = Start-Process (Join-Path $tmp 'dusk.exe') -PassThru
Start-Sleep 8
Check 'starts and keeps running' (-not $p.HasExited)
Check 'its bar is there' ([W]::FindWindow('DuskWindow', 'Dusk bar') -ne [IntPtr]::Zero)
Shot 'live'
(New-Object -ComObject Shell.Application).MinimizeAll()
Start-Sleep 2
Shot 'live-desktop'
$p.Refresh(); $a = $p.TotalProcessorTime; $t = Get-Date
Start-Sleep 20
$p.Refresh()
$cpu = ($p.TotalProcessorTime - $a).TotalSeconds / ((Get-Date) - $t).TotalSeconds / [Environment]::ProcessorCount * 100
Say ('at rest: {0:N2} % of the processor, {1:N0} MB working set, {2:N0} MB private, {3} handles' -f $cpu, ($p.WorkingSet64 / 1MB), ($p.PrivateMemorySize64 / 1MB), $p.HandleCount)
$second = Start-Process (Join-Path $tmp 'dusk.exe') -PassThru
Check 'a second one ends at once' ($second.WaitForExit(5000))
# ---- with the window of another program
[W]::Keys(0x11, 0x12, 0x20); Start-Sleep 2; Shot 'live-start'; [W]::Keys(0x1B); Start-Sleep 1
$n = Start-Process charmap.exe -PassThru; $m = Start-Process mspaint.exe -PassThru
Start-Sleep 5
$n.Refresh(); $w = $n.MainWindowHandle; [void][W]::SetForegroundWindow($w); Start-Sleep 1
[W]::Keys(0x11, 0x12, 0x57); Start-Sleep 2; Shot 'live-windows'; [W]::Keys(0x1B); Start-Sleep 1
$m.Refresh(); $w = $m.MainWindowHandle
if ($w -ne [IntPtr]::Zero) {
    [void][W]::SetForegroundWindow($w); Start-Sleep 1
    $a = [W]::Place($w); [W]::Keys(0x11, 0x12, 0x27); Start-Sleep 2; $b = [W]::Place($w); Shot 'live-zone'
    Say "a window of another program went from $a to $b"
    Check 'moves a window into a zone by keyboard' ($a -ne $b)
} else { Say 'no window of another program to move' }
$n, $m | Stop-Process -ErrorAction SilentlyContinue
# ---- what it does with text, tried on a text box that belongs to this script
function Pump($ms) { $e = (Get-Date).AddMilliseconds($ms); while ((Get-Date) -lt $e) { [System.Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 15 } }
function There($title) { [W]::FindWindow('DuskWindow', $title) -ne [IntPtr]::Zero }
$form = New-Object System.Windows.Forms.Form; $form.Text = 'Text box'; $form.TopMost = $true; $form.Width = 500
$box = New-Object System.Windows.Forms.TextBox; $box.Dock = 'Fill'; $form.Controls.Add($box)
$form.Show(); Pump 500
function Front($text) { $box.Text = $text; [void][W]::SetForegroundWindow($form.Handle); $form.Activate(); [void]$box.Focus(); $box.SelectAll(); Pump 600
    if ([W]::GetForegroundWindow() -ne $form.Handle) { [W]::Keys(0x12); [void][W]::SetForegroundWindow($form.Handle); Pump 600 }
    if ([W]::GetForegroundWindow() -ne $form.Handle) { Say 'the text box did not come to the front' }
    $box.SelectAll(); Pump 200 }
[System.Windows.Forms.Clipboard]::SetText('the first'); Pump 700
[System.Windows.Forms.Clipboard]::SetText('the second'); Pump 700
Front ''
[W]::Keys(0x11, 0x12, 0x56); Pump 1500; Shot 'live-clips'
[W]::Keys(0x28); Pump 300; [W]::Keys(0x0D); Pump 1500
Check "pastes an older entry of the clipboard (got '$($box.Text)')" ($box.Text -eq 'the first')
$d = New-Object System.Windows.Forms.DataObject
$d.SetText("plain$([char]0xA0)words"); $d.SetData('HTML Format', '<b>plain words</b>'); [System.Windows.Forms.Clipboard]::SetDataObject($d, $true)
Front ''
[W]::Keys(0x11, 0x12, 0x10, 0x56); Pump 1500
Check 'pastes as plain text, and only text is left' ($box.Text -eq 'plain words' -and -not [System.Windows.Forms.Clipboard]::ContainsData('HTML Format'))
[System.Windows.Forms.Clipboard]::SetText('kept'); Front 'lvpfh'
[W]::Keys(0x11, 0x12, 0x4B); Pump 2500
$want = -join [char[]](0x645, 0x631, 0x62D, 0x628, 0x627)
Check 'turns text from the wrong keyboard, and keeps the clipboard' ($box.Text -eq $want -and [System.Windows.Forms.Clipboard]::GetText() -eq 'kept')
$form.Close(); Pump 300
[W]::Keys(0x11, 0x12, 0x20); Pump 1500
[System.Windows.Forms.SendKeys]::SendWait('timer 4 seconds'); Pump 900; Shot 'live-order'; [W]::Keys(0x0D); Pump 1800; Shot 'live-timer'; Pump 4500
Check 'a timer that was typed tells when it is over' (There "Time is up $([char]0xB7) 4 s")
Shot 'live-notice'
[void][W]::SetCursorPos(400, 400); Pump 300
Check 'Start is closed' (-not (There 'start'))
[void][W]::SetCursorPos(0, 0); [W]::Nudge(); Pump 1500
Check 'a corner of the screen opens Start' (There 'start')
[W]::Keys(0x1B); [void][W]::SetCursorPos(400, 400); Pump 800
# ---- the adhkar: counted with the mouse, moved, and away again
[W]::Keys(0x11, 0x12, 0x20); Pump 1500
[System.Windows.Forms.SendKeys]::SendWait('morning adhkar'); Pump 900; [W]::Keys(0x0D); Pump 1800; Shot 'live-adhkar'
$card = [W]::FindWindow('DuskWindow', 'Morning adhkar')
Check 'the card of the adhkar comes, and the keyboard stays where it was' ($card -ne [IntPtr]::Zero -and [W]::GetForegroundWindow() -ne $card)
if ($card -ne [IntPtr]::Zero) {
    $r = New-Object W+R; [void][W]::GetWindowRect($card, [ref]$r); $x = [int](($r.l + $r.r) / 2); $y = [int](($r.t + $r.b) / 2)
    [void][W]::SetCursorPos($x, $y); Pump 200
    1..4 | ForEach-Object { [W]::Button($true); Pump 40; [W]::Button($false); Pump 60 } # as fast as somebody who counts
    Pump 600; $said = Get-Content (Join-Path $tmp 'data\adhkar.txt') -TotalCount 1; Shot 'live-adhkar-4'
    Check "counts every click, also fast ones (after four it says '$said')" ($said -match ' 2 0 0$')
    $a = [W]::Place($card); [W]::Button($true); Pump 100; 1..10 | ForEach-Object { [void][W]::SetCursorPos($x - 15 * $_, $y - 8 * $_); Pump 30 }; [W]::Button($false); Pump 800
    $b = [W]::Place($card); $after = Get-Content (Join-Path $tmp 'data\adhkar.txt') -TotalCount 1; Shot 'live-adhkar-moved'
    Check "can be moved, which does not count ($a to $b)" ($a -ne $b -and $after -eq $said -and (Get-Content (Join-Path $tmp 'data\dusk.toml') -Raw) -match '(?s)\[adhkar\].*?\nat = \[')
    [void][W]::GetWindowRect($card, [ref]$r); $k = ($r.r - $r.l) / 416
    [void][W]::SetCursorPos([int]($r.l + 51 * $k), [int]($r.t + 48 * $k)); Pump 200; [W]::Button($true); Pump 60; [W]::Button($false); Pump 1500
    Check 'its cross sends it away' (-not (There 'Morning adhkar'))
    [void][W]::SetCursorPos(400, 400); Pump 300
}
# ---- a mode, and back
$cfg = Join-Path $tmp 'data\dusk.toml'
$disp = [System.Windows.Forms.Screen]::PrimaryScreen.DeviceName; $wa = [System.Windows.Forms.Screen]::PrimaryScreen.WorkingArea
function Bare { # several places, as something may lie over one of them
    (@((620, 470), (600, 300), (620, 300), (30, 700)) | ForEach-Object { $i = New-Object System.Drawing.Bitmap 1, 1; $g = [System.Drawing.Graphics]::FromImage($i)
        $g.CopyFromScreen($_[0], $_[1], 0, 0, $i.Size); $c = $i.GetPixel(0, 0); $g.Dispose(); $i.Dispose(); "$($c.R) $($c.G) $($c.B)" }) -join ', ' }
$bare = Bare
$wall = [W]::Wall(); Say "the wallpaper of Windows is '$wall'"
[W]::Keys(0x11, 0x12, 0x31); Pump 10000; Shot 'live-mode'
$n = Get-Process charmap -ErrorAction SilentlyContinue | Select-Object -First 1
Check 'a mode opens its program' ($null -ne $n)
if ($n) { Say "its window is at $([W]::Place($n.MainWindowHandle)), the free area is $($wa.X),$($wa.Y) $($wa.Width)x$($wa.Height)"
    $r = New-Object W+R; [void][W]::GetWindowRect($n.MainWindowHandle, [ref]$r)
    Check 'and puts it at its place' ([Math]::Abs($r.l - $wa.X - $wa.Width * 0.1) -lt 20 -and [Math]::Abs($r.t - $wa.Y - $wa.Height * 0.2) -lt 20) }
$t = Get-Content $cfg -Raw
Check 'the way back is written down' ($t -match 'now = "work"' -and $t -match 'look = "dark"')
# A bare piece of the desktop says more than the path, which Windows may answer in another form.
$green = Bare; Say "the desktop went from $bare to $green, Windows says '$([W]::Wall())'"
if ($t -match 'wall:') { Check 'the mode changes the wallpaper' ($green -match '\b0 100 0\b') } else { Say 'the wallpaper here is no single picture, so the mode left it alone' }
[W]::Keys(0x11, 0x12, 0x31); Pump 3000; Shot 'live-mode-back'
$t = Get-Content $cfg -Raw; $again = Bare; Say "then to $again, Windows says '$([W]::Wall())'"
Check 'the same shortcut brings the wallpaper back' ($again -eq $bare)
Check 'and the look' ($t -match 'now = ""' -and $t -match 'mode = "Dark"')
Get-Process charmap -ErrorAction SilentlyContinue | Stop-Process
# ---- the worst case: killed while the taskbar of Windows is hidden
$host_ = [W]::FindWindow('DuskWindow', 'Dusk host')
Check 'answers to its name' ($host_ -ne [IntPtr]::Zero)
[void][W]::PostMessage($host_, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
Check 'ends when asked' ($p.WaitForExit(8000))
# ---- night light: on, ended, and killed while it is on
$white = [W]::White($disp); Say "white on $disp is $white"
if ([W]::Obeys($disp)) {
    "[night]`non = true`nwarm = 1.0`nsun = false`nfrom = 0`nto = 1439`nslow = 0" | Set-Content $cfg -Encoding utf8NoBOM
    foreach ($how in 'asked', 'killed') {
        $p = Start-Process (Join-Path $tmp 'dusk.exe') -PassThru; Pump 7000
        $now = [W]::White($disp); Check "night light warms the display (white $now)" ($now -ne $white)
        if ($how -eq 'asked') { [void][W]::PostMessage([W]::FindWindow('DuskWindow', 'Dusk host'), 0x10, [IntPtr]::Zero, [IntPtr]::Zero); [void]$p.WaitForExit(8000) } else { Stop-Process $p -Force; Pump 3000 }
        Check "its colors are back after Dusk was $how" ([W]::White($disp) -eq $white -and -not (Test-Path (Join-Path $tmp 'data\night.txt')))
    }
} else { Say 'this display takes no color table: the night light was not tried' }
$bar = [W]::FindWindow('Shell_TrayWnd', [NullString]::Value)
if ($bar -ne [IntPtr]::Zero -and [W]::IsWindowVisible($bar)) {
    # Dusk writes its settings only once something was changed, so this file is made here.
    New-Item -ItemType Directory -Force (Split-Path $cfg) | Out-Null
    "[general]`nhide_taskbar = true" | Set-Content $cfg -Encoding utf8NoBOM
    $p = Start-Process (Join-Path $tmp 'dusk.exe') -PassThru
    Start-Sleep 5
    Check 'hides the taskbar when told to' (-not [W]::IsWindowVisible($bar))
    Shot 'live-without-taskbar'
    Stop-Process $p -Force
    Start-Sleep 6
    Check 'the taskbar is back after a crash' ([W]::IsWindowVisible($bar))
} else { Say 'no taskbar on this PC: hiding it was not tried' }
# ---- in and out again
$x = Start-Process (Join-Path $Dir 'dusk-recovery.exe') '--install', '--quiet' -PassThru -Wait
$to = Join-Path $env:LOCALAPPDATA 'Programs\Dusk'
$key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Dusk'
Check 'installs' ($x.ExitCode -eq 0 -and (Test-Path "$to\dusk.exe") -and (Test-Path $key))
$x = Start-Process "$to\dusk-recovery.exe" '--uninstall', '--quiet' -PassThru -Wait
Start-Sleep 6
Check 'removes itself completely' ($x.ExitCode -eq 0 -and -not (Test-Path $to) -and -not (Test-Path $key))
Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
$lines | Set-Content (Join-Path $Out 'live.txt')
if ($bad) { exit 1 }
