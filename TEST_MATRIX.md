# Test matrix

What is tested, by what, and where it runs. In-game procedures are in
`docs/TESTING.md`; results of in-game runs are in `RUNTIME_VERIFICATION.md`.

## Where tests run

| Runner | What | When |
|---|---|---|
| Windows CI (`windows-2022`, MSVC, `/W4 /WX`) | builds the client DLL, launcher and tests, runs `iw4iris_tests`, packages | every push |
| Linux CI (`ubuntu-24.04`, GCC, `-Werror -Wconversion -Wshadow -Wpedantic`) | `iw4iris_tests`, again under ASan / UBSan | every push |
| Development machine | `build\cmake-win32\Release\iw4iris_tests.exe`, plus the real-data tests below; in-game checks | before each push |
| Real-data tests (opt-in) | read the local game installation; **never run in public CI** (no game files there, and none may be uploaded) | development machine |

## Automated suites (`iw4iris_tests`, 248 cases)

| Area | Files | Cases |
|---|---|---|
| Maths, curves (incl. ease shapes), cameras, rigs (incl. shake presets and hits) | `test_math`, `test_curve`, `test_camera`, `test_rig` | 50 |
| Timeline, timeline view, history | `test_timeline`, `test_timeline_view`, `test_history` | 17 |
| Projects, presets, shipped samples, sources | `test_project`, `test_presets`, `test_samples`, `test_sources` | 17 |
| Demos (incl. the map from the gamestate), players, moments (incl. clip margins, filters), angle sync | `test_demo`, `test_players`, `test_moments`, `test_sync` | 39 |
| Audio, BeatSync | `test_audio`, `test_beatsync` | 15 |
| Recording (incl. the built-in MP4: NV12, bitrate; destinations), preflight, exporters | `test_recording`, `test_preflight`, `test_exporters` | 17 |
| Director, Director sync | `test_director`, `test_director_sync` | 28 |
| Motion-graphics geometry | `test_geometry` | 18 |
| Diagnostics, search | `test_diagnostics`, `test_search` | 4 |
| Launcher install rules, self-update | `test_launcher`, `test_update` | 11 |
| **PC images (IWI) and pictures** | `test_iwi` | 7 |
| **Texture Studio rules** | `test_textures` | 6 |
| **Texture index (archives, search order)** | `test_texture_index` | 2 |
| **Experiments (A0): catalogue, picture comparison, depth, dvar listing, findings, result file** | `test_experiments` | 8 |
| **Keymap (A2.3): actions, chords, presets, conflicts, swap / replace, JSON** | `test_keymap` | 5 |

Python: `tests/python/test_blender_addon.py`, `tests/python/test_gsc.py`.

## Real-data tests (opt-in, local)

| Variable | Test | Last result (2026-12-02) |
|---|---|---|
| `IW4IRIS_IWI_SAMPLES=<folder of .iwi>` | every file parses, decodes, re-encodes; a replacement made from it has the original's exact size and quality-level sizes when the format is kept | 351 textures covering every format/flag class (DXT1/3/5 with and without mips, cube maps, RGBA, RGB, LA, L, wavelet): passed |
| `IW4IRIS_IWI_PNG_OUT=<folder>` | writes each decoded texture as PNG for a visual check | checked by eye: loading screen (RGB order), Ghost menu image (RGBA), Intervention skin (DXT), sky cube face |
| `IW4IRIS_GAME_FOLDER=<game>` | index of every archive and loose-file folder in the engine's order (printed); reads and decodes the Intervention's skin | 18,929 textures, 59 places, 0 unreadable, 129 ms |
| `IW4IRIS_BENCH=1` | replacement speed at 2048 × 2048 | see `PERFORMANCE_REPORT.md` |

A separate script check (Python, not part of the repository) went over all
19,433 images of the installation and confirmed the layout rules the reader
relies on for every decodable one.

## In-game (manual)

| Area | Procedure | State |
|---|---|---|
| Start-up, offline guard, editor | `docs/TESTING.md` §1–§3 | runtime-verified (0.5.x–0.6.x) |
| Film sets, Director, templates | `docs/TESTING.md` §8 | runtime-verified for start, templates, showcase actors (`docs/BACKLOG.md` F-48 – F-56) |
| Auto-update | release 0.6.0 → 0.6.1 | end-to-end verified |
| **Experiments (A0)** | `docs/TESTING.md` §14 | not run yet |
| **Texture Studio** | `docs/TESTING.md` §10 | steps 1–5 runtime-verified 2026-12-02 (replaced skin seen in a film set); restore, discard, re-apply pending |
