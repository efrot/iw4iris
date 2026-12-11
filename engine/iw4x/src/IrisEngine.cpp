// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "Engine.hpp"
#include "../FastFiles.hpp"
#include "Log.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <utility>

namespace IW4Iris::Engine
{
  namespace
  {
    // Every binding below is declared by IW4x (src/Game/*.cpp) and used by
    // IW4x components; see COMPATIBILITY.md for the references.

    Game::dvar_t* Find(const char* name)
    {
      return Game::Dvar_FindVar(name);
    }

    struct Saved
    {
      Game::dvar_type type{};
      Game::DvarValue value{};
      std::string string;  // for string dvars
    };

    std::mutex overridesMutex;
    std::map<std::string, Saved> overrides;

    void Remember(Game::dvar_t* dvar)
    {
      std::lock_guard _(overridesMutex);
      if (overrides.contains(dvar->name))
        return;
      Saved s;
      s.type = dvar->type;
      s.value = dvar->current;
      if (dvar->type == Game::DVAR_TYPE_STRING && dvar->current.string)
        s.string = dvar->current.string;
      overrides.emplace(dvar->name, s);
    }

    void Apply(Game::dvar_t* dvar, const Saved& s)
    {
      switch (s.type)
      {
      case Game::DVAR_TYPE_BOOL:
        Game::Dvar_SetBool(dvar, s.value.enabled);
        break;
      case Game::DVAR_TYPE_FLOAT:
        Game::Dvar_SetFloat(dvar, s.value.value);
        break;
      case Game::DVAR_TYPE_INT:
      case Game::DVAR_TYPE_ENUM:
        Game::Dvar_SetInt(dvar, s.value.integer);
        break;
      case Game::DVAR_TYPE_STRING:
        Game::Dvar_SetString(dvar, s.string.c_str());
        break;
      default:
        // Vectors and colours have no typed setter bound in IW4x: write
        // the value and mark the dvar modified, as the engine's own
        // setters do.
        dvar->current = s.value;
        dvar->latched = s.value;
        dvar->modified = true;
        break;
      }
    }
  }

  bool IsCgameReady()
  {
    return Game::CL_IsCgameInitialized() && Game::CL_GetLocalClientConnectionState(0) == Game::CA_ACTIVE;
  }

  bool IsDemoPlaying()
  {
    return Game::clientConnections->demoplaying != 0;
  }

  int ConnectionState()
  {
    return static_cast<int>(Game::CL_GetLocalClientConnectionState(0));
  }

  bool IsServerRunning()
  {
    return Game::sv_running && *Game::sv_running && (*Game::sv_running)->current.enabled;
  }

  bool IsFrontendReady()
  {
    return Game::CL_GetLocalClientConnectionState(0) == Game::CA_DISCONNECTED && !IsDemoPlaying() &&
           !IsServerRunning() && Components::FastFiles::Ready() && Game::DB_IsZoneLoaded("ui_mp");
  }

  void PlayDemoNow(const std::string& name)
  {
    auto* clc = Game::clientConnections;
    if (clc->demoplaying && clc->demofile > 0)
    {
      Game::FS_FCloseFile(clc->demofile);
      clc->demofile = 0;
    }
    Components::Command::Execute("demo \"" + name + "\"", true);
  }

  std::string DemoName()
  {
    std::string name(Game::clientConnections->demoName,
                     strnlen(Game::clientConnections->demoName, sizeof(Game::clientConnections->demoName)));
    if (name.ends_with(".dm_13"))
      name.resize(name.size() - 6);
    return name;
  }

  std::string MapName()
  {
    const auto* map = Game::clients[0].mapname;
    return {map, strnlen(map, sizeof(Game::clients[0].mapname))};
  }

  int ClientServerTime()
  {
    return Game::clients[0].serverTime;
  }

  int SnapshotServerTime()
  {
    return Game::clients[0].snap.serverTime;
  }

  int Realtime()
  {
    return Game::cls->realtime;
  }

  void SetRealtime(int value)
  {
    Game::cls->realtime = value;
  }

