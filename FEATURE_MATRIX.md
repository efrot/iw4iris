# Feature matrix

Status labels (the same verification states as [docs/BACKLOG.md](docs/BACKLOG.md)):

* **End-to-end verified** — the whole user workflow run for real and its result checked.
* **Runtime-tested** — run in IW4x (Windows 11, Steam MW2 with IW4x, on the development machine or by a user) with the result recorded in docs/BACKLOG.md.
* **Unit-tested** — game-independent logic covered by the automated tests (Linux CI job).
* **Windows-built** — compiled into the cinematic client by the Windows (MSVC) CI job and the MinGW cross build, **not yet run in the game**.
* **Implemented** — compiled into the cinematic client (MinGW cross build), **not yet run in the game**.
* **Experimental** — implemented, but depends on engine behaviour that is still unconfirmed.
* **Planned** — designed, not implemented; the project format already stores it where noted.
* **Blocked** — needs engine research or bindings that are not available yet.

Since 0.5.1 parts of IW4Iris are tested in the game; those rows say so,
with the evidence in docs/BACKLOG.md. Every other row has not been run in
the game yet, whatever its state.

## Core (game independent)

| Feature | Status | Notes |
| --- | --- | --- |
| Engine-convention angles / axes, quaternions, slerp, squad | Unit-tested | tested against id Tech 3 `AngleVectors` |
| Keyframe curves: hold, linear, smooth (auto-clamped), Bézier handles, eases | Unit-tested | |
| Camera paths: linear, smooth, centripetal Catmull-Rom, Bézier tangents, hold | Unit-tested | |
| Quaternion and Euler (multi-turn) rotation | Unit-tested | |
| Constant-speed traversal, reverse, retime, shift, smooth | Unit-tested | |
| Lens: focal length ↔ FOV, sensors, anamorphic, `cg_fov` conversion, thin-lens DoF | Unit-tested | |
| Rational frame rates, timecode, frame ranges | Unit-tested | 23.976 / 29.97 / 59.94 exact |
| Speed ramps, slow motion (time remap) | Unit-tested | |
| Camera cuts, markers, loop / in / out | Unit-tested | |
| `.iw4iris` project format, migrations, atomic save, relative paths, autosave paths | Unit-tested | |
| Undo / redo with merged steps | Unit-tested | |
| IWXMVM / T6Iris campath import | Unit-tested | |
| Recording validation, FFmpeg arguments, command-line quoting, disk estimate | Unit-tested | |
| Exact per-frame clock steps | Unit-tested | |
| Blender / After Effects / CSV exporters | Unit-tested | Blender add-on tested against the exporter's output; AE script not run in AE |
| Demo metadata, record scanning | Unit-tested | against IW4x's own Huffman coder and record layout; not against real demos |
| Shot presets (12) | Unit-tested | keys stay editable |
| Scene model: actors, clips, props, effects, graphics, evaluation at time t | Unit-tested | |
| Directions (wait, walk / run to, turn, face actor / camera, play animation, crouch, aim, enter, exit, follow) compiled to tracks | Unit-tested | deterministic, warnings for missing targets |
| Asset library: readable names and categories from engine asset names, body-head pairing, search | Unit-tested | against representative names; real lists come from the game |
| Shot generator (17 framed shot types from a subject) | Unit-tested | the subject lands in the frame centre at the lens' distance |
| Scene and title templates | Unit-tested | build ordinary editable content |
| Project schema 2 (scene section), schema 1 migration | Unit-tested | |
| 2D geometry: contours, nesting (even-odd / non-zero), earcut triangulation | Unit-tested | |
| Extrusion with round / chamfer bevels, oversize bevel reduction | Unit-tested | closed, outward-wound solids |
| Fonts: TrueType / OpenType (CFF) outlines, kerning, alignment, lines, vertical, circular text | Unit-tested | no complex-script shaping (one glyph per code point) |
| SVG logos (fills, fill rules, colours, transforms) | Unit-tested | strokes are not converted (warning); gradients become solid colours |
| Transparent PNG / JPEG / TGA / BMP tracing into silhouettes with holes | Unit-tested | WebP not supported |
| OBJ model import (polygons, normals, groups, MTL colours, limits) | Unit-tested | glTF / FBX planned |
| Graphic animation presets (18) and easings, seeded randomness | Unit-tested | same time, same pose |
| Graphic tracking: world, actor attach point, billboard, camera lens, parenting | Unit-tested (maths) | in-game bone reports unverified |
| View / projection maths for renderer, gizmos and picking | Unit-tested | both depth conventions |
| Deterministic shake | Unit-tested | |
| Rebindable shortcuts (A2.3): 52 actions with stable IDs, contexts (global / object selected), presets IW4Iris / Blender-like / Premiere-like, conflicts with swap / replace, reset, copy / paste as JSON; Settings → Controls with search and press-to-bind; the ? window and the palette read the keymap | Unit-tested (core `iris/keymap`); editor Windows-built | the flying keys (handled by the runtime, not the editor) and F1 are not rebindable yet; gamepad not researched |
| Ease shapes (overshoot, bounce, spring with an amount) and 12 ease presets; saved per key, older files read unchanged (A4.4) | Unit-tested (core); editor Windows-built | Key inspector *Ease shape* / *Ease presets*, key menu → *Ease* (favourites first, copy / paste ease); graph-editor keys (property tracks) use shapes from files but have no shape control yet |
| Shake presets (handheld, walk, run, breathe, vehicle, earthquake, drone, explosion hit), per-axis amounts, keyable intensity, hits on markers (kill, beat, ...) (A4.3) | Unit-tested (core); editor Windows-built | the previous shake is the *Handheld* preset and gives exactly the same frames (tested) |

