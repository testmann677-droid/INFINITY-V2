# Infinity 1.1 - rebuilt from the original exe

Source rebuild of **Infinity 1.1** (`Infinity.exe`), made from that exe only.

Reference binary: `Infinity.exe` 1.1, 2,977,792 bytes,
SHA-256 `ea6aef3159936138477218431956cab44aa754bbbcab59b419ef25fe4e1e048c`.
No other rebuild or repository was used as a source. The old `AuroraHub` rebuild and the
`infinitemacro-rebuilt` repo are **not** used here.

**Download:** [Releases](../../releases/latest) -> `Infinity.exe` (Windows x64). The GitHub Actions
workflow builds the exe on `windows-latest` (MSVC Release with Ninja), runs
`Infinity.exe --selftest`, uploads the `Infinity-windows-x64` artifact and creates or updates the
`v1.1.0` release.

This is a clean re-implementation driven by data recovered from the exe, **not** a decompiled copy of
its machine code. It is not a verified pixel-for-pixel or 1:1 copy of the original. See
[Known gaps and differences](#known-gaps-and-differences-not-11).

## What came straight from the exe

All of this was extracted from `Infinity.exe` itself:

| Item | In the repo | Source in the exe |
|---|---|---|
| Inter Regular + Medium fonts (4.001) | `src/assets/fonts/Inter-*.ttf` | `RCDATA` 101 / 102; embedded at build time with the same IDs (byte-exact) |
| App icon (9 sizes, 16-256 px; 256 is PNG) | `src/assets/app.ico`, `src/assets/app_icon.png` | `RT_GROUP_ICON` 1 + `RT_ICON` 1..9 (icon bitmaps byte-exact; `app.ico` is an ICO container rebuilt from them) |
| Manifest, version info | `src/assets/app.manifest`, `src/app.rc.in` | `RT_MANIFEST` (asInvoker), `RT_VERSION` (Infinity 1.1.0.0). The manifest values are reproduced in the build; the embedded manifest is re-serialised by the linker, so it is not byte-identical |
| Five HLSL shaders | `src/assets/shaders/{background,blur,blobs,glass_a,glass_b}.hlsl` | plain HLSL source strings in `.rdata` (byte-exact; `.gitattributes` disables line-ending conversion so the checkout stays exact) |
| Key names, key parser | `src/app/data_keys.cpp` | wide key-name table (file 0x17a960), parse rules in `FUN_14001c900` |
| 31 action binds and default keys | `src/app/data_keys.cpp` | bind table (file 0x1771e0), default initializer |
| Pages, macro names, short/long descriptions, tooltips, options, palettes (exact colour values) | `src/app/data_features.cpp` | app strings and palette table in `.rdata` |
| Macro setting defaults and ranges | `src/app/data_features.cpp` | feature definitions and defaults (defaults read from the exe's initializer) |
| Menu/tutorial text | `src/app/data_features.cpp` | menu commands (`kMenuCommands`) and tutorial strings/card order |
| Tuning defaults | `src/app/config.cpp` | frame rate 60..144, ping 0..0, no display limit, "Tune for" = Reliability (third choice, 0-based index 2), tuning off |
| UI and HUD defaults | `src/app/config.cpp` | accent, Graphite palette, blur on, menu key Insert, glass on, frost 45, effect None, effect level 60, speed 100, HUD style Liquid, Accent colour, Show Always, watermark name "Infinity" |
| Config layout | `src/app/config.cpp` | `Macros.json` + `profiles/<Name>.json`, name rules, `.tmp`/`.bad` handling, legacy INI file detection |
| Window class, title, single-instance mutex | `src/main.cpp` | `InfiniteMacro`, `Infinity`, `Local\MacrosImGui` |
| CLI: `--selftest` | `src/main.cpp`, `src/selftest.cpp` | trigger `--selftest` and PASS/FAIL output format |
| Macro logic | `src/app/engine.cpp` | rebuild of the `input` / `Engine` / `timeline` behaviour |

The original also accepts `--benchmark`, `--latency` and `--widgets`; those modes are not rebuilt.

`--selftest` runs built-in checks (config save/load/round trip, damaged config fallback, DPAPI round
trip, key names/parser and default bind keys, the exe-matched macro/tuning defaults such as Drag
edit on, drag delay 15, tuning 60..144, ping 0..0 and Reliability, macro engine simulation,
feature data validation, tutorial and time-key data) and prints `PASS` or `%d check(s) failed`.
The build fails if it does not print `PASS`.

Build dependencies (libraries, not app code): Dear ImGui **1.93.2 WIP (19313)**, pinned to commit
`34e18a4b854a19f7fe8bb4e1185d3e332ab0950f`, and nlohmann/json **3.12.0** (single header, SHA-256
pinned in CMake) - the same versions the original exe was compiled with (its version string and
RTTI names were read from the exe). Windows SDK + MSVC are used to compile.

## Build on GitHub Actions

`.github/workflows/build.yml` runs on `windows-latest`:
MSVC developer environment (`ilammy/msvc-dev-cmd@v1`) -> `cmake -G Ninja` (Release) -> build ->
`Infinity.exe --selftest` -> upload artifact -> create/update the `v1.1.0` release with
`Infinity.exe`. The build fails if the self-test does not print `PASS`.

## Build locally (Windows)

Use an **x64 Native Tools / Developer PowerShell for Visual Studio** (MSVC + Ninja) with CMake 3.24+:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
.\build\Infinity.exe --selftest
.\build\Infinity.exe
```

## Known gaps and differences (not 1:1)

- **GUI layout is not pixel-verified.** Pages, labels, tooltips, option order, palettes (exact
  colours), the menu command list and the two fonts come from the exe, but the layout, spacing
  and animation code was rewritten and has not been compared with the original on screen. The
  original uses full-display borderless ImGui windows (menu panel 820x560 logical units, HUD
  placement with an 18-unit margin); the rebuild uses a normal resizable ImGui window. The exe's
  own GUI was only read through its decompiled code and data, never run side by side.
- **Menu, Time and Tuning panels are reachable but simplified.** The top bar has **Tuning** and
  **Time** buttons, and the **Infinity** brand button opens a command popup built from the exe's
  ten `kMenuCommands` entries plus a "Time left" row (Start or stop macros, Switch view, Open
  settings, Tutorial, Automatic tuning, Calibrate aim, Compare aim with and without, Show keys,
  Visuals, Move visuals on screen). Several of those actions only open the related page or panel;
  they do not reproduce the original animation or layout.
- **Feature ids in profile JSON differ.** The rebuild uses `instant`, `sprint` and `weaponpull`;
  the original exe uses `instabuild`, `clicksprint` and `pullout`, and also has a `learn` feature id
  the rebuild does not have. The rebuild ignores unknown ids when loading a profile, so a profile
  saved by the original will not enable those features here. Some setting keys also differ from
  the exe's JSON keys (for example `extraHold` vs `release`, `shots`/`wait` vs `count`/`delay`),
  so original profiles do not round-trip exactly. The JSON layout also differs: the rebuild
  writes feature settings under `vals` (exe: `settings`), stores choice values 0-based (exe:
  1-based), stores some multi-choice settings as bitmasks (exe: boolean fields), writes keys as
  numbers (exe: key-name strings), uses `tuneFor` (exe: `for`), stores `displayLimit` as an index
  (exe: Hz) and `palette` (exe: `tone`). A profile saved by one app loads only partly in the other.
- **Look key choices:** the exe has three "Look key use" choices (Hold to look, Press on/off,
  Hold to select); the rebuild has only two ("Hold to look", "Hold to select"). "Press on/off" is
  missing.
- **Missing UI parts:** the column view, the aim calibration/compare arena, the HUD shared look
  panel and its five part records (size, opacity, glow, roundness and stickiness are not stored by
  the rebuild's `UiSettings`), working move-on-screen, the 16 key questions and key-capture flow in
  the tutorial, key conflict checks in the Keys page, the Own Combo record UI, and several
  home-screen toggles (in games only, hide from captures, hide from taskbar, sound).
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
  exist. The rebuild has no limit either, and its Time panel has the same text, DPAPI storage
  (`dpapi:` + CryptProtectData) and browser link, but the online validation
  (`work.ink/3gLR/infinity-12-hour`) is not wired: entering a key only stores it locally and does
  not check it.
- **Own Combo:** record/playback exists in the engine; the aim-curve clipboard (`infinite-aim`) is
  not wired and there is no Record UI.
- **Engine gaps:** trigger-key consumption and bind conflict handling, in-games-only and
  menu-settings gating, automatic tuning / ping / display-limit timing, dynamic aim model, and the
  output retry/crash release layer are missing or simplified. Some timing defaults (for example
  hidden per-mode waits) are inferred rather than read instruction by instruction.
- **Defaults:** the feature, key, tuning, UI and HUD defaults listed above now match the exe's
  initializer. Values that exist only in hidden code paths remain partly inferred.
- **Not run on Windows by the author.** The rebuild has only been compiled and run by
  `--selftest` on GitHub Actions; the GUI and macros have not been visually checked or played with
  on Windows in this repository.