  std::optional<GameView> ReadView(int localClientNum)
  {
    if (localClientNum != 0)
      return std::nullopt;
    const auto& refdef = Game::cgArray[0].refdef;
    GameView v;
    v.origin = {refdef.view.org[0], refdef.view.org[1], refdef.view.org[2]};
    for (int i = 0; i < 3; ++i)
      v.axis.col[i] = {refdef.view.axis[i][0], refdef.view.axis[i][1], refdef.view.axis[i][2]};
    v.tanHalfFovX = refdef.view.tanHalfFovX;
    v.tanHalfFovY = refdef.view.tanHalfFovY;
    v.width = static_cast<int>(refdef.width);
    v.height = static_cast<int>(refdef.height);
    return v;
  }

  void WriteView(int localClientNum, const iris::CameraState& camera)
  {
    if (localClientNum != 0)
      return;
    auto& refdef = Game::cgArray[0].refdef;
    const auto axis = iris::AnglesToAxis(camera.angles);
    for (int i = 0; i < 3; ++i)
    {
      refdef.view.org[i] = static_cast<float>(camera.position[i]);
      for (int j = 0; j < 3; ++j)
        refdef.view.axis[i][j] = static_cast<float>(axis.col[i][j]);
    }
    const double tanX = std::tan(iris::Clamp(camera.horizontalFov, 1.0, 179.0) * 0.5 * iris::kDegToRad);
    const double aspect = refdef.width > 0 && refdef.height > 0
                              ? static_cast<double>(refdef.height) / static_cast<double>(refdef.width)
                              : 9.0 / 16.0;
    refdef.view.tanHalfFovX = static_cast<float>(tanX);
    refdef.view.tanHalfFovY = static_cast<float>(tanX * aspect);
  }

  iris::CameraState ToCameraState(const GameView& view)
  {
    iris::CameraState s;
    s.position = view.origin;
    s.angles = iris::AxisToAngles(view.axis);
    s.orientation = iris::AnglesToQuat(s.angles);
    s.horizontalFov = 2.0 * std::atan(view.tanHalfFovX) * iris::kRadToDeg;
    return s;
  }

  int RenderWidth()
  {
    return Components::Renderer::Width();
  }

  int RenderHeight()
  {
    return Components::Renderer::Height();
  }

  std::vector<PlayerInfo> Players()
  {
    std::vector<PlayerInfo> out;
    if (!IsCgameReady())
      return out;
    for (int i = 0; i < 18; ++i)
    {
      const auto& ent = Game::cg_entitiesArray[i].entity;
      PlayerInfo p;
      p.clientNum = i;
      p.present = ent.nextValid && ent.nextState.eType == Game::ET_PLAYER;
      p.origin = {ent.pose.origin[0], ent.pose.origin[1], ent.pose.origin[2]};
      char name[64]{};
      if (Game::CL_GetClientName(0, i, name, sizeof(name)))
        p.name = name;
      if (p.present || !p.name.empty())
        out.push_back(std::move(p));
    }
    return out;
  }

