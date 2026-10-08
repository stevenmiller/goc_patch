# Builds the 32-bit DSETUP.dll shim with Zig's bundled clang.
# Requires the project venv:  python -m venv .venv ; .venv\Scripts\pip install ziglang
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot; $py = "$root\.venv\Scripts\python.exe"
New-Item -ItemType Directory -Force "$root\build" | Out-Null
$sources = 'dsetup_shim.c', 'mci_music.c', 'file_trace.c', 'patches.c', 'window_fix.c', 'registry_redirect.c', 'mixer_trace.c','miniaudio_impl.c', 'dsetup.def' | ForEach-Object { "$root\src\$_" }
& $py -m ziglang cc -target x86-windows-gnu -O2 -shared -o "$root\build\DSETUP.dll" `
  -I "$root\third_party\miniaudio" @sources -lkernel32 -luser32 -lgdi32 -lole32
if ($LASTEXITCODE) { throw "build failed" }
"built: " + (Get-Item "$root\build\DSETUP.dll").Length + " bytes"
