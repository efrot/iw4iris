# IW4Studio feature parity (PC)

Every capability of IW4Studio (PS3, revision `33ce9134`), what its PC
counterpart in IW4Iris is, and how far that counterpart is verified.
IW4Iris' own cinematic features (cameras, demos, Director, timeline,
recording, motion graphics) are listed in `FEATURE_MATRIX.md`; they are not
IW4Studio features and are not repeated here.

States, strongest first:

* **End-to-end verified** — the whole workflow run in IW4x and the result seen.
* **Runtime-verified** — run in IW4x, result checked, not the whole workflow.
* **Unit-tested** — automated tests, including tests on real PC game files run locally.
* **Implemented** — built, not yet tested beyond compiling.
* **Planned** — designed (see `docs/INTEGRATION_ARCHITECTURE.md`), not implemented.
* **Blocked** — needs format or engine knowledge that is not available yet.
* **Not applicable** — PS3-specific; PC does not need it.

Last updated 2026-12-02.

## Workbench

| IW4Studio (PS3) | IW4Iris (PC) | State | Notes |
|---|---|---|---|
| Open a fastfile (`IWffu100`) | PC fastfiles (`IWff0100`) through OpenAssetTools' unlinker | Planned | IW4Studio cannot read PC fastfiles at all (`DbHeaderReader.cs:15`) |
| Asset list of a fastfile | asset list from the unlinker's output | Planned | |
| Fastfile dependency graph | same, from PC zone contents | Planned | |
| "With dependencies": linked zones and streamed images | texture search over IW4x's own `main\iw4x\x86` archives and loose images and every `main\*.iwd`, in the engine's search order | Runtime-verified | 18,929 textures, 129 ms; the order is the one IW4x's `path` command printed in the game |
| Asset search | search words + quick filters (Textures page) | Implemented | `textures::Matches`, `InGroup` unit-tested |
| Apply changes → Save As (transactional) | Install into the environment (written beside, then moved over) | Implemented | game files are never written |
| Undo applied changes | Restore original | Implemented | removes only files IW4Iris made |
| Asset-reference inspector | — | Planned | |
| Companion-file warnings | unreadable archives listed on the Textures page | Implemented | |

## Image

| IW4Studio (PS3) | IW4Iris (PC) | State | Notes |
|---|---|---|---|
| Show an image | Texture Studio preview (colour, colour only, alpha, R, G, B; fit / 100–400 %; pixel values) | Runtime-verified | used on screen 2026-12-02 (Intervention skin, test pattern, pixel values) |
| Decode DXT1 / DXT3 / DXT5 | `iwi::Decode` | Unit-tested | real installation: all 19,397 decodable images parse; 351 sampled across every format/flag class decode and re-encode |
| Decode uncompressed (RGBA, RGB, L, LA, A) | `iwi::Decode` | Unit-tested | channel order checked visually on `loadscreen_mp_highrise` |
| Cube maps | read (face 1 shown) | Unit-tested | 78 on the installation; layout checked visually (`chechnya_ft`) |
| Wavelet images (formats 6–9) and format 23 | recognised, not decoded | Blocked | 36 files; format undocumented |
| Export PNG | Export PNG … (save dialog) | Implemented | PNG writer unit-tested |
| Replace image (PNG import, preview, apply) | Replace with a picture … / drop a picture; preview shows the encoded result | Unit-tested | scaling, format choice, flags, quality levels; a replacement of a real texture has the original's exact size and size fields |
| — | Edit in my picture editor (opens Paint or the PNG editor, watches saves) | Implemented | IW4Iris addition |
| Write the image into the fastfile | `userraw\images\<name>.iwi` in the environment | Implemented | DXT1 / DXT5 / RGBA encoder unit-tested (2048² DXT1 in 0.23 s) |
| Streamed images (`imagefile*.pak`) | — | Not applicable | PC streams from `.iwd` |
| Image appears in game | film set with the texture's model | End-to-end verified | 2026-12-02: a test pattern installed for `weapon_cheytac_new_col` showed on the Intervention in the Afghan Sniper showcase |

## Text assets

| IW4Studio (PS3) | IW4Iris (PC) | State | Notes |
|---|---|---|---|
| Localize table editor | localized strings for the cinematic copy | Planned | |
| RawFile / GSC editor | GSC in `userraw\` | Planned (editor) | IW4x loads GSC from `userraw` — runtime-verified with the Director Mod |
| GSC compiler / checker (`IW4.Gsc`) | — | Planned | |
| StringTable editor | — | Planned | |
| StructuredData editor | — | Planned | |
| Leaderboard editor | — | Not applicable | online feature |

## Menus

| IW4Studio (PS3) | IW4Iris (PC) | State | Notes |
|---|---|---|---|
| Menu canvas, item outline, properties | — | Planned | |
| Menu "Play" preview | — | Planned | needs a menu renderer |
| Font editor | — | Planned | |

## Models, animation, effects

| IW4Studio (PS3) | IW4Iris (PC) | State | Notes |
|---|---|---|---|
| XModel preview, LOD switch | model preview from unlinker exports | Planned | the Director already spawns models by name in the game (runtime-verified) |
| XModelSurfs | — | Planned | |
| XAnim inspection | — | Planned | the Director plays animations by name (runtime-verified) |
| FX editor (layers, replay) | — | Planned | effects are placed and played by the Director in film sets |
| ImpactFx, Tracer | — | Planned | |
| Material editor | — | Planned | |
| Material technique sets | — | Planned | |
| Shader editor | — | Not applicable for now | PC shaders are D3D9 bytecode; editing them is out of scope |
| Character editor | Director character templates (body, head, environment per map) | Runtime-verified (cinematic scope) | different purpose: cinematic casting, not asset editing |
| Weapon editor (camo preview, aim settings) | weapon showcase in the Director; texture replacement for skins | Planned (properties) | skins via Texture Studio |
| Vehicle editor | — | Planned | |
| PhysPreset, PhysCollmap | — | Planned | |
| LightDef | — | Planned | |
| Sound, LoadedSound, SndCurve | — | Planned | |

## Maps and tools

| IW4Studio (PS3) | IW4Iris (PC) | State | Notes |
|---|---|---|---|
| IW4 Radiant (level editor) | — | Planned (long term) | |
| D3DBSP / AddonMapEnts editors | — | Planned | |
| Linker (build fastfiles) | IW4x ZoneBuilder | Planned | `zonebuilder.exe` present in the game folder |
| Unlinker (dump fastfiles) | OpenAssetTools `Unlinker.exe` | Planned | present in the game folder (v0.1.1-2379-g7f378834) |
| MapConverter (IW3 → IW4 PS3, IW4 PS3 → Xbox 360) | — | Not applicable | PC custom maps are built with ZoneBuilder |
| ShaderConvert (D3D9 → PS3 RSX) | — | Not applicable | PC runs D3D9 shaders natively |
| AI training tools | — | Not applicable | not a cinematic need |
| OpenGL / WebGPU / Metal renderers | the game's own D3D9 renderer (in game), D3D9 previews (launcher) | Not applicable | |

## Summary

| State | Rows |
|---|---|
| Unit-tested | 5 |
| Implemented | 8 |
| Runtime-verified (cinematic scope) | 1 |
| Planned | 29 |
| Blocked | 1 |
| Not applicable | 7 |

The image slice is the first one being taken to end-to-end verification; the
other areas follow the order in `docs/INTEGRATION_ARCHITECTURE.md`.
