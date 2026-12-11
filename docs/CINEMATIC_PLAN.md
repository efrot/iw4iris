# Cinematic plan: the ultimate cinematic and motion-tracking studio

The working plan for the "ultimate cinematic" track (branch
`claude/ultimate-cinematic`, started from `claude/studio-texture-studio`):
FartTool 1.3.0 parity (Part A), beyond it (Part B), no regressions. Every
item has the ID of the task brief; commits, docs and the FartTool
comparison use the same IDs.

States are the repository's own (FEATURE_MATRIX.md): Planned, Implemented,
Unit-tested, Windows-built, Runtime-tested, Runtime-verified, End-to-end
verified, Blocked, Not planned. Nothing here goes past Unit-tested /
Windows-built until Roman has run its in-game check (docs/TESTING.md).
"Exists" means the feature is already in IW4Iris; its state is the one in
FEATURE_MATRIX.md.

Rules that hold for every item (the brief, section 2): offline only, the
game folder is read-only, no game assets, no new engine addresses (only
bindings IW4x declares and uses at the pinned revision, listed in
COMPATIBILITY.md), clean-room for FartTool (docs/FARTTOOL_COMPARISON.md is
the only source), determinism (every timeline value a pure function of
cinematic time t; every random-looking effect seeded), backward-compatible
project format.

## Phases

