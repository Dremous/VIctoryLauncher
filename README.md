# VIctory Launcher

A native Windows launcher for [VIctory-NVIDIA](https://github.com/trustno1-coder/VIctory-NVIDIA), written in C++/WinRT with WinUI 3 — the fastest UI stack Windows offers. The UI has a blue gradient title bar, top page tabs, a left launch panel and rounded cards.

## What it does

- **Launch** your own copy of the supported title through `victory.exe play`, with the graphics profile you pick.
- **Check versions**: reads the installed `victory.exe`, compares it with GitHub Releases, and shows release notes.
- **Update** with one click: downloads `victory.exe` from the upstream release, verifies its SHA-256 against the digest GitHub publishes, keeps a backup of the old build and swaps it in.
- **Update the launcher itself**: checks `Dremous/VIctoryLauncher` releases, downloads the new single-file `VictoryLauncher.exe`, verifies SHA-256, and replaces the outer exe. Restart the launcher to unpack the new runtime.
- **Configure the picture**: Series X / Series S, 2560x1440 / 1080p-to-1440p / 1080p-to-4K / 4K, DLSS mode, DLSS / FSR frame generation, frame cap, borderless fullscreen, lighting estimate, grey shadow lift, ray tracing, texture budget, pipeline workers, shader preload and the rest of the F1 switches.
- **Set every F1 row**: a dedicated F1 page covers every settings row of the upstream F1 menu, grouped by PICTURE, LIGHTING, MEMORY, FRAME GENERATION, DISPLAY AND INFO, STATS PANEL, CONTROLS and ADVANCED. Each row shows the exact `VICTORY_` key, what it changes, what it costs in performance, and whether it is live in the game. The page writes values to the launch command and, with F1 sync on, to `victory-settings.txt`.
- **One-click F1 presets**: CUSTOM, ULTRA PERFORMANCE, LOW, MEDIUM, HIGH, VERY HIGH and MAX, with a confirmation dialog that lists exactly what will be overwritten before applying.
- **Settings checks and one-click safe mode**: a read-only validator flags risky combinations (Series S + DLAA, missing DXR, DLSS/frame-generation mismatches, VRAM over-budget, fullscreen conflicts, and more). Safe mode backs up `state.json`, then applies a conservative Series S / 720p / DLSS-off / 60 FPS / windowed profile and clears the F1 overrides that can fight it.
- **Shader preload manager**: shows the cache path, file count and size, opens the cache folder, starts `victory.exe preload`, clears the cache with confirmation, and exposes `VICTORY_PRELOAD_JOBS`, `VICTORY_KEEP_OLD_SHADERS`, `VICTORY_SHADER_CACHE_DAYS` and `preloadShaders`.
- **Diagnostics and support bundle**: a diagnostics page shows OS/CPU/RAM/GPU, runtime and paths, then exports a zip with launcher logs, crash logs, `state.json`, `victory-settings.txt`, recent game logs, the system report and the validation report.
- **Keep the game's F1 menu in step**: optionally writes the chosen values to `victory-settings.txt` (with a backup), so the game menu does not silently override the launcher.
- **Logs**: reads the play logs `victory.exe` writes, and keeps a launcher diagnostics log for startup, update, download and crash troubleshooting.

The launcher contains no game files, no game assets and no upstream binaries. It only downloads the upstream `victory.exe` at your request.

## Single exe, portable

The build produces exactly one file: `VictoryLauncher.exe` (about 22 MB). Put it directly in the game folder and run it. It looks for `game_scarlett_master.exe` and `victory.exe` next to itself and preselects that folder. The outer exe and the unpacked UI both carry the multi-resolution V icon for Explorer, the taskbar and Alt-Tab.

The WinUI 3 app and its self-contained Windows App SDK runtime are embedded in the exe as a compressed payload. The stub always unpacks them to one fixed folder, `VictoryLauncher.runtime\app`, next to the exe. A fingerprint marker means a newer exe replaces that folder in place instead of creating a new `0.5.0`/`0.6.0` folder for every build, so launcher updates do not keep growing the disk footprint.

Everything the launcher owns stays beside the exe; nothing is installed and no registry entries are written:

```
VictoryLauncher.exe
VictoryLauncher.runtime\
  app\            WinUI 3 + Windows App SDK runtime (fixed, replaced in place)
  data\           state.json and victory.exe backups
  runtime\        victory.exe downloaded by the launcher, when used
  victory-home\   default VICTORY_HOME: F1 settings and play logs
  log\            launcher.log and crash.log
```

`VICTORY_HOME` is forwarded to `victory.exe` so its settings and play logs use the portable folder by default. An explicitly chosen VICTORY_HOME in Settings is still honored.

## Diagnostics

Logs live beside the exe at `VictoryLauncher.runtime\log\launcher.log`. They include stub unpacking, app startup, window/DPI setup, page navigation, GitHub requests, update download/verification/replacement and unhandled exceptions. The file rotates at 2 MB and keeps five files; Settings → 诊断日志 → 打开目录 opens it directly. Unhandled UI exceptions also write `VictoryLauncher.runtime\log\crash.log`.

## Requirements

- Windows 10 1809+ or Windows 11, x64.
- Windows App SDK runtime — not needed: the whole runtime is inside the single exe.
- For playing: the requirements of VIctory-NVIDIA itself (an NVIDIA RTX card, 32 GB RAM, an SSD, your own dump of the supported title).

## Build

The project builds with MSBuild and the Windows App SDK NuGet packages; nothing else is required beyond Visual Studio 2022 with the C++ desktop workload.

```powershell
msbuild VictoryLauncher.sln -t:Restore -p:Configuration=Release -p:Platform=x64
msbuild VictoryLauncher.sln -p:Configuration=Release -p:Platform=x64
```

The UI build output is `out\Release\x64\VictoryLauncher.exe` plus its self-contained runtime folder. CI packs that folder into the single-file stub and uploads only `VictoryLauncher.exe` as the artifact and release asset.

## Tests

Core logic is covered without starting WinUI or touching the user's real state. The test project compiles the same `src\Core` sources with a lightweight test precompiled header and writes everything under the OS temp folder.

```powershell
msbuild tests\VictoryLauncher.Tests.vcxproj -p:Configuration=Release -p:Platform=x64
.\out\tests\Release\x64\VictoryLauncher.Tests.exe --functional
.\out\tests\Release\x64\VictoryLauncher.Tests.exe --stability
```

The functional suite covers validation rules, safe mode, shader-cache discovery, support-bundle zip creation, F1 settings read/write/backup, argument quoting, line splitting, version comparison and SHA-256. The stability suite repeats validation, safe mode and F1 round-trips 100 times, adds four concurrent workers doing 50 more iterations each, and checks working-set growth, handle count, exceptions and total runtime. It fails on any hang beyond 60 seconds or failed assertion.

Both `.github/workflows/build.yml` and `.github/workflows/release.yml` run a separate `tests` job before the build/release job; a failing test blocks the artifact and the release.

## Layout

```
src/
  Core/       state, paths, GitHub release client, download and hash, PE/version helpers, process launch
  Pages/      Launch, Versions, Graphics, F1, Advanced, Diagnostics, Logs, Settings
  MainWindow  shell: title bar, tabs, left launch panel
  Core/CorePch.h  lightweight test precompiled header selected by VICTORY_CORE_TEST
```

```
tests/
  main.cpp                 core functional and stability harness
  VictoryLauncher.Tests.vcxproj  console test project
```

## Legal

VIctory-NVIDIA is GPL-3.0. This launcher is an independent front end: it starts the program and edits its documented settings; it does not link against it or ship any of its code. The title's game files are never included or downloaded by this project.