  std::vector<iris::PlayerObservation> ObservePlayers()
  {
    std::vector<iris::PlayerObservation> out;
    if (!IsCgameReady())
      return out;
    const auto& cg = Game::cgArray[0];
    const Game::snapshot_s* snap = cg.snap;
    if (!snap)
      return out;
    constexpr int kMaxClients = 18;  // IW4: snapshot_s::clients[18]
    std::array<iris::PlayerObservation, kMaxClients> obs{};
    std::array<bool, kMaxClients> used{};
    auto stanceOf = [](int eFlags) {
      return (eFlags & Game::EF_PRONE) ? iris::Stance::Prone
             : (eFlags & Game::EF_CROUCHING) ? iris::Stance::Crouch
                                               : iris::Stance::Stand;
    };

    // The client list: who is connected, their name and team.
    const int numClients = std::clamp(snap->numClients, 0, kMaxClients);
    for (int i = 0; i < numClients; ++i)
    {
      const auto& c = snap->clients[i];
      if (c.clientIndex < 0 || c.clientIndex >= kMaxClients)
        continue;
      auto& o = obs[static_cast<std::size_t>(c.clientIndex)];
      used[static_cast<std::size_t>(c.clientIndex)] = true;
      o.clientNum = c.clientIndex;
      o.name.assign(c.name, strnlen(c.name, sizeof(c.name)));
      o.team = static_cast<int>(c.team);
      o.inRoster = true;
    }

    // The player entities in this snapshot: where they are now.
    const int numEntities = std::clamp(snap->numEntities, 0, static_cast<int>(std::size(snap->entities)));
    const float f = std::clamp(cg.frameInterpolation, 0.0f, 1.0f);
    for (int i = 0; i < numEntities; ++i)
    {
      const auto& e = snap->entities[i];
      if (e.eType != Game::ET_PLAYER || e.clientNum < 0 || e.clientNum >= kMaxClients || e.number < 0 ||
          e.number >= static_cast<int>(Game::MAX_GENTITIES))
        continue;
      auto& o = obs[static_cast<std::size_t>(e.clientNum)];
      used[static_cast<std::size_t>(e.clientNum)] = true;
      o.clientNum = e.clientNum;
      o.visible = true;
      o.dead = (e.lerp.eFlags & Game::EF_DEAD) != 0;
      o.stance = stanceOf(e.lerp.eFlags);
      o.weapon = e.weapon;
      o.airborne = e.groundEntityNum == static_cast<int>(Game::ENTITYNUM_NONE);
      o.ads = (e.lerp.eFlags & Game::EF_ADS) != 0;
      const auto& cent = Game::cg_entitiesArray[e.number].entity;
      if (cent.nextValid)
      {
        // Interpolated between the previous and the next snapshot with the
        // cgame's factor for this frame (computed here rather than read
        // from the entity's pose, which may still hold the previous frame
        // when the view is built), so cameras on players match the frame.
        const auto& pp = cent.prevState.pos.trBase;
        const auto& np = cent.nextState.lerp.pos.trBase;
        const float jump = std::abs(np[0] - pp[0]) + std::abs(np[1] - pp[1]) + std::abs(np[2] - pp[2]);
        const float k = jump > 512.0f ? 1.0f : f;  // a respawn / teleport: no sweep across the map
        o.origin = {pp[0] + (np[0] - pp[0]) * k, pp[1] + (np[1] - pp[1]) * k, pp[2] + (np[2] - pp[2]) * k};
        const auto lerpAngle = [f](float a, float b) {
          float d = std::fmod(b - a, 360.0f);
          if (d > 180.0f)
            d -= 360.0f;
          if (d < -180.0f)
            d += 360.0f;
          return a + d * f;
        };
        const auto& pa = cent.prevState.apos.trBase;
        const auto& na = cent.nextState.lerp.apos.trBase;
        o.angles = {lerpAngle(pa[0], na[0]), lerpAngle(pa[1], na[1]), 0.0};
      }
      else
      {
        o.origin = {e.lerp.pos.trBase[0], e.lerp.pos.trBase[1], e.lerp.pos.trBase[2]};
        o.angles = {e.lerp.apos.trBase[0], e.lerp.apos.trBase[1], 0.0};
      }
    }

    // The recording player: the predicted player state is their exact view.
    const int local = cg.clientNum;
    if (local >= 0 && local < kMaxClients)
    {
      auto& o = obs[static_cast<std::size_t>(local)];
      used[static_cast<std::size_t>(local)] = true;
      const auto& ps = cg.predictedPlayerState;
      o.clientNum = local;
      o.recording = true;
      o.visible = true;
      o.dead = (ps.eFlags & Game::EF_DEAD) != 0;
      o.stance = stanceOf(ps.eFlags);
      o.airborne = ps.groundEntityNum == static_cast<int>(Game::ENTITYNUM_NONE);
      o.ads = (ps.eFlags & Game::EF_ADS) != 0;
      o.origin = {ps.origin[0], ps.origin[1], ps.origin[2]};
      o.angles = {ps.viewangles[0], ps.viewangles[1], 0.0};
      o.eyeHeight = ps.viewHeightCurrent;
    }

    for (int i = 0; i < kMaxClients; ++i)
    {
      if (!used[static_cast<std::size_t>(i)])
        continue;
      auto& o = obs[static_cast<std::size_t>(i)];
      if (o.name.empty())
      {
        char name[64]{};
        if (Game::CL_GetClientName(0, i, name, sizeof(name)))
          o.name = name;
      }
      out.push_back(std::move(o));
    }
    return out;
  }

