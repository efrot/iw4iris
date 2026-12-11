# Compatibility

The machine-readable summary is `compatibility/manifest.json`.

## Targeted IW4x revision

| | |
| --- | --- |
| Repository | https://github.com/iw4x/iw4x-client |
| Commit | `912099b7c405c8083df3c4bac049693915086dae` (2026-11-22) |
| Base executable | `iw4x.exe` from the iw4x-rawfiles (`iw4mp_ceg.exe` marker at `0x6F9358`, checked by IW4x's `DllMain`) |
| Pinned as | the `external/iw4x-client` submodule |

The cinematic client is IW4x at this commit plus `engine/iw4x/patches/` and
the IW4Iris component. Another IW4x revision may move or remove the
bindings below; the overlay scripts warn when the checkout differs.

**Runtime status: none of the engine integration has been tested in the
game by the IW4Iris authors yet** (the development environment has no
copy of the game). Everything below compiles and links against the pinned
IW4x; the "needs runtime verification" column says what has to be confirmed
in the game (procedures in `docs/TESTING.md`).

## Engine bindings used

IW4Iris adds **no engine address of its own**. Each binding is declared by
IW4x at the pinned revision; the "IW4x reference" column shows where IW4x
declares and uses it.

| Binding | IW4x reference | Used for | Needs runtime verification |
| --- | --- | --- | --- |
| `Game::cgArray` (`cg_s`, 0x7F0F78) `.refdef.view` | `Game/Client.cpp`; `Structs.hpp` `static_assert(offsetof(cg_s, refdef) == 0x6A778) // CONFIRMED CORRECT`; read by `Rumble.cpp` | camera read / override | that the override at the hook below reaches the main scene render |
| `cg_s::clientNum`, `predictedPlayerState.origin` | `Structs.hpp` | demo player, presets | — |
| Call site 0x486DEC (`R_EndDobjScene` in `CG_DrawActiveFrame`) | hooked by IW4x `Rumble::CG_SetRumbleReceiver`, which reads `refdef.view.org` | where the view is overridden (via the patch) | see above; FX culling and view-model placement happen earlier and still use the game's view |
| `Game::clients` (`clientActive_t`, 0xB2C698) `.serverTime`, `.snap.serverTime`, `.mapname` | `Game/Client.cpp`, `Theatre.cpp` (`AdjustTimeDelta`) | demo time, map name | — |
| `Game::cls` (`clientStatic_t`, 0xA7FE90) `.realtime` | `Game/Client.cpp`, `Theatre.cpp` | pause (hold) and forward seek (advance) | that holding / advancing it pauses / skips demo playback |
| `Game::clientConnections` (0xA1E878) `.demoplaying`, `.demoName`, `.serverAddress`, `.demofile` | `Theatre.cpp` (`AssertOffset(... demoplaying, 0x40194)`) | demo state, offline session check; the demo file handle closed before a demo restarts (the engine's `demo` command does not close it) | — |
| `Game::FS_FCloseFile` | `Game/FileSystem.hpp`; `ClientCommand.cpp`, `Debug.cpp` | closing the playing demo's file before a restart | — |
| `Game::dvar_t` `.type`, `.flags`, `.description`, `.current`, `.latched`, `.reset`, `.domain` (enumeration, integer, value) | `Game/Structs.hpp`; `Dvar.cpp` (writes `latched`, reads `domain.enumeration`) | Experiments (A0): describing dvars and setting them from text, typed by the dvar | — |
| `Components::Logger::PipeOutput` around `Command::Execute(…, true)` | `Logger.cpp`; `RCon.cpp` (`RConExecutor`) | Experiments: the game's own `dvarlist` output, captured | that `dvarlist` prints one dvar per line (the raw text is kept) |
| `GfxCmdBufSourceState` (0x6CAF080) `.input.codeImages[TEXTURE_SRC_CODE_FLOATZ]`; `GfxImage` `.name`, `.width`, `.height`, `.texture.map` | `Renderer.cpp` (`ListSamplers` reads `codeImages` and their names); `Friends.cpp`, `MapDump.cpp` read `texture.map` | Experiments (depth): the renderer's float depth image, read back on the render thread at present time | **what the experiment answers**: whether the image still holds the frame's depth when the frame is presented |
| `Game::DB_FindXAssetEntry(ASSET_TYPE_COMWORLD, "maps/mp/<map>.d3dbsp")`, `ComWorld::primaryLights` | `Renderer.cpp` (`DrawPrimaryLights`) | Experiments (lights): the map's primary lights | — |
| `Game::cg_entitiesArray` `.entity.prevState.eFlags`, `.nextState.lerp.eFlags`; `Game::EF_NODRAW` | `Game/Client.cpp`; `Debug.cpp` names `EF_NODRAW` | Experiments (hide one player): **written**, only while the experiment runs in a demo or film set and cleared afterwards | **what the experiment answers**: whether the cgame skips an entity carrying the flag |
| `Game::sv_running`, `Game::DB_IsZoneLoaded`, `Components::FastFiles::Ready` | `Game/Dvars.cpp`, `Game/Database.cpp`; `Dedicated.cpp`, `QuickPatch.cpp`, `AssetHandler.cpp` | whether the main menu is back (`ui_mp` loaded, nothing loading, no local server) before a demo of another map starts | — |
| `Game::cg_entitiesArray` (0x8F3CA8) `.entity.pose.origin`, `.nextValid`, `.nextState.eType` | `Game/Client.cpp` (`CG_GetEntity`) | orbit / follow targets, player list | that `pose.origin` is the interpolated origin |
| `Game::CL_GetClientName` (0x4563D0) | `Game/Client.cpp` | player names | — |
| `Game::CL_IsCgameInitialized` (0x43EB20), `CL_GetLocalClientConnectionState` | `Game/Client.cpp`, `Discord.cpp` | readiness | — |
| `Game::Sys_SendPacket` (0x60FDC0) | `Game/System.cpp`; used by `Network::SendRaw` | **hooked** by the offline guard: packets to network addresses are dropped; NA_LOOPBACK / NA_BOT / NA_BAD go to the original through a trampoline holding its first instruction (`A1 xx xx xx xx`, `mov eax,[moffs32]`, checked at install; disassembled from the game executable, 2026-11-26) | that the first instruction is 5 position-independent bytes (checked; without it every packet is dropped and film sets cannot load, shown in Diagnostics); verified in the game: film sets join their local server |
| `Game::fs_gameDirVar` (0x63D0CC0) | `Game/Dvars.cpp`; `ModList.cpp` (Mods menu) | the film set's game files (standard or a chosen mod), set right before its map loads | that the map load restarts the file system with it, as IW4x's Mods menu relies on |
| `Game::Sys_Milliseconds` (0x42A660) | `Game/System.cpp`, `Theatre.cpp` | render-clock self check | `Clock::Verify` checks at run time |
| `Game::com_timescale` (0x1AD7920) | `Game/Dvars.cpp` | playback speed | — |
| `Game::Dvar_FindVar`, `Dvar_SetBool/Float/Int/String` | `Game/Dvars.cpp` | all dvar access | — |
| `Game::fs_basepath` | `Game/Dvars.cpp`, `FileSystem.cpp` | IW4Iris folder | — |
| `Game::Key_IsCatcherActive` (`KEYCATCH_CONSOLE`) | `Game/Functions.cpp` | console passthrough | — |
| `Game::CL_DrawStretchPicPhysical`, `sharedUiInfo->assets.whiteMaterial` | `Game/Client.cpp`; used by `Toast.cpp` from the `RENDERER` pipeline | capture sync tags | that the tag reaches the back buffer unmodified (measured each capture) |
| `Utils::Huffman::Decompress` | `Utils/Huffman.cpp`; used by `Huffman.cpp` for `CL_ParseServerMessage` | demo index | — |
| `Renderer::OnBackendFrame`, `OnDeviceRecoveryBegin/End`, `Width/Height` | `Renderer.cpp` (stub in `RB_SwapBuffers` before `Present`) | editor drawing, back-buffer capture, device reset | that the back buffer holds the finished frame |
| `Window::OnCreate`, `Window::GetWindow` | `Window.cpp` | editor input | — |
| `Scheduler` `MAIN`, `RENDERER`, `OnGameShutdown` | `Scheduler.cpp` | per-frame logic, 2D tags, shutdown | — |
| `Command::Add`, `Command::Execute` | `Command.cpp` | console commands, `demo` (run synchronously inside `iw4iris_demo`), `disconnect` | — |
| `Dedicated::IsEnabled`, `ZoneBuilder::IsEnabled` | | the component stays off on servers / ZoneBuilder | — |
| `RawMouse::IN_Frame`, `IN_MouseMove`, `IN_RecenterMouse` | `RawMouse.cpp` (wraps every call site) | gated by the patch while the editor has the mouse | — |
| `Components::GSC::Script::AddFunction` | `GSC/Script.cpp` (names lower-cased; `Common_GetFunctionStub` resolves them) | the Director builtins | that the mod compiles and calls them |
| Custom script loading from `scripts/`, `scripts/mp/`, `scripts/mp/<map>/`, `scripts/mp/<gametype>/` (`init` / `main`) | `GSC/Script.cpp` `LoadCustomScripts` | starts the Director Mod | that `userraw/scripts/mp` is found |
| `Game::Scr_GetNumParam`, `Scr_GetString`, `Scr_GetInt`, `Scr_GetFloat`, `Scr_AddInt`, `Scr_AddFloat`, `Scr_AddString`, `Scr_MakeArray`, `Scr_AddArray` | `Game/Script.hpp`; arrays as in `Maps::GSCr_GetMapList` | builtin parameters and results | — |
| `Game::DB_EnumXAssets`, `DB_GetXAssetName`, `XAssetType::ASSET_TYPE_XMODEL / XANIMPARTS / WEAPON / FX` | `Game/Database.hpp`; used by `ZoneBuilder` (`listassets`) | the asset libraries and manifest validation | — |
| `Game::UI_UpdateArenas`, `arenaCount`, `ArenaLength::NewArenas` | `Maps::GSCr_GetMapList`, `ArenaLength.hpp` | map browser | — |
| `Game::SEH_StringEd_GetString` | `Game/Functions.hpp` | localised map names | — |
| `Components::FastFiles::Exists` | `FastFiles.cpp` | installed-map check | — |
| `Game::G_TraceCapsule`, `bounds_origin`, `ENTITYNUM_NONE`; `CONTENTS_SOLID = 1` | `Game/Game.hpp`, `Structs.hpp`; used by `Missile.cpp` | placement, snap to ground (film sets) | — |
| `Game::GfxCmdBufSourceState` at `0x6CAF080` (`sceneDef.time`, `viewParms3D`) | the address IW4x's `Renderer::ListSamplers` uses; struct in `Structs.hpp` | graphics frame sync, engine view / projection | checked every frame: used only when its camera matches the frame's |

GSC builtins of MW2 used by the Director Mod (stock game functions, as
used by the game's own multiplayer scripts and by MW2 cinematic mods):
`spawn("script_model")`, `setModel`, `scriptModelPlayAnim`,
`precacheModel`, `precacheMPAnim`, `precacheItem`, `loadFX`, `playFX`,
`getTagOrigin`, `getTagAngles`, `linkTo`, `unlink`, `enableLinkTo`,
`hide`, `show`, `hidePart`, `getWeaponModel`, `getWeaponHideTags`,
`getEntityNumber`, `getTime`, `strTok`, `getArrayKeys`, `closepopupMenu`,
`closeInGameMenu`, the `"menuresponse"` notify for the team menu. None has
been run by IW4Iris yet.

IW4x's Sentry crash reporting (`src/Sentry`) only starts when the build
carries a DSN (`--sentry-dsn`). IW4Iris builds pass none, so the reporter
is off and `sentry-crash.exe` is never started.

Address-free techniques (no game addresses involved):

* import-table patching of the executable's `timeGetTime`,
  `QueryPerformanceCounter` (render clock) and of the executable's and the
  DLL's `connect`, `sendto`, `WSAConnect`, `WSASendTo`, `listen`, `InternetOpenA/W`,
  `URLDownloadToFileA/W`, `WinHttpOpen` (offline guard);
* Direct3D 9 interfaces for back-buffer readback and drawing;
* window subclassing for input.

## Dvars

Used only when present; the editor checks every 2 s and lists them in
Help > Diagnostics. Controls whose dvars are missing say so.

| Purpose | Dvars |
| --- | --- |
| Playback / capture | `timescale`, `com_maxfps` |
| Cinematic cameras | `cg_thirdPerson`, `cg_thirdPersonRange`, `cg_thirdPersonAngle`, `cg_drawGun`, `cg_draw2D`, `cg_drawCrosshair`, `r_lodBiasRigid`, `r_lodBiasSkinned` |
| Colour | `r_filmUseTweaks`, `r_filmTweakEnable`, `r_filmTweakBrightness`, `r_filmTweakContrast`, `r_filmTweakDesaturation`, `r_filmTweakLightTint`, `r_filmTweakDarkTint`, `r_filmTweakInvert` |
| Depth of field | `r_dof_tweak`, `r_dof_enable`, `r_dof_nearStart`, `r_dof_nearEnd`, `r_dof_farStart`, `r_dof_farEnd`, `r_dof_nearBlur`, `r_dof_farBlur`, `r_dof_bias` |
| Sun (experimental) | `r_lightTweakSunColor`, `r_lightTweakSunLight`, `r_lightTweakSunDirection` |
| Fog | `r_fog` |

## Renderer capabilities

| Capability | Status |
| --- | --- |
| Back-buffer formats | `X8R8G8B8`, `A8R8G8B8` (others: the capture refuses with an error) |
| Multisampled back buffers | resolved with `StretchRect` before readback |
| Device reset during capture | the capture fails cleanly (frames would be missing) |
| Render size | the game's resolution (`r_mode`); off-screen rendering is not implemented |
| Render passes | beauty only |

## Demo formats

| Format | Support |
| --- | --- |
| IW4x `.dm_13` + `.dm_13.json` | listing, metadata, playback through the engine, record scan (snapshot times / offsets) |
| Retail / Steam demos | IW4x's `-retaildemo` / `-steamdemo` flags apply as in IW4x; not tested with IW4Iris |
| Black Ops / BO2 theater files | not applicable |

## Known limitations

* Backward seeks restart the demo and replay to the target (exact, but as
  slow as parsing up to the target).
* Freeze frames (speed 0) cannot be rendered offline yet: every output
  frame must advance the scene by at least 1 ms.
* Kill / event markers are manual; obituaries are delta-coded entity events
  in snapshots, which the record scanner does not decode.
* Things the engine computes before the view hook still follow the game's
  view: effect culling, the view model's placement (hidden in cinematic
  cameras), and model LOD (forced to maximum).
* Script-model animations start at their beginning and run at engine speed:
  no scrubbing, offsets, speed or blending; seeking restarts them at their
  clip. Animation and effect starts land on 50 ms server frames.
* Assets have to be precached when a film set's map starts; new characters,
  animations, weapons or effects used later appear after "Reload set".
* Motion graphics are drawn after post-processing (no map lighting, shadows,
  fog or DoF on them) and are occluded only when the depth check passes.
* Lights beyond the sun, render passes other than beauty, bone cameras and
  ReShade are not implemented (see FEATURE_MATRIX.md).

## Game file formats (PC)

IW4Iris reads the PC game's textures (`.iwi` in `main\*.iwd`, IWI version
8 and 9) and writes replacements in the same format; the format and how it
was verified are in [docs/PLATFORM_COMPATIBILITY.md](docs/PLATFORM_COMPATIBILITY.md).
PS3 files (as used by IW4Studio) are a different format and are never
loaded.

