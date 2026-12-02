# IW4Studio — analysis for IW4Iris Studio 2.0

What IW4Studio is, what it can do, how it was built and tested here, and what
of it can and cannot be used for IW4Iris, which runs on the **PC** version of
Modern Warfare 2 through IW4x. Every statement below was checked on
2026-12-02 against the source and a real build; file references point into
the IW4Studio repository.

## The project

| | |
|---|---|
| Repository | github.com/jacob-schroeder/IW4Studio |
| Revision analysed | `33ce9134` (2026-11-29) |
| Licence | MIT (Copyright (c) 2026 Jacob Schroeder) |
| Language / UI | C# and F# on .NET 11 (SDK 11.0.100 from `global.json`), Avalonia desktop UI |
| Size | 2,532 C# files outside the tests; about 538,000 lines of C# and F# in total |
| Target | **PlayStation 3** Modern Warfare 2 (its README: "a desktop asset editor for the PlayStation 3 version") |

### Projects (22)

| Area | Projects |
|---|---|
| Engine model | `IW4.Game` (asset structures, codecs), `IW4.Loaders` (fastfile readers), `IW4.Runtime`, `IW4.Streaming` |
| Authoring | `IW4.Studio` (documents, editing sessions), `IW4.Formats` (source formats, D3DBSP), `IW4.Formats.XAnim` (F#), `IW4.Linker`, `IW4.Unlinker`, `IW4.Gsc`, `IW4.AI` |
| Rendering | `IW4.Render`, `IW4.Render.OpenGl`, `IW4.Render.WebGpu`, `IW4.Render.Metal` |
| Apps | `IW4Studio` (the editor), `IW4.Radiant.Desktop` (level editor) |
| Tools | `ShaderConvert` (D3D9 bytecode → PS3 RSX Cg), `MapConverter` (IW3 → IW4 PS3, IW4 PS3 → Xbox 360), `MapConverter.IW3` (F#), `IW4.AI.Training` |
| Tests | `IW4.Studio.Tests` |

### Editors in the app (`apps/IW4Studio/Editors`)

AddonMapEnts, Character, D3dbsp, Font, Fx, Gsc, Image, ImpactFx, Leaderboard,
LightDef, LoadedSound, Localize, Material, MaterialTechset, Menu,
PhysCollmap, PhysPreset, RawFile, Shader, SndCurve, Sound, StringTable,
StructuredData, Tracer, Vehicle, Weapon, XAnim, XModel, XModelSurfs — plus an
asset-reference inspector, a fastfile dependency graph
(`src/Authoring/IW4.Studio/Documents/FastFileDependencyGraph.cs`), transactional
"Save As" (`TransactionalSaveAsService.cs`) and a menu "Play" preview.

## Build here

| Step | Result |
|---|---|
| .NET SDK 11.0.100 (official `dotnet-install.ps1`; winget only had a preview) | installed per user |
| `dotnet build IW4Studio.sln -c Release`, first attempt | failed in `ShaderConvert`: its native MojoShader/cgcomp build calls `clang` (MSB3073, exit 9009) |
| LLVM (winget `LLVM.LLVM`), `clang` on `PATH` | installed |
| Rebuild | **all 22 projects built, 0 errors, 10 warnings**, all from clang in the bundled MojoShader C sources (`va_copy` redefined, `strcpy`/`strcat` deprecated) |

Logs: `iw4studio-baseline.txt`, `iw4studio-build2.txt` (next to the
repositories, not committed).

## Tests here

`dotnet test`: **145 tests, 128 passed, 17 failed** — the same before and after
the full rebuild.

| Failures | Cause | Ours to fix? |
|---|---|---|
| 16 × `StockFastFileRoundTripTests` | The tests read the author's own PS3 fastfiles from hard-coded paths (`C:\Users\jacob\Repositories\MW2\fastfiles`, `C:\Users\jacob\Repositories\IW4Studio`). Those files are proprietary and not in the repository. | No: environment-specific, cannot run without the author's PS3 dumps |
| 1 × `NativeStreamPackageTests.Save_failure_after_sidecar_commit_restores_previous_destination_package` | Real assertion failure: after a simulated failed save the destination should hold the previous package (`01 22 FE 7A ...`) but holds a new fastfile (`IWff...`). A rollback defect in the upstream save path, or a Windows-specific file-replacement difference. | Upstream's; recorded, not patched (we do not ship this code) |

The 128 passing tests cover the format codecs, linker/unlinker round trips on
synthetic data, GSC, menus and the editing sessions.

## Platform: why IW4Studio cannot read the PC game

IW4Iris runs the PC game. IW4Studio's whole asset pipeline is the PS3 one:

| Evidence | PS3 (IW4Studio) | PC MW2 (IW4x) |
|---|---|---|
| Fastfile magic | `IWffu100` (unsigned). `src/Engine/IW4.Loaders/Database/DbHeaderReader.cs:15-16` throws "Expected PS3 fastfile magic 'IWffu100'" for anything else | `IWff0100` (signed) followed by an `IWffs100` authentication block (read from `zone\english\common_mp.ff`, `mp_afghan.ff` here) |
| Fastfile version | `0x10D` (`src/Engine/IW4.Game/FastFiles/XFileVersion.cs`); authoring refuses anything else (`FastFileEditingSession.cs:1176`, `FastFilePackager.cs:144`) | `0x114` |
| Byte order | big-endian throughout (`src/Engine/IW4.Game/IO/FastFileCursor.cs:36-50`, vertex codecs write big-endian halves) | little-endian |
| Images | PS3 GCM/RSX layouts, swizzled (`GfxImagePixelLayout.cs`), streamed from `imagefile*.pak` | IWI files (version 8/9) in `main\*.iwd`, DXT1/3/5 and uncompressed; see `core/include/iris/iwi.hpp` |
| Shaders | RSX Cg programs; `ShaderConvert` turns D3D9 bytecode **into** PS3 programs | D3D9 shader bytecode is the native form |
| Maps | `MapConverter` targets IW4 PS3 (and Xbox 360) | IW4x loads PC zones built by IW4x's ZoneBuilder |

Treating a PS3 file as a PC one (or the reverse) is wrong by construction:
pointers, endianness, image memory layout, shader code and the fastfile
envelope all differ. IW4Studio itself only touches PC formats where it reads
**IW3 (CoD4) PC** files for conversion (`tools/MapConverter/README.md`: PC
IWD archives and the IWI 6 header, with OpenAssetTools as reference) — not
MW2 PC.

## What IW4Iris takes from IW4Studio

1. **Ideas and workflows**, which are platform independent and MIT licensed:
   asset browser with dependency graph, per-asset editors with export →
   edit → replace → apply, transactional save, "keep companion files
   available" for linked zones and streamed images, an inspector for asset
   references.
2. **Format knowledge shared by both platforms**, re-derived and verified on
   PC data rather than copied: asset kinds, the XAsset type list, how weapons,
   menus and localize entries are structured.
3. **No code is copied into IW4Iris.** IW4Iris is GPL-3.0 (from IW4x); MIT
   code could be included with its notice, but every reader in IW4Studio is
   PS3-specific, so copying would only import wrong assumptions. No PS3
   executable patches, no proprietary binaries and no game assets are taken.

## What IW4Iris uses for PC instead

| Need | PC tool or code | State |
|---|---|---|
| Textures (`.iwi` in `main\*.iwd`) | IW4Iris' own IWI reader/writer (`core/src/iwi.cpp`), verified on all 19,433 images of the installation | Implemented, unit-tested, verified on real files |
| Fastfile contents (PC) | OpenAssetTools `Unlinker.exe` (GPL-3.0) found in the game folder, version `0.1.1-2379-g7f378834` | Present; integration planned (run as an external tool, never bundled with game data) |
| Building PC zones | IW4x `zonebuilder.exe` (same project as the client) | Present in the game folder; integration planned |
| Loading user content | IW4x search path: `userraw\` before `main\` (`FileSystem::RegisterFolders`, IW4x `src/Components/Modules/FileSystem.cpp:258-266`) | Used by Texture Studio |

See `docs/PLATFORM_COMPATIBILITY.md` for the per-format table and
`docs/INTEGRATION_ARCHITECTURE.md` for how the studios fit together.
