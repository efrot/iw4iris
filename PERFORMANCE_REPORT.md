# Performance report

Measured on the development machine (Windows 11, Release builds, MSVC
2022 x86) on 2026-12-02. Numbers come from the test binary's printed
timings, so they can be measured again with the same commands.

## Texture Studio

| What | Result | How measured |
|---|---|---|
| Index of every texture the engine can find (58 archives and a loose-file folder, 18,929 textures) | 129 ms | `IW4IRIS_GAME_FOLDER=<game> build\cmake-win32\Release\iw4iris_tests.exe` ("texture index: the real installation") |
| Replacement of a 2048 × 2048 texture with all mip levels, DXT1 (stb_dxt high quality) | 226 ms, 2.8 MB | `IW4IRIS_BENCH=1 …iw4iris_tests.exe` ("textures: replacement speed") |
| Same, DXT5 | 266 ms, 5.6 MB | same |
| Same, uncompressed RGBA | 81 ms, 22.4 MB | same |
| Decoding and re-encoding 351 real textures of every format/flag class | about 2 s for the whole test run | `IW4IRIS_IWI_SAMPLES=<folder>` |

The index and every decode, encode and file read run on worker threads; the
launcher's window keeps drawing while they work. A preview texture is
created once per texture and view, not per frame.

## Unit tests

| Suite | Cases | Time |
|---|---|---|
| `iw4iris_tests` (Release, Windows) | 211 | about 2 s with the real-data tests enabled |

## Earlier measurements

Cinematic recording, demo seeking and Director timings are described in
`docs/BACKLOG.md` (F-05, F-06, F-23) and `docs/EXPORT.md`; they were not
re-measured in this pass.
