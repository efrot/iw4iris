// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// Motion tracks of a recording: the camera every recorded frame was rendered
// with and where the tracked points (players' eyes / feet, characters) were,
// logged while the frames are built and written next to the footage when
// the recording has finished: <name>.jsx (After Effects), <name>.iw4cam.json
// (Blender) and <name>.tracks.csv. Frame numbers are the recording's own
// (the footage's file numbers), so everything lines up with the pictures.
#pragma once

#include <iris/camera.hpp>

#include <optional>
#include <string>

namespace IW4Iris
{
  class Session;
}

namespace IW4Iris::MotionTracks
{
  // Main thread, once per built frame with the session locked: `captureTime`
  // is Capture::FrameTime() (none outside a recording), `shown` the camera
  // the frame shows.
  void OnFrame(Session& s, std::optional<double> captureTime, const iris::CameraState& shown);

  // The files the last finished recording wrote (empty when none).
  std::string LastWritten();
}  // namespace IW4Iris::MotionTracks
