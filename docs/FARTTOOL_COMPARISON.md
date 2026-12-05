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
Studio 2.0 branch, not released yet.

### Setting up

| FartTool | IW4Iris | State |
|---|---|---|
| Copy files into the game folder, replacing them (`d3d9.dll`) | A separate cinematic copy; the game folder is never changed | IW4Iris: by design |
| `CINETIME.exe` picks the 32- or 64-bit IW4x | The launcher sets up and starts its own 32-bit build | End-to-end verified (64-bit IW4x not supported) |
| IW4M | — | Not planned |
| Update notice, "Update now" | Automatic updates with SHA-256 checks and rollback | End-to-end verified |
| ReShade installer, ReShade effects keyed on the timeline | — | Planned (only with the user's consent: it downloads from reshade.me) |

### Working in the editor

| FartTool | IW4Iris | State |
|---|---|---|
| Primary tabs | Step bar: Footage → Scene → Camera → Look → Render, with what to do next | New |
| Command palette, shortcuts window | Ctrl+K palette, shortcuts window | Runtime-tested |
| Controls rebinding | — | Planned |
| UI font, rounding, spacing, wallpaper, accent | UI scale, accent | Partly |

### Demos

| FartTool | IW4Iris | State |
|---|---|---|
| Demo loader | Demos panel (search, favourites, labels, map, mode, length) | Runtime-tested |
| Kills list with pre-roll / post-roll | Moments (kills, deaths, trickshot candidates) | Implemented |
| Players: hide, character, face paint, stowed weapons, death animation | Players: watch, follow, cut to | Partly (appearance: planned, needs engine research) |
| Loadouts: body, head, weapon, camo per player | — | Planned (engine research) |

### Cameras

| FartTool | IW4Iris | State |
|---|---|---|
| Free, dolly, orbit cameras | Free, dolly, orbit, follow, tripod, first / third person | Runtime-tested (free, dolly) |
| Bone camera (bone, steady, turn) | — | Blocked (needs bone positions from the engine) |
| Camera shake | Handheld shake | Unit-tested |
| Graph editor, ease presets | Graph editor with Bézier handles, eases | Implemented |
| Lens: focal length, FOV | Lens with real sensor sizes, anamorphic | Unit-tested |
| Lens: fisheye, distortion, chromatic aberration, vignette, dirt, flares (tracked to a point) | — | Planned (post-processing) |
| Depth of field following a pin | Depth of field from the lens | Partly |

### Scene

| FartTool | IW4Iris | State |
|---|---|---|
| Actors in demos (walk paths, shooting, deaths, wounds, crowds, faces) | Characters in film sets (directions, clips, weapons, attachments) | Runtime-tested in film sets; in demos planned |
| Snap to ground | Placing by aiming: on the ground under the mouse, walls → floor in front, sky → ground ahead; dragging keeps feet on the ground | New |
| Props, effects, map effects | Props and effects in film sets | Runtime-tested (spawn) |
| Dynamic lights | Sun only | Blocked |
| Killstreaks | — | Not planned yet |

### Look

| FartTool | IW4Iris | State |
|---|---|---|
| Film tweaks, tint, look presets, A / B | Film tweaks, lighting presets, keyable look | Implemented |
| Sky replacement (HDRI, gradient, haze, match the lighting) | — | Planned (needs depth) |
| HUD parts: 2D, crosshair, killfeed, score, blood, flashbang, player HUD | Hide HUD, gun, crosshair | Partly (finer toggles planned) |

### Recording and export

| FartTool | IW4Iris | State |
|---|---|---|
| Frame rates, formats, codecs | PNG / JPEG sequences, H.264 / H.265 / ProRes / FFV1, any frame rate, deterministic clock, queue | Runtime-tested (start) |
| Render resolution above the screen | Refused with the way around it | Blocked (off-screen rendering) |
| Passes: depth (range, curve), normals, green screen, solo actors | Beauty only | Planned: the engine has a linear-depth target (`r_floatz`), `r_clear` / `r_clearColor` and `r_skipPvs`; needs experiments in the game |
| Shutter (motion blur from sub-frames) | — | Planned |
| After Effects: camera and nulls | After Effects comp with the footage, the camera rig of every recorded frame, 3D and 2D nulls on players and characters | New (checked against a model of AE) |
| Blender scene | Camera and empties (add-on 0.2) | New |
| Unreal scene | — | Not planned yet |