  std::vector<iris::KillObservation> ObserveKills()
  {
    std::vector<iris::KillObservation> out;
    if (!IsCgameReady() || !Game::cgArray[0].snap)
      return out;
    const Game::snapshot_s* snap = Game::cgArray[0].snap;
    const int numEntities = std::clamp(snap->numEntities, 0, static_cast<int>(std::size(snap->entities)));
    // Obituaries are event entities (ET_EVENTS + EV_OBITUARY): victim in
    // otherEntityNum, killer in attackerEntityNum (world kills: no slot).
    constexpr int kObituary = static_cast<int>(Game::ET_EVENTS) + static_cast<int>(Game::EV_OBITUARY);
    for (int i = 0; i < numEntities; ++i)
    {
      const auto& e = snap->entities[i];
      if (e.eType != kObituary)
        continue;
      iris::KillObservation k;
      k.victim = e.otherEntityNum >= 0 && e.otherEntityNum < 18 ? e.otherEntityNum : -1;
      k.attacker = e.attackerEntityNum >= 0 && e.attackerEntityNum < 18 ? e.attackerEntityNum : -1;
      k.weapon = e.weapon;
      k.means = static_cast<int>(e.eventParm);
      if (k.victim >= 0)
        out.push_back(k);
    }
    return out;
  }

  std::optional<iris::Vec3> EntityOrigin(int entityNum)
  {
    if (!IsCgameReady() || entityNum < 0 || entityNum >= static_cast<int>(Game::MAX_GENTITIES))
      return std::nullopt;
    const auto& ent = Game::cg_entitiesArray[entityNum].entity;
    if (!ent.nextValid)
      return std::nullopt;
    return iris::Vec3{ent.pose.origin[0], ent.pose.origin[1], ent.pose.origin[2]};
  }

  int LocalClientNum()
  {
    return Game::cgArray[0].clientNum;
  }

  iris::Vec3 LocalPlayerOrigin()
  {
    const auto& ps = Game::cgArray[0].predictedPlayerState;
    return {ps.origin[0], ps.origin[1], ps.origin[2]};
  }

  bool HasDvar(const char* name)
  {
    return Find(name) != nullptr;
  }

  std::optional<float> GetFloat(const char* name)
  {
    const auto* d = Find(name);
    if (!d || d->type != Game::DVAR_TYPE_FLOAT)
      return std::nullopt;
    return d->current.value;
  }

  std::optional<int> GetInt(const char* name)
  {
    const auto* d = Find(name);
    if (!d || (d->type != Game::DVAR_TYPE_INT && d->type != Game::DVAR_TYPE_ENUM))
      return std::nullopt;
    return d->current.integer;
  }

  std::optional<bool> GetBool(const char* name)
  {
    const auto* d = Find(name);
    if (!d || d->type != Game::DVAR_TYPE_BOOL)
      return std::nullopt;
    return d->current.enabled;
  }

  std::optional<std::string> GetString(const char* name)
  {
    const auto* d = Find(name);
    if (!d || d->type != Game::DVAR_TYPE_STRING || !d->current.string)
      return std::nullopt;
    return std::string(d->current.string);
  }

  std::optional<iris::Vec3> GetVec3(const char* name)
  {
    const auto* d = Find(name);
    if (!d || (d->type != Game::DVAR_TYPE_FLOAT_3 && d->type != Game::DVAR_TYPE_FLOAT_3_COLOR))
      return std::nullopt;
    return iris::Vec3{d->current.vector[0], d->current.vector[1], d->current.vector[2]};
  }

  std::optional<std::pair<float, float>> FloatDomain(const char* name)
  {
    const auto* d = Find(name);
    if (!d || d->type != Game::DVAR_TYPE_FLOAT)
      return std::nullopt;
    return std::make_pair(d->domain.value.min, d->domain.value.max);
  }

