// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "DemoControl.hpp"
#include "Engine.hpp"
#include "Log.hpp"
#include "Session.hpp"

#include <iris/demo.hpp>
#include <iris/sync.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <thread>

namespace IW4Iris::DemoControl
{
  namespace
  {
    constexpr const char* kTempFolder = "iw4iris";
    // Demo time read per frame while seeking forward: it grows while frames
    // stay quick and shrinks when reading the demo makes them slow, so the
    // editor keeps answering during a long seek.
    constexpr int kSeekChunkMinMs = 250;
    constexpr int kSeekChunkMaxMs = 8000;
    constexpr double kSeekFrameBudget = 0.025;  // seconds per frame
    constexpr int kSeekToleranceMs = 25;

    double speed = 1.0;
    bool paused = false;
    int pausedRealtime = 0;
    std::optional<int> firstServerTime;
    struct Clock
    {
      int mainFirstServerTime = 0;
      int offsetMs = 0;
    };
    std::optional<Clock> clock;  // an angle on the main demo's clock
    std::string currentDemo;
    std::filesystem::path currentFile;

    // A demo waiting for the main menu (see Play): the session before it is
    // being left. Started once the menu has settled.
    bool pendingStart = false;
    int pendingSettledFrames = 0;
    std::chrono::steady_clock::time_point pendingSince;
    constexpr int kPendingSettleFrames = 30;
    constexpr double kPendingTimeoutSeconds = 20.0;

    enum class Seek
    {
      Idle,
      Restart,
      Forward,
    } seek = Seek::Idle;
    double seekTarget = 0.0;
    int seekFrames = 0;
    int seekChunkMs = 1000;
    std::chrono::steady_clock::time_point seekLastFrame;

    void StartCurrentDemo()
    {
      Engine::Execute("iw4iris_demo \"" + currentDemo + "\"");
    }

    // "maps/mp/mp_favela.d3dbsp" and "mp_favela" -> "mp_favela".
    std::string BaseMapName(std::string_view name)
    {
      if (const auto slash = name.find_last_of("/\\"); slash != std::string_view::npos)
        name.remove_prefix(slash + 1);
      if (const auto dot = name.find('.'); dot != std::string_view::npos)
        name = name.substr(0, dot);
      std::string out(name);
      std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      return out;
    }

    float MinTimescale()
    {
      if (const auto d = Engine::FloatDomain("timescale"))
        return std::max(d->first, 0.0001f);
      return 0.001f;
    }

    // Demo control changes the engine's timescale only while a demo plays
    // (pause holds it near 0, speed ramps change it). It must give it back:
    // a film set or a local map started afterwards would otherwise run at
    // the demo's paused timescale, about 1000 times too slow, and seem to
    // hang on the loading screen.
    bool ownsTimescale = false;

    void ApplyTimescale(double value)
    {
      ownsTimescale = std::abs(value - 1.0) > 1e-6;
      if (const auto d = Engine::FloatDomain("timescale"))
        value = std::clamp(value, static_cast<double>(d->first), static_cast<double>(d->second));
      // com_timescale is the engine's "timescale" dvar (Game::com_timescale in IW4x).
      if (Game::com_timescale && *Game::com_timescale)
        Game::Dvar_SetFloat(*Game::com_timescale, static_cast<float>(value));
    }

    // Scans the demo file in the background. Each demo started gets a new
    // generation; a scan that finishes after another demo was started is
    // dropped (it used to overwrite the newer demo's index: wrong length,
    // wrong seek points).
    void ScanIndexAsync(const std::filesystem::path& file, std::uint64_t generation)
    {
      std::thread([file, generation] {
        std::string error;
        auto index = iris::ScanDemoFile(file, Utils::Huffman::Decompress, &error);
        auto& s = GetSession();
        std::lock_guard _(s.mutex);
        if (generation != s.demoGeneration)
        {
          Log::Info("Demo index of {} dropped: another demo was opened meanwhile", file.filename().string());
          return;
        }
        if (index)
        {
          for (const auto& w : index->warnings)
            Log::Warn("Demo index: {}", w);
          Log::Info("Demo index: {} snapshots, {:.2f} s", index->snapshots.size(), index->DurationSeconds());
          s.demoIndex = std::move(index);
        }
        else
        {
          Log::Warn("Demo index: {}", error);
        }
      }).detach();
    }
  }

