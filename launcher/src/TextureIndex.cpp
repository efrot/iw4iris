// IW4Iris Launcher — the game's textures, as the engine finds them
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "TextureIndex.hpp"

#include <algorithm>
#include <cctype>
#include <unordered_map>

#include <miniz.h>

#include <iris/textures.hpp>

namespace fs = std::filesystem;

namespace iris::launcher::texture_index
{
  namespace
  {
    // miniz takes UTF-8 file names (and opens them with _wfopen on Windows).
    std::string Utf8(const fs::path& path)
    {
      const auto u8 = path.u8string();
      return std::string(u8.begin(), u8.end());
    }

    std::string Lower(std::string s)
    {
      for (auto& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      return s;
    }
  }  // namespace

  std::shared_ptr<Index> Build(const fs::path& folder)
  {
    auto index = std::make_shared<Index>();
    index->folder = folder;
    std::vector<std::string> names;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; it != end; it.increment(ec))
      if (it->is_regular_file(ec) && Lower(Utf8(it->path().extension())) == ".iwd")
        names.push_back(Utf8(it->path().filename()));
    std::unordered_map<std::string, std::size_t> byName;
    for (const auto& archiveName : textures::SearchOrder(names))
    {
      const fs::path path = folder / fs::path(std::u8string(archiveName.begin(), archiveName.end()));
      mz_zip_archive zip{};
      if (!mz_zip_reader_init_file(&zip, Utf8(path).c_str(), 0))
      {
        index->unreadable.push_back(archiveName);
        continue;
      }
      index->archives.push_back(path);
      index->archiveNames.push_back(archiveName);
      const auto archive = static_cast<std::uint16_t>(index->archives.size() - 1);
      const mz_uint count = mz_zip_reader_get_num_files(&zip);
      for (mz_uint i = 0; i < count; ++i)
      {
        mz_zip_archive_file_stat st{};
        if (!mz_zip_reader_file_stat(&zip, i, &st) || st.m_is_directory)
          continue;
        const auto name = textures::ImageNameFromEntry(st.m_filename);
        if (!name)
          continue;
        const auto [it, inserted] = byName.try_emplace(*name, index->entries.size());
        if (inserted)
          index->entries.push_back({*name, {}});
        auto& sources = index->entries[it->second].sources;
        // The same name twice in one archive: the engine finds the first.
        if (sources.empty() || sources.back().archive != archive)
          sources.push_back({archive, i, static_cast<std::uint32_t>(st.m_uncomp_size)});
      }
      mz_zip_reader_end(&zip);
    }
    std::sort(index->entries.begin(), index->entries.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
    return index;
  }

  std::optional<std::vector<std::uint8_t>> Read(const Index& index, const Source& source, std::string* error)
  {
    if (source.archive >= index.archives.size())
    {
      *error = "no such archive";
      return std::nullopt;
    }
    mz_zip_archive zip{};
    if (!mz_zip_reader_init_file(&zip, Utf8(index.archives[source.archive]).c_str(), 0))
    {
      *error = "could not open " + index.archiveNames[source.archive];
      return std::nullopt;
    }
    std::size_t size = 0;
    void* data = mz_zip_reader_extract_to_heap(&zip, source.entry, &size, 0);  // checks the CRC-32
    std::optional<std::vector<std::uint8_t>> out;
    if (data)
    {
      const auto* p = static_cast<const std::uint8_t*>(data);
      out.emplace(p, p + size);
      mz_free(data);
    }
    else
      *error = "could not read the texture from " + index.archiveNames[source.archive];
    mz_zip_reader_end(&zip);
    return out;
  }

  const Entry* Find(const Index& index, const std::string& name)
  {
    const std::string key = Lower(name);
    const auto it = std::lower_bound(index.entries.begin(), index.entries.end(), key,
                                     [](const Entry& e, const std::string& k) { return e.name < k; });
    return it != index.entries.end() && it->name == key ? &*it : nullptr;
  }
}  // namespace iris::launcher::texture_index
