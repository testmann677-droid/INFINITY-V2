# Infinity 1.1 - rebuilt from the original exe

Source rebuild of **Infinity 1.1** (`Infinity.exe`), made from that exe only.

Reference binary: `Infinity.exe` 1.1, 2,977,792 bytes,
SHA-256 `ea6aef3159936138477218431956cab44aa754bbbcab59b419ef25fe4e1e048c`.
No other rebuild or repository was used as a source. The old `AuroraHub` rebuild and the
`infinitemacro-rebuilt` repo are **not** used here.

**Download:** [Releases](../../releases/latest) -> `Infinity.exe` (Windows x64). Every push to `main`
builds the exe on GitHub Actions (`windows-latest`, MSVC Release), runs `Infinity.exe --selftest`,
uploads the `Infinity-windows-x64` artifact and updates the `v1.1.0` release.

This is a clean re-implementation driven by data recovered from the exe, **not** a decompiled copy of
its machine code. It is not a verified pixel-for-pixel copy of the original. See
[Known gaps](#known-gaps-not-yet-11).

## What came straight from the exe

All of this was extracted from `Infinity.exe` itself:

| Item | In the repo | Source in the exe |
|---|---|---|
| Inter Regular + Medium fonts (4.001) | `src/assets/fonts/Inter-*.ttf` | `RCDATA` 101 / 102; embedded at build time with the same IDs |
| App icon (9 sizes, 16-256 px; 256 is PNG) | `src/assets/app.ico`, `src/assets/app_icon.png` | `RT_GROUP_ICON` 1 + `RT_ICON` 1..9 |
| Manifest, version info | `src/assets/app.manifest`, `src/app.rc.in` | `RT_MANIFEST` (asInvoker), `RT_VERSION` (Infinity 1.1.0.0) |
| Five HLSL shaders | `src/assets/shaders/{background,blur,blobs,glass_a,glass_b}.hlsl` | plain HLSL source strings in `.rdata` (byte-exact) |
| Key names, key parser | `src/app/data_keys.cpp` | wide key-name table (file 0x17a960), parse rules in `FUN_14001c900` |
| 31 action binds and default keys | `src/app/data_keys.cpp` | bind table (file 0x1771e0), default initializer |
| Pages, macro names, short/long descriptions, tooltips, options, palettes (exact colour values) | `src/app/data_features.cpp` | app strings and palette table in `.rdata` |
| Menu/tutorial text | `src/app/data_features.cpp` | tutorial strings and card order |
| Config layout | `src/app/config.cpp` | `Macros.json` + `profiles/<Name>.json`, name rules, `.tmp`/`.bad` handling, legacy INI keys |
| Window class, title, single-instance mutex | `src/main.cpp` | `InfiniteMacro`, `Infinity`, `Local\MacrosImGui` |
| CLI: `--selftest` | `src/main.cpp`, `src/selftest.cpp` | trigger `--selftest` and PASS/FAIL output format |
| Macro logic | `src/app/engine.cpp` | rebuild of the `input` / `Engine` / `timeline` behaviour |

The original also accepts `--benchmark`, `--latency` and `--widgets`; those modes are not rebuilt.

`--selftest` runs built-in checks (config/save/load, DPAPI round trip, key parsing, macro engine
simulation, feature data, tutorial/time data) and prints `PASS` or `%d check(s) failed`.

Build dependencies (libraries, not app code): Dear ImGui **1.93.2 WIP (19313)**, pinned to commit
`34e18a4b854a19f7fe8bb4e1185d3e332ab0950f`, and nlohmann/json **3.12.0** (single header) - the same
versions the original exe was compiled with (its version string and RTTI names were read from the
exe). Windows SDK + MSVC are used to compile.

## Build on GitHub Actions

`.github/workflows/build.yml` runs on `windows-latest`:
MSVC developer environment (`ilammy/msvc-dev-cmd@v1`) -> `cmake -G Ninja` (Release) -> build ->
`Infinity.exe --selftest` -> upload artifact -> create/update the `v1.1.0` release with `Infinity.exe`.
The build fails if the self-test does not print `PASS`.

## Build locally (Windows)

Use an **x64 Native Tools / Developer PowerShell for Visual Studio** (MSVC + Ninja) with CMake 3.24+:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
.\build\Infinity.exe --selftest
.\build\Infinity.exe
```

## Known gaps (not yet 1:1)

- **GUI layout is not pixel-verified.** Pages, labels, tooltips, option order, palettes (exact
  colours) and the two fonts come from the exe, but the layout, spacing and animation code was
  rewritten and has not been compared pixel-for-pixel with the original. The original uses
  full-display borderless ImGui windows (menu panel 820x560 logical units); the rebuild uses a
  normal resizable ImGui window.
- **Missing UI parts:** the column view, the aim calibration/compare arena, the HUD shared look
  panel and working move-on-screen, the 16 key questions in the tutorial, key conflict checks, the
  Own Combo record UI, and several home-screen toggles (in games only, hide from captures, hide
  from taskbar, sound). The Infinity brand button opens the command menu and the top bar reaches
  the Tuning and Time panels, but these are simplified versions of the original panels.
- **GPU passes are not drawn yet.** The five original shaders are embedded and compiled at startup
  with `D3DCompile`, but the background / blur / glass / blob compositing pipeline and the desktop
  capture behind the panel (BitBlt + blur chain) are not implemented. Only the transparent
  DirectComposition window and ImGui drawing are live.
- **Edit assist** is a stub (tile vision, overlays and status text are not implemented).
- **Dynamic sensitivity** partially works: base mouse scaling (`multiplier`, `vertical`) is applied;
  the measured curve, correction strength, calibration/compare model, finder key and flick
  learning are not implemented.
- **Work.ink time keys:** in the original exe the time gate is hard-coded to 10 years (always
  unlocked, UI shows "Your macros are unlocked."), although the panel, request code and self-tests
  exist. The rebuild has no limit either, and has the panel text, DPAPI storage (`dpapi:` +
  CryptProtectData) and browser link, but the online validation (`work.ink/3gLR/infinity-12-hour`)
  is not wired and the panel is not reachable from the UI yet.
- **Own Combo:** record/playback exists in the engine; the aim-curve clipboard (`infinite-aim`) is
  not wired and there is no Record UI.
- **Engine gaps:** trigger-key consumption and bind conflict handling, menu/game gating,
  automatic tuning / ping / display-limit timing, dynamic aim model, and the output retry/crash
  release layer are missing or simplified. Timing defaults are partly inferred from descriptions.
- **Defaults** are partly inferred (not every value could be extracted instruction by instruction).
- The rebuild has not been run or visually checked on Windows by the author of this repo yet; only
  the GitHub Actions build and `--selftest` result are verified.