  bool OverrideFloat(const char* name, float value)
  {
    auto* d = Find(name);
    if (!d || d->type != Game::DVAR_TYPE_FLOAT)
      return false;
    Remember(d);
    if (d->current.value != value)
      Game::Dvar_SetFloat(d, value);
    return true;
  }

  bool OverrideInt(const char* name, int value)
  {
    auto* d = Find(name);
    if (!d || (d->type != Game::DVAR_TYPE_INT && d->type != Game::DVAR_TYPE_ENUM))
      return false;
    Remember(d);
    if (d->current.integer != value)
      Game::Dvar_SetInt(d, value);
    return true;
  }

  bool OverrideBool(const char* name, bool value)
  {
    auto* d = Find(name);
    if (!d || d->type != Game::DVAR_TYPE_BOOL)
      return false;
    Remember(d);
    if (d->current.enabled != value)
      Game::Dvar_SetBool(d, value);
    return true;
  }

  bool OverrideVec3(const char* name, const iris::Vec3& v)
  {
    auto* d = Find(name);
    if (!d || (d->type != Game::DVAR_TYPE_FLOAT_3 && d->type != Game::DVAR_TYPE_FLOAT_3_COLOR))
      return false;
    Remember(d);
    Game::DvarValue value = d->current;
    for (int i = 0; i < 3; ++i)
      value.vector[i] = static_cast<float>(v[i]);
    if (std::memcmp(&value, &d->current, sizeof(value)) != 0)
    {
      d->current = value;
      d->latched = value;
      d->modified = true;
    }
    return true;
  }

  bool OverrideColor(const char* name, const iris::Vec3& rgb, float alpha)
  {
    auto* d = Find(name);
    if (!d)
      return false;
    if (d->type == Game::DVAR_TYPE_FLOAT_4 || d->type == Game::DVAR_TYPE_FLOAT_3_COLOR || d->type == Game::DVAR_TYPE_FLOAT_3)
    {
      Remember(d);
      Game::DvarValue value = d->current;
      for (int i = 0; i < 3; ++i)
        value.vector[i] = static_cast<float>(rgb[i]);
      if (d->type == Game::DVAR_TYPE_FLOAT_4)
        value.vector[3] = alpha;
      if (std::memcmp(&value, &d->current, sizeof(value)) != 0)
      {
        d->current = value;
        d->latched = value;
        d->modified = true;
      }
      return true;
    }
    if (d->type == Game::DVAR_TYPE_COLOR)
    {
      Remember(d);
      Game::DvarValue value = d->current;
      for (int i = 0; i < 3; ++i)
        value.color[i] = static_cast<unsigned char>(iris::Clamp(rgb[i], 0.0, 1.0) * 255.0 + 0.5);
      value.color[3] = static_cast<unsigned char>(iris::Clamp(static_cast<double>(alpha), 0.0, 1.0) * 255.0 + 0.5);
      if (std::memcmp(&value, &d->current, sizeof(value)) != 0)
      {
        d->current = value;
        d->latched = value;
        d->modified = true;
      }
      return true;
    }
    return false;
  }

  void Restore(const char* name)
  {
    Saved s;
    {
      std::lock_guard _(overridesMutex);
      const auto it = overrides.find(name);
      if (it == overrides.end())
        return;
      s = it->second;
      overrides.erase(it);
    }
    if (auto* d = Find(name))
      Apply(d, s);
  }

  void RestoreAll()
  {
    std::map<std::string, Saved> all;
    {
      std::lock_guard _(overridesMutex);
      all.swap(overrides);
    }
    for (const auto& [name, s] : all)
      if (auto* d = Find(name.c_str()))
        Apply(d, s);
    if (!all.empty())
      Log::Info("Restored {} dvar(s) to their original values", all.size());
  }

  std::vector<std::string> OverriddenDvars()
  {
    std::lock_guard _(overridesMutex);
    std::vector<std::string> out;
    for (const auto& [name, _s] : overrides)
      out.push_back(name);
    return out;
  }

  void Execute(const std::string& command)
  {
    Components::Command::Execute(command, false);
  }

  std::string BasePath()
  {
    if (!Game::fs_basepath || !*Game::fs_basepath || !(*Game::fs_basepath)->current.string)
      return {};
    return (*Game::fs_basepath)->current.string;
  }

