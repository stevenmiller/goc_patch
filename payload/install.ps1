<#
  Gangsters: Organized Crime - Windows 11 patch installer.

  Installs next to your own copy of the game (GOG release). No game files are replaced: the original DSETUP.dll is
  kept as DSETUP_orig.dll and can be restored with uninstall.ps1.

  Usage:  powershell -ExecutionPolicy Bypass -File install.ps1 [-GameDir "C:\path\to\Gangsters"]
#>
param(
    [string]$GameDir,
    [switch]$NoElevate
)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$files = Join-Path $here 'files'
$marker = [Text.Encoding]::ASCII.GetBytes('GOC_PATCH_SHIM_V1')

function Test-ContainsBytes([string]$path, [byte[]]$needle) {
    $b = [IO.File]::ReadAllBytes($path)
    $n = $needle.Length
    for ($i = 0; $i -le $b.Length - $n; $i++) {
        if ($b[$i] -eq $needle[0]) {
            $ok = $true
            for ($j = 1; $j -lt $n; $j++) { if ($b[$i + $j] -ne $needle[$j]) { $ok = $false; break } }
            if ($ok) { return $true }
        }
    }
    return $false
}

function Find-GameDir {
    foreach ($k in 'HKLM:\SOFTWARE\WOW6432Node\GOG.com\GOGGANGSTERS', 'HKLM:\SOFTWARE\GOG.com\GOGGANGSTERS') {
        if (Test-Path $k) {
            $p = (Get-ItemProperty $k).PATH
            if ($p -and (Test-Path (Join-Path $p 'gangsters.exe'))) { return $p.TrimEnd('\') }
        }
    }
    foreach ($p in "${env:ProgramFiles(x86)}\GOG Galaxy\Games\Gangsters", "$env:ProgramFiles\GOG Galaxy\Games\Gangsters",
                   'C:\GOG Games\Gangsters', 'D:\GOG Games\Gangsters') {
        if (Test-Path (Join-Path $p 'gangsters.exe')) { return $p }
    }
    return $null
}

if (-not $GameDir) { $GameDir = Find-GameDir }
if (-not $GameDir) { $GameDir = (Read-Host 'Could not find the game. Enter the folder containing gangsters.exe').Trim('"') }
if (-not (Test-Path (Join-Path $GameDir 'gangsters.exe'))) { throw "gangsters.exe not found in '$GameDir'." }
Write-Host "Game folder: $GameDir"

# Need write access (Program Files is protected). Re-launch elevated if required.
$probe = Join-Path $GameDir '.goc_write_test'
try { [IO.File]::WriteAllText($probe, 'x'); Remove-Item $probe -Force; $writable = $true } catch { $writable = $false }
if (-not $writable) {
    if ($NoElevate) { throw 'The game folder is not writable. Run this script as administrator.' }
    Write-Host 'Administrator rights are needed to write to the game folder; requesting elevation...'
    $argList = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$($MyInvocation.MyCommand.Path)`"", '-GameDir', "`"$GameDir`"", '-NoElevate')
    Start-Process powershell -Verb RunAs -ArgumentList $argList -Wait
    return
}

if (Get-Process gangsters -ErrorAction SilentlyContinue) { throw 'Close the game before installing.' }

# --- DSETUP.dll shim (the original is preserved as DSETUP_orig.dll) ---
$dsetup = Join-Path $GameDir 'DSETUP.dll'
$orig = Join-Path $GameDir 'DSETUP_orig.dll'
if (Test-Path $dsetup) {
    if (Test-ContainsBytes $dsetup $marker) {
        if (-not (Test-Path $orig)) { throw 'DSETUP.dll is already a patch DLL but DSETUP_orig.dll is missing; verify the game files first.' }
        Write-Host 'Updating existing patch installation.'
    } else {
        if (Test-Path $orig) { Remove-Item $orig -Force }
        Move-Item $dsetup $orig
        Write-Host 'Original DSETUP.dll saved as DSETUP_orig.dll'
    }
} elseif (-not (Test-Path $orig)) {
    throw 'DSETUP.dll was not found in the game folder; this does not look like the GOG release.'
}
Copy-Item (Join-Path $files 'DSETUP.dll') $dsetup -Force

# --- DirectDraw wrapper, manifest, shaders ---
foreach ($f in 'ddraw.dll', 'gangsters.exe.manifest') { Copy-Item (Join-Path $files $f) $GameDir -Force }
Copy-Item (Join-Path $files 'Shaders') $GameDir -Recurse -Force
# Config files: keep the player's own edits on re-install.
foreach ($f in 'ddraw.ini', 'gangsters_patch.ini') {
    $dst = Join-Path $GameDir $f
    if (Test-Path $dst) { Copy-Item (Join-Path $files $f) "$dst.new" -Force; Write-Host "Kept your existing $f (new defaults saved as $f.new)" }
    else { Copy-Item (Join-Path $files $f) $dst -Force }
}
# Windows caches "this exe has no manifest"; changing the exe's timestamp makes it pick up gangsters.exe.manifest.
(Get-Item (Join-Path $GameDir 'gangsters.exe')).LastWriteTime = Get-Date

# --- Remove compatibility flags that conflict with the patch (admin rights, DWM off, themes off) ---
$exePath = (Join-Path $GameDir 'gangsters.exe')
$removed = @()
foreach ($hive in 'HKCU:', 'HKLM:') {
    $key = "$hive\Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers"
    if (Test-Path $key) {
        $item = Get-ItemProperty $key
        $val = $item.$exePath
        if ($val) {
            $tokens = $val -split '\s+' | Where-Object { $_ -and $_ -notin 'RUNASADMIN', 'DISABLEDWM', 'DISABLETHEMES' }
            $new = ($tokens -join ' ').Trim()
            if ($new -eq '~' -or $new -eq '') { Remove-ItemProperty $key -Name $exePath } else { Set-ItemProperty $key -Name $exePath -Value $new }
            $removed += "$hive $val"
        }
    }
}
if ($removed) { Write-Host "Cleared old compatibility settings: $($removed -join '; ')" }

Write-Host ''
Write-Host 'Done. Start the game from GOG Galaxy or the "Launch Gangsters" shortcut as usual.'
Write-Host "Settings: $GameDir\ddraw.ini (display) and $GameDir\gangsters_patch.ini (fixes). Log: $GameDir\gangsters_patch.log"
