// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// Demo playback control on the game's main thread.
//
//   * Play: the demo is copied to <game>/userraw/demos/iw4iris/ (userraw is a
//     search path IW4x registers) and started with the engine's "demo"
//     command; the user's demo folders are never written to.
//   * Speed: the engine's timescale (Game::com_timescale).
//   * Pause: holds clientStatic_t::realtime, which drives the client's demo
//     clock, at the paused value (and the timescale at its minimum).
//   * Seek forward: advances clientStatic_t::realtime in steps so the client
//     reads the demo up to the target, as fast as the game can parse it. The
//     timescale stays at 1 meanwhile and the step adapts to the frame time.
//   * Seek backward: there is no engine state to rewind to, so the demo is
//     restarted (its first snapshot is the checkpoint) and played forward to
//     the target. Exact, but takes as long as parsing up to the target.
//
// Scene time is the demo's time in seconds since its first snapshot. When
// the demo is an angle of a project (another recording of the main demo's
// match), SetClock makes scene time the main demo's instead: the angle's
// own time plus its shift, so the timeline, cuts and moments line up.
#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace IW4Iris::DemoControl
{
  bool Play(const std::filesystem::path& demo, std::string* error);
  void Stop();
  // Ends pause / seek and gives the engine's timescale back (1.0). Called
  // when a demo ends or is stopped, and before a film set loads.
  void ReleaseTime();

  void Update();  // once per frame

  double SceneTime();
  // The demo playing is an angle: scene time follows the main demo's clock
  // (whose first snapshot has `mainFirstServerTime`), with the angle's server
  // time `offsetMs` ahead of the main demo's. Cleared by Play and ClearClock.
  void SetClock(int mainFirstServerTime, int offsetMs);
  void ClearClock();
  // Seconds added to the demo's own time (0 without a clock, or before the
  // demo's first snapshot is known).
  double SceneShift();
  // Server time of the demo's first snapshot (its time origin), once known.
  std::optional<int> FirstServerTime();
  bool HasScene();          // a demo is playing and its first snapshot is known
  bool Seek(double sceneTime);
  bool IsSeeking();
  void CancelSeek();

  void SetPaused(bool paused);
  bool IsPaused();
  // A paused or seeking demo: IW4Iris holds the demo's clock (pause keeps the
  // timescale near 0). IW4x's frame wait asks this on the main thread so the
  // engine's low-timescale frame limit (timescale x 320 FPS, at least 1)
  // does not slow the editor down to about one frame a second
  // (patches/0002-iw4iris-render-clock-frame-wait.patch).
  bool HoldsTime();
  // Advances a paused demo by `seconds` of scene time.
  void Step(double seconds);
  // Playback speed (timescale) while not paused; clamped to the dvar's range.
  void SetSpeed(double speed);
  double Speed();
}
