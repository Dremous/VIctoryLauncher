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

## Requirements

- Windows 10 1809+ or Windows 11, x64.
- Windows App SDK runtime — not needed: the app is self-contained.
- For playing: the requirements of VIctory-NVIDIA itself (an NVIDIA RTX card, 32 GB RAM, an SSD, your own dump of the supported title).

## Build

The project builds with MSBuild and the Windows App SDK NuGet packages; nothing else is required beyond Visual Studio 2022 with the C++ desktop workload.

```powershell
msbuild VictoryLauncher.sln -t:Restore -p:Configuration=Release -p:Platform=x64
msbuild VictoryLauncher.sln -p:Configuration=Release -p:Platform=x64
```

The output is `out\Release\x64\VictoryLauncher.exe` and is self-contained. CI does the same on `windows-latest` and uploads the folder as an artifact.

## Layout

```
src/
  Core/       state, paths, GitHub release client, download and hash, PE/version helpers, process launch
  Pages/      Launch, Versions, Graphics, Advanced, Logs, Settings
  MainWindow  PCL-style shell: title bar, tabs, left launch panel
```

## Legal

VIctory-NVIDIA is GPL-3.0. This launcher is an independent front end: it starts the program and edits its documented settings; it does not link against it or ship any of its code. The title's game files are never included or downloaded by this project.
