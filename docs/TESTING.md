# Testing

## Automated (game independent)

```
tools/run-tests.sh
```

* `iw4iris_tests` — 211 test cases (TEST_MATRIX.md lists them by area): math against id Tech 3's `AngleVectors`,
  curves, camera paths, lenses, timeline, time remapping, recording
  configuration and frame steps, project round trips / migrations / atomic
  saves, undo, rigs, shake, free camera, exporters, demo metadata and record
  scanning (with IW4x's Huffman coder), presets, the launcher's install
  rules and Director Mod manifest rules, the shipped samples, and for
  Director Mode / motion graphics: scene evaluation, directions, the asset
  library, shots, templates, project schema 2, contours, triangulation,
  extrusion and bevels (closed solids), fonts (Rubik), SVG and traced
  logos, OBJ import, projection maths, tracking and animation presets.
* `tests/python/test_blender_addon.py` — the Blender add-on's helpers,
  including an export written by the C++ exporter (run the C++ tests first).

The cinematic client, the launcher and the Win32 test binary are also built
by the cross build; a successful build is itself a check of every engine
binding the component uses against the pinned IW4x headers.

## In the game

None of the following has been run by the authors yet. Run them on Windows
with the release package and report the results (log + Diagnostics
screenshot) in the issue tracker. Each step names what it verifies.

### 1. Start-up and offline guard

1. Launch from the launcher. **Expect** the game to start normally.
2. Open the console (~): `iw4iris_status`. **Expect** "capture idle".
3. Open `<environment>\iw4iris\logs\iw4iris.log`. **Expect** "Offline guard
   installed: engine sends blocked, N Winsock and M HTTP imports guarded"
   and "Render clock: ... virtualised".
4. Try to join any server (server browser or `connect <ip>`). **Expect**
   no connection; if a connection starts, the log says "tried to connect to
   a network server" and the editor is disabled. *(fail-closed guard)*

### 2. Editor overlay and input

1. Press F1. **Expect** the editor (menu bar, toolbar, docked panels) with
   the game visible in the middle; the mouse moves an editor cursor; the
   game's view does not turn. *(RawMouse gating, input routing)*
2. Press F1 again. **Expect** normal game input.
3. Open the console with ~ while the editor is shown and type. **Expect**
   the console receives the keys.
4. `vid_restart` with the editor shown. **Expect** the editor to come back
   after the restart. *(device recovery)*

### 3. Free camera — the first milestone

1. Play a demo (Demos panel, double-click).
2. Hold the right mouse button over the game view; move the mouse and use
   WASD / Space / Ctrl / Q / E / Shift / wheel. **Expect** the view to fly
   freely. *(view hook: COMPATIBILITY.md, "Needs runtime verification")*
3. Release the button. **Expect** the view to stay where it is (the Free
   camera is now the active camera).
4. Note anything rendered from the wrong place (effects, the gun, model
   detail) — see "Known limitations".

### 4. Acceptance workflow (v0.1 release criteria)

1. Launch IW4Iris from the launcher.
2. The session is isolated and offline (step 1 above).
3. Load a demo.
4. Open the editor (F1).
5. Move the free camera.
6. Add at least three camera keys at different times (K).
7. Make "Dolly 1" active and preview (Space): **expect** a smooth path
   matching the overlay.
8. Save the project (Ctrl+S).
9. File → New project, then File → Open the saved project: **expect** the
   same keys and the demo to load.
10. Recording panel → PNG sequence → Start recording.
11. **Expect** an image sequence in `iw4iris\recordings\` and a
    `.capture.json` report with `"syncVerified": true`, `"unalignedFrames": 0`,
    `"clockDriftMs": 0`.
12. Compare the frames with the preview: the camera must follow the path.
    Export the camera (Export → Blender), import it in Blender with the
    add-on over the image sequence: **expect** the Blender camera to line up
    with the footage.

### 5. Demo control

1. Pause (Space) and step frames (→). **Expect** the scene to freeze and
   advance one frame per step. Note any jitter. *(realtime hold)*
2. Click far ahead on the ruler. **Expect** "seeking", then the demo at the
   new time. *(forward seek)*
3. Click back before the current time. **Expect** the demo to restart and
   arrive at the earlier time. *(restart-and-replay seek)*
4. Add playback-speed keys (clock button) with a dip to 0.25; play.
   **Expect** slow motion in the dip.
5. Play a demo, open a match, a film set or let a demo end, then play a
   demo again. **Expect** colour from the first frame (never black and
   white). *(patch 0003: configstring backlog)*
6. While a demo of one map plays (e.g. Favela), press Play on a demo of
   another map (e.g. Highrise). **Expect** the main menu for a moment, then
   the new demo on its own map; no crash. iw4iris.log: "other map ... leaving
   to the main menu first". *(demo switch across maps)*
7. While a demo plays, press Play on another demo of the **same** map.
   **Expect** it restarts in place without the main menu (log: "same map:
   restarted in place").
8. Seek backwards ten times, then type `fs_listOpenFiles` or check the
   console's "File Handles" listing. **Expect** one open demo file, not
   one per seek. *(handle leak)*
9. Play a long demo, then a short one. **Expect** the timeline to end
   with the short demo; with an in point set, or keys after its end, the
   timeline keeps its length. *(timeline refit)*

### 5a. Angles (two demos of one match)

Needs two players' demos of the same match (same map, same session).

1. Open demo A, play a few seconds, **Find all moments**. Right-click demo
   B in the Demos panel, **Add as an angle of this match**. Open B from the
   Angles panel (**Open here**), **Find all moments**.
2. **Suggest from kills**. **Expect** "Same server clock (+0.00 s)" or a
   small offset, with most kills matched. *(obituaries reach every client;
   one session shares the server clock)*
3. **Use**, then with B playing go to a kill marker of A: **expect** the
   kill to happen at the marker in B too. Nudge if it does not; note the
   offset needed.
4. **Cut to it here** on B, a cut back to A a few seconds later; play
   across the cut. **Expect** the toolbar to say the next cut is in the
   other recording, and **Open it** to land at the same moment.
5. Render queue: **Queue per angle**, **Render queue** with PNG.
   **Expect** one numbered sequence without gaps or duplicates, B's part
   showing B's own view.

### 5b. Music (BeatSync)

1. Music panel: choose a WAV, then an MP3 (needs FFmpeg). **Expect** the
   waveform on the Music row and the length in the panel.
2. Play: **expect** to hear it in time with the playhead; seek and scrub:
   **expect** it to follow (or stay silent while scrubbing).
3. **Find beats** on a song with a clear beat: **expect** a sensible BPM and
   ticks on the beats you hear; correct one by dragging.
4. **Cuts on beats** every 2 beats with two cameras; play: cuts on the beat.
5. Record H.264: **expect** the music in the MP4, in sync (count frames at a
   beat). Record PNG: **expect** `<name>_music.wav` with the range's length.

### 6. Recording determinism

1. Record the same range twice at 60 FPS. **Expect** identical frame
   counts and visually identical frames.
2. Record at 24 and at 120 FPS. **Expect** frame counts of exactly
   range × FPS, and motion that plays at the same speed in both.
3. Record H.264 and ProRes 4444 with FFmpeg. **Expect** files that play;
   on failure the error shows FFmpeg's output.
4. Disconnect / `vid_restart` during a capture. **Expect** "failed" with a
   clear message, never a crash or a half-written file without a report.

### 7a. MP4 without FFmpeg

1. Recording panel: Format H.264, *Encode with FFmpeg* unticked; hover
   *Quality (CRF)*. **Expect** a bitrate in Mbit/s; *Preset* greyed out
   with a tooltip.
2. Record 10 s at 60 FPS. **Expect** iw4iris.log "MP4: Windows H.264
   encoder", an `.mp4` that plays in the Windows media player and in a
   video editor, exactly 600 frames (e.g. `ffprobe -count_frames`), the
   same colours as the game (no washed-out or crushed blacks).
3. With music in the project: **Expect** the warning that the built-in
   writer has no sound, and a `.wav` next to the `.mp4`.
4. Tick 4:4:4 with FFmpeg unticked. **Expect** an error that names FFmpeg;
   tick *Encode with FFmpeg*: the recording runs through FFmpeg.
5. Record the same range twice. **Expect** the same frame count; the
   files may differ only in their metadata.

### 7. Look

For each Look section, toggle Override and change values; **expect** a
visible change, and "Reset the game's look to defaults" to restore the
original look exactly. Record which dvars Diagnostics reports as missing.

### 8. Director Mode — Milestone B (the gate for scene creation)

1. Launcher → Setup: **expect** "Director Mod: installed and up to date".
2. In the game, F1 → Director → Create new scene → Highrise → Empty film
   set → Create. **Expect** the map to load, the Director panel to say
   "mp_highrise is ready" and the Director Mod log to show
   "precached ... models" and "Director Mod ready". *Verifies script
   loading from userraw, the builtins, the precache manifest.*
3. Characters panel: add a character. **Expect** a body with its head where
   the camera looks, standing in its idle animation. *Verifies spawn,
   head link, `scriptModelPlayAnim`.*
4. Move it with the gizmo (G, drag an axis) and by keys at two times; play.
   **Expect** smooth movement, no jitter at 60 FPS. *Verifies per-frame
   poses and the timing prediction.*
5. Animations panel: add a clip at the playhead. **Expect** it to play.
6. Object inspector → Weapon → Intervention. **Expect** the rifle in the
   right hand, attachments hidden. *Verifies `getWeaponModel`, tags,
   `hidePart`.*
7. Delete the actor, undo. **Expect** it to disappear and come back.
8. Save, quit the game, start again, open the project, Director → Reload or
   create the scene on the same map. **Expect** the same scene.
9. Report any "request failed" lines of the Director log.

### 9. Motion graphics — Milestones 1–3

1. In a film set (or a demo), Motion Graphics → Shape → Box. **Expect** a
   lit box where the camera looks. Fly around it: it stays fixed in the
   world (Test A).
2. Place it half inside a wall. Motion Graphics → Renderer **expect**
   "Depth occlusion: verified"; the wall hides the part behind it (Test
   C). If it says "unavailable: ...", report the text.
3. 3D Text "oGinStyle", orbit around it: front, back, sides, bevels, the
   holes of o / G (Test B).
4. Logo → an SVG and a transparent PNG with holes; extruded, metallic.
5. Cinematic title → "Montage title" with "Generate a camera orbit", record
   6 seconds: graphics in the frames, no editor UI (Test G).
6. Scrub back and forth over the title's fly-in: identical frames at the
   same time (Test E).
7. Floating player name on an actor's head, actor walking: the name follows
   (Test D).

### 10. Texture Studio

1. Launcher → **Textures**. **Expect** about 18,900 textures (with
   all map packs installed) within a second.
2. Search `cheytac`, pick `weapon_cheytac_new_col`. **Expect** the
   Intervention's skin, *From* `main\iw_…iwd`, DXT format, quality levels.
3. Switch the views (alpha, red, green, blue) and zoom; hover for pixel
   values. Export PNG and open it.
4. **Edit in my picture editor**: paint something obvious (a bright
   colour band), save. **Expect** the edit in the preview within a second,
   marked *edited, not installed yet*. Click **Install into IW4Iris**.
   **Expect** `<environment>\userraw\images\weapon_cheytac_new_col.iwi`
   and an entry in `<environment>\iw4iris\textures\overrides.json`; the
   game folder unchanged.
5. Create a cinematic on Afghan with the **Sniper showcase** and press
   *Reload set* when the Director panel asks for it (the rifle is loaded
   then). **Expect** the actor's Intervention to carry the painted band.
   (`fs_debug 1` does not help here: the game reads textures on its
   database thread, which fs_debug does not report. The search order can
   be printed with the console command `path`.)
6. **Restore original**, restart the set. **Expect** the original skin.
7. Uninstall the environment keeping user data, set it up again. **Expect**
   a replacement installed before the uninstall to be back.

### 11. Step bar

1. Start the cinematic copy. **Expect** the step bar under the toolbar,
   *1 Footage* highlighted, the hint "Pick a demo in Demos and press Play …".
2. Play a demo. **Expect** a check mark on *Footage* and "Next: the scene".
3. Click each step. **Expect** the panels named in its tooltip and nothing
   else; the timeline always.
4. Add two camera keys (K). **Expect** a check mark on *Camera*.

### 12. Motion tracks

1. In a demo with several players visible, record 3 seconds as a PNG
   sequence with *Also write camera & motion tracks* on.
2. **Expect** `<name>.jsx`, `<name>.iw4cam.json` and `<name>.tracks.csv`
   next to the pictures, and "Motion tracks: … written" in the log.
3. `node tests/js/test_ae_export.js <name>.jsx` **expects** OK with the
   footage found (no alert), and the 3D nulls on their 2D tracks.
4. Open the first picture and check that a player's "(2D)" position in the
   CSV is on that player's head.
5. With After Effects: run the script; the comp shows the footage, the
   nulls stay on the players while scrubbing.

### 13. Placing on the ground

1. In a film set, add a character. **Expect** it on the ground where the
   camera looks, then following the mouse with a ring on the ground.
2. Point at a wall, at a roof, at the sky. **Expect** the floor in front of
   the wall, the roof, the ground ahead; never in the air.
3. Click. **Expect** it placed there; drag it along X up a slope or stairs:
   its feet stay on the ground.

### 14. Experiments (A0)

Help → Experiments (engine research), or Ctrl+K "experiment". Save the
project first. After each run, open its result (Results list) and send the
folder `iw4iris\experiments\<time>-<id>` (or a support bundle).

1. In the main menu: **Settings inventory**. **Expect** "N dvars listed"
   with N in the hundreds, `dvars.json` and `dvarlist.txt` in its folder,
   and the list of candidate names the game has. If it says the listing
   printed nothing, send `dvarlist.txt` anyway.
2. Play a demo, pause on a frame with near and far things, players and the
   sky. Run **Depth**. **Expect** `00-as-it-is.png` equal to the screen
   (without the editor), and either `depth.png` (near bright, far dark) with
   "The FLOATZ image was read …" or a note saying why not. Then
   `01-r-showfloatzdebug-1.png`.
3. Same frame: **Clear colour and green background**. **Expect** four
   pictures; note which ones show players on green. The game must return to
   its normal look afterwards (compare with the screen).
4. Same frame: **Draw switches**. **Expect** one picture per setting the
   game has, "no such setting" for the others, and the normal look
   afterwards. If the game crashes, note the last picture in the folder:
   `result.json` names the step that was running.
5. Demo in the recording player's own view (camera: Game first person),
   HUD visible: **HUD parts**. **Expect** a picture per HUD setting.
6. A frame with another player near the middle: **Hide one player**.
   **Expect** the second picture without that player; note whether a name,
   shadow or weapon stays. The player is visible again afterwards.
7. In a film set: **Lights**, then **Render size** and, if ReShade is
   installed, **ReShade** (once with its effects on, once off).
8. Play a demo at a moment where grenades or rockets fly: **Projectiles
   and entity types** (5 seconds, the demo plays). **Expect** the entity
   types and, if any flew, "N projectile entities seen".
9. Start any experiment and press **Cancel**. **Expect** "failed:
   cancelled", the normal look, and the demo paused or playing as before.
10. Help → Diagnostics → Overview → *Save a support bundle*. **Expect** an
    `experiments` section with the latest result of each.

### 15. Ease shapes and shake presets (A4.4, A4.3)

1. A dolly with three keys a few seconds apart. Select the first key; in
   the inspector set *Ease shape* to *Overshoot*. **Expect** the path in
   the viewport to go past the second key and come back; playback does the
   same. *Bounce*: the camera reaches the second key and moves back off
   it a few times. *Spring*: swings around it. *Shape amount* changes how
   much.
2. Right-click a key → *Ease* → star *Bounce*. **Expect** *Bounce* listed
   first from then on (also after a restart). *Copy ease* on one key,
   select two others, *Paste ease*: both get the same ease.
3. Save, close and open the project: the shapes are still there.
4. Inspector → *Shake*: pick *Walk*, play. **Expect** an up-and-down step
   rhythm; *Earthquake* shakes strongly; *Breathe* barely moves. Changing a
   slider shows "Custom".
5. Key *Intensity* at 0 at the start and at 1 two seconds later (diamond).
   **Expect** the shake to fade in.
6. Moments panel → add a kill as a marker; *Shake* → *Explosion hit*.
   **Expect** a jolt at the marker that dies out in about half a second;
   untick *kill* and it is gone.
7. Record the same 5 seconds twice. **Expect** identical frames (the shake
   depends only on the time).

### 16. Moments: margins, stars, filters, queue (A3.2)

1. Play a demo with kills; Moments panel. **Expect** the margins "3.0 s
   before / 2.0 s after". Double-click a kill: in / out is 3 s before to
   2 s after the kill, and the playhead jumps to the in point.
2. Change the margins to 1 s / 1 s; clip another kill: 2 s long. Restart
   the game: the margins are kept.
3. Click the **-** in front of a kill: it turns into a star. Right-click:
   rating ***, own margins 5 s / 0.5 s; *Make clip*: 5.5 s. Save, reopen
   the project: star, rating and margins are still there.
4. Filters: untick Kills (kills disappear), pick a player (only their kills
   and deaths), *Favourites* (only starred), rating "*** or more".
5. *Queue all N for rendering*. **Expect** N jobs in the Render Queue,
   each named "... moment NN: ..." and covering its clip; run two and check
   the videos start and end at the margins.
6. Right-click a plain kill → *Make cinematic*: slow motion and chase /
   eyes cuts as for trickshots.

### 17. Recording destinations (A7.1)

1. Game at 1920 x 1080. Recording panel → *Destination* → *YouTube 1080p*.
   **Expect** format H.264 MP4, 60 FPS, quality 16, no warning; record 5 s.
2. *YouTube 4K*. **Expect** an orange note: the game renders 1920 x 1080,
   the destination wants 3840 x 2160. Set the game to 3840 x 2160 (if the
   monitor allows) and the note goes away.
3. *Vertical 1080 x 1920*: the note says to record 16:9 and crop.
4. *Editing master* without FFmpeg: the panel lists "needs FFmpeg" as an
   error. Change the frame rate by hand: the *Destination* shows "Choose
   where it goes ..." again.

### 18. Rebindable shortcuts (A2.3)

1. Without touching Controls, check the usual keys: Space, ← / →
   (Shift: 1 s), Home / End, ↑ / ↓, I / O, K, M, Ctrl+Z / Ctrl+Y, Ctrl+K,
   ?, 1–9, and with an object selected G / R / S / F / Del / Esc / Ctrl+D.
   **Expect** the same as before.
2. Settings → *Controls*: search "marker", click **M**, press **J**.
   **Expect** J adds a marker, M does nothing; the ? window and Ctrl+K show
   J.
3. Give *Add a key from the view* the key **J**. **Expect** "J is already
   used by: Add a marker" with *Swap* / *Replace*. *Swap*: K adds markers,
   J adds keys.
4. *Reset all*; *Keys like* → *Blender-like*: I adds a key, Ctrl+Home
   sets the in point, F3 opens the palette.
5. *Copy keys*, change something, *Paste keys*: back to the copied keys.
   Copy some other text and *Paste keys*: "no keys", nothing changes.
6. Restart the game: the keys are kept.
7. While the "press a key" window is open, Space does not play.

### Extended (later releases)

* Rewind correctness: a frame reached by seeking backwards must equal the
  same frame reached by playing forwards (capture both and diff).
* Actor determinism: the same actor pose at the same time after any seek.
* Render-pass alignment: every pass of a frame shares camera, time and
  scene state (diff edges of the beauty and matte passes).
