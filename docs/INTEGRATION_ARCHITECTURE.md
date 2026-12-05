# Integration architecture — IW4Iris Studio 2.0

How the asset studios join the cinematic tool. The guiding decision, from
`docs/IW4STUDIO_ANALYSIS.md`: IW4Studio is a PS3 program, so its features
are rebuilt for PC on verified PC formats and PC tools, inside IW4Iris'
existing structure, one complete vertical slice at a time.

## Layers

```
┌──────────────────────────── launcher (Windows, D3D9 + ImGui) ─────────────────┐
│  Home · Projects · STUDIO: Textures (…Models, Weapons, Menus later) · Setup    │
│  desktop studio host: browses game data, edits, installs into the environment │
└───────────────┬───────────────────────────────────────────────┬───────────────┘
                │ core (game independent, unit-tested)          │ environment
                │ iwi · picture · textures · project · scene …  │ %LOCALAPPDATA%\IW4Iris\game
┌───────────────┴───────────────────────────────┐   ┌───────────┴───────────────┐
│ engine/iw4x/src (IW4Iris component of IW4x)   │   │ userraw\images\*.iwi      │
│ in-game editor: cameras, demos, Director,     │◄──┤ userraw\maps\mp\… (GSC)   │
│ timeline, recording, motion graphics          │   │ iw4iris\projects, textures│
└───────────────────────────────────────────────┘   └───────────────────────────┘
                ▲ reads (never writes)
     game folder: main\*.iwd, zone\*.ff, iw4x.exe
```

* **core** holds every format reader/writer and every rule that does not
  need Windows: `iris::iwi` (PC images), `iris::picture` (PNG/JPEG/BMP/TGA),
  `iris::textures` (names, search order, replacements, the override list).
  Tested by `iw4iris_tests` on Windows and Linux CI; real-data tests run when
  `IW4IRIS_IWI_SAMPLES` / `IW4IRIS_GAME_FOLDER` point at local game files
  (never in public CI).
* **launcher** is the desktop studio host. It already owns the environment
  (setup, repair, update), so it is where game data is browsed and edited
  while the game is closed. `TextureIndex` lists archives; `TextureStudio`
  draws the page.
* **engine component** is the in-game editor. Assets edited in the launcher
  reach it through the environment's search path; nothing is injected into
  the running game.
* **environment** is the only place anything is written. The launcher's
  manifest (`iw4iris-environment.json`) records what setup created;
  `iw4iris\textures\overrides.json` records texture replacements with their
  fitted pictures, so a repair or reinstall writes them again.

## Studio workflow (every editor follows it)

| Step | Texture Studio (first slice) | Later editors |
|---|---|---|
| Browse | 18,929 textures from 58 archives and a loose-file folder, in the order IW4x searches them, search words, quick filters (weapons, emblems, calling cards, loading screens, HUD, vehicles, replaced) | assets from fastfiles via OpenAssetTools' unlinker output |
| Preview | exact decode, colour/alpha/R/G/B views, zoom, pixel values, source archive and duplicates | model/animation viewport, menu preview |
| Edit | replace with a picture (file dialog or drop), or edit in the user's picture editor with save-watching | property editors, text editors |
| Save / build | encode IWI in the original's format, flags and version | ZoneBuilder for assets that must live in a zone |
| Install | `userraw\images\<name>.iwi` in the environment, listed in `overrides.json` | `userraw\` or an environment-owned mod folder |
| Load in IW4x | the cinematic copy finds it first | same search path |
| Verify | in-game: the film set shows the new texture | same |
| Use in a cinematic | the actor / prop / screen that uses the texture is filmed | same |
| Undo | Restore original removes the file and the record | same |

## Safety

* The game folder and its archives are opened read only; the only writes go
  to the environment and to files the user picks in a save dialog.
* Overrides that IW4Iris did not create (a `.iwi` the user copied into
  `userraw\images` by hand) are shown and never overwritten or deleted.
* Files are written next to their target and moved over it, so a crash
  never leaves half a texture.
* Asset preview never runs scripts. External tools (OpenAssetTools,
  ZoneBuilder) will only run on an explicit user action, on files in the
  environment, and are never downloaded automatically.
* No multiplayer feature is touched: the cinematic copy stays offline (the
  offline guard drops all non-loopback traffic).

## Interoperability with the cinematic tools

* A replaced texture is visible in film sets, demos played in the cinematic
  copy, recordings and motion-graphics shots, because all of them render
  through the same game.
* Projects do not embed textures (they would carry game-derived pixels);
  they reference texture names, and the environment provides them.
* The launcher's Diagnostics page lists how many replacements are installed.

## Next slices

1. **Fastfile browser (read only)**: run OpenAssetTools' unlinker on a
   chosen zone into the environment's work folder, list the assets and their
   dependencies (the dependency graph IW4Studio has, rebuilt on PC data).
2. **Raw files and GSC**: open/edit menu and script text that IW4x already
   loads from `userraw`.
3. **Weapon properties**: weapon files as text, written to `userraw`,
   checked in the Director's weapon showcase.
4. **Models**: preview of XModels exported by the unlinker.
