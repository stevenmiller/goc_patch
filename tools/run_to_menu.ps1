# Launches the game, skips the intro videos with ESC and screenshots the main menu.
# Default target is the development copy (work\game), into which the freshly built build\DSETUP.dll is copied first.
# Use -dir to test another install (e.g. work\install_test) exactly as it is.
param($shot = 'work\shots\menu.png', [int]$introWait = 14, $dir = '')
$root = Split-Path $PSScriptRoot -Parent
if (-not $dir) { $dir = "$root\work\game"; $copyBuild = $true } else { $dir = (Resolve-Path $dir).Path; $copyBuild = $false }
Get-Process gangsters -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 1
if ($copyBuild) { Copy-Item "$root\build\DSETUP.dll" $dir -Force }
Remove-Item "$dir\gangsters_patch.log" -ErrorAction SilentlyContinue
$pr = Start-Process "$dir\gangsters.exe" -WorkingDirectory $dir -PassThru
Start-Sleep $introWait
Add-Type -AssemblyName System.Windows.Forms
[System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep 5
[System.Windows.Forms.SendKeys]::SendWait('{ESC}'); Start-Sleep 7
& powershell -NoProfile -File "$root\tools\shot.ps1" -out "$root\$shot" -scale 0.5
"alive=$([bool](Get-Process gangsters -ErrorAction SilentlyContinue))"
