Windows x64 build of Infinity 1.1, rebuilt from the original `Infinity.exe` only (SHA-256 ea6aef3159936138477218431956cab44aa754bbbcab59b419ef25fe4e1e048c).

- Source: this repository.
- Built on GitHub Actions (windows-latest, MSVC Release), not on the author's PC.
- Fonts, icon, manifest, version resource and the five HLSL shaders are the exact bytes extracted from the original exe.
- The built-in `--selftest` suite must pass for this release to be published.

This is an in-progress rebuild. It is not a verified pixel-for-pixel copy of the original yet; see the README for the known gaps.
