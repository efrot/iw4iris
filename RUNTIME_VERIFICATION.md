# Runtime verification

In-game and on-Windows runs of IW4Iris, what was checked and what was seen.
Nothing is listed here that was not actually run. Machine: Windows 11,
Steam MW2 with IW4x (the cinematic copy is `%LOCALAPPDATA%\IW4Iris\game`;
the user's normal installation is never used for these runs).

## Before Studio 2.0 (0.5.1 – 0.6.1)

The evidence for these runs is in `docs/BACKLOG.md` (Evidence column) and
`CHANGELOG.md`:

| Finding | What was run | Seen |
|---|---|---|
| F-48 | film set on mp_highrise, afterwards Afghan and Terminal | loads past the loading screen (was stuck on every map) |
| F-50 | *Reload set* after adding a rifle | the set reloads and the actor holds the new weapon |
| F-51, F-56 | film set after a demo from a modded server | standard game files restored, set loads |
| F-52 | Sniper showcase on Afghan | the actor wears the desert ghillie, not the arctic one |
| F-53, F-54, F-49 | scene wizard with docked panels; start screen; demo list | template built; editor at start; demo list readable |
| F-55 | launcher 0.6.0 started with 0.6.1 published | updated itself, restarted, files checked |

## Studio 2.0

| Date | What | Result |
|---|---|---|
| 2026-12-02 | IW4Studio build and tests on this machine (`docs/IW4STUDIO_ANALYSIS.md`) | 22/22 projects built; 128/145 tests passed (16 need the author's PS3 files, 1 upstream defect) |
| 2026-12-02 | IWI reader on every image of the installation (script check) and 351 sampled textures (`iw4iris_tests`) | every decodable image matches the layout rules; samples decode and re-encode |
| 2026-12-02 | Decoded textures looked at as PNG | Highrise loading screen (golden sky, red star, blue lights: channel order right), Ghost menu picture, Intervention skin, a sky cube face (cube layout right) |
| 2026-12-02 | Texture index on the real archives | 17,784 textures in 42 archives, 110 ms (main only; see below) |
| 2026-12-02 | Texture Studio page on screen: 17,784 textures, *cheytac* search, preview of `weapon_cheytac_new_col` (1024 x 1024 DXT5 from `main\iw_07.iwd`), Replaced filter, pixel tooltip | as designed |
| 2026-12-02 | Replace with a test pattern (1500 x 900 PNG): preview "Scaled to 1024 x 1024", written as DXT5, 1.3 MB; **Install** | file written (1,398,160 bytes, the original's size) and listed; **the launcher closed**: the preview's Direct3D texture was released while the frame still drew it. Fixed (textures released one frame later); Install and re-install then ran without a problem |
| 2026-12-02 | Cinematic copy, *Create a cinematic on a map*: Afghan, Sniper showcase, *Reload set* | **the Intervention carries the test pattern**: the replacement in the environment's `userraw\images` is loaded by IW4x |
| 2026-12-02 | Console `path` in the cinematic copy | search order `userraw`, `main\iw4x\x86\*.iwd` (later names first), `main\iw4x\x86`, `main\*.iwd`, `main`, ..., `localized_*` last. The index did not know `main\iw4x\x86` yet and put localized archives first; both fixed (18,929 textures, 129 ms) |
| 2026-12-02 | Second film set (Quarry, Sniper showcase) right after a restart of the cinematic copy | **failed**: "Could not find label 'main' in script 'maps/mp/gametypes/dm'", 51 menus not loaded: reads from `main\iw4x\x86\iw4x_00.iwd` failed after the server start. The same set on Afghan worked minutes before; the user's Highrise set on 2026-12-05 worked; IW4x's own updater rewrites that archive (last on 2026-12-04). Not reproduced yet (docs/BACKLOG.md F-58) |
| pending | Restore original, Discard, Export PNG, Edit in my picture editor, re-apply after a repair, Quarry again | needs the PC |

## Ultimate cinematic track (branch `claude/ultimate-cinematic`)

| Date | What | Result |
|---|---|---|
| 2026-12-10 | Black-and-white demos after another session (patch 0003), Favela demo with the build of that day | colour from the first frame (seen on screen) |
| 2026-12-10 | Intervention skin after removing the Texture Studio test replacement from the environment | default (desert) skin in the Favela demo (seen on screen) |
| pending | Demo switching across maps, no handle per backward seek, timeline refit (docs/TESTING.md §5.5–5.9) | built and installed in the environment; not checked in the game |
| pending | MP4 without FFmpeg (§7a) | Windows-built; not recorded in the game |
| pending | Experiments A0 (§14) | Windows-built; not run in the game |
