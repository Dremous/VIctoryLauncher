# VIctory Launcher

A native Windows launcher for [VIctory-NVIDIA](https://github.com/trustno1-coder/VIctory-NVIDIA), written in C++/WinRT with WinUI 3 — the fastest UI stack Windows offers. The visual language follows [PCL](https://github.com/Meloong-Git/PCL): a blue gradient title bar, top page tabs, a left launch panel and rounded cards.

## What it does

- **Launch** your own copy of the supported title through `victory.exe play`, with the graphics profile you pick.
- **Check versions**: reads the installed `victory.exe`, compares it with GitHub Releases, and shows release notes.
- **Update** with one click: downloads `victory.exe` from the upstream release, verifies its SHA-256 against the digest GitHub publishes, keeps a backup of the old build and swaps it in.
- **Configure the picture**: Series X / Series S, 2560x1440 / 1080p-to-1440p / 4K, DLSS mode, DLSS / FSR frame generation, frame cap, borderless fullscreen, lighting estimate, grey shadow lift, ray tracing, texture budget, pipeline workers, shader preload and the rest of the F1 switches.
- **Keep the game's F1 menu in step**: optionally writes the chosen values to `victory-settings.txt` (with a backup), so the game menu does not silently override the launcher.
- **Logs**: reads the play logs `victory.exe` writes and opens their folder.

The launcher contains no game files, no game assets and no upstream binaries. It only downloads the upstream `victory.exe` at your request.

## Single exe, portable

The build produces exactly one file: `VictoryLauncher.exe` (about 22 MB). Put it directly in the game folder and run it, PCL style. It looks for `game_scarlett_master.exe` and `victory.exe` next to itself and preselects that folder.

The WinUI 3 app and its self-contained Windows App SDK runtime are embedded in the exe as a compressed payload. On first launch the stub unpacks them to `%LOCALAPPDATA%\VictoryLauncher\app\0.2.0`; nothing is installed, and the game folder stays clean apart from the launcher and the files it downloads when you ask it to update. No separate DLLs, no runtime installer.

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

The UI build output is `out\Release\x64\VictoryLauncher.UI.exe` plus its self-contained runtime folder. CI packs that folder into the single-file stub and uploads only `VictoryLauncher.exe` as the artifact and release asset.

## Layout

```
src/
  Core/       state, paths, GitHub release client, download and hash, PE/version helpers, process launch
  Pages/      Launch, Versions, Graphics, Advanced, Logs, Settings
  MainWindow  PCL-style shell: title bar, tabs, left launch panel
```

## Legal

VIctory-NVIDIA is GPL-3.0. This launcher is an independent front end: it starts the program and edits its documented settings; it does not link against it or ship any of its code. The title's game files are never included or downloaded by this project.
