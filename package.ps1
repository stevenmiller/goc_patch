# Builds everything and assembles dist\GangstersPatch (+ zip). Contains no game files.
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
& "$root\tools\fetch_deps.ps1"
& "$root\build.ps1"

$out = "$root\dist\GangstersPatch"
if (Test-Path $out) { Remove-Item $out -Recurse -Force }
New-Item -ItemType Directory -Force "$out\files", "$out\licenses" | Out-Null

foreach ($f in 'Install.bat', 'Uninstall.bat', 'install.ps1', 'uninstall.ps1') { Copy-Item "$root\payload\$f" $out }
Copy-Item "$root\build\DSETUP.dll" "$out\files\DSETUP.dll"
$dd = "$root\third_party\cnc-ddraw\extracted"
Copy-Item "$dd\ddraw.dll" "$out\files\ddraw.dll"
Copy-Item "$dd\Shaders" "$out\files\Shaders" -Recurse
foreach ($f in 'ddraw.ini', 'gangsters_patch.ini', 'gangsters.exe.manifest') { Copy-Item "$root\payload\$f" "$out\files\$f" }
Copy-Item "$root\third_party\licenses\*" "$out\licenses"
Copy-Item "$root\third_party\NOTICE.md" "$out\licenses\NOTICE.md"
Copy-Item "$root\payload\README.txt" "$out\README.txt"

$zip = "$root\dist\GangstersPatch.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path "$out\*" -DestinationPath $zip
"packaged: $zip ($([math]::Round((Get-Item $zip).Length / 1MB, 2)) MB)"
