# Development status

Persistent notes so development can continue across sessions. Update this
file with every significant change.

_Last updated: 2026-12-02 — Studio 2.0 started (unreleased): IW4Studio
analysed, Texture Studio in the launcher (see below). Before that:
v0.6.1 (film sets use the standard game files
unless a mod is chosen, and record no demos of themselves; 0.6.0:
automatic updates from GitHub Releases; 0.5.1: film sets load again,
editor UX found while testing in the game). Audit findings and their verification state:
[docs/BACKLOG.md](docs/BACKLOG.md); comparison with other tools:
[docs/COMPETITIVE.md](docs/COMPETITIVE.md)._

### Handoff (read first)

* **Ultimate cinematic track (2026-12-11, branch
  `claude/ultimate-cinematic`, unreleased):** the plan with one ID per
  item (A0 … B6.3) and its phases is
  [docs/CINEMATIC_PLAN.md](docs/CINEMATIC_PLAN.md); the FartTool
  comparison has a "Plan item" column. **Phase 1 (A0, Experiments) is
  Windows-built** (Help → Experiments; docs/TESTING.md §14; the client
  with it is installed in the cinematic copy, 2026-12-11 12:15). Baseline on this machine: MSVC
  build of the client DLL, launcher and tests green; 219 C++ test cases
  (65,597 checks), 7 Blender add-on tests, 8 GSC tests and the After
  Effects export tests pass (227 / 68,570 with the experiments). GCC / MinGW are not installed here: the
  `-Werror` GCC build runs in the Linux CI job only. Done on this branch
  and **waiting for Roman's in-game check** (docs/TESTING.md §5.5–5.9,
  §7a): colour from a demo's first frame (patch 0003), demo switching
  across maps (no crash), no file handle per backward seek, the timeline
  refit to a shorter demo, MP4 without FFmpeg (Windows' H.264 encoder).
  Computer use is not used for in-game checks any more: every check is a
  numbered step in docs/TESTING.md for Roman.

* **Studio 2.0 (2026-12-02, unreleased):** the plan is MASTER_PLAN.md.
  IW4Studio (PS3 only; MIT) was cloned next to this repository, built and
  tested (docs/IW4STUDIO_ANALYSIS.md); nothing of it is copied. Phase 3,
  the first vertical slice, is **Texture Studio** in the launcher:
  `core/src/iwi.cpp` (PC IWI reader/writer), `core/src/picture.cpp`,
  `core/src/textures.cpp`, `launcher/src/TextureIndex.cpp`,
  `launcher/src/TextureStudio.cpp`. Unit-tested, including opt-in tests on
  the real installation (TEST_MATRIX.md). **Not yet done:** the page has
  not been looked at on screen, and the in-game check (docs/TESTING.md
  section 10: replaced Intervention skin in the Sniper showcase, `fs_debug 1`
  for the archive order and `userraw` winning) has not run, because the
  user was playing. Do that before releasing it.
* **Tool locations on the development machine:** .NET SDK 11.0.100 in
  `%LOCALAPPDATA%\Microsoft\dotnet` (IW4Studio only), LLVM in
  `C:\Program Files\LLVM` (IW4Studio's ShaderConvert), Python 3.12 as `py -3`.

* **Releasing (since 0.6.0):** users get new versions automatically from
  GitHub Releases (launcher/src/Updater.hpp). To release: bump the version
  in `CMakeLists.txt` and `core/include/iris/version.hpp`, write its
  `## X.Y.Z — date` section in CHANGELOG.md (it becomes the release notes),
  build and check in the game, refresh the root binaries
  (`tools/build.ps1`, `tools/package.ps1`, `bash tools/update-prebuilt.sh`),
  commit, push, then `git tag vX.Y.Z` and `git push origin vX.Y.Z`. The
  *release* job publishes the CI-built package and SHA256SUMS.txt only when
  both build jobs pass and the tag matches CMakeLists.txt. Never re-use or
  move a tag: launchers compare versions, a changed package under an old
  tag would not reach anyone.
* **Repository settings (2026-11-27):** a tool to use, not an open project.
  No collaborators; pull requests only from collaborators; wiki, projects,
  discussions and commit comments off; issues open for bug reports;
  **releases are immutable** (a broken release is fixed by a new version,
  never by replacing its files); rulesets block deleting / force-pushing
  the default branch and moving or deleting `v*` tags (creating new tags
  is allowed, so releasing works); outside contributors' workflows need
  approval. See CONTRIBUTING.md.

* **In-game testing is possible on the development machine** (Windows 11,
  Steam MW2 with IW4x, Visual Studio 2022 Build Tools, CMake, Python 3.12):
  `tools/build.ps1` builds everything with MSVC; the launcher at the
  repository root installs `client/` into the cinematic environment
  (`%LOCALAPPDATA%\IW4Iris\game`), and the game can be driven and observed
  there. Runtime results go into docs/BACKLOG.md with their evidence.
* **Film set loading screen (F-48, fixed in 0.5.1):** every film set stayed
  on the loading screen because layer 1 of the offline guard dropped
  loopback packets that IW4x sends through `Sys_SendPacket`. Reproduced in
  the game with 0.5.0; the loopback trampoline is in
  `IrisOfflineGuard.cpp`. Before 0.5.1 no film set ever reached the game
  view, so **every Director-mode feature (actors, props, effects, motion
  graphics in a set) is still unverified in the game**.
* **Verified in the game with 0.5.1:** film set from the main menu
  (Highrise) and while a modded server's demo played (Afghan); template
  actor spawned; *Reload set* precached the rifle and rebuilt the actor
  holding it; demo opened with the new Play button; panels docked after an
  update. The demo's mod folder (`fs_game`) staying active in a film set
  started after it is resolved in 0.6.1 (F-56): standard game files unless
  a mod is chosen, verified in the game.
* **Earlier user results:** the Director Mod compiles and answers in the
  game (0.3.1 scripts: "Director Mod ready: protocol 2", 48 models
  precached on mp_highrise); a 1248 s demo plays, indexes, fits the
  timeline and seeks backwards (user logs of commit c499116).
* **Engine bindings used for players / moments:** only IW4x's size-checked
  structures (`cg_s::snap`, `snapshot_s::clients / entities`, `centity_s`
  prev / next states, `cg_s::frameInterpolation`, `playerState_s`, entity
  flags `EF_DEAD / EF_CROUCHING / EF_PRONE / EF_ADS`, `ET_EVENTS +
  EV_OBITUARY`, `ENTITYNUM_NONE`). No new addresses.
* **Angles (0.5):** `iris/sync` (kill feeds, sync suggestion, scene-time
  shift), `Project::angles`, `CameraCut::angle`, `RenderJob::angle`.
  DemoControl's clock (`SetClock`) moves an angle's scene time onto the
  main demo's; everything that works in scene time (playhead, seeks,
  moments, captures) follows. `Session::loadedAngle` says which recording
  plays (identified by path per demo generation); a project with angles
  never replaces its main demo. Unverified: obituaries reach every client
  (kill feeds match), one server session shares the server clock.
* **BeatSync (0.5):** `iris/audio` (WAV, peaks, onsets, tempo, Ellis DP
  beat tracking: tested on synthetic click tracks only), `iris/beatsync`
  (beats in file time, actions, `AudioForRange`), `Project::audio`.
  `IrisAudio.cpp` loads (WAV directly, else FFmpeg to mono s16le 44.1 kHz),
  analyses in a thread, previews through waveOut (mono, restarts when it
  drifts > 120 ms). Captures add the music through FFmpeg. Unverified: the
  preview in the game (waveOut next to the game's own sound), FFmpeg's
  `adelay=...:all=1` (FFmpeg >= 4.2) and `apad=whole_dur` (>= 4.2).
* **Unverified assumptions to check first with a real multi-player demo:**
  the snapshot client list holds every connected player; player entity
  `apos.trBase` carries the view pitch; obituary entities carry victim in
  `otherEntityNum` and killer in `attackerEntityNum`; the 3x analysis pass
  sees every snapshot at the user's frame rate.

## State

| Area | State |
| --- | --- |
| Core library (`core/`) | scene, Director reconciler, timeline navigation, fuzzy search, diagnostics, players, moments, preflight, angle sync, audio analysis and BeatSync, PC images (IWI) and Texture Studio rules; 211 test cases pass on Windows (MSVC); 187 passed on Linux (GCC 13, `-Werror` with `-Wconversion -Wshadow -Wpedantic`) and under ASan / UBSan |
| Director Mod (`mods/iw4iris_director`) | **runtime-tested (start only):** compiles at map load and answers "ready: protocol 2" with its precache (user logs, 0.3.1 scripts; and in the game here with 0.5.0). Requests (actors, props, effects) not yet exercised: until 0.5.1 the game never joined a film set (F-48) |
| Director bridge, graphics renderer, Director / motion graphics editor | implemented; cross-compile warning-free; **never run in the game** |
| IW4x component (`engine/iw4x/`) | implemented; **cross-compiles and links** into IW4x `912099b7c405` with IW4x's `-Werror` flags; **builds with MSVC in the Windows CI job** (client DLL since run 3); **runs in the game** (0.5.0 here: editor, start screen, scene wizard, film set start, diagnostics; users: demos, camera, seeking) |
| Launcher (`launcher/`) | **runtime-tested on Windows:** environment setup, Director Mod install, *Update & Launch* (user logs; and here with 0.5.0); automatic update end-to-end verified (0.6.0 → 0.6.1). Texture Studio: built warning-free, logic unit-tested, page not yet seen on screen |
| Blender add-on | helpers tested against the C++ exporter; not run inside Blender |
| After Effects script | generated and structure-tested; not run in AE |
| Windows (MSVC) build | GitHub Actions `windows-2022` job runs `tools/build.ps1`: green since run 5 (455594a) except runs 20 to 23 (C4459, fixed in a9fa81b); runs 24 to 29 green (angles, coverage, BeatSync): client DLL, launcher and tests built with Visual Studio 2022, the test suite runs and passes on Windows, the package is uploaded as an artifact |
| Win32 test binary | cross-compiles; runs and passes on Windows in the CI job (MSVC build); Wine does not run in the container |

## How the current binaries were produced

**Since 0.5.1 (Windows, MSVC):** `toolsuild.ps1 -Configuration Release`
(tests included), `tools\package.ps1`, then `bash tools/update-prebuilt.sh`
on the development machine, after the in-game checks in docs/BACKLOG.md
(F-45, F-48 to F-51). The version comes from `CMakeLists.txt`.

**Up to 0.5.0 (Linux container, MinGW cross-build):**

```
apt-get install g++-mingw-w64-i686-posix gcc-mingw-w64-i686-posix   # GCC 13
# mingw-w64 13 headers/libs (Ubuntu archive, arch-independent):
dpkg -i --force-depends mingw-w64-common_13.0.0-2ubuntu1_all.deb mingw-w64-i686-dev_13.0.0-2ubuntu1_all.deb
# premake5 5.0.0-beta8 (GitHub release) and UASM (built from github.com/Terraspace/UASM) on PATH
tools/cross/build-all.sh          # or step by step:
tools/iw4x-overlay.sh <iw4x-checkout>
tools/cross/build-iw4x.sh <iw4x-checkout> release
cmake -S . -B build/win32 -DCMAKE_TOOLCHAIN_FILE=tools/cross/mingw32.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/win32
tools/package.sh <iw4x.dll> "build/win32/launcher/IW4Iris Launcher.exe"
tools/update-prebuilt.sh      # refresh the prebuilt binaries at the repository root
```

Pitfalls met (all handled by the scripts now):

* IW4x needs mingw-w64 ≥ 13 headers (Ubuntu 24.04 has 11).
* GCC 13 needs `std::ceilf` shims, a non-fatal "#pragma once in main file"
  for the PCH and suppression of known libstdc++ false positives — GCC ≥ 14
  needs none of this.
* Do **not** pass `UASM=...` on the make command line: make exports it,
  and UASM reads its options from the `UASM` environment variable.
* `FORCE_INCLUDE` on the make command line reaches every sub-make, so the
  dependencies are built first without it (two-phase make in the script).
* Component `.cpp` files are prefixed `Iris*` because IW4x already has
  `Runtime.cpp`, `Clock.cpp`, `Engine.cpp` and `Session.cpp`; premake puts
  all objects in one directory. After renaming sources, delete stale
  `obj/.../*.d` files that mention `IW4Iris/`.

## Decisions needed (Roman)

Choices this repository does not make on its own (the cinematic brief,
section 7). Each one blocks only its own item.

1. **A1.2 — 64-bit IW4x.** IW4Iris builds the 32-bit client at the pinned
   revision. Supporting a 64-bit client would change every engine binding
   and the offline guard. Research note to come (docs/PLATFORM_64BIT.md);
   until then: not supported, and the launcher says so.
2. **A1.3 — IW4M.** What it is and whether it may be used offline is not
   known here yet; not planned until it is written up.
3. **A1.5 — ReShade.** A guided install would download from reshade.me
   (after consent, with version and checksum shown). Is that wanted, or
   only detecting a ReShade the user installed themselves?
4. **A6.4 — skies.** Bundling a few CC0 HDR skies (e.g. Poly Haven) in
   releases, or only a "use your own HDRI" field?
5. **Releasing this branch.** Not before the in-game checks listed in the
   hand-off pass. No version bump, tag or release is made from here.
6. **Bones in demos.** IW4x declares `Com_GetClientDObj` and
   `DObjGetBoneIndex` but uses neither (parameters unnamed). Allow them
   (with an in-game signature check), or keep bone cameras and attached
   trackers to film sets? (docs/CINEMATIC_PLAN.md, research notes.)
7. **New engine addresses.** None requested so far. Any item that turns
   out to need one stays Blocked with its research note in
   docs/CINEMATIC_PLAN.md and is listed here.

## Next steps (priority order)

0. **Texture Studio in the game** (docs/TESTING.md section 10), then
   release it; then Phase 4 of MASTER_PLAN.md (fastfile browser through
   OpenAssetTools' unlinker).
1. **In-game confirmation of the film set start** (user is testing): the
   map loads, iw4iris.log shows "Director Mod ready". If not, the log shows
   the last step reached.
2. **Milestone A in the game** (docs/TESTING.md §1–§6): camera override,
   editor, recording of real frames.
3. **Demo Director in the game** with a real multi-player demo: player
   list complete, names / teams right, eyes / chase cameras stable,
   moments (kills) found, the analysis pass returns to its start.
3a. **Angles in the game** (§5a) with two demos of one match: the
   suggestion, a kill at its marker in both, switching, Queue per angle.
3b. **Music in the game** (§5b): preview heard in time, beats on real
   music, music in recorded MP4 / next to PNG sequences.
4. **Milestone B** (§8): an actor spawns, animates, holds a weapon, is
   deleted and respawned.
5. **Motion graphics in the game** (§9): is a matching depth buffer bound
   at present time? If not, research a scene-stage draw.
6. Then: checkpoint rewind research (needs a way to restore client and
   cgame state; IW4x does not offer one), bone cameras (DObj bone
   bindings), render passes, persistent GPU buffers (F-06) after profiling.

## Conventions

* Core code: 4-space indent, `iris::` namespace, no engine knowledge.
* Component code: IW4x style (2-space indent), `IW4Iris::` namespace,
  files `Iris*.cpp`; all game access through `IrisEngine.cpp`.
* Never add an engine address IW4x does not already declare and use. The
  one address the component writes out itself, `0x6CAF080`
  (`GfxCmdBufSourceState`), is the one IW4x's `Renderer::ListSamplers`
  uses, and its contents are validated every frame before use.
* The Director Mod is IW4Iris' own code; iw4cine has no licence and was only
  studied.
* Every feature is listed in FEATURE_MATRIX.md with an honest status.
