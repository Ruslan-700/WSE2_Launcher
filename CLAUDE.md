# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

WSE2 Launcher is a Windows GUI application for launching Mount & Blade Warband WSE2 (modding engine). Built with C++17, SFML, and TGUI. Windows-only (Win32 API, registry, CreateProcess).

## Build System

Visual Studio 2022 (MSVC v143, PlatformToolset v143). Solution file: `WSE2_Launcher.sln`.

**The launcher ships x86 only.** Build `Win32`, which the solution names `x86`:

- `Release|Win32` — Standard Warband WSE2 launcher
- `WFaS|Win32` — Warband: Fire and Sword variant (defines `WFAS` preprocessor macro)
- `Debug|Win32` — Debug build

**Build from command line:**
```
msbuild WSE2_Launcher.sln /p:Configuration=Release /p:Platform=x86
msbuild WSE2_Launcher.sln /p:Configuration=WFaS /p:Platform=x86
```

The `x64` configurations exist in the project but are not used and do not build here:
they point their include and library paths at a vcpkg tree (`C:\src\vcpkg\...`, x86 at
that) instead of the bundled `SDK/`, which only the `Win32` configurations use.
`Debug|Win32` likewise points at a hardcoded `C:\src\sfml\...`.

**Output:** `wse2_launcher.exe`

All libraries are statically linked (`SFML_STATIC`, `TGUI_STATIC`). The Steam API DLL is delay-loaded and renamed to `steam_api_wse2.dll` to avoid conflicts with the vanilla game.

## Architecture

### Single class design

The entire application is the `Class_Engine` class, split across multiple `.cpp` files by responsibility:

- **Start.cpp** — `main()` entry point; delay-load hook redirecting `steam_api.dll` → `steam_api_wse2.dll`
- **Engine.cpp** — `Initialize()`: reads user paths, language, localization, then sets up UI
- **Engine_Start.cpp** — `Start()`: DPI detection, window creation, transparency setup
- **Engine_Runtime.cpp** — `Runtime()`: main loop; holds `UpdateThread_Mutex` around `Interact_Main()` and drawing
- **Engine_Initialize_Main.cpp** — Main window UI (module selector, buttons, labels)
- **Engine_Initialize_Options.cpp** — Options window UI
- **Engine_Interact.cpp** — Event handlers (mouse, keyboard, window events)
- **Engine_Buttons.cpp** — Button click handlers (Launch, Launch Dedicated, Options)
- **Engine_Options.cpp** — Reading/writing `rgl_config.ini` settings
- **Engine_RefreshModulesList.cpp** — Discovers game modules from filesystem
- **Engine_Update.cpp** — Background thread that checks GitHub Releases and installs WSE2 updates, through the source lists in `Engine.h`
- **Http.cpp** — Minimal HTTPS client on WinHTTP (SFML cannot do TLS)
- **UpdateIntegrity.cpp** — Release tag/digest parsing and streaming SHA-256, no SFML/TGUI dependency
- **Zip.cpp** — Zip reader with its own inflate, so no compression library has to be linked
- **Engine_UpdateText.cpp** — Applies localized text to UI elements
- **Engine_FillMissingLocalizationKeys.cpp** — Fallback to English for missing translations
- **steamWorkshopItem.cpp** — Steam Workshop integration (compiled out when `WFAS` is defined)

### WFaS conditional compilation

`#if !defined WFAS` / `#if defined WFAS` guards throughout the codebase switch between Warband and Fire & Sword variants. This controls: Steam Workshop support (Warband only), registry keys, executable names, and the release asset name. Key defines are in `Engine.h`.

### Embedded resources

`Fonts.h` and `Images.h` contain raw binary data for fonts and UI images embedded directly in the executable — these files are very large (3MB+ and 5MB+). Do not modify these unless updating assets.

`default_rgl_config.ini` is the `rgl_config.ini` the launcher writes when the player has none. `WSE2_Launcher.rc` builds it into the executable; edit it as text and rebuild. Keep it to what must differ from the engine defaults: the game fills in every missing key at its first start, while a value written here counts as the player's own choice and never follows the engine.

### Dependencies (in SDK/)

- **SFML 2.5.1** — Graphics and windowing
- **TGUI 0.9** — GUI widgets on top of SFML
- **Steamworks SDK 1.57** — Steam Workshop (delay-loaded)
- **FreeType, zlib, libpng, Brotli, bz2** — Font rendering and image handling

The `SDK/` directory is gitignored. Dependencies must be present locally to build.

### Threading

Update checking and installing run asynchronously via `std::future` + `std::mutex`. The worker thread owns `Current_UpdateState` and touches widgets only under `UpdateThread_Mutex`, which the main loop holds around event handling and drawing.

The launcher updates itself: files it holds open (its own exe, `steam_api_wse2.dll`) cannot be overwritten, so they are renamed to `*.wse2old` and removed on the next start.

### Update traffic

GitHub is tried first for the version check. `UPDATE_API_MIRRORS` starts with the empty prefix (the direct connection) and only falls back to the mirror entries when that request fails or times out. A mirror's `tag_name` is accepted only when it is `v` plus four single-digit components, because it becomes part of the download URL.

The release's `assets[]` entry for `UPDATE_ASSET` carries GitHub's `sha256:...` digest. That digest is the only thing downloads are verified against; a missing or malformed digest means no install. When the direct api.github.com request failed, the mirror API answer may supply the tag and digest; the install uses that digest directly. If `TrustMirrorDigestOnDirectFailure` is false, mirrors only provide the tag and an install is refused until a later direct check supplies a digest.

Downloads use the line probe in `Engine_Update.cpp`: every entry of `UPDATE_DOWNLOAD_MIRRORS` (including the empty direct prefix) is sampled once per session (256 KB, 4 s, at least 32 KB, head `PK`/`MZ`; a source still sending when the 4 s run out is ranked by what it delivered), the fastest is tried first, and the others follow. If no source qualifies, all of them are tried in list order anyway, since a slow line still finishes a full download. The download itself keeps the default WinHTTP timeouts (15 s / 30 s) and has no total budget. The archive is hashed with BCrypt while it is written and must match `LatestArchiveSha256` before `ExtractUpdate()` runs; a mismatch deletes the file and tries the next source. Probes honour `UpdateCommand_Stop` and are bounded by a total deadline as well as the per-operation WinHTTP timeout.

### Data storage

- Windows Registry (`HKCU\SOFTWARE\MountAndBladeWarbandKeys`) — user preferences, last module
- `rgl_config.ini` — graphics/audio settings (in user's Documents path)
- `languages/[code]/*.csv` — localization strings (12 languages: en, ru, de, fr, es, pl, hu, cz, tr, cnt, cns)

## Code Conventions

- Class naming: `Class_Engine`
- UI initialization methods: `Initialize_UI_Main()`, `Initialize_UI_Options()`
- Interaction methods: `Interact_Main()`, `Interact_Options()`
- Button handlers: `Button_[Name]_onClick()`
- Member variables: no consistent prefix (some `m_`, some bare names)
- Charset: MultiByte (not Unicode)