| Phase | Content | State |
|---|---|---|
| 0 — Baseline and plan | baseline tests; this file; "Cinematic track" in MASTER_PLAN.md; "Plan item" column in the FartTool comparison | Done (2026-12-11) |
| 1 — Experiments | A0, with TESTING.md steps (§14) | Windows-built; waiting for Roman's runs |
| 2 — Editor and workflow | A1.4, A2.2–A2.4, A3.2, A4.3, A4.4, A6.1, A7.1 presets, B2.1, B2.2, B2.6, B3.1–B3.5, B5, B6.1, recipes, first-run tour | Planned |
| 3 — Post-processing pass | A6.2, A4.6, A6.3 overlays, B2.4, B2.5, B2.7 | Planned |
| 4 — Tracking and exports | B1, A7.5–A7.7, A5.2 snapping | Planned |
| 5 — Render passes | A7.3, alpha / EXR, A6.4, A4.7 depth DoF (after the A0 results) | Planned |
| 6 — Shutter and resolution | A7.4, A7.2 | Planned |
| 7 — Cameras and scene | A4.2 a/c/d, A4.7 pins, B2.3, A5.1 route 2, A5.3–A5.5 | Planned |
| 8 — Research-gated demo features | A3.3, A3.4, A4.2 b, A5.1 route 1, B4.1 | Planned |
| 9 — Optional integrations | A1.5 (consent), A1.2 / A1.3 (Roman's decision), A7.1 game sound | Planned |
| 10 — Polish | tour, samples, README guide, accessibility, performance, docs | Planned |

## Baseline (2026-12-11)

* Windows 11, MSVC (Visual Studio 2022 Build Tools): `tools/build.ps1`
  builds the IW4x client DLL with IW4Iris, the launcher and the tests, and
  runs them: the C++ suite (ctest), the Blender add-on tests, the GSC tests
  and the After Effects export tests. All pass (counts in
  DEVELOPMENT_STATUS.md's hand-off).
* `tools/run-tests.sh` is the Linux path (GCC, `-Werror`, ASan / UBSan in
  CI). It is not run on this machine; the Linux CI job runs it.
* The MinGW cross toolchain (`tools/cross/build-all.sh`) is not installed
  on this machine; the Windows (MSVC) build here and in CI is the build of
  record.

## Part A: FartTool parity

### A0. Experiments panel

| ID | Approach | Research / dependencies | State |
|---|---|---|---|
| A0 | Help → Diagnostics → Experiments. One button per experiment; each changes only the cinematic copy's live state (dvars through `Engine::Override*`, restored with `Engine::Restore`), captures its evidence (back-buffer frames as PNG through the capture's own read-back, dvar existence / domains / values, timings, log lines) into `iw4iris/experiments/<time>-<id>/`, writes `result.json` (after every step, so a crash shows how far it got), and the support bundle includes the latest results (not the pictures). Built (2026-12-11): settings inventory (the game's own `dvarlist`, captured the way IW4x's RCon does, every dvar described), depth (the renderer's FLOATZ code image, read back at present time, as `depth.png` and raw `depth.f32`), clear colour / green background, draw switches, HUD parts (candidate names; the game says which exist), hide one player (EF_NODRAW on the cgame entity), lights (the map's primary lights, as IW4x's `r_drawLights` reads them), projectiles (snapshot entity types and missile paths over 5 s of playback), render size, ReShade (files, loaded modules, a picture to compare). Bone positions: **Blocked** (see below). Core logic in `iris/experiments` (unit-tested); runner `IrisExperiments.cpp`; UI Help → Experiments and Ctrl+K | needs Roman to run them (docs/TESTING.md §14); results go to docs/BACKLOG.md and decide A7.3, A6.3, A4.7, A6.4, A3.3, A5.4, A4.2 c | Windows-built |

### A1. Setting up

| ID | Approach | Research / dependencies | State |
|---|---|---|---|
| A1.1 | Keep the separate cinematic copy (game folder never changed). First start in at most 3 clicks with progress and the sentence "Your normal MW2 stays untouched."; README explains why this is safer than a proxy `d3d9.dll` | launcher | Exists (End-to-end verified); wording / click count: Planned |
| A1.2 | docs/PLATFORM_64BIT.md: does a 64-bit IW4x client exist, what would change (core is game-independent; every binding and the offline guard would change); launcher detects the variant and says what is supported | Roman's decision | Planned |
| A1.3 | Find out what "IW4M" is (project, licence, offline use); write it up | Roman's decision | Planned |
| A1.4 | "What's new" panel once after an update, from the release's CHANGELOG section; update status in Help | updater exists | Planned |
| A1.5 | ReShade optional: detect it in the cinematic copy; guided install only after consent (reshade.me, version and checksum shown); keys for techniques / uniforms through its add-on API; capture order from A0 | A0 (ReShade order); licence of any header | Planned (Phase 9) |

### A2. Working in the editor

| ID | Approach | Research / dependencies | State |
|---|---|---|---|
| A2.1 | Step bar stays; each step's panel lists its tools; step and layout remembered per project | — | Exists (step bar: New); per-project memory: Planned |
| A2.2 | Every new action in the palette with synonyms; "recent actions"; shortcuts window reads the keymap | A2.3 | Exists (palette, shortcuts window); the ? window and the palette now read the keymap, palette has *Controls* (2026-12-11); every new action with synonyms, "recent actions": Planned |
| A2.3 | Stable action IDs; keymap JSON in user settings; Settings → Controls (search, press-to-bind, conflicts with swap / replace, reset, import / export); presets IW4Iris / Blender-like / AE-Premiere-like; free-camera controls; gamepad if IW4x's own support can be used. Keymap logic in core (`iris/keymap`), unit-tested | IW4x gamepad declarations | Planned |
| A2.4 | Font (Rubik or a system font, size), rounding, density, themes (dark, darker, light, high contrast), start-screen wallpaper (dim, blur), named layouts; live preview; themes as JSON | — | Partly (UI scale, accent) |

### A3. Demos

| ID | Approach | Research / dependencies | State |
|---|---|---|---|
| A3.1 | Thumbnails cached at first open; players / kills / map / length from the index (the map is now read from the gamestate, `iris::ReadDemoMapName`); "open as a new angle"; background index of a folder | — | Exists (Demos panel: Runtime-tested); additions: Planned |
| A3.2 | Moments: pre- / post-roll per moment (defaults 3 s / 2 s in Settings), "Make clip" (in/out + cut + optional recipe), "Queue all filtered", favourite / rating, filters (player, weapon, type) | B2.1 | Clip margins (settings, per moment), stars / ratings in the project, filters (kind, player, favourites, rating), Make clip, Make cinematic on kills, queue one / all filtered: core Unit-tested, panel Windows-built (2026-12-11; TESTING §16). Weapon filter: Planned (kills carry weapon numbers; a name lookup through a binding IW4x declares and uses is not researched yet). The "optional recipe" waits for recipes (B3) |
| A3.3 | Hide per player (keyable, "everyone except", name tags, world weapon) from A0; appearance (body, head, stowed weapon, death animation) only if declared structures allow it; check whether MW2 has face paint at all | A0 hiding; declared client info / entity state / DObj | Planned (research) |
| A3.4 | Film sets: loadouts already through the Director (make it easier); demos depend on A3.3 | A3.3 | Film sets: Exists; demos: Planned (research) |

### A4. Cameras

| ID | Approach | Research / dependencies | State |
|---|---|---|---|
| A4.1 | Free, dolly, orbit exist; write the orbit camera's in-game check | — | Exists |
| A4.2 a | Bone camera in film sets from the Director Mod's tag reports (`IW4IrisReportTag`): actor + bone list; Bone / Steady (smoothed rotation, horizon lock) / Turn (lag); offset gizmo; smoothing; server-frame samples interpolated to render frames deterministically | Director tag reports | Planned (Phase 7) |
| A4.2 b | Bone camera in demos: DObj bone positions of client entities through declared bindings only | A0 bones | Blocked until A0 shows a declared way |
| A4.2 c | Projectile follow from entity origins in snapshots (already bound): follow / chase / look-at, offset, smoothing; throwing-knife cam | A0 projectiles | Planned (Phase 7) |
| A4.2 d | Weapon-mounted camera: film sets from tag reports; demos only with A4.2 b | A4.2 a / b | Planned |
| A4.3 | Shake presets (walk, run, breathe, explosion hit, vehicle, earthquake, drone), amplitude / frequency per axis, keyable intensity, shake on events (kill, beat, marker); deterministic (seeded from t) | handheld shake exists | Presets, per-axis amounts, keyable intensity (track `camera.<id>.shake`), hits on markers of chosen kinds (kills and beats arrive as markers): core Unit-tested, editor Windows-built (2026-12-11; docs/TESTING.md §15) |
| A4.4 | Ease library (in/out strength, overshoot, bounce, spring, favourites), copy / paste ease, speed / value graph switch, velocity on the curve, numeric entry | graph editor exists | Shapes overshoot / bounce / spring with amount, 12 presets, favourites, copy / paste ease: core Unit-tested, editor Windows-built (2026-12-11; camera keys); speed / value graph switch, velocity on the curve, numeric entry, shape control for graph-editor keys: Planned |
| A4.5 | Focal length / FOV with real sensors and anamorphic; in-game check | — | Exists (Unit-tested) |
| A4.6 | Lens effects in the post pass: fisheye (equidistant, stereographic) and barrel / pincushion by overscan + remap (edge quality shown), chromatic aberration, vignette, dirt (procedural or user texture), procedural flares tracked to a point / tracker / sun / player, fading off-frame (depth occlusion after A7.3) | A6.2 | Planned (Phase 3) |
| A4.7 | Focus pins (player, actor, bone, tracker, world point), focus distance per frame, rack focus with ease, focus plane and peaking in the viewport; engine DoF dvar limits documented; depth-based DoF in post after A7.3 | A6.2, A7.3 | Partly (DoF from the lens) |

### A5. Scene

| ID | Approach | Research / dependencies | State |
|---|---|---|---|
| A5.1 | Route 2 (build): "Add actors to this demo shot": record the demo shot, open a film set on the same map with the same camera at the same cinematic time, render the actors only (green screen / alpha from A7.3), combine in IW4Iris or as an AE / Blender comp. Crowds: duplicated actors with seeded variation. Route 1 (native actors in demos) only if declared bindings allow it | A7.3; A0 | Film sets: Exists (Runtime-tested); route 2: Planned (Phase 7); route 1: Planned (research) |
| A5.2 | Snap options: surface normal, grid, other objects; in-game check | placing by aiming exists | Exists (New); snapping: Planned (Phase 4) |
| A5.3 | FX browser with preview in the film set; map ambient effects (hide / show / re-trigger, as far as GSC reaches); effects keyed on the timeline and on beats | Director Mod | Exists (props / effects spawn); additions: Planned |
| A5.4 | Practical lights as far as the engine allows (FX that carry lights, dvars); the UI says what cannot change | A0 lights | Blocked (sun only) until A0 |
| A5.5 | Killstreaks in film sets (models from the MP assets, effects, sounds; ready-made sequences); killstreak moments in demos | Director Mod | Planned |

### A6. Look

| ID | Approach | Research / dependencies | State |
|---|---|---|---|
| A6.1 | A/B split wipe, look library with thumbnails from the current frame, looks as JSON, keyable transitions between looks | A6.2 for the wipe | Exists (film tweaks, presets, keyable look); additions: Planned |
| A6.2 | D3D9 post pass on the render thread after the scene, before the capture read and the editor UI (preview = render, UI never graded): grading, curves, `.cube` LUTs (parser in core, unit-tested), grain (seeded), vignette, sharpen, bloom, CA, distortion, dirt, flares, letterbox; keyable; "flat" output; ps_3_0; cost per effect in Diagnostics | shader build choice (BUILD.md) | Planned (Phase 3) |
| A6.3 | HUD switches per part (2D, crosshair, hit markers, killfeed, score, compass, ammo, name tags, blood, flash, chat, centre messages, killstreak HUD, gun), keyable; disabled with a reason where nothing controls a part; IW4Iris overlays (killfeed B2.5, text, logo) | A0 HUD | Partly (HUD, gun, crosshair) |
| A6.4 | Sky mask from depth or a sky test; HDRI (equirectangular, rotation, exposure, projected with the real camera), gradient sky, depth haze, "match lighting"; a few CC0 skies bundled after Roman's decision | A7.3 / A0; bundling = Roman's decision | Planned (Phase 5) |

### A7. Recording and export

| ID | Approach | Research / dependencies | State |
|---|---|---|---|
| A7.1 | Destination presets (YouTube 4K / 1440p / 1080p60, vertical 1080×1920, ProRes 422 HQ master, FFV1 archive, compositing EXR / 16-bit PNG + passes + tracks); alpha output with a matte pass; EXR through tinyexr; game sound research (at least a 1× reference recording). **Built-in MP4** (2026-12-11): H.264 through Windows' Media Foundation, no FFmpeg needed | tinyexr licence (BSD-3) | Exists (formats Implemented); built-in MP4: Windows-built; destination presets (format, rate, quality, size advice): core Unit-tested, panel Windows-built (2026-12-11; TESTING §17); alpha, EXR, 16-bit, game sound: Planned |
| A7.2 | Larger back buffer in windowed mode, custom mode dvars, supersampling + downscale; otherwise keep the honest refusal with the research note | A0 render size | Blocked until A0 |
| A7.3 | Multi-pass rendering by re-rendering the range per pass (deterministic clock): depth (range, curve, fixed / per shot, 16-bit PNG / EXR), normals (reconstructed from depth if needed, labelled), green screen (no spill, key picker, alpha), solo actors, ID mattes, clean plate, FX-only; pass viewer | A0 (r_floatz, r_clear, r_skipPvs, draw switches) | Blocked until A0 (beauty only) |
| A7.4 | Motion blur from N sub-frames (4–64) across the shutter angle, accumulated in float, box / gaussian; the clock's millisecond steps limit samples (documented per frame rate); frame blending from a high-fps render | clock | Planned (Phase 6) |
| A7.5 | After Effects camera and nulls; improved in B1 | — | Exists (New) |
| A7.6 | Blender: film-set actors as animated empties per bone (tag reports), props as named placeholders, motion-graphics geometry as meshes | add-on 0.2 | Exists (camera, empties); additions: Planned |
| A7.7 | Unreal editor Python script: CineCameraActor in a Level Sequence (transform, focal length, focus, aperture, filmback, frame rate), trackers as actors; conversion documented (IW4 Z-up right-handed inches → Unreal Z-up left-handed cm); pure logic tested in Python | — | Planned (Phase 4) |

## Part B: beyond FartTool

| ID | Approach | Research / dependencies | State |
|---|---|---|---|
| B1.1 | Pixel-exact contract (≤ 0.1 px): aspect, letterbox, `cg_fov` ↔ true FOV, widescreen rule, pixel centres; core tests projecting random points through engine maths and every exporter (AE, Blender, Unreal, glTF, Nuke) | — | Planned (Phase 4) |
| B1.2 | Trackers: point (null), plane (normal, size; 3D plane + corner pin), attached (eye, feet, bone, actor, prop, projectile); named, coloured, drawn, keyable visibility; 3D null + 2D track with on-screen / occluded flags | placing rules exist; A7.3 for occlusion | Planned |
| B1.3 | Track check overlay over the live image using the export maths; optional test-pattern frame | B1.1 | Planned |
| B1.4 | Exports: AE JSX (comp, cameras per shot or switching, nulls, planes as solids, zoom, DoF, markers), AE keyframe clipboard text, Blender, Unreal, glTF 2.0, Nuke / Fusion `.chan`, CSV / JSON | — | Partly (AE, Blender, CSV) |
| B1.5 | Every export in output-frame time, tested with speed ramps and cuts | — | Planned |
| B1.6 | ST-map (or parameters) when distortion / fisheye is used | A4.6 | Planned |
| B1.7 | Overscan margin for render and export | — | Planned |
| B1.8 | Compositing package: footage, passes, tracks, AE and Blender project files, README.txt, one naming convention | — | Planned |
| B1.9 | Camera import back from Blender / AE / Unreal (extends the campath import) | campath import exists | Planned |
| B2.1 | Trickshot finder: spins (yaw, 360s), airborne, no-scope / quick-scope, distance, weapon class, last kill, collaterals / multi-kills, knife kills; each signal documented as measured or not available; badges, filters, sort by score | trickshot candidates exist | Partly |
| B2.2 | Clip bin across a folder of demos (background index, moments, tags, ratings); batch render with one preset and recipe | A3.1 | Planned |
| B2.3 | Recipes: trickshot replay, bullet cam, spin cam, knife cam, final killcam; editable, one undo step | recipe framework (Phase 2) | Planned |
| B2.4 | 9:16 reframing that keeps the subject in frame (2D track); safe-area guides | B1.2, A6.2 | Planned |
| B2.5 | Custom killfeed overlay (team colours, clan tags); rename / hide real names in the output | A6.2 | Planned |
| B2.6 | Auto-cut moments to beats, snap in/out to beats, speed ramps on drops | BeatSync exists | Partly (beat actions) |
| B2.7 | Logo watermark, intro / outro templates on the motion-graphics templates | A6.2 | Planned |
| B3.1 | Live camera takes: fly while the demo plays, record keys with smoothing and key reduction, several takes | — | Planned |
| B3.2 | Look-at / aim constraints, follow with damping, auto-framing (thirds) | orbit / follow exist | Partly |
| B3.3 | Path in the viewport: handles, frame ticks, speed colouring, onion-skin frustums, direct editing | path overlay exists | Partly |
| B3.4 | Several cameras, cuts, transitions (cut, whip-pan, dip), settings per shot | cuts exist | Partly |
| B3.5 | Speed-ramp presets (ease into slow motion, ramp on a beat), frame-accurate | TimeRemap exists | Partly |
| B3.6 | Smooth POV: stabilised first-person view as a camera mode | players' eyes exist | Planned |
| B4.1 | Snapshot-checkpoint rewinding with declared bindings only | client-state reset research | Planned (research) |
| B4.2 | Speeds down to 0.01×, frame stepping, exact seeking, deterministic; in-game checks | — | Exists (Experimental / Runtime-tested) |
| B5.1 | Collect project: zip of the project, demos, music and the user's own files (never game assets) | — | Planned |
| B5.2 | Presets browser (camera presets, looks, recipes, keymaps, themes), import / export | — | Planned |
| B5.3 | Render queue across projects, angles and passes; resume after a crash; log per job; notification | queue exists | Partly |
| B5.4 | "Save version" snapshots | — | Planned |
| B6.1 | Frame check after every render (count, duplicates, drops, durations), short report | — | Planned |
| B6.2 | Measure each feature's cost; Roman's measurements in PERFORMANCE_REPORT.md | — | Continuous |
| B6.3 | Experiments and every subsystem's state in the support bundle (redacted) | A0 | Partly (bundle exists) |

## Decisions made here (with the reason)

* **2026-12-11 — Built-in MP4 writer uses Windows' software H.264
  encoder only** (Media Foundation sink writer, NV12 input converted in
  core with BT.709 limited range, bitrate from the CRF setting). Reason:
  the same file on every PC (hardware encoders differ by vendor and
  driver), no download, no FFmpeg needed for the most common format.
  FFmpeg stays available (x264 preset, 4:4:4, music inside the file).
* **2026-12-11 — A demo of another map is started from the main menu.**
  The engine's `demo` command keeps the loaded map while a demo plays
  (only the cgame restarts), which crashed the game when the new demo was
  on another map. IW4Iris reads the demo's map from its gamestate; same
  map: restart in place (fast, used by backward seeks and angles);
  another map: disconnect, wait for the menu, then start. No new
  addresses (the decision uses `sv_running`, `DB_IsZoneLoaded`,
  `FastFiles::Ready`, `FS_FCloseFile`, all declared and used by IW4x).
* **2026-12-11 — Experiments live in Help → Diagnostics → Experiments**,
  as the brief says, and reuse the capture's back-buffer read for their
  pictures, so an experiment's picture is exactly what a recording would
  contain.

## Research notes

* **Bones in demos (A4.2 b, A4.2 d, B1.2 attached trackers).** IW4x
  declares `Com_GetClientDObj` and `DObjGetBoneIndex` (Game/Functions)
  but uses neither, and `DObjGetBoneIndex`'s parameters are unnamed
  (`int a1, int a2, unsigned char* a3`). The rule is "bindings IW4x itself
  declares **and uses**", so demo bones stay Blocked. Film sets do not need
  them: the Director Mod reports tags (`IW4IrisReportTag`). Decision for
  Roman: allow these two declared-but-unused bindings (with an in-game
  check of their signatures), or keep bones to film sets.
* **Depth (A7.3, A4.7, A6.4).** The renderer's code images include
  `TEXTURE_SRC_CODE_FLOATZ`; IW4x's `r_listSamplers` reads that table
  from the source state IW4Iris already uses. Whether the image still holds
  the finished frame's depth at present time, in which format, is what the
  depth experiment answers.
* **Hiding a player (A3.3).** `EF_NODRAW` is declared by IW4x and set on
  the cgame entity's previous and next state; whether the cgame skips such
  an entity (and its name, shadow, weapon) is what the experiment answers.

## Decisions needed (Roman)

See DEVELOPMENT_STATUS.md, "Decisions needed". From this plan: A1.2
(64-bit IW4x), A1.3 (IW4M), A1.5 (ReShade download), A6.4 (bundling CC0
skies), the two declared-but-unused bone bindings (research notes above),
and any item that turns out to need a new engine address.