## Editor and engine integration

| Feature | Status | Notes |
| --- | --- | --- |
| Native IW4x component, compiles and links | Windows-built | MinGW-w64 cross build and the MSVC CI job (client DLL built with MSVC since CI run 3) |
| Offline guard (engine sends, Winsock, HTTP, session check) | Implemented | fail closed when the packet hook cannot be installed |
| Editor overlay toggle (F1), docking UI, theme, workspaces | Runtime-tested | opens with the game and its start screen; panels dock after an update (F-49, F-54) |
| Free camera (WASD, vertical, roll, speed, acceleration, smoothing, FOV wheel, gamepad) | Implemented | |
| Camera override through the view hook | Experimental | see COMPATIBILITY.md |
| Dolly cameras with keys, eases, tangents | Implemented | |
| Orbit, follow, static (look-at), game first / third person | Implemented | |
| Demo players: roster from the snapshot's client list and player entities, identities through death, respawn, leaving, slot reuse and equal names; availability (in view / dead / not in view / not connected) | Windows-built | identity rules unit-tested (`iris/players`); engine side reads IW4x's `snapshot_s` / `centity_s` (size-checked structures) |
| Players panel: teams, search, favourites, previous / next ([ / ]), names over players in the view (click to select), watch: eyes / chase / follow / orbit, or as a cut at the playhead | Windows-built | |
| Player's eyes camera: exact for the recording player (the demo's view), reconstructed for others (position, stance eye height, view angles interpolated like the cgame) | Windows-built | rig unit-tested; other players' weapon motion, recoil and view bob are not in the demo; their own model may be in view |
| Chase camera (third person of any player, turns with them; distance, height, shoulder, angle) | Windows-built | rig unit-tested |
| Moments: kills (game obituary events), deaths, spawns, joins / leaves (inferred, approximate across skipped frames), analysis pass of the whole demo; kills as ticks on the timeline, Up / Down jump between them | Windows-built | detection unit-tested (`iris/moments`): de-duplication, replay after seeking, out-of-order frames |
| Trickshot candidates (airborne kill, turn in the air, air time, scope) with confidence; clip; one-click editable trickshot cinematic (slow motion, chase / eyes cuts) | Windows-built | detection and slow-motion placement unit-tested |
| Render preflight: cuts to deleted cameras, dollies without keys (errors); unknown players, single-key dollies, unusually fast camera moves (warnings, with the time) | Windows-built | unit-tested (`iris/preflight`); shown in the Recording panel, errors block recording |
| Angles: other players' demos of the main demo's match in one project (refused for another map / mode); recorder learnt from the demo | Windows-built | model, format and compatibility unit-tested (`iris/sync`, `iris/project`) |
| Angle sync suggestion from the kill feeds both recordings show (offset, matches, misses in the shared time, confidence); manual offset and nudges; suggested / set by hand / confirmed states | Windows-built | algorithm unit-tested: same clock, shifted clock, repeated pairs, other matches, coincidences, partial coverage; never applied without the user |
| Switching recordings at the same moment of the match (angle clock moved onto the main demo's); cuts carry their recording; toolbar warning when the cut at the playhead needs another recording | Windows-built | scene-time shift unit-tested; switching replays the demo up to the moment (slow) |
| Music (BeatSync): WAV decoder (PCM 8 / 16 / 24 / 32, float, extensible), other formats via FFmpeg; waveform; music row (move, trim, volume, mute) | Windows-built | decoder and peaks unit-tested (`iris/audio`); FFmpeg decode not run here |
| Tempo and beats: spectral-flux onsets, autocorrelation tempo with clarity, dynamic-programming beat tracking; corrections (drag, add, remove, x2, /2, typed grid) | Windows-built | unit-tested on synthetic click tracks (90 / 120 / 128 / 140 BPM within 1.5 BPM, beats within 30 ms, no beats in silence, noise has low clarity); not measured on real music |
| Beat actions: cuts on every N-th beat round cameras, markers on beats, slow motion between beats | Windows-built | unit-tested (`iris/beatsync`) |
| Music preview along the playhead (waveOut, mono) | Windows-built | never heard: needs the game |
| Music in recordings (in the video by container, or a WAV next to a sequence; per-angle sequences get one file) | Windows-built | FFmpeg arguments unit-tested; FFmpeg itself not run here |
| Recording coverage: the stretch of the match each recording covers (learnt when opened), shown in the Angles panel and as red bands on cuts outside it; preflight refuses such parts | Windows-built | coverage and the preflight check unit-tested |
| Rendering across angles: recordings refuse a range that needs another recording than the one playing; "Queue per angle" (one job per part, each opens its recording; one image sequence) | Windows-built | job planning unit-tested (frames of the parts do not overlap and cover the range) |
| Bone camera, weapon-mounted, projectile follow | Blocked | needs DObj bone bindings |
| Path / key / frustum overlay (never recorded) | Implemented | |
| Viewport gizmo for scene objects (move along X / Y / Z, rotate, size; Ctrl snaps) | Implemented | camera keys are still moved with "update from view" and the inspector |
| Multitrack timeline: keys, box select, drag, snap, zoom, pan, markers, cuts, speed | Windows-built | |
| Timeline navigation: scrub on ruler or empty rows, magnet (Alt: off), typed times, in/out bar, overview scroll bar, row scrolling, follow, edit-point stepping | Windows-built | arithmetic unit-tested (`iris/timeline_view`) |
| Timeline fits a loaded demo's length (grows; shrinks to a shorter demo while the timeline is as the last fit left it) | Windows-built | `FitTimelineToSource` unit-tested |
| Free view (navigation camera) separate from the shot; camera from view; move camera to view | Windows-built | flying never changes the project's cameras |
| Command palette (Ctrl+K) | Windows-built | fuzzy matching unit-tested |
| Start screen | Windows-built | |
| Experiments (Help → Experiments, A0): settings inventory, depth (FLOATZ read-back), clear colour / green background, draw switches, HUD parts, hide one player, lights, projectiles, render size, ReShade; pictures from the recording's read-back point, every dvar put back, results in `iw4iris/experiments/` and the support bundle; bone positions shown as Blocked | Windows-built | catalogue, picture comparison, depth statistics, half floats, dvar listing parser, findings and result file unit-tested (`test_experiments`); never run in the game yet (docs/TESTING.md §14) |
| Diagnostics: capability states, guided self-test, redacted support bundle | Windows-built | model and redaction unit-tested |
| Graph editor: values, Bézier handles, tangent modes | Implemented | |
| Track lock / hide | Implemented | stored per track |
| Ripple editing, nested track groups | Planned | |
| Look: film tweaks, DoF (manual / from lens), HUD | Implemented | dvar presence detected at run time |
| Sun override | Experimental | live effect unconfirmed |
| Fog | Implemented (on/off only) | IW4 fog parameters come from map scripts |
| Lift / gamma / gain, curves, LUTs, grain, vignette, bloom controls | Planned | need a post-process pass |
| Reset to defaults (restore every changed dvar) | Implemented | |
| Demo browser: folders, search, favourites, labels, metadata; listed by map, mode, length, date; Play button | Runtime-tested | F-54 (screenshots) |
| Demo playback, speed | Runtime-tested | demos open with Play, also when opened before (F-45, F-51); a 1248 s demo played and indexed (user log) |
| Pause, frame step | Experimental | holds `clientStatic_t::realtime` |
| Forward seek | Experimental | advances `realtime` in steps |
| Backward seek | Runtime-tested | restarts the demo and replays (checkpoint = first snapshot); seen working in a user log |
| Snapshot-checkpoint rewinding | Planned | the record scanner already indexes snapshot offsets |
| Moments: clip margins (default 3 s / 2 s, per moment), stars and ratings saved in the project, filters (kind, player, favourites, rating), *Make clip*, *Make cinematic* on any kill, queue one or all filtered moments for rendering (A3.2) | Windows-built | margins, keys, filters and the saved marks unit-tested; weapon filter planned (demos carry weapon numbers only); not checked in the game (docs/TESTING.md §16) |
| Kill / event markers from demo data | Windows-built | the Moments panel and the timeline's kill ticks (above) |
| Recording: PNG / JPEG sequences (built-in) | Implemented | |
| Recording: H.264, H.265, ProRes 422 / HQ / 4444 / 4444 XQ, FFV1 (FFmpeg) | Implemented | needs FFmpeg |
| Recording destinations (A7.1): YouTube 4K / 1440p / 1080p (60 FPS MP4), vertical 1080 x 1920, ProRes 422 HQ master, FFV1 archive, PNG compositing; format, frame rate and quality in one choice, with a note when the game's size differs | Windows-built | presets unit-tested (what they set, what they keep, the size advice); custom render sizes, EXR and 16-bit are not implemented, and the presets say so |
| Recording: H.264 MP4 without FFmpeg (Windows' software H.264 encoder through Media Foundation; 4:2:0; bitrate from the CRF; music as a WAV next to it) | Windows-built | NV12 conversion (BT.709 limited range), bitrate and validation unit-tested; never recorded in the game yet (docs/TESTING.md §7a) |
| Deterministic offline clock | Experimental | self-verified before every capture |
| Frame-sync calibration | Implemented | |
| Render queue | Implemented | |
| Custom resolutions / above monitor resolution | Planned | needs off-screen rendering research |
| Temporal supersampling / motion blur | Planned | |
| Render passes: beauty | Implemented | |
| World only, players only, no weapons, weapons only, green screen | Blocked | need renderer research (entity / surface filtering) |
| Depth, normals, object ID, motion vectors | Blocked | need access to IW4's depth / G-buffer |
| Actors, animations, weapons, attachments, camos | Implemented | Director Mod (GSC script models); see *Director Mode* below |
| Props and effects placement | Implemented | Director Mode film sets; killstreak vehicles are planned |
| Dynamic lights | Blocked | IW4 primary lights are baked per map |
| Lighting presets (sun + colour) | Implemented | |
| ReShade | Planned | to be checked with IW4x's D3D9Ex wrapper |
| Export: Blender, After Effects, CSV | Implemented | |
| glTF / FBX / Alembic | Planned | |
| Autosave, crash recovery files, recent projects | Implemented | |
| Missing-asset (demo) detection | Implemented | |
| Onboarding, shortcuts window, tooltips | Implemented | |

## Director Mode (film sets)

| Feature | Status | Notes |
| --- | --- | --- |
| Film set: a map loaded as a local, offline listen server (no timer, score limit, countdown) | Runtime-tested | Highrise, Afghan, Terminal; from the main menu and after a demo from a modded server (F-48, F-51) |
| Film set game files: the standard game unless a mod is chosen (saved with the project); no server log, no demo of itself | Runtime-tested | after a modded server's demo, standard sets on Terminal and Afghan and a set with the mod chosen (F-56, 0.6.1) |
| Director Mod (GSC) installed into the environment by the launcher, inactive outside film sets | Runtime-tested | compiles and answers in the game ("Director Mod ready: protocol 2"; a static check runs in CI) |
| Editor ↔ mod protocol: GSC builtins, requests, responses, capability report | Implemented | IW4x `Script::AddFunction`; docs/DIRECTOR_PROTOCOL.md |
| Asset discovery from the loaded fast files (models, animations, weapons, effects) | Implemented | `DB_EnumXAssets` |
| Precache manifest validated against the loaded assets; "Reload set" for new ones | Runtime-tested | Reload set precached a rifle and rebuilt the actor holding it (F-50) |
| Map browser: installed maps, names, descriptions, search, favourites, recent | Implemented | preview images planned |
| Scene wizard (map, template, game files, create) | Runtime-tested | Afghan + Sniper showcase builds its actor, dressed for the map (F-52, F-53) |
| Character library by faction, search, favourites, add where the camera looks | Implemented | |
| Actors: script-model body + linked head, transform / path, visibility | Runtime-tested (spawn, weapon) | a template actor spawned and held its weapon; paths and visibility not checked yet |
| Animation clips (start, duration) and idle animation | Implemented | clips play from their start at engine speed; no scrubbing, offset, speed or blending for script models |
| Weapons on tags with hidden attachment parts, camo index, extra attachments | Implemented | |
| Directions applied to actors | Implemented | in-place animations moved along the path; foot sliding depends on the chosen speed |
| Props on the map or on an actor's bone | Implemented | |
| Effects: one-shot / repeating plays, on actor bones | Implemented | particles run on the engine's clock: not scrubbable |
| Click-to-select, outlines, actor paths in the view | Implemented | |
| Click-to-place / snap to ground (world trace) | Implemented | `G_TraceCapsule` with `CONTENTS_SOLID`, film sets only |
| Shots from an actor (17 types) | Implemented | |
| Composition guides: thirds, centre, safe areas, horizon, aspect masks | Implemented | never recorded |
| Beginner / professional mode | Implemented | professional shows raw names and advanced parameters |
| Scene objects on the timeline: clips (move / trim / delete), keys, graphic animations, effect plays | Implemented | |
| Recording film sets | Implemented | server frames are 50 ms: clip and effect starts snap to them |
| Bot actors, performance recording | Planned | bots give real movement animations but are not deterministic |
| Pose editor, IK, look-at constraints, bone overrides | Blocked | no verified bone-control path for script models |
| Vehicles / killstreak sequences, campaign maps and characters | Planned | |
| Dynamic / custom lights | Blocked | IW4 primary lights are baked per map |

## Motion graphics

| Feature | Status | Notes |
| --- | --- | --- |
| Native renderer: text, logos, shapes, models, image planes in world space | Implemented | D3D9 fixed function, drawn before the capture reads the frame |
| Frame sync: draw list matched to the presented frame's scene time | Implemented | engine source state at 0x6CAF080 (used by IW4x); reported in the panel |
| Engine view / projection when they match the frame's camera, else own | Implemented | validated per frame |
| Depth occlusion by world and characters | Experimental | only with a depth buffer that matches the back buffer and an occlusion probe confirms holds the scene; otherwise the panel says why and graphics draw on top |
| Render modes: depth tested, always on top, X-ray | Implemented | |
| Materials (19 presets, colour, specular, gloss, metallic tint, emission, opacity, per part) | Implemented | Blinn–Phong approximations, not physically based |
| Lighting of graphics | Implemented (own key light) | the sun override drives it; the map's lights, shadows and fog do not affect graphics |
| Depth of field, motion blur, colour grading on graphics | Blocked | graphics are drawn after the game's post-processing |
| Shadows cast by graphics | Planned | |
| Motion Graphics panel, cinematic title generator, camera orbit around a graphic | Implemented | |
| Graphics-only / mask / tracking-reference passes | Planned | |
| Native XModel assets via ZoneBuilder | Planned | for shadows / native lighting; needs a map reload per change |
| Audio waveform, beats, BPM | Planned | |

## Launcher

| Feature | Status | Notes |
| --- | --- | --- |
| Steam library detection, manual folder, validation | Implemented | rules unit-tested |
| Isolated environment (junctions, copies, own players / userraw) | Implemented | |
| Repair, uninstall (only what it created, never through junctions) | Implemented | |
| Setup rollback: a failed setup removes what it created; atomic manifest | Windows-built | not run on Windows yet |
| Install & Launch / Update & Launch (one click), quick actions | Windows-built | client and Director Mod compared with the package |
| Diagnostics page with support report (home folder and account name removed) | Windows-built | report model and redaction unit-tested |
| Launch offline, launch with a project | Implemented | |
| FFmpeg: locate, choose, open download page with consent | Implemented | no automatic download |
| Logs, projects, recordings | Implemented | |
| Director Mod: install, verify against the package, repair | Implemented | manifest paths restricted to relative `.gsc` files (unit-tested) |
| Third-party extensions | Planned | format documented (docs/EXTENSIONS.md); never enabled without explicit approval |
| No administrator rights | Implemented | `asInvoker` manifest |
| Automatic updates from GitHub Releases (HTTPS, SHA-256 checked, every file backed up and restored on failure); Setup > Updates | End-to-end verified | an older launcher updated itself to the published v0.6.0 and restarted (F-55); update logic unit-tested |

## Asset studios (Studio 2.0)

PC counterparts of IW4Studio's editors; the full list, including what is
planned, is docs/IW4STUDIO_FEATURE_PARITY.md.

| Feature | Status | Notes |
| --- | --- | --- |
| IWI reader: DXT1 / DXT3 / DXT5, RGBA, RGB, L, LA, A, cube maps | Unit-tested | layout rules verified on all 19,433 images of a real installation; 351 sampled textures decode and re-encode |
| IWI writer: DXT1, DXT5, RGBA with mip levels and quality-level sizes | Unit-tested | a replacement of a real texture has the original's exact layout |
| Texture index in the engine's search order (`main\iw4x\x86` archives and loose images, `main\*.iwd`, localized last) | Runtime-tested | 18,929 textures in 129 ms; order identical to IW4x's `path` output |
| Texture Studio page: search, filters, preview views, zoom, pixel values | Runtime-tested | used on screen 2026-12-02 |
| Replace with a picture (file dialog), preview of the encoded result, Install | Runtime-tested | the first run closed the launcher after Install (a preview texture released mid-frame); fixed and run again |
| Export PNG, drop a picture, edit in a picture editor, Discard, Restore original, re-apply after repair | Windows-built | not yet run on screen; game folder never written |
| Replaced texture visible in a film set | End-to-end verified | 2026-12-02: test pattern on the Intervention in the Afghan Sniper showcase |

## Studio 2.0 (editor, recording)

See docs/FARTTOOL_COMPARISON.md for the features FartTool has and where IW4Iris stands.

| Feature | Status | Notes |
| --- | --- | --- |
| Step bar (Footage, Scene, Camera, Look, Render) with guidance | Windows-built | not yet seen in the game |
| Motion tracks with every recording: AE comp (footage, camera rig, 3D + 2D nulls), Blender empties, CSV | Unit-tested | AE script checked against a model of AE's scripting objects (CI); not yet recorded in the game |
| Placing by aiming: on the ground under the mouse, walls / sky handled; X / Y drags keep feet on the ground | Unit-tested | placement rules tested on synthetic geometry; not yet run in the game |