  bool Play(const std::filesystem::path& demo, std::string* error)
  {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_regular_file(demo, ec))
    {
      if (error)
        *error = "The demo file does not exist: " + demo.string();
      return false;
    }
    const auto base = Engine::BasePath();
    if (base.empty())
    {
      if (error)
        *error = "The game's base path is not known yet.";
      return false;
    }
    // Copy into userraw/demos/iw4iris/ so the engine finds it on its search
    // path without touching the user's demo folders.
    const fs::path folder = fs::path(base) / "userraw" / "demos" / kTempFolder;
    fs::create_directories(folder, ec);
    const fs::path target = folder / demo.filename();
    if (fs::absolute(demo, ec) != fs::absolute(target, ec))
    {
      // copy_options::overwrite_existing is not reliable here: the MinGW
      // libstdc++ build reports "File exists" for an existing target (seen
      // in a user's log when a demo was opened a second time). Reuse an
      // identical copy, otherwise remove the old one and copy again.
      std::error_code sizeError, timeError;
      const bool same = fs::is_regular_file(target, ec) &&
                        fs::file_size(target, sizeError) == fs::file_size(demo, sizeError) && !sizeError &&
                        fs::last_write_time(target, timeError) == fs::last_write_time(demo, timeError) && !timeError;
      if (!same)
      {
        fs::remove(target, ec);
        std::error_code copyError;
        fs::copy_file(demo, target, copyError);
        if (!copyError)
          fs::last_write_time(target, fs::last_write_time(demo, ec), ec);
        std::error_code checkError;
        if (!fs::is_regular_file(target, checkError) ||
            fs::file_size(target, checkError) != fs::file_size(demo, checkError))
        {
          if (error)
            *error = "Could not copy the demo to " + target.string() +
                     (copyError ? ": " + copyError.message() : std::string(" (is the file open in another program?)"));
          return false;
        }
      }
    }

    // The map it plays on (from its gamestate), to know whether the loaded
    // map can stay.
    std::string mapError;
    const auto mapName = iris::ReadDemoMapName(demo, Utils::Huffman::Decompress, &mapError);
    if (!mapName)
      Log::Warn("Demo map not known ({}): the game leaves the current session first", mapError);

