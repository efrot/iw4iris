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
| 2026-12-02 | Texture index on the real archives | 17,784 textures in 42 archives, 110 ms |
| pending | Texture Studio page on screen; a replaced Intervention skin in the Director's Sniper showcase; `fs_debug 1` to confirm the archive order and that `userraw\images` wins | waits for the PC to be free (the user was playing) |
