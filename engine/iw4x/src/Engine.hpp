// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// The IW4 engine adapter: the only code in IW4Iris that reads or writes game
// state. It uses nothing but the bindings the pinned IW4x revision itself
// declares and uses (Game::* in src/Game, Components::* in src/Components);
// COMPATIBILITY.md lists each one with where IW4x uses it. Every function
// here runs on the game's main thread unless noted.
#pragma once

#include <iris/camera.hpp>
#include <iris/experiments.hpp>
#include <iris/math.hpp>

#include <iris/moments.hpp>
#include <iris/players.hpp>

#include <optional>
#include <string>
#include <vector>

struct IDirect3DBaseTexture9;

namespace IW4Iris::Engine
{
  // ---------------------------------------------------------------- state

  bool IsCgameReady();        // cgame initialised and the client active
  bool IsDemoPlaying();
  int ConnectionState();      // Game::connstate_t
  bool IsServerRunning();     // a local server runs (a film set); the engine plays no demo then
  // The main menu is up and settled enough to start a demo from: no session,
  // no local server, the frontend's fast file (ui_mp) loaded, nothing loading.
  bool IsFrontendReady();
  // Starts a demo now; called from a console command (inside the command
  // buffer, where the engine's own commands run). The engine's "demo"
  // command opens the new file without closing the one that plays (one file
  // handle lost per restart, and the game has few), so that one is closed
  // first.
  void PlayDemoNow(const std::string& name);
  std::string DemoName();     // clientConnections->demoName (no extension)
  std::string MapName();      // clientActive_t::mapname

  int ClientServerTime();     // clientActive_t::serverTime (interpolated client time, ms)
  int SnapshotServerTime();   // the latest snapshot's server time
  int Realtime();             // clientStatic_t::realtime
  void SetRealtime(int value);

  // The view the game computed for this frame (cg_s::refdef), before any
  // override. Only meaningful from Hooks::OnViewReady.
  struct GameView
  {
    iris::Vec3 origin;
    iris::Mat3 axis;
    double tanHalfFovX = 1.0;
    double tanHalfFovY = 1.0;
    int width = 0;
    int height = 0;
  };
  std::optional<GameView> ReadView(int localClientNum);
  // Replaces the view origin, axis and field of view of this frame.
  void WriteView(int localClientNum, const iris::CameraState& camera);
  iris::CameraState ToCameraState(const GameView& view);

  int RenderWidth();
  int RenderHeight();

  // ---------------------------------------------------------------- entities

  struct PlayerInfo
  {
    int clientNum = -1;
    std::string name;
    iris::Vec3 origin;
    bool present = false;
  };
  std::vector<PlayerInfo> Players();
  // Every player the current snapshot lists or shows (demo or film set):
  // the client list gives slot, name and team; the player entities in the
  // snapshot give position, view angles (interpolated like the cgame does),
  // stance and life; the recording player comes from the predicted player
  // state (exact eyes). Main thread.
  std::vector<iris::PlayerObservation> ObservePlayers();
  // The kills the current snapshot announces (obituary event entities).
  std::vector<iris::KillObservation> ObserveKills();
  std::optional<iris::Vec3> EntityOrigin(int entityNum);
  int LocalClientNum();          // the demo's / game's own client number
  iris::Vec3 LocalPlayerOrigin();

  // ---------------------------------------------------------------- dvars

  bool HasDvar(const char* name);
  std::optional<float> GetFloat(const char* name);
  std::optional<int> GetInt(const char* name);
  std::optional<bool> GetBool(const char* name);
  std::optional<std::string> GetString(const char* name);
  std::optional<iris::Vec3> GetVec3(const char* name);
  // Range of a float dvar, when it has one.
  std::optional<std::pair<float, float>> FloatDomain(const char* name);

  // Dvar overrides remember the original value the first time a dvar is
  // changed through them, so RestoreAll() puts the game back exactly as it
  // was ("reset to defaults"). They return false when the dvar is missing.
  bool OverrideFloat(const char* name, float value);
  bool OverrideInt(const char* name, int value);
  bool OverrideBool(const char* name, bool value);
  bool OverrideVec3(const char* name, const iris::Vec3& value);
  bool OverrideColor(const char* name, const iris::Vec3& rgb, float alpha = 1.0f);
  void Restore(const char* name);
  void RestoreAll();
  std::vector<std::string> OverriddenDvars();

  // ---------------------------------------------------------------- commands

  void Execute(const std::string& command);  // through the game's command buffer
  std::string BasePath();                    // fs_basepath

  // ---------------------------------------------------------------- experiments (A0)

  // Everything the game knows about a dvar: type, current / reset / latched
  // value as text that sets it back exactly, domain, flags, description.
  iris::DvarDescription DescribeDvar(const char* name);
  // Sets a dvar from text, typed by the dvar ("1", "0.5", "0 1 0 1", an
  // enum name or index), remembered like the overrides above. False (and
  // the reason) when the dvar is missing or the text does not fit it.
  bool OverrideFromText(const char* name, const std::string& text, std::string* error = nullptr);
  bool IsOverridden(const char* name);
  // Runs a console command at once and returns what it printed (IW4x's own
  // way, RCon.cpp: Logger::PipeOutput around Command::Execute). Main thread.
  std::string ExecuteCaptured(const std::string& command);

  // One of the renderer's code images (TEXTURE_SRC_CODE_*), as IW4x's
  // r_listSamplers lists them. Render thread.
  struct CodeImage
  {
    std::string name;
    int width = 0;
    int height = 0;
    IDirect3DBaseTexture9* texture = nullptr;
  };
  constexpr int kCodeImageFloatZ = 15;  // TEXTURE_SRC_CODE_FLOATZ
  std::optional<CodeImage> RendererCodeImage(int index);

  // The loaded map's primary lights (as IW4x's r_drawLights reads them).
  struct PrimaryLight
  {
    int index = 0;
    int type = 0;
    bool shadows = false;
    iris::Vec3 origin, direction, colour;
    double radius = 0.0;
    double cosHalfFovOuter = 0.0, cosHalfFovInner = 0.0;
    std::string definition;
  };
  std::vector<PrimaryLight> PrimaryLights();

  // The current snapshot's entities: number, type, flags, position.
  struct SnapshotEntity
  {
    int number = 0;
    int type = 0;
    int flags = 0;
    iris::Vec3 origin;
  };
  std::vector<SnapshotEntity> SnapshotEntities();
  // Sets or clears EF_NODRAW on an entity of the current snapshot (its
  // cgame entity's previous and next state). Returns false when the entity
  // is not in the snapshot.
  bool SetEntityHidden(int entityNum, bool hidden);
}
