// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "MotionTracks.hpp"
#include "Capture.hpp"
#include "Director.hpp"
#include "Log.hpp"
#include "Session.hpp"

#include <iris/motion_export.hpp>
#include <iris/players.hpp>
#include <iris/recording.hpp>
#include <iris/scene.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>

namespace IW4Iris::MotionTracks
{
  namespace
  {
    struct Log_
    {
      bool active = false;
      iris::RecordingSettings recording;
      iris::ExportSettings exports;
      std::int64_t first = 0;
      std::int64_t count = 0;
      int width = 1920;
      int height = 1080;
      std::string projectName;
      std::string mapName;
      std::map<std::int64_t, iris::CameraState> camera;
      std::map<std::string, iris::Track> tracks;  // by name
    } log;

    std::mutex writtenMutex;
    std::string written;

    void Add(const std::string& name, const char* kind, std::int64_t frame, const iris::Vec3& world)
    {
      auto& t = log.tracks[name];
      if (t.name.empty())
      {
        t.name = name;
        t.kind = kind;
      }
      if (!t.frames.empty() && t.frames.back().frame == frame)
        t.frames.back().world = world;  // the same recorded frame built again
      else if (t.frames.empty() || t.frames.back().frame < frame)
        t.frames.push_back({frame, world});
    }

    void Begin(const Session& s)
    {
      log = {};
      log.active = true;
      log.recording = s.project.recording;
      log.exports = s.project.exports;
      const auto range = iris::ResolveRange(s.project.recording, s.project.timeline);
      const auto frames = iris::FramesInRange(range.start, range.end, s.project.recording.frameRate);
      log.first = frames.first;
      log.count = frames.count;
      log.width = s.status.renderWidth > 0 ? s.status.renderWidth : 1920;
      log.height = s.status.renderHeight > 0 ? s.status.renderHeight : 1080;
      log.projectName = s.project.name;
      log.mapName = std::filesystem::path(s.status.mapName).stem().string();  // "mp_quarry"
    }

    void Record(const Session& s, double time, const iris::CameraState& shown)
    {
      const std::int64_t frame = log.recording.frameRate.SecondsToFrame(time);
      if (frame < log.first || frame >= log.first + log.count)
        return;  // warm-up frames before the range
      log.camera[frame] = shown;
      if (log.exports.trackPlayers || log.exports.trackFeet)
        for (const auto& p : s.players.Players())
        {
          if (p.availability != iris::PlayerAvailability::Visible || !p.latest)
            continue;
          if (log.exports.trackPlayers)
            if (const auto eyes = s.players.EyesOf(p))
              Add(p.name + " eyes", "player-eyes", frame, eyes->position);
          if (log.exports.trackFeet)
            Add(p.name + " feet", "player-feet", frame, p.latest->origin);
        }
      if (log.exports.trackActors && Director::InFilmSet())
        for (const auto& a : s.project.scene.actors)
        {
          const auto st = iris::EvaluateActor(a, time);
          if (st.visible)
            Add(a.name + " eyes", "actor", frame,
                st.transform.position + iris::Vec3{0, 0, iris::EyeHeight(iris::Stance::Stand)});
        }
    }

    // The footage the recording wrote: the first picture of a sequence, or
    // the video.
    std::string FootagePath(const std::string& outputBase)
    {
      const std::filesystem::path base(std::u8string(outputBase.begin(), outputBase.end()));
      const auto dir = base.parent_path().u8string();
      const auto name = base.filename().u8string();
      std::string pattern = iris::BuildOutputPath(log.recording, std::string(dir.begin(), dir.end()),
                                                  std::string(name.begin(), name.end()));
      if (const auto at = pattern.find("%06d"); at != std::string::npos)
      {
        char number[32];
        std::snprintf(number, sizeof(number), "%06lld", static_cast<long long>(log.first));
        pattern.replace(at, 4, number);
      }
      for (auto& c : pattern)
        if (c == '\\')
          c = '/';
      return pattern;
    }

    void Finish(const std::string& outputBase)
    {
      iris::MotionExport m;
      m.info.name = log.projectName.empty() ? std::string("IW4Iris") : log.projectName;
      m.info.projectName = log.projectName;
      m.info.mapName = log.mapName;
      m.info.frameRate = log.recording.frameRate;
      m.info.width = log.width;
      m.info.height = log.height;
      m.info.unitsPerMetre = log.exports.unitsPerMetre;
      m.info.unitsPerPixel = log.exports.aeUnitsPerPixel;
      for (const auto& [frame, cam] : log.camera)
        m.camera.push_back({frame, log.recording.frameRate.FrameToSeconds(frame), cam});
      for (auto& [name, track] : log.tracks)
        m.tracks.push_back(std::move(track));
      m.tracks3d = log.exports.tracks3d;
      m.tracks2d = log.exports.tracks2d;
      m.footage = FootagePath(outputBase);
      m.footageIsSequence = iris::IsImageSequence(log.recording.format);
      const auto missing = log.count - static_cast<std::int64_t>(m.camera.size());
      log = {};
      if (m.camera.empty())
        return;
      std::thread([m = std::move(m), outputBase, missing] {
        const std::filesystem::path base(std::u8string(outputBase.begin(), outputBase.end()));
        auto write = [&](const char* suffix, const std::string& text) {
          auto path = base;
          path += suffix;
          std::ofstream out(path, std::ios::binary);
          out << text;
          return static_cast<bool>(out);
        };
        const bool ok = write(".jsx", iris::ExportMotionJsx(m)) && write(".iw4cam.json", iris::ExportMotionBlenderJson(m)) &&
                        write(".tracks.csv", iris::ExportTracksCsv(m));
        if (ok)
        {
          Log::Info("Motion tracks: {} frames, {} tracks written next to the recording ({}.jsx / .iw4cam.json / "
                    ".tracks.csv){}",
                    m.camera.size(), m.tracks.size(), outputBase,
                    missing > 0 ? " (" + std::to_string(missing) + " frames of the range were not built)" : "");
          std::lock_guard _(writtenMutex);
          written = outputBase + ".jsx";
        }
        else
          Log::Warn("Motion tracks: could not write next to {}", outputBase);
      }).detach();
    }
  }  // namespace

  void OnFrame(Session& s, std::optional<double> captureTime, const iris::CameraState& shown)
  {
    if (captureTime)
    {
      if (!log.active)
        Begin(s);
      Record(s, *captureTime, shown);
      return;
    }
    if (!log.active || Capture::IsActive())
      return;  // nothing logged, or the recording is still finishing
    const auto p = Capture::GetProgress();
    if (p.state == Capture::State::Done && log.exports.withRecording && !p.outputPath.empty())
      Finish(p.outputPath);
    else
      log = {};
  }

  std::string LastWritten()
  {
    std::lock_guard _(writtenMutex);
    return written;
  }
}  // namespace IW4Iris::MotionTracks
