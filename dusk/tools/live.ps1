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