    auto stem = demo.stem().string();
    firstServerTime.reset();
    clock.reset();
    currentDemo = std::string(kTempFolder) + "/" + stem;
    currentFile = demo;
    ReleaseTime();
    std::uint64_t generation = 0;
    {
      auto& s = GetSession();
      std::lock_guard _(s.mutex);
      s.loadedDemoPath = demo;
      s.demoIndex.reset();
      generation = ++s.demoGeneration;
    }
    ScanIndexAsync(demo, generation);
    // The engine's "demo" command, while a demo plays, keeps the loaded map
    // and only restarts the cgame on it. That is right for a demo of the same
    // map (a backward seek, another angle of the match, quick), but a demo of
    // another map then ran on the wrong one and crashed the game in its
    // physics code. Then the session is left first, and Update starts the
    // demo once the main menu is back (the way a demo started from the menu
    // loads its map).
    const bool sameMap = Engine::IsDemoPlaying() && Engine::IsCgameReady() && mapName &&
                         BaseMapName(*mapName) == BaseMapName(Engine::MapName());
    pendingStart = false;
    if (Engine::IsFrontendReady() || sameMap)
    {
      Log::Info("Playing demo {}{}", demo.string(), sameMap ? " (same map: restarted in place)" : "");
      StartCurrentDemo();
    }
    else
    {
      pendingStart = true;
      pendingSettledFrames = 0;
      pendingSince = std::chrono::steady_clock::now();
      const bool inSession = Engine::IsDemoPlaying() || Engine::ConnectionState() > Game::CA_DISCONNECTED ||
                             Engine::IsServerRunning();
      Log::Info("Playing demo {} ({}) once the main menu is back", demo.string(), mapName ? *mapName : "map not known");
      if (inSession)
        Engine::Execute("disconnect");
    }
    return true;
  }

  void Stop()
  {
    ReleaseTime();
    pendingStart = false;
    Engine::Execute("disconnect");
  }

  void ReleaseTime()
  {
    seek = Seek::Idle;
    paused = false;
    if (ownsTimescale)
    {
      ApplyTimescale(1.0);
      Log::Info("Demo control: timescale back to 1");
    }
  }

  std::optional<int> FirstServerTime()
  {
    return firstServerTime;
  }

  void SetClock(int mainFirstServerTime, int offsetMs)
  {
    clock = Clock{mainFirstServerTime, offsetMs};
  }

  void ClearClock()
  {
    clock.reset();
  }

  double SceneShift()
  {
    if (!clock || !firstServerTime)
      return 0.0;
    return iris::AngleSceneShift(clock->mainFirstServerTime, *firstServerTime, clock->offsetMs);
  }

  double SceneTime()
  {
    if (!firstServerTime)
      return 0.0;
    return (Engine::ClientServerTime() - *firstServerTime) / 1000.0 + SceneShift();
  }

  bool HasScene()
  {
    return Engine::IsDemoPlaying() && Engine::IsCgameReady() && firstServerTime.has_value();
  }

  bool Seek(double sceneTime)
  {
    if (!Engine::IsDemoPlaying() || currentDemo.empty())
      return false;
    // seekTarget is in the demo's own time (since its first snapshot).
    seekTarget = std::max(0.0, sceneTime - SceneShift());
    seekFrames = 0;
    seekChunkMs = 1000;
    seekLastFrame = {};
    if (HasScene() && seekTarget * 1000.0 >= (Engine::ClientServerTime() - *firstServerTime) - kSeekToleranceMs)
    {
      seek = Seek::Forward;
    }
    else
    {
      // Backward: replay from the demo's first snapshot.
      seek = Seek::Restart;
      firstServerTime.reset();
      Log::Info("Seeking backwards to {:.3f} s: restarting the demo", seekTarget);
      StartCurrentDemo();
    }
    return true;
  }

  bool IsSeeking()
  {
    return seek != Seek::Idle;
  }

  void CancelSeek()
  {
    seek = Seek::Idle;
  }

  void SetPaused(bool p)
  {
    if (p == paused)
      return;
    paused = p;
    if (paused)
    {
      pausedRealtime = Engine::Realtime();
      ApplyTimescale(MinTimescale());
    }
    else
    {
      ApplyTimescale(speed);
    }
  }

  bool IsPaused()
  {
    return paused;
  }

  bool HoldsTime()
  {
    return (paused || seek != Seek::Idle) && Engine::IsDemoPlaying();
  }

  void Step(double seconds)
  {
    if (!paused)
      return;
    pausedRealtime += static_cast<int>(std::llround(seconds * 1000.0));
  }

  void SetSpeed(double s)
  {
    speed = std::max(0.0, s);
    if (!paused && seek == Seek::Idle)
      ApplyTimescale(speed);
  }

  double Speed()
  {
    return speed;
  }

  void Update()
  {
    if (pendingStart)
    {
      // Start the demo once the main menu has settled: leaving a demo of a
      // modded server switches the mod folder back (the game reloads its
      // files), so a moment of quiet is waited for, as the Director does
      // before a film set's map.
      const bool settled = Engine::ConnectionState() <= Game::CA_DISCONNECTED && !Engine::IsDemoPlaying() &&
                           !Engine::IsServerRunning();
      pendingSettledFrames = settled ? pendingSettledFrames + 1 : 0;
      const double waited = std::chrono::duration<double>(std::chrono::steady_clock::now() - pendingSince).count();
      const bool ready = pendingSettledFrames >= kPendingSettleFrames && Engine::IsFrontendReady();
      const bool timedOut = pendingSettledFrames >= kPendingSettleFrames && waited > kPendingTimeoutSeconds;
      if (ready || timedOut)
      {
        pendingStart = false;
        if (timedOut && !ready)
          Log::Warn("The main menu did not report ready after {:.0f} s: starting the demo anyway", waited);
        Log::Info("Main menu reached: starting {}", currentDemo);
        StartCurrentDemo();
      }
      return;
    }

    if (!Engine::IsDemoPlaying())
    {
      if (seek == Seek::Restart)
        return;  // still loading the restarted demo
      firstServerTime.reset();
      // The demo ended or was left: pause and speed belonged to it.
      if (ownsTimescale || paused)
        ReleaseTime();
      seek = Seek::Idle;
      return;
    }

    // The first snapshot of the demo is its time origin. Prefer the demo
    // index (read from the file) and fall back to the first time seen.
    if (!firstServerTime && Engine::IsCgameReady() && Engine::SnapshotServerTime() > 0)
    {
      auto& s = GetSession();
      std::lock_guard _(s.mutex);
      if (s.demoIndex && s.demoIndex->FirstServerTime())
        firstServerTime = *s.demoIndex->FirstServerTime();
      else
        firstServerTime = Engine::SnapshotServerTime();
    }

    switch (seek)
    {
    case Seek::Idle:
      if (paused)
        Engine::SetRealtime(pausedRealtime);
      break;
    case Seek::Restart:
      if (HasScene())
      {
        seek = Seek::Forward;
        seekFrames = 0;
      }
      break;
    case Seek::Forward:
    {
      ++seekFrames;
      const int now = Engine::ClientServerTime() - *firstServerTime;
      const int target = static_cast<int>(std::llround(seekTarget * 1000.0));
      const int remaining = target - now;
      if (remaining <= kSeekToleranceMs || seekFrames > 20000)
      {
        seek = Seek::Idle;
        if (paused)
        {
          pausedRealtime = Engine::Realtime();
          ApplyTimescale(MinTimescale());
        }
        else
          ApplyTimescale(speed);
        if (seekFrames > 20000)
          Log::Warn("Seek gave up before reaching {:.3f} s", seekTarget);
        break;
      }
      // Read ahead at the normal timescale. (It used to be held near 0 here:
      // below a timescale of 0.1 the engine limits itself to timescale x 320
      // frames per second, at least 1, so a seek to a few minutes in took
      // minutes and the editor answered about once a second.)
      ApplyTimescale(1.0);
      const auto frameStart = std::chrono::steady_clock::now();
      if (seekLastFrame != std::chrono::steady_clock::time_point{})
      {
        const double took = std::chrono::duration<double>(frameStart - seekLastFrame).count();
        if (took < kSeekFrameBudget * 0.5)
          seekChunkMs = std::min(seekChunkMs * 2, kSeekChunkMaxMs);
        else if (took > kSeekFrameBudget * 2.0)
          seekChunkMs = std::max(seekChunkMs / 2, kSeekChunkMinMs);
      }
      seekLastFrame = frameStart;
      Engine::SetRealtime(Engine::Realtime() + std::min(remaining, seekChunkMs));
      if (paused)
        pausedRealtime = Engine::Realtime();
      break;
    }
    }
  }
}
