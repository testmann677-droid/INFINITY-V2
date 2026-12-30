# Infinity 1.1 - rebuilt from the original exe

Source rebuild of **Infinity 1.1** (`Infinity.exe`), made from that exe only.

Reference binary: `Infinity.exe` 1.1, 2,977,792 bytes,
SHA-256 `ea6aef3159936138477218431956cab44aa754bbbcab59b419ef25fe4e1e048c`.
No other rebuild or repository was used as a source. The old `AuroraHub` rebuild and the
`infinitemacro-rebuilt` repo are **not** used here.

**Download:** [Releases](../../releases/latest) -> `Infinity.exe` (Windows x64). Every push to `main`
builds the exe on GitHub Actions (`windows-latest`, MSVC Release), runs `Infinity.exe --selftest`,
uploads the `Infinity-windows-x64` artifact and updates the `v1.1.0` release.

## What came straight from the exe

All of this was extracted from `Infinity.exe` itself:

| Item | In the repo | Source in the exe |
|---|---|---|
| Inter Regular + Medium fonts | `src/assets/fonts/Inter-*.ttf` | `RCDATA` 101 / 102 (embedded at build time as the same resource IDs) |
| App icon (9 sizes, 16-256 px) | `src/assets/app.ico`, `src/assets/app_icon.png` | `RT_GROUP_ICON` 1 + `RT_ICON` 1..9 (256 px PNG) |
| Manifest, version info | `src/assets/app.manifest`, `src/app.rc.in` | `RT_MANIFEST`, `RT_VERSION` (Infinity 1.1.0.0) |
| Five HLSL shaders | `src/assets/shaders/{background,blur,blobs,glass_a,glass_b}.hlsl` | plain HLSL source strings in `.rdata` (byte-exact) |
| Key names, key parser | `src/app/data_keys.cpp` | wide key-name table at file 0x17a960, parser rules |
| 31 default binds and default keys | `src/app/data_keys.cpp` | bind table at file 0x1771e0, initializer |
| Pages, feature names, descriptions, tooltips, option lists, palettes | `src/app/data_features.cpp` | app strings in `.rdata` |
| Menu/tutorial text | `src/app/data_features.cpp` | tutorial text and card order in the exe |
| Config layout | `src/app/config.cpp` | `Macros.json` + `profiles/<Name>.json` logic |
| Window class/title, single-instance mutex | `src/main.cpp` | `InfiniteMacro`, `Infinity`, `Local\MacrosImGui` |
| Macro logic | `src/app/engine.cpp` | rebuild of the `input` / `Engine` / `timeline` behaviour |
| CLI switches | `src/main.cpp`, `src/selftest.cpp` | `--selftest` (from the original) |

`--selftest` runs built-in checks (config/save/load, key parsing, macro engine simulation, data,
tutorial/time) and prints `PASS` or `%d check(s) failed`.

Build dependencies (libraries, not app code): Dear ImGui **1.93.2 WIP (19313)** and
nlohmann/json **3.12.0** - the same versions the original exe was compiled with (its version string
and RTTI names were read from the exe). Windows SDK + MSVC are used to compile.

## Build locally (Windows)

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
.\build\Release\Infinity.exe --selftest
.\build\Release\Infinity.exe
```

## Known gaps (not yet 1:1)

This is a clean re-implementation driven by data recovered from the exe, not a decompiled copy of
its machine code. The following parts are not yet equal to the original:

- **Pixel-exact GUI**: the pages, labels, tooltips, option order, palettes (exact colour values)
  and fonts come from the exe, but the layout/spacing/animation code was rewritten and has not
  been compared pixel-for-pixel against the original.
- **GPU passes**: the five original shaders are embedded and compiled at startup, but the full
  background/glass/blur/blob compositing pipeline (and screen capture of the desktop behind the
  panel) is not drawn yet.
- **Edit assist**: tile vision is a stub; the settings and texts exist.
- **Dynamic sensitivity**: mouse scaling works; the two-minute calibration/compare model and
  aim-curve learning are not implemented.
- **Work.ink time keys**: the panel, DPAPI storage (`dpapi:` + CryptProtectData) and browser link
  exist; the online check at `work.ink/3gLR/infinity-12-hour` is not wired yet.
- **Own Combo**: record/playback works; the aim-curve clipboard (`infinite-aim`) is not wired.
- **Macro timing** defaults are inferred from descriptions, not extracted instruction by instruction.
- The rebuild has not been run or visually checked on Windows by the author of this repo yet; only
  the GitHub Actions self-test/build result is verified.
