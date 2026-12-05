# Functional inventory

What IW4Iris can do today, area by area, with the strongest verification
each area has reached. Row-level detail and evidence: `FEATURE_MATRIX.md`
(cinematic tools), `docs/IW4STUDIO_FEATURE_PARITY.md` (asset studios),
`docs/BACKLOG.md` (in-game evidence). Updated 2026-12-02.

| Area | What it does | Strongest state | Not yet |
|---|---|---|---|
| Launcher: install and update | finds IW4x, builds the isolated offline copy, repairs, uninstalls, installs the Director Mod, updates itself from GitHub releases with SHA-256 checks and rollback | End-to-end verified (auto-update 0.6.0 → 0.6.1); setup and *Install & Launch* runtime-tested | setup rollback after a mid-way failure has not been forced on Windows |
| Launcher: Diagnostics | capability table, redacted support report | Windows-built, used during testing | |
| **Launcher: Texture Studio** | browse 18,929 game textures, preview (channels, zoom, pixel values), export PNG, replace with a picture or by editing in a picture editor, install into the cinematic copy, restore | Unit-tested (codec, rules, index on the real installation) | first look at the page on screen; the replaced texture in a film set |
| Offline guard | blocks every non-loopback packet, Winsock and HTTP call of the cinematic copy | Runtime-tested | |
| In-game editor | F1 overlay, docking, start screen, command palette, workspaces | Runtime-tested | |
| Free camera, dolly cameras, keyframes | flying, keys, interpolation, lens, shake | Unit-tested maths; editor runtime-tested | full camera acceptance run (`docs/TESTING.md` §4) |
| Demos | browser, playback, speed, seeking (replay from start), players, moments, multi-demo angles | Runtime-tested (browser, playback, seeking) | pause precision, two-demo angle run |
| Director (film sets) | maps as offline sets, scene wizard and templates, actors with weapons dressed for the map, props, effects, reload set | Runtime-tested (start, templates, showcase actor, reload) | paths, visibility, effects in a full scene |
| Timeline, BeatSync | tracks, markers, speed ramps, music row, beat detection | Unit-tested | music heard in the game |
| Recording | image sequences, FFmpeg formats, deterministic clock, render queue | Unit-tested validation; capture implemented | a recorded clip checked frame by frame; render passes other than beauty (Blocked); custom render sizes (refused, see `STUB_AUDIT.md`) |
| Motion graphics | text, logos, shapes, 3-D extrusion, tracking to world points | Geometry unit-tested | occlusion depth in the game |
| Exporters | Blender, After Effects, CSV | Unit-tested | run inside Blender / AE |
| Projects | `.iw4iris` format, migrations, autosave, undo | Unit-tested | |
