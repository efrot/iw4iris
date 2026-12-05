// IW4Iris Launcher — the game's textures, as the engine finds them
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "TextureIndex.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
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

    fs::path FromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

    std::string Lower(std::string s)
    {
      for (auto& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      return s;
    }

    // The search folders below the game folder, first searched first.
    struct Layer
    {
      const char* relative;  // with '/' separators
      const char* label;     // with '\' separators, as Windows users see it
    };
    constexpr Layer kLayers[] = {{"main/iw4x/x86", "main\\iw4x\\x86"}, {"main", "main"}};

    std::vector<std::string> IwdFiles(const fs::path& folder)
    {
      std::vector<std::string> names;
      std::error_code ec;
      for (fs::directory_iterator it(folder, ec), end; it != end; it.increment(ec))
        if (it->is_regular_file(ec) && Lower(Utf8(it->path().extension())) == ".iwd")
          names.push_back(Utf8(it->path().filename()));
      return names;
    }

    class Builder
    {
    public:
      explicit Builder(Index& index) : index_(index) {}

      void AddArchive(const fs::path& path, const std::string& name)
      {
        mz_zip_archive zip{};
        if (!mz_zip_reader_init_file(&zip, Utf8(path).c_str(), 0))
        {
          index_.unreadable.push_back(name);
          return;
        }
        const auto archive = Push({path, name, false});
        const mz_uint count = mz_zip_reader_get_num_files(&zip);
        for (mz_uint i = 0; i < count; ++i)
        {
          mz_zip_archive_file_stat st{};
          if (!mz_zip_reader_file_stat(&zip, i, &st) || st.m_is_directory)
            continue;
          if (const auto texture = textures::ImageNameFromEntry(st.m_filename))
            Add(*texture, {archive, i, static_cast<std::uint32_t>(st.m_uncomp_size)});
        }
        mz_zip_reader_end(&zip);
      }

      void AddLooseFolder(const fs::path& folder, const std::string& name)
      {
        std::error_code ec;
        const fs::path images = folder / "images";
        if (!fs::is_directory(images, ec))
          return;
        const auto archive = Push({folder, name, true});
        for (fs::directory_iterator it(images, ec), end; it != end; it.increment(ec))
        {
          if (!it->is_regular_file(ec))
            continue;
          if (const auto texture = textures::ImageNameFromEntry("images/" + Utf8(it->path().filename())))
            Add(*texture, {archive, 0, static_cast<std::uint32_t>(it->file_size(ec))});
        }
      }

    private:
      std::uint16_t Push(Archive archive)
      {
        index_.archives.push_back(std::move(archive));
        return static_cast<std::uint16_t>(index_.archives.size() - 1);
      }

      void Add(const std::string& texture, Source source)
      {
        const auto [it, inserted] = byName_.try_emplace(texture, index_.entries.size());
        if (inserted)
          index_.entries.push_back({texture, {}});
        auto& sources = index_.entries[it->second].sources;
        // The same name twice in one archive: the engine finds the first.
        if (sources.empty() || sources.back().archive != source.archive)
          sources.push_back(source);
      }

      Index& index_;
      std::unordered_map<std::string, std::size_t> byName_;
    };
  }  // namespace

  std::shared_ptr<Index> Build(const fs::path& gameFolder)
  {
    auto index = std::make_shared<Index>();
    index->gameFolder = gameFolder;
    Builder builder(*index);
    std::error_code ec;
    struct Localized
    {
      fs::path path;
      std::string name;
    };
    std::vector<Localized> localized;
    for (const auto& layer : kLayers)
    {
      const fs::path folder = gameFolder / FromUtf8(layer.relative);
      if (!fs::is_directory(folder, ec))
        continue;
      for (const auto& archive : textures::SearchOrder(IwdFiles(folder)))
      {
        const std::string name = std::string(layer.label) + "\\" + archive;
        if (textures::IsLocalizedArchive(archive))
          localized.push_back({folder / FromUtf8(archive), name});
        else
          builder.AddArchive(folder / FromUtf8(archive), name);
      }
      builder.AddLooseFolder(folder, std::string(layer.label) + "\\images (loose files)");
    }
    for (const auto& l : localized)
      builder.AddArchive(l.path, l.name);
    std::sort(index->entries.begin(), index->entries.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
    return index;
  }

  std::optional<std::vector<std::uint8_t>> Read(const Index& index, const std::string& name, const Source& source,
                                                std::string* error)
  {
    if (source.archive >= index.archives.size())
    {
      *error = "no such archive";
      return std::nullopt;
    }
    const auto& archive = index.archives[source.archive];
    if (archive.loose)
    {
      std::ifstream in(archive.path / "images" / FromUtf8(name + ".iwi"), std::ios::binary | std::ios::ate);
      if (in)
      {
        const auto size = static_cast<std::size_t>(in.tellg());
        std::vector<std::uint8_t> data(size);
        in.seekg(0);
        if (!size || in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size)))
          return data;
      }
      *error = "could not read the texture from " + archive.name;
      return std::nullopt;
    }
    mz_zip_archive zip{};
    if (!mz_zip_reader_init_file(&zip, Utf8(archive.path).c_str(), 0))
    {
      *error = "could not open " + archive.name;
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
      *error = "could not read the texture from " + archive.name;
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
