# Platform compatibility: PS3 (IW4Studio) and PC (IW4x)

IW4Iris targets **Modern Warfare 2 on PC through IW4x**. IW4Studio targets
**Modern Warfare 2 on PlayStation 3**. The engine is the same IW4 engine, but
the files it loads are not interchangeable. This page lists, format by
format, what differs, what IW4Iris does on PC, and how the two are kept
apart. "Verified" means checked on the real files of a Steam MW2 + IW4x
installation on 2026-12-02.

## Rules

1. **Platform adapters are explicit.** Every reader or writer in IW4Iris
   names the platform it is for. PC code lives in IW4Iris (`core/`,
   `launcher/`, `engine/`). There is no PS3 adapter in IW4Iris; IW4Studio
   is the PS3 reference and stays a separate program.
2. **No file crosses platforms unconverted.** A PS3 asset is never loaded
   as a PC one or the other way round. Nothing in IW4Iris opens a PS3
   fastfile (`IWffu100`) and IW4Studio cannot open a PC one (`IWff0100`).
3. **No PS3 executable patches in IW4x**, no proprietary binaries, no
   game assets in the repository, in releases or in public CI.
4. **The game folder is read only.** User content goes into the cinematic
   environment (`%LOCALAPPDATA%\IW4Iris\game`), which IW4x searches before
   the game's own files.

## Formats

| Format | PS3 (IW4Studio) | PC (IW4x) | IW4Iris on PC | State |
|---|---|---|---|---|
| Fastfile envelope | `IWffu100`, version `0x10D`, big-endian, image-stream language tables | `IWff0100` (signed), version `0x114` little-endian, allow-update byte, FILETIME, then the `IWffs100` authentication block | Not read by IW4Iris itself; PC fastfiles are read by OpenAssetTools' `Unlinker.exe` and built by IW4x's `zonebuilder.exe` | Header verified; tool integration planned |
| Fastfile byte order | big-endian | little-endian | — | Verified (headers) |
| Images (pixel data) | inside the fastfile or streamed from `imagefile*.pak`; GCM/RSX layouts | `images/<name>.iwi` in `main\*.iwd` (zip), found through the file system's search path | `core/src/iwi.cpp`: reads DXT1/3/5, RGBA, RGB, L, LA, A; writes DXT1, DXT5, RGBA | **Verified on all 19,433 images** (19,397 decodable; 35 wavelet + 1 format 23 recognised, not decoded) |
| IWI header | not used (PS3 keeps image headers in the fastfile) | 32 bytes: `IWi`, version 8 (base) / 9 (map packs), flags, format, w/h/depth, four quality-level file sizes | `iwi::ParseHeader` | Verified (all files) |
| Cube maps | — | six faces per mip level, smallest level first | read (face 1 shown), not written | Verified (78 cube maps) |
| Archive paths | — | `images/x.iwi`; `iw_dlc10_00.iwd` uses `images\x.iwi` (2,410 entries) | both accepted | Verified |
| Archive search order | — | `userraw\`, then IW4x's base folder `main\iw4x\x86` (archives, then loose files), then `main\*.iwd`, `main\`, and the `localized_*` archives last; within a folder later names first (`iw_dlc9_00` … `iw_dlc3_00`, `iw_dlc10_00`, `iw_23` … `iw_00`) | `textures::SearchOrder`, `texture_index::Build` | **Verified**: identical to the list IW4x's `path` command printed in the cinematic copy (2026-12-02) |
| Shaders | RSX Cg programs | D3D9 shader-model 2/3 bytecode | not edited | Out of scope for now |
| XModel / XAnim / materials / FX / weapons / menus / localize / rawfiles | in PS3 fastfiles (big-endian structures) | in PC fastfiles; loose overrides in `userraw\` for raw files (GSC, menus as text) | Director Mod GSC lives in `userraw\maps\mp\…` (verified in Phase A) | Others planned via OpenAssetTools / ZoneBuilder |
| Maps | IW4 PS3 D3DBSP via `MapConverter` | IW4x custom maps are PC zones in `usermaps\` | not built by IW4Iris | Planned (ZoneBuilder) |
| Sounds | PS3 sound banks (MP3 frames) | PC loaded sounds in fastfiles, streamed sounds as files | not edited | Planned |

## IWI in detail (PC, verified)

```
0   char[3]  "IWi"
3   u8       version: 8 (base game) or 9 (map packs)
4   u32      flags: 0x2 no mip levels, 0x10000 cube map, others kept as they are
8   u8       format: 1 RGBA (stored B G R A), 2 RGB (B G R), 3 LA, 4 L, 5 A,
             11 DXT1, 12 DXT3, 13 DXT5, 6-9 wavelet, 23 (one file)
10  u16 x3   width, height, depth
16  u32 x4   file size without the 0..3 largest mip levels ([0] = whole file),
             or the file size four times when the image has no quality levels
32  data     mip levels from the smallest to the largest; a cube map has its
             six faces one after another in every level
```

Counts on the installation: 17,505 images with quality levels and 1,892
without, both rules exact for every decodable image; 1,445 texture names in
more than one archive, 1,426 of them with different content (base game vs.
map packs).

## How a PC texture replacement reaches the game

```
main\iw_05.iwd : images/weapon_cheytac_new_col.iwi      (game, read only)
        │ Texture Studio reads, decodes, shows
        ▼
your picture (PNG/JPEG/BMP/TGA) ── scaled to the original size,
        │                           written in the original's format, flags, version
        ▼
%LOCALAPPDATA%\IW4Iris\game\userraw\images\weapon_cheytac_new_col.iwi
        │ IW4x registers userraw after main, so it is searched first
        ▼
the cinematic copy of IW4x loads it when the texture is next loaded
```

Only the cinematic environment's `userraw` is written. The user's normal
IW4x installation keeps loading its own files.
