Windows x64 build of Infinity 1.1, rebuilt from the original `Infinity.exe` only (SHA-256 ea6aef3159936138477218431956cab44aa754bbbcab59b419ef25fe4e1e048c).

- Source: this repository. App code and assets were derived from the original exe only; no other rebuild was used.
- Built on GitHub Actions (windows-latest, MSVC Release with Ninja), not on the author's PC.
- Fonts (RCDATA 101/102), icon (group 1 + icons 1..9) and the five HLSL shaders are the exact bytes extracted from the original exe; the embedded manifest (asInvoker) and version resource reproduce the original exe's values.
- The built-in `--selftest` suite must pass for this release to be published.

This is an in-progress clean re-implementation, not a decompiled copy. It is NOT a verified 1:1 or pixel-for-pixel copy of the original: the GPU background/blur/glass passes, aim calibration, Edit assist, parts of the UI and several engine subsystems are still missing or simplified. See the README for the full list of known gaps.
