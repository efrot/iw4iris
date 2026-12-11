# Master plan — IW4Iris Studio 2.0

IW4Iris becomes a complete filmmaking studio for MW2 on PC: the cinematic
tools it already has (cameras, demos, Director, timeline, BeatSync,
recording, motion graphics) plus asset studios that do on PC what IW4Studio
does on PS3. Rules that hold in every phase:

* Nothing is claimed that has not been run; states follow
  `docs/IW4STUDIO_FEATURE_PARITY.md` (Planned → Implemented → Unit-tested →
  Runtime-verified → End-to-end verified, or Blocked).
* PC formats only, verified on PC files; PS3 code is reference, never loaded
  (`docs/PLATFORM_COMPATIBILITY.md`).
* The game folder is read only; the user's online game is never changed; no
  multiplayer cheats, no anti-cheat bypasses; no game assets in the
  repository, releases or public CI; no scripts run on preview.
* Working cinematic features are never traded for new ones.

Status on 2026-12-02 (version 0.6.1 released; Studio work on branch
`claude/iw4iris-cinematic-studio-lk8xpn`).

| Phase | Content | State |
|---|---|---|
| 0 — Audit and baseline | IW4Iris audit (Phase A: loading-screen hang, map restarts, panels, wizard, mod folders, ghillie, auto-update, repository lock-down, all runtime-verified and released in 0.6.0 / 0.6.1); IW4Studio cloned, built (22/22 projects after installing clang), tested (128/145; 16 failures need the author's PS3 files, 1 upstream defect) | Done |
| 1 — Analysis and architecture | `docs/IW4STUDIO_ANALYSIS.md`, `docs/PLATFORM_COMPATIBILITY.md`, `docs/INTEGRATION_ARCHITECTURE.md`, `docs/IW4STUDIO_FEATURE_PARITY.md` | Done |
| 2 — PC format foundations | IWI reader/writer (DXT1/3/5, uncompressed, cube maps), PNG/JPEG/BMP/TGA input, PNG output, archive index in the engine's search order | Unit-tested, verified on every image of a real installation |
| 3 — First vertical slice: Texture Studio | browse → preview → export → replace / edit externally → install into the environment → load in IW4x → see it in a film set → film it; restore | Implemented and unit-tested; **in-game verification next** |
| 4 — Fastfile browser | PC zone contents via OpenAssetTools' unlinker (run on demand), asset list, dependency graph, asset search | Planned |
| 5 — Text assets | GSC / raw files, localized strings, string tables, menus as text, written to `userraw` | Planned |
| 6 — Weapons and characters | weapon properties, camo / skin workflow on top of Texture Studio, character looks for the Director | Planned |
| 7 — Models, animation, effects | previews of models and animations exported by the unlinker; effect inspection | Planned |
| 8 — Build pipeline and maps | IW4x ZoneBuilder for assets that must live in zones; custom maps for film sets | Planned |
| 9 — Polish and release | performance passes, docs, release with auto-update | Continuous |

## Cinematic track

The "ultimate cinematic" track (FartTool 1.3.0 parity, then beyond it:
motion tracking and compositing, trickshot workflow, camera pro tools,
render passes) has its own plan with one ID per item (A0 … B6.3), its
phases 0 to 10, the choices made and the decisions needed:
[docs/CINEMATIC_PLAN.md](docs/CINEMATIC_PLAN.md). Branch
`claude/ultimate-cinematic` (from `claude/studio-texture-studio`).

The cinematic feature track keeps its own plan in `ROADMAP.md`; its open
items (render passes, custom render sizes, bone cameras, checkpoint
rewinding) stay listed there and in `docs/BACKLOG.md`.

## Where things are written down

| Question | File |
|---|---|
| What works, in detail | `FEATURE_MATRIX.md`, `FUNCTIONAL_INVENTORY.md` |
| What IW4Studio has and what we have | `docs/IW4STUDIO_FEATURE_PARITY.md` |
| What was run in the game, and how | `RUNTIME_VERIFICATION.md`, `docs/BACKLOG.md` (evidence column) |
| Which tests exist | `TEST_MATRIX.md`, `docs/TESTING.md` |
| Unfinished code paths | `STUB_AUDIT.md` |
| Speed | `PERFORMANCE_REPORT.md` |
| Day-to-day state and hand-off | `DEVELOPMENT_STATUS.md` |
| Changes per release | `CHANGELOG.md` |