  // ---------------------------------------------------------------- experiments (A0)

  namespace
  {
    std::string FloatText(float f)
    {
      char text[32];
      std::snprintf(text, sizeof(text), "%.9g", static_cast<double>(f));
      return text;
    }

    std::string ValueText(const Game::dvar_t* d, const Game::DvarValue& v)
    {
      switch (d->type)
      {
      case Game::DVAR_TYPE_BOOL:
        return v.enabled ? "1" : "0";
      case Game::DVAR_TYPE_FLOAT:
        return FloatText(v.value);
      case Game::DVAR_TYPE_FLOAT_2:
        return FloatText(v.vector[0]) + " " + FloatText(v.vector[1]);
      case Game::DVAR_TYPE_FLOAT_3:
      case Game::DVAR_TYPE_FLOAT_3_COLOR:
        return FloatText(v.vector[0]) + " " + FloatText(v.vector[1]) + " " + FloatText(v.vector[2]);
      case Game::DVAR_TYPE_FLOAT_4:
        return FloatText(v.vector[0]) + " " + FloatText(v.vector[1]) + " " + FloatText(v.vector[2]) + " " +
               FloatText(v.vector[3]);
      case Game::DVAR_TYPE_INT:
        return std::to_string(v.integer);
      case Game::DVAR_TYPE_ENUM:
        if (d->domain.enumeration.strings && v.integer >= 0 && v.integer < d->domain.enumeration.stringCount &&
            d->domain.enumeration.strings[v.integer])
          return d->domain.enumeration.strings[v.integer];
        return std::to_string(v.integer);
      case Game::DVAR_TYPE_STRING:
        return v.string ? v.string : "";
      case Game::DVAR_TYPE_COLOR:
      {
        std::string text;
        for (int i = 0; i < 4; ++i)
          text += (i ? " " : "") + FloatText(static_cast<float>(v.color[i]) / 255.0f);
        return text;
      }
      default:
        return "?";
      }
    }

    const char* TypeName(Game::dvar_type type)
    {
      switch (type)
      {
      case Game::DVAR_TYPE_BOOL: return "bool";
      case Game::DVAR_TYPE_FLOAT: return "float";
      case Game::DVAR_TYPE_FLOAT_2: return "float2";
      case Game::DVAR_TYPE_FLOAT_3: return "float3";
      case Game::DVAR_TYPE_FLOAT_4: return "float4";
      case Game::DVAR_TYPE_INT: return "int";
      case Game::DVAR_TYPE_ENUM: return "enum";
      case Game::DVAR_TYPE_STRING: return "string";
      case Game::DVAR_TYPE_COLOR: return "color";
      case Game::DVAR_TYPE_FLOAT_3_COLOR: return "float3color";
      default: return "unknown";
      }
    }

    std::vector<float> ParseFloats(const std::string& text)
    {
      std::vector<float> values;
      const char* p = text.c_str();
      while (*p)
      {
        char* end = nullptr;
        const float f = std::strtof(p, &end);
        if (end == p)
          break;
        values.push_back(f);
        p = end;
      }
      return values;
    }

    std::string captured;
    void CaptureOutput(const std::string& text)
    {
      captured += text;
    }
  }

  iris::DvarDescription DescribeDvar(const char* name)
  {
    iris::DvarDescription out;
    out.name = name;
    const auto* d = Find(name);
    if (!d)
      return out;
    out.exists = true;
    out.type = TypeName(d->type);
    out.value = ValueText(d, d->current);
    out.reset = ValueText(d, d->reset);
    out.latched = ValueText(d, d->latched);
    out.flags = d->flags;
    out.description = d->description ? d->description : "";
    switch (d->type)
    {
    case Game::DVAR_TYPE_FLOAT:
    case Game::DVAR_TYPE_FLOAT_2:
    case Game::DVAR_TYPE_FLOAT_3:
    case Game::DVAR_TYPE_FLOAT_4:
    case Game::DVAR_TYPE_FLOAT_3_COLOR:
      out.domain = FloatText(d->domain.value.min) + " .. " + FloatText(d->domain.value.max);
      break;
    case Game::DVAR_TYPE_INT:
      out.domain = std::to_string(d->domain.integer.min) + " .. " + std::to_string(d->domain.integer.max);
      break;
    case Game::DVAR_TYPE_ENUM:
      for (int i = 0; d->domain.enumeration.strings && i < d->domain.enumeration.stringCount; ++i)
        out.domain += (i ? " | " : "") + std::string(d->domain.enumeration.strings[i] ? d->domain.enumeration.strings[i] : "?");
      break;
    default:
      break;
    }
    return out;
  }

