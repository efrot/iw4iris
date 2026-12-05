# Exporting cameras and motion tracks for compositing

Two ways to get the game's camera and tracked points into After Effects,
Blender or a script:

1. **With every recording** (default): when a recording finishes, three files
   are written next to the footage, under the recording's name. They hold the
   camera **each recorded frame was actually rendered with**, so cameras that
   follow or orbit a player, speed ramps and cuts are exactly what the
   footage shows.
2. **The camera alone** (Export panel → *The camera alone*): the shot's
   camera computed for the recording range without recording. Fine for dolly
   and fixed cameras; a camera that follows a player is computed from where
   the players are *now*, so use a recording for those.

| File | For | What it holds |
| --- | --- | --- |
| `<name>.jsx` | After Effects | builds a composition with the footage, the camera of every frame and a null per tracked point |
| `<name>.iw4cam.json` | Blender (IW4Iris add-on) | camera per frame and an empty per tracked point |
| `<name>.tracks.csv` | anything | every tracked point per frame, in the world and on the picture |

Frame numbers are the recording's own: the first picture of
`shot_000120.png …` is frame 120 in all three files.

## What is tracked

Export panel → *With every recording*:

* **Players' eyes** (default on): every player in view, at eye height
  (exact for the player who recorded the demo, from the stance for the
  others).
* **Players' feet**: their position on the ground.
* **Characters** (film sets, default on): at eye height above where they stand.
* **3D nulls** / **2D nulls**: see below.

A point is only keyed on frames where it is known (a player who is dead or
out of the snapshot has no key there).

## After Effects

File → Scripts → **Run Script File...** and pick `<name>.jsx`. You get:

* a composition at the recording's size, frame rate and length, starting at
  the recording's first frame number;
* the footage imported (an image sequence or the video) at the bottom,
  aligned frame for frame — if it was moved, the script says so and builds
  the rest;
* the camera, as a small rig of nulls in which every layer turns about one
  axis only:

  ```
  IW4Iris camera position   (Position)
    IW4Iris camera yaw      (Y Rotation)
      IW4Iris camera pitch  (X Rotation)
        <camera>            (Z Rotation = roll, Zoom, Focus Distance)
  ```

  Sources disagree on the order in which After Effects applies a layer's X,
  Y and Z Rotation; with one axis per layer the order cannot matter. The
  rig layers are locked so they are not moved by accident;
* a **3D null** per tracked point (position per frame in the camera's space:
  parent 3D layers, lights or particles to it);
* a **2D null** "… (2D)" per tracked point (its exact position on the
  picture, computed by IW4Iris with the same projection as the game: parent
  text, shapes or effects to it). The 2D nulls do not depend on any camera
  convention.

`zoom = width / 2 / tan(hfov / 2)` (horizontal film size); IW4 (x, y, z) maps
to AE (x, −z, y) / *units per pixel* (default 1: one game unit, an inch, per
pixel).

### How it is checked

There is no After Effects on the test machines, so the export is checked
against a model of the After Effects scripting objects it uses
(`tests/js/test_ae_export.js`, run in CI): the script runs, builds the comp,
rig and nulls, and for every frame the model's 3D camera projects each 3D
null onto its 2D null (worst difference 0.000006 px). What the model
assumes and AE's documentation shows: a camera looks along its local +Z
with X right and Y down; positive rotations follow the right-hand rule in
AE's frame (that is what makes a positive Z Rotation turn clockwise on
screen); a child's transform applies inside its parent's.

## Blender

1. Install `tools/blender/iw4iris_import.py` (in a release:
   `resources\tools\blender\`): Edit → Preferences → Add-ons → Install.
2. File → Import → **IW4Iris camera (.iw4cam.json)**.

The add-on (0.2) creates a camera with `sensor_fit = HORIZONTAL` and the
export's sensor width, keys `location`, `rotation_quaternion`, `lens`,
focus distance and f-stop on every frame (linear between frames), sets the
scene's frame rate (NTSC rates as `fps` + `fps_base`), resolution and frame
range, and adds an empty per tracked point (spheres for players, axes for
other points) in a collection "IW4Iris tracks". The camera looks down its
local −Z: `[−left | up | −forward]` of the IW4 view; world axes are shared
with IW4, scaled to metres (`unitsPerMetre`, default 39.37).

To composite: use the recorded image sequence as the camera's background
image or on a plane; 3D elements placed in Blender line up with the footage.

## CSV

* `<name>.tracks.csv`: `frame,track,x,y,z,screen_x,screen_y` (IW4 units;
  picture pixels, empty when the point is behind the camera).
* *The camera alone* as CSV: `frame,time,x,y,z,pitch,yaw,roll,hfov,focus,fstop`.

## Coordinate systems

| System | Axes | Units |
| --- | --- | --- |
| IW4 | right-handed, X forward, Y left, Z up | inches (game units) |
| Blender | right-handed, Z up; **world axes shared with IW4** | metres (`unitsPerMetre`, default 39.37) |
| After Effects | right-handed, X right, Y down, Z away from the viewer; IW4 (x, y, z) → AE (x, −z, y) | pixels (`unitsPerPixel`) |

Angles in IW4 are `[pitch, yaw, roll]`, rotation `Rz(yaw)·Ry(pitch)·Rx(roll)`
(`iris::AnglesToAxis`, tested against the engine's `AngleVectors`).
