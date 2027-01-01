# Builds Dusk and puts everything that belongs to it into dusk\dist.
#   .\tools\package.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
Push-Location $root
try {
    cargo build --release --locked -p dusk -p dusk-recovery
    if ($LASTEXITCODE) { throw 'The build failed.' }
    $out = Join-Path $root 'dist\Dusk'
    if (Test-Path $out) { Remove-Item $out -Recurse -Force }
    New-Item -ItemType Directory -Force $out | Out-Null
    Copy-Item target\release\dusk.exe, target\release\dusk-recovery.exe, edge $out -Recurse
    Copy-Item ..\LICENSE (Join-Path $out 'LICENSE.txt')
    Copy-Item assets\LUCIDE-LICENSE (Join-Path $out 'LUCIDE-LICENSE.txt')
    Get-ChildItem $out -Filter *.exe | ForEach-Object { '{0,8:N0} KB  {1}' -f ($_.Length / 1KB), $_.Name }
} finally { Pop-Location }
