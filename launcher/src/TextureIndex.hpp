// IW4Iris Launcher — the game's textures, as the engine finds them
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// Lists images/*.iwi the way IW4x's file system searches for them, read
// from its `path` command (2026-12-02):
//
//   main\iw4x\x86\*.iwd        IW4x's own base folder (BASEGAME), later names first
//   main\iw4x\x86\images\       loose files there
//   main\*.iwd                  the game's archives, later names first
//   main\images\                loose files there
//   localized_*.iwd             of both folders, last
//
// (The cinematic environment's userraw comes before all of these; Texture
// Studio handles it as the replacements.) Every place that has a name is
// kept, in that order. Read only. No Windows or Direct3D here (unit-tested).
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace iris::launcher::texture_index
{
  struct Archive
  {
    std::filesystem::path path;  // the .iwd, or the folder that holds images\ for loose files
    std::string name;            // shown to the user: "main\iw4x\x86\iw4x_00.iwd", "main\images (loose files)"
    bool loose = false;
  };

  struct Source
  {
    std::uint16_t archive = 0;  // into Index::archives
    std::uint32_t entry = 0;    // file index inside an .iwd (unused for loose files)
    std::uint32_t size = 0;     // bytes
  };

  struct Entry
  {
    std::string name;             // texture name, lower case
    std::vector<Source> sources;  // search order: the first is the one the game uses
  };

  struct Index
  {
    std::filesystem::path gameFolder;
    std::vector<Archive> archives;        // search order
    std::vector<Entry> entries;           // sorted by name
    std::vector<std::string> unreadable;  // archives that could not be opened
  };

  // `gameFolder` is the IW4x installation (the folder with main\).
  std::shared_ptr<Index> Build(const std::filesystem::path& gameFolder);

  // The file of texture `name` at one of its sources (CRC-checked for archives).
  std::optional<std::vector<std::uint8_t>> Read(const Index& index, const std::string& name, const Source& source,
                                                std::string* error);

  // The entry of a texture name, or nullptr.
  const Entry* Find(const Index& index, const std::string& name);
}  // namespace iris::launcher::texture_index
