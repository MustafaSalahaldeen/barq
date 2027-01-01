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
[W]::Keys(0x11, 0x12, 0x09); Start-Sleep 2; Shot 'live-windows'; [W]::Keys(0x1B); Start-Sleep 1
$m.Refresh(); $w = $m.MainWindowHandle
if ($w -ne [IntPtr]::Zero) {
    [void][W]::SetForegroundWindow($w); Start-Sleep 1
    $a = [W]::Place($w); [W]::Keys(0x11, 0x12, 0x27); Start-Sleep 2; $b = [W]::Place($w); Shot 'live-zone'
    Say "a window of another program went from $a to $b"
    Check 'moves a window into a zone by keyboard' ($a -ne $b)
} else { Say 'no window of another program to move' }
$n, $m | Stop-Process -ErrorAction SilentlyContinue
# ---- the worst case: killed while the taskbar of Windows is hidden
$host_ = [W]::FindWindow('DuskWindow', 'Dusk host')
Check 'answers to its name' ($host_ -ne [IntPtr]::Zero)
[void][W]::PostMessage($host_, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
Check 'ends when asked' ($p.WaitForExit(8000))
$cfg = Join-Path $tmp 'data\dusk.toml'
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
