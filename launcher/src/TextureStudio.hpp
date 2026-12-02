// IW4Iris Launcher — Texture Studio
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// Browse the game's textures (main\*.iwd), preview them, export them as PNG
// and replace them with your own pictures. A replacement is an .iwi file in
// the cinematic environment's userraw\images, which IW4x searches before the
// game's archives; the game folder is only read. What was replaced is listed
// in <environment>\iw4iris\textures\overrides.json together with the fitted
// pictures, so a repair or a reinstall of the environment puts it back.
#pragma once

#include <d3d9.h>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "Environment.hpp"

namespace iris::launcher::texture_studio
{
  struct Context
  {
    IDirect3DDevice9* device = nullptr;
    std::filesystem::path gameFolder;   // the IW4x installation (read only)
    std::filesystem::path environment;  // the cinematic environment
    bool environmentReady = false;
    LogFn log;
    std::function<void()> launch;       // starts IW4Iris
  };

  // The Textures page.
  void Draw(const Context& context);

  // Files dropped onto the launcher window: a picture becomes the
  // replacement of the selected texture.
  void DropFiles(const std::vector<std::filesystem::path>& files);
  // Whether a dropped picture is waiting for the Textures page.
  bool HasDroppedFiles();

  // Writes every listed replacement whose .iwi is missing from userraw\images
  // again (after a repair or a reinstall). Returns how many were written.
  int ReapplyOverrides(const std::filesystem::path& environment, const LogFn& log);
  // How many replacements are listed (for Diagnostics).
  int CountOverrides(const std::filesystem::path& environment);

  // Releases the preview textures (before the device goes away).
  void Shutdown();
}  // namespace iris::launcher::texture_studio