  bool OverrideFromText(const char* name, const std::string& text, std::string* error)
  {
    const auto fail = [&](std::string reason) {
      if (error)
        *error = std::move(reason);
      return false;
    };
    auto* d = Find(name);
    if (!d)
      return fail("the game has no such setting");
    const auto floats = ParseFloats(text);
    switch (d->type)
    {
    case Game::DVAR_TYPE_BOOL:
      if (text == "1" || text == "true" || text == "on")
        return OverrideBool(name, true);
      if (text == "0" || text == "false" || text == "off")
        return OverrideBool(name, false);
      return fail("'" + text + "' is not on / off");
    case Game::DVAR_TYPE_FLOAT:
      if (floats.size() != 1)
        return fail("'" + text + "' is not a number");
      return OverrideFloat(name, floats[0]);
    case Game::DVAR_TYPE_INT:
    {
      char* end = nullptr;
      const long v = std::strtol(text.c_str(), &end, 10);
      if (end == text.c_str() || *end)
        return fail("'" + text + "' is not a whole number");
      if (v < d->domain.integer.min || v > d->domain.integer.max)
        return fail("'" + text + "' is outside " + std::to_string(d->domain.integer.min) + " .. " +
                    std::to_string(d->domain.integer.max));
      return OverrideInt(name, static_cast<int>(v));
    }
    case Game::DVAR_TYPE_ENUM:
    {
      for (int i = 0; d->domain.enumeration.strings && i < d->domain.enumeration.stringCount; ++i)
      {
        const char* option = d->domain.enumeration.strings[i];
        if (option && _stricmp(option, text.c_str()) == 0)
          return OverrideInt(name, i);
      }
      char* end = nullptr;
      const long v = std::strtol(text.c_str(), &end, 10);
      if (end != text.c_str() && !*end && v >= 0 && v < d->domain.enumeration.stringCount)
        return OverrideInt(name, static_cast<int>(v));
      return fail("'" + text + "' is not one of its choices");
    }
    case Game::DVAR_TYPE_STRING:
      Remember(d);
      if (!d->current.string || text != d->current.string)
        Game::Dvar_SetString(d, text.c_str());
      return true;
    case Game::DVAR_TYPE_COLOR:
      if (floats.size() < 3)
        return fail("'" + text + "' is not a colour (r g b [a], 0 to 1)");
      return OverrideColor(name, {floats[0], floats[1], floats[2]}, floats.size() > 3 ? floats[3] : 1.0f);
    case Game::DVAR_TYPE_FLOAT_2:
    case Game::DVAR_TYPE_FLOAT_3:
    case Game::DVAR_TYPE_FLOAT_4:
    case Game::DVAR_TYPE_FLOAT_3_COLOR:
    {
      const std::size_t count = d->type == Game::DVAR_TYPE_FLOAT_2 ? 2 : d->type == Game::DVAR_TYPE_FLOAT_4 ? 4 : 3;
      if (floats.size() < count)
        return fail("'" + text + "' needs " + std::to_string(count) + " numbers");
      Remember(d);
      Game::DvarValue value = d->current;
      for (std::size_t i = 0; i < count; ++i)
        value.vector[i] = floats[i];
      if (std::memcmp(&value, &d->current, sizeof(value)) != 0)
      {
        d->current = value;
        d->latched = value;
        d->modified = true;
      }
      return true;
    }
    default:
      return fail("unknown setting type");
    }
  }

  bool IsOverridden(const char* name)
  {
    std::lock_guard _(overridesMutex);
    return overrides.contains(name);
  }

