# Builds the 32-bit DSETUP.dll shim with Zig's bundled clang.
# Requires the project venv:  python -m venv .venv ; .venv\Scripts\pip install ziglang
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot; $py = "$root\.venv\Scripts\python.exe"
New-Item -ItemType Directory -Force "$root\build" | Out-Null
& $py -m ziglang cc -target x86-windows-gnu -O2 -shared -o "$root\build\DSETUP.dll" `
  -I "$root\third_party\miniaudio" `
  "$root\src\dsetup_shim.c" "$root\src\mci_music.c" "$root\src\miniaudio_impl.c" "$root\src\dsetup.def" `
  -lkernel32 -luser32 -lole32
if ($LASTEXITCODE) { throw "build failed" }
"built: " + (Get-Item "$root\build\DSETUP.dll").Length + " bytes"
