# FartTool 1.3.0 and IW4Iris

FartTool ("Fart Tool 1.3.0 - Green Screen FIX", 2026-12-03) is a demo editor
for MW2 on IW4x and IW4M by Zorm, given to us as a zip on 2026-12-05. This
page records what it does and where IW4Iris stands for each feature, so the
features worth having are built into IW4Iris.

## How it was looked at

* The zip holds a `d3d9.dll` loader for the game folder, `iris\IW4iris.dll`
  (32- and 64-bit), FFmpeg, `CINETIME.exe`, a ReShade installer script,
  Blender and Unreal export scripts, three HDR sky images and two animation
  libraries extracted from the MW2 and Black Ops 2 campaigns.
* Its classes are in the `IWXMVM` namespace and it logs to `IWXMVM.log`: it
  is built on IWXMVM (GPL-3.0). Its own repository (`zormedits/farttool-iw4`)
  is private; no licence file is in the zip.
* Read: `READ ME FIRST.txt`, the version files, the visible text of the DLL
  (window and control names, help texts). Nothing was run, nothing was
  decompiled, and no code, shader or data of it is used in IW4Iris. The
  campaign animation libraries are game data and are not something IW4Iris
  may ship.

## Features

States as in `docs/IW4STUDIO_FEATURE_PARITY.md`. "New" = in the current
Studio 2.0 branch, not released yet. "Plan item" is the item's ID in
[CINEMATIC_PLAN.md](CINEMATIC_PLAN.md), where its approach, research and
dependencies are written down.

### Setting up

| FartTool | IW4Iris | State | Plan item |
|---|---|---|---|
| Copy files into the game folder, replacing them (`d3d9.dll`) | A separate cinematic copy; the game folder is never changed | IW4Iris: by design | A1.1 |
| `CINETIME.exe` picks the 32- or 64-bit IW4x | The launcher sets up and starts its own 32-bit build | End-to-end verified (64-bit IW4x not supported) | A1.2 |
| IW4M | — | Not planned | A1.3 |
| Update notice, "Update now" | Automatic updates with SHA-256 checks and rollback | End-to-end verified | A1.4 |
| ReShade installer, ReShade effects keyed on the timeline | — | Planned (only with the user's consent: it downloads from reshade.me) | A1.5 |

### Working in the editor

| FartTool | IW4Iris | State | Plan item |
|---|---|---|---|
| Primary tabs | Step bar: Footage → Scene → Camera → Look → Render, with what to do next | New | A2.1 |
| Command palette, shortcuts window | Ctrl+K palette, shortcuts window | Runtime-tested | A2.2 |
| Controls rebinding | — | Planned | A2.3 |
| UI font, rounding, spacing, wallpaper, accent | UI scale, accent | Partly | A2.4 |

### Demos

| FartTool | IW4Iris | State | Plan item |
|---|---|---|---|
| Demo loader | Demos panel (search, favourites, labels, map, mode, length) | Runtime-tested | A3.1 |
| Kills list with pre-roll / post-roll | Moments (kills, deaths, trickshot candidates) | Implemented | A3.2 |
| Players: hide, character, face paint, stowed weapons, death animation | Players: watch, follow, cut to | Partly (appearance: planned, needs engine research) | A3.3 |
| Loadouts: body, head, weapon, camo per player | — | Planned (engine research) | A3.4 |

### Cameras

| FartTool | IW4Iris | State | Plan item |
|---|---|---|---|
| Free, dolly, orbit cameras | Free, dolly, orbit, follow, tripod, first / third person | Runtime-tested (free, dolly) | A4.1 |
| Bone camera (bone, steady, turn) | — | Blocked (needs bone positions from the engine) | A4.2 |
| Camera shake | Handheld shake | Unit-tested | A4.3 |
| Graph editor, ease presets | Graph editor with Bézier handles, eases | Implemented | A4.4 |
| Lens: focal length, FOV | Lens with real sensor sizes, anamorphic | Unit-tested | A4.5 |
| Lens: fisheye, distortion, chromatic aberration, vignette, dirt, flares (tracked to a point) | — | Planned (post-processing) | A4.6 |
| Depth of field following a pin | Depth of field from the lens | Partly | A4.7 |

### Scene

| FartTool | IW4Iris | State | Plan item |
|---|---|---|---|
| Actors in demos (walk paths, shooting, deaths, wounds, crowds, faces) | Characters in film sets (directions, clips, weapons, attachments) | Runtime-tested in film sets; in demos planned | A5.1 |
| Snap to ground | Placing by aiming: on the ground under the mouse, walls → floor in front, sky → ground ahead; dragging keeps feet on the ground | New | A5.2 |
| Props, effects, map effects | Props and effects in film sets | Runtime-tested (spawn) | A5.3 |
| Dynamic lights | Sun only | Blocked | A5.4 |
| Killstreaks | — | Not planned yet | A5.5 |

### Look

| FartTool | IW4Iris | State | Plan item |
|---|---|---|---|
| Film tweaks, tint, look presets, A / B | Film tweaks, lighting presets, keyable look | Implemented | A6.1 |
| Sky replacement (HDRI, gradient, haze, match the lighting) | — | Planned (needs depth) | A6.4 |
| HUD parts: 2D, crosshair, killfeed, score, blood, flashbang, player HUD | Hide HUD, gun, crosshair | Partly (finer toggles planned) | A6.3 |

### Recording and export

| FartTool | IW4Iris | State | Plan item |
|---|---|---|---|
| Frame rates, formats, codecs | PNG / JPEG sequences, H.264 / H.265 / ProRes / FFV1, any frame rate, deterministic clock, queue | Runtime-tested (start) | A7.1 |
| Render resolution above the screen | Refused with the way around it | Blocked (off-screen rendering) | A7.2 |
| Passes: depth (range, curve), normals, green screen, solo actors | Beauty only | Planned: the engine has a linear-depth target (`r_floatz`), `r_clear` / `r_clearColor` and `r_skipPvs`; needs experiments in the game | A7.3 |
| Shutter (motion blur from sub-frames) | — | Planned | A7.4 |
| After Effects: camera and nulls | After Effects comp with the footage, the camera rig of every recorded frame, 3D and 2D nulls on players and characters | New (checked against a model of AE) | A7.5 |
| Blender scene | Camera and empties (add-on 0.2) | New | A7.6 |
| Unreal scene | — | Not planned yet | A7.7 |
