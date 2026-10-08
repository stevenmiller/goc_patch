# Gangsters: Organized Crime - Windows 11 patch

Makes the GOG release of *Gangsters: Organized Crime* (1998) run on modern Windows 11 PCs and high-resolution displays.
The patch contains **no game files**; it is a set of small DLLs and a config that sit next to your own copy of the game.

## Problems fixed

| Symptom | Cause | Fix |
|---|---|---|
| Crash ~2 s after launch (`msmpeg2ac3dec.dll`, `0xC0000602`), launcher says "gangsters.exe cannot be started" | Game plays `Music\*.mp3` through MCI; on current Windows 11 builds this routes through DirectShow whose AC3 decoder fail-fasts | `DSETUP.dll` shim hooks the game's MCI calls and plays the music with [miniaudio](https://github.com/mackron/miniaudio) (built-in mp3 decoder) |
| "Unable to start game as I can't access the direct draw driver. Please try a 256 colour mode..." | 8-bit DirectDraw modes are not available on modern GPUs/desktops | [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) (MIT) as `ddraw.dll` |
| Tiny 640x480 window on a 1440p/4K screen | Fixed-resolution engine | cnc-ddraw borderless fullscreen with aspect-correct, shader-filtered upscaling (`ddraw.ini`) |

## How it works

`gangsters.exe` imports `DSETUP.dll` from its own folder, so we ship our `DSETUP.dll` (forwarding all exports to the
original, renamed `DSETUP_orig.dll`) and use it as an injection point. GOG's `PATCH.dll` already maps the game's CD-audio
commands to `Music\N.mp3` MCI calls; we hook PATCH.dll's `mciSendCommandA` import and serve those mp3 devices ourselves.

A `winmm.dll` proxy does not work: a Windows compatibility shim loads the System32 copy before the game folder is searched.

## Building

```powershell
python -m venv .venv
.venv\Scripts\pip install ziglang
tools\fetch_deps.ps1
.\build.ps1          # -> build\DSETUP.dll (32-bit)
```

Diagnostics are written to `gangsters_patch.log` next to the exe.

## Status

Work in progress. See issues/commits for current state.
