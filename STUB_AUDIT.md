# Stub audit

Every place in IW4Iris' own code (`core/`, `launcher/src/`,
`engine/iw4x/src/`, `mods/`) where a feature is visible but does not do its
job, and how it is presented to the user. Searched on 2026-12-02 for
`TODO`, `FIXME`, `XXX`, `HACK`, `stub`, `not implemented`, `placeholder`,
`coming soon`, `unimplemented` and `dummy`, and by reading the editor's
disabled controls. Third-party code is not included.

| Where | What | How the user sees it | Misleading? |
|---|---|---|---|
| `core/src/recording.cpp:158-162` | Recording at a size other than the game's resolution | Validation error before recording: "Custom render sizes are not available yet: set the game resolution (r_mode) …" | No: refused with the way around it |
| `core/src/recording.cpp:186-192`, `engine/iw4x/src/IrisEditor.cpp:1826-1840` | Render passes other than Beauty (world only, players only, no weapons, weapons only, greenscreen, depth, normals, object ID) | Shown disabled with the tooltip "Not implemented for IW4x yet (needs renderer research)"; validation refuses them | No: disabled and labelled |
| `core/src/experiments.cpp` (catalogue entry `bones`), `engine/iw4x/src/IrisEditorDiagnostics.cpp` | "Bone positions in demos" experiment | Listed with "Blocked" instead of a Run button; the tooltip names the two bindings IW4x declares but does not use and that it is Roman's decision | No: labelled Blocked with the reason |
| `launcher/src/TextureStudio.cpp` | Cube maps and wavelet-compressed textures cannot be replaced | Replace buttons disabled, with "Cube maps and wavelet-compressed textures cannot be replaced yet." | No |
| `core/src/iwi.cpp` | Wavelet formats 6–9 and format 23 are not decoded (36 of 19,433 images) | Preview says "<format> textures cannot be shown yet" | No |

Hits that are not stubs: `core/include/iris/diagnostics.hpp:58` (redaction
placeholders in support reports, by design), `core/src/project.cpp:1192`
(comment about the schema-1 migration), `ToDouble` in `core/src/model.cpp`,
`ImGui::Dummy` (an ImGui layout call).

No function returns fake data, no button pretends to work, no test is
skipped to pass. Capabilities that need engine research are listed as
Blocked in `docs/BACKLOG.md` ("Blocked or planned capabilities").