  std::string ExecuteCaptured(const std::string& command)
  {
    captured.clear();
    Components::Logger::PipeOutput(&CaptureOutput);
    Components::Command::Execute(command, true);
    Components::Logger::PipeOutput(nullptr);
    return std::exchange(captured, {});
  }

  std::optional<CodeImage> RendererCodeImage(int index)
  {
    // The renderer's source state: the address IW4x itself uses for it
    // (Renderer::ListSamplers, 0x6CAF080), which also reads codeImages.
    const auto* source = reinterpret_cast<const Game::GfxCmdBufSourceState*>(0x6CAF080);
    if (index < 0 || index >= static_cast<int>(std::size(source->input.codeImages)))
      return std::nullopt;
    const Game::GfxImage* image = source->input.codeImages[index];
    if (!image)
      return std::nullopt;
    CodeImage out;
    out.name = image->name ? image->name : "";
    out.width = image->width;
    out.height = image->height;
    out.texture = image->texture.basemap;
    return out;
  }

  std::vector<PrimaryLight> PrimaryLights()
  {
    std::vector<PrimaryLight> lights;
    if (!IsCgameReady())
      return lights;
    std::string asset = MapName();
    if (asset.rfind("maps/", 0) != 0)
      asset = "maps/mp/" + asset + ".d3dbsp";
    const auto* entry = Game::DB_FindXAssetEntry(Game::XAssetType::ASSET_TYPE_COMWORLD, asset.c_str());
    if (!entry || !entry->asset.header.comWorld || !entry->asset.header.comWorld->primaryLights)
      return lights;
    const auto* world = entry->asset.header.comWorld;
    for (unsigned int i = 0; i < world->primaryLightCount; ++i)
    {
      const auto& l = world->primaryLights[i];
      PrimaryLight p;
      p.index = static_cast<int>(i);
      p.type = l.type;
      p.shadows = l.canUseShadowMap != 0;
      p.origin = {l.origin[0], l.origin[1], l.origin[2]};
      p.direction = {l.dir[0], l.dir[1], l.dir[2]};
      p.colour = {l.color[0], l.color[1], l.color[2]};
      p.radius = l.radius;
      p.cosHalfFovOuter = l.cosHalfFovOuter;
      p.cosHalfFovInner = l.cosHalfFovInner;
      p.definition = l.defName ? l.defName : "";
      lights.push_back(std::move(p));
    }
    return lights;
  }

  std::vector<SnapshotEntity> SnapshotEntities()
  {
    std::vector<SnapshotEntity> out;
    if (!IsCgameReady() || !Game::cgArray[0].snap)
      return out;
    const Game::snapshot_s* snap = Game::cgArray[0].snap;
    const int count = std::clamp(snap->numEntities, 0, static_cast<int>(std::size(snap->entities)));
    out.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i)
    {
      const auto& e = snap->entities[i];
      out.push_back({e.number, e.eType, e.lerp.eFlags,
                     {e.lerp.pos.trBase[0], e.lerp.pos.trBase[1], e.lerp.pos.trBase[2]}});
    }
    return out;
  }

  bool SetEntityHidden(int entityNum, bool hidden)
  {
    if (!IsCgameReady() || !Game::cgArray[0].snap || entityNum < 0 ||
        entityNum >= static_cast<int>(Game::MAX_GENTITIES))
      return false;
    const Game::snapshot_s* snap = Game::cgArray[0].snap;
    const int count = std::clamp(snap->numEntities, 0, static_cast<int>(std::size(snap->entities)));
    bool inSnapshot = false;
    for (int i = 0; i < count && !inSnapshot; ++i)
      inSnapshot = snap->entities[i].number == entityNum;
    if (!inSnapshot)
      return false;
    auto& cent = Game::cg_entitiesArray[entityNum].entity;
    if (hidden)
    {
      cent.prevState.eFlags |= Game::EF_NODRAW;
      cent.nextState.lerp.eFlags |= Game::EF_NODRAW;
    }
    else
    {
      cent.prevState.eFlags &= ~static_cast<int>(Game::EF_NODRAW);
      cent.nextState.lerp.eFlags &= ~static_cast<int>(Game::EF_NODRAW);
    }
    return true;
  }
}
