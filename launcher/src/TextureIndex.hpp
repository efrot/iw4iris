// IW4Iris Launcher — the game's textures, as the engine finds them
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// Lists images/*.iwi in the .iwd archives of a folder (main\), with every
// archive that has a name in the engine's search order (textures::SearchOrder),
// and reads a texture out of its archive. Read only. No Windows or Direct3D
// here (unit-tested).
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace iris::launcher::texture_index
{
  struct Source
  {
    std::uint16_t archive = 0;  // into Index::archives
    std::uint32_t entry = 0;    // file index inside the archive
    std::uint32_t size = 0;     // uncompressed bytes
  };

  struct Entry
  {
    std::string name;             // texture name, lower case
    std::vector<Source> sources;  // search order: the first is the one the game uses
  };

  struct Index
  {
    std::filesystem::path folder;
    std::vector<std::filesystem::path> archives;  // search order
    std::vector<std::string> archiveNames;
    std::vector<Entry> entries;                   // sorted by name
    std::vector<std::string> unreadable;          // archives that could not be opened
  };

  std::shared_ptr<Index> Build(const std::filesystem::path& folder);

  // The texture's file from its archive (CRC-checked).
  std::optional<std::vector<std::uint8_t>> Read(const Index& index, const Source& source, std::string* error);

  // The entry of a texture name, or nullptr.
  const Entry* Find(const Index& index, const std::string& name);
}  // namespace iris::launcher::texture_index
