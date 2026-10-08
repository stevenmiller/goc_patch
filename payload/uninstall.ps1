<#
  Removes the Gangsters Windows 11 patch and restores the original DSETUP.dll.
  Usage:  powershell -ExecutionPolicy Bypass -File uninstall.ps1 [-GameDir "C:\path\to\Gangsters"]
#>
param(
    [string]$GameDir,
    [switch]$NoElevate
)
$ErrorActionPreference = 'Stop'

if (-not $GameDir) {
    foreach ($k in 'HKLM:\SOFTWARE\WOW6432Node\GOG.com\GOGGANGSTERS', 'HKLM:\SOFTWARE\GOG.com\GOGGANGSTERS') {
        if (Test-Path $k) { $p = (Get-ItemProperty $k).PATH; if ($p) { $GameDir = $p.TrimEnd('\'); break } }
    }
}
if (-not $GameDir) { $GameDir = (Read-Host 'Enter the folder containing gangsters.exe').Trim('"') }
if (-not (Test-Path (Join-Path $GameDir 'gangsters.exe'))) { throw "gangsters.exe not found in '$GameDir'." }

$probe = Join-Path $GameDir '.goc_write_test'
try { [IO.File]::WriteAllText($probe, 'x'); Remove-Item $probe -Force } catch {
    if ($NoElevate) { throw 'The game folder is not writable. Run this script as administrator.' }
    Start-Process powershell -Verb RunAs -ArgumentList @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$($MyInvocation.MyCommand.Path)`"", '-GameDir', "`"$GameDir`"", '-NoElevate') -Wait
    return
}
if (Get-Process gangsters -ErrorAction SilentlyContinue) { throw 'Close the game before uninstalling.' }

$orig = Join-Path $GameDir 'DSETUP_orig.dll'
if (Test-Path $orig) {
    Move-Item $orig (Join-Path $GameDir 'DSETUP.dll') -Force
    Write-Host 'Restored original DSETUP.dll'
} else { Write-Host 'DSETUP_orig.dll not found; leaving DSETUP.dll alone.' }
foreach ($f in 'ddraw.dll', 'ddraw.ini', 'ddraw.ini.new', 'gangsters_patch.ini', 'gangsters_patch.ini.new', 'gangsters_patch.log', 'gangsters.exe.manifest') {
    $p = Join-Path $GameDir $f
    if (Test-Path $p) { Remove-Item $p -Force; Write-Host "Removed $f" }
}
$sh = Join-Path $GameDir 'Shaders'
if (Test-Path $sh) { Remove-Item $sh -Recurse -Force; Write-Host 'Removed Shaders' }
Write-Host 'Patch removed. (Settings saved by the game under HKEY_CURRENT_USER\Software\Hothouse were left in place.)'
