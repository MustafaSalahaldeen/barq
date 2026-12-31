# Builds Barq.exe with the C++ tools of Visual Studio 2022 or newer. Nothing is downloaded.
#   .\build.ps1            build, check, and put Barq.exe into dist
#   .\build.ps1 -NoTest    without the checks
#   .\build.ps1 -Fast      while working on it: only changed files, a slightly larger program
param([string]$Out = (Join-Path $env:TEMP 'barq-build'), [switch]$NoTest, [switch]$Fast)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1
if (-not $vs) { throw 'The C++ tools of Visual Studio are missing (workload "Desktop development with C++").' }
New-Item -ItemType Directory -Force $Out, (Join-Path $root 'dist') | Out-Null

$libs = 'user32 gdi32 shell32 ole32 oleaut32 advapi32 shlwapi dwmapi d2d1 dwrite windowscodecs winhttp iphlpapi dxva2 powrprof propsys version comdlg32 wtsapi32 secur32 windowsapp uuid cfgmgr32 msimg32 wintrust crypt32 ws2_32 bcrypt'.Split(' ') | ForEach-Object { "$_.lib" }
$late = 'comdlg32 winhttp dxva2 powrprof version iphlpapi secur32 d2d1 dwrite windowscodecs propsys wtsapi32 dwmapi msimg32 wintrust crypt32 ws2_32 bcrypt'.Split(' ') | ForEach-Object { "/DELAYLOAD:$_.dll" }
$all = Get-ChildItem (Join-Path $root 'src') -Filter *.cpp
$objs = Join-Path $Out $(if ($Fast) { 'fast' } else { 'full' })
New-Item -ItemType Directory -Force $objs | Out-Null
$head = (Get-Item (Join-Path $root 'src\core.h')).LastWriteTime
$todo = if ($Fast) { $all | Where-Object { $o = Get-Item (Join-Path $objs "$($_.BaseName).obj") -ErrorAction SilentlyContinue; -not $o -or $o.LastWriteTime -lt $_.LastWriteTime -or $o.LastWriteTime -lt $head } } else { $all }
$src = $todo | ForEach-Object { "`"$($_.FullName)`"" }
$ltcg = if ($Fast) { '', '' } else { '/GL', '/LTCG' }
$cmd = @(
    '@echo off'
    "call `"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>nul || exit /b 1"
    "cd /d `"$Out`" || exit /b 1"
    "rc /nologo /fo barq.res `"$root\res\barq.rc`" || exit /b 1"
    $(if ($src) { "cl /nologo /c /std:c++20 /utf-8 /EHsc /O1 /Gy /Gw $($ltcg[0]) /MT /MP /W3 /DUNICODE /D_UNICODE /DNDEBUG /Fo`"$objs\\`" @sources.rsp || exit /b 1" } else { 'rem nothing changed' })
    "link /nologo /OUT:Barq.exe `"$objs\*.obj`" barq.res $($ltcg[1]) /OPT:REF /OPT:ICF /SUBSYSTEM:WINDOWS /MANIFEST:NO /DYNAMICBASE /NXCOMPAT /GUARD:CF delayimp.lib $($libs -join ' ') $($late -join ' ') || exit /b 1"
) -join "`r`n"
# cmd cuts lines that are longer than 8191 characters, so the list of files has a file of its own
[IO.File]::WriteAllText((Join-Path $Out 'sources.rsp'), ($src -join "`r`n"), [Text.UTF8Encoding]::new($true))
$bat = Join-Path $Out 'build.cmd'
[IO.File]::WriteAllText($bat, $cmd, [Text.UTF8Encoding]::new($false))
& cmd.exe /d /c $bat
if ($LASTEXITCODE) { throw "The build failed ($LASTEXITCODE)." }

$exe = Join-Path $Out 'Barq.exe'
if (-not $NoTest) {
    $p = Start-Process $exe '--selftest' -PassThru -Wait -NoNewWindow -RedirectStandardOutput (Join-Path $Out 'selftest.txt')
    Get-Content (Join-Path $Out 'selftest.txt')
    if ($p.ExitCode) { throw "$($p.ExitCode) checks failed." }
}
Copy-Item $exe (Join-Path $root 'dist\Barq.exe') -Force
'{0:N0} KB  {1}' -f ((Get-Item $exe).Length / 1KB), (Join-Path $root 'dist\Barq.exe')
