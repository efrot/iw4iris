// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// Experiments (A0, Help → Diagnostics → Experiments). Runs one entry of
// iris::ExperimentCatalogue() in the cinematic copy:
//
//   1. refuses unless a demo or film set runs (the dvar inventory also runs
//      in the main menu), no recording runs and the offline guard is up;
//   2. pauses the demo (or plays it, for the projectile experiment), so
//      pictures differ only by what the experiment changes;
//   3. takes the first picture "as it is", then for each step applies its
//      dvars (from the experiment's base state), waits for the renderer and
//      takes a picture, read from the back buffer before the editor is
//      drawn, exactly what a recording would contain;
//   4. puts every dvar back as it was (overrides the editor had made stay),
//      un-hides what it hid and resumes the demo as it was;
//   5. writes iw4iris/experiments/<time>-<id>/: result.json (updated after
//      every step, so a crash still shows how far it got), the pictures as
//      PNG and the kind's raw data. Pictures are written on worker threads.
//
// While an experiment runs, the runtime does not re-apply the editor's
// camera and look dvars (they would undo the experiment's changes).
#pragma once

#include <iris/experiments.hpp>

#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json_fwd.hpp>

struct IDirect3DDevice9;

namespace IW4Iris
{
  class Session;
}

namespace IW4Iris::Experiments
{
  struct Status
  {
    bool running = false;
    std::string id;
    std::string title;
    std::string step;        // what happens now
    int stepIndex = 0;       // 0 = the first picture
    int stepCount = 0;
    std::string lastFolder;  // the last run, relative to iw4iris/
    std::string lastOutcome; // "finished", "failed: ...", "cancelled"
  };

  // Main thread (Session::Post from the editor).
  bool Start(Session& s, const std::string& id, std::string* error);
  void Cancel();
  // Main thread, once per frame with the session locked.
  void MainFrame(Session& s);
  // Any thread.
  bool IsRunning();
  Status GetStatus();

  // Render thread, before the editor is drawn: serves picture requests.
  void BackendFrame(IDirect3DDevice9* device);

  // Finished and failed runs, newest first (reads their result.json).
  struct PastRun
  {
    std::string folder;
    std::string id;
    std::string title;
    std::string startedAt;
    bool completed = false;
    std::string error;
    std::vector<std::string> findings;
  };
  std::vector<PastRun> PastRuns(const std::filesystem::path& baseDirectory, std::size_t limit = 50);
  // The latest result of each experiment, for the support bundle.
  nlohmann::json LatestResults(const std::filesystem::path& baseDirectory);
}
