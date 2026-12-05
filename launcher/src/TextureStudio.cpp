// IW4Iris Launcher — Texture Studio
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "TextureStudio.hpp"

#include "TextureIndex.hpp"

#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <ctime>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <thread>

#include <iris/iwi.hpp>
#include <iris/picture.hpp>
#include <iris/textures.hpp>

namespace fs = std::filesystem;

namespace iris::launcher::texture_studio
{
  namespace
  {
    namespace tx = iris::textures;

    const ImVec4 kAccent(0.545f, 0.486f, 0.965f, 1.0f);
    const ImVec4 kGood(0.5f, 0.9f, 0.6f, 1.0f);
    const ImVec4 kWarn(1.0f, 0.75f, 0.4f, 1.0f);
    const ImVec4 kBad(1.0f, 0.45f, 0.45f, 1.0f);

    // ------------------------------------------------------------ files

    fs::path TexturesFolder(const fs::path& env) { return env / "iw4iris" / "textures"; }
    fs::path ManifestFile(const fs::path& env) { return TexturesFolder(env) / "overrides.json"; }
    fs::path PicturesFolder(const fs::path& env) { return TexturesFolder(env) / "pictures"; }
    fs::path WorkFolder(const fs::path& env) { return TexturesFolder(env) / "work"; }
    fs::path OverridesFolder(const fs::path& env) { return env / "userraw" / "images"; }
    fs::path OverrideFile(const fs::path& env, const std::string& name) { return OverridesFolder(env) / Utf8Path(name + ".iwi"); }

    std::string Lower(std::string s)
    {
      for (auto& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      return s;
    }

    std::optional<std::vector<std::uint8_t>> ReadWholeFile(const fs::path& path, std::size_t limit = 256u << 20)
    {
      std::ifstream in(path, std::ios::binary | std::ios::ate);
      if (!in)
        return std::nullopt;
      const auto size = static_cast<std::size_t>(in.tellg());
      if (size > limit)
        return std::nullopt;
      std::vector<std::uint8_t> data(size);
      in.seekg(0);
      if (size && !in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size)))
        return std::nullopt;
      return data;
    }

    // Written next to the target, then moved over it.
    bool WriteFileAtomic(const fs::path& path, const std::vector<std::uint8_t>& data, std::string* error)
    {
      std::error_code ec;
      fs::create_directories(path.parent_path(), ec);
      const fs::path temporary = path.wstring() + L".tmp";
      {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        if (!out)
        {
          if (error)
            *error = "could not write " + Narrow(temporary.wstring());
          return false;
        }
      }
      if (!MoveFileExW(temporary.wstring().c_str(), path.wstring().c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
      {
        fs::remove(temporary, ec);
        if (error)
          *error = "could not replace " + Narrow(path.wstring()) + " (error " + std::to_string(GetLastError()) + ")";
        return false;
      }
      return true;
    }

    std::string NowIso()
    {
      const auto now = std::time(nullptr);
      std::tm tm{};
      gmtime_s(&tm, &now);
      char buf[32];
      std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm);
      return buf;
    }

    std::vector<tx::OverrideRecord> LoadManifest(const fs::path& env, std::string* error)
    {
      const auto data = ReadWholeFile(ManifestFile(env), 16u << 20);
      if (!data)
        return {};
      const std::string text(data->begin(), data->end());
      auto records = tx::ParseManifest(text, error);
      return records ? std::move(*records) : std::vector<tx::OverrideRecord>{};
    }

    bool SaveManifest(const fs::path& env, const std::vector<tx::OverrideRecord>& records, std::string* error)
    {
      const std::string text = tx::ManifestJson(records);
      return WriteFileAtomic(ManifestFile(env), std::vector<std::uint8_t>(text.begin(), text.end()), error);
    }

    std::string Bytes(std::size_t n)
    {
      char buf[32];
      if (n >= (1u << 20))
        std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(n) / (1024.0 * 1024.0));
      else
        std::snprintf(buf, sizeof(buf), "%.0f KB", static_cast<double>(n) / 1024.0);
      return buf;
    }

    using texture_index::Entry;
    using texture_index::Index;

    // ------------------------------------------------------------ preview

    enum class View
    {
      Color,
      Opaque,
      Alpha,
      Red,
      Green,
      Blue
    };
    const char* kViewNames[] = {"Colour + transparency", "Colour only", "Alpha (transparency)", "Red", "Green", "Blue"};

    // A preview texture, made on the UI thread (the device is not shared
    // with the worker threads) for one image (key) in one view.
    // Textures given up during a frame. The frame's draw list may still
    // use them, so they are released at the start of the next frame
    // (ReleaseRetired), after that frame was rendered.
    std::vector<IDirect3DTexture9*>& Retired()
    {
      static std::vector<IDirect3DTexture9*> retired;
      return retired;
    }

    void ReleaseRetired()
    {
      for (auto* texture : Retired())
        texture->Release();
      Retired().clear();
    }

    struct Preview
    {
      IDirect3DTexture9* texture = nullptr;
      std::uint64_t key = 0;
      View view = View::Color;

      void Release()
      {
        if (texture)
          Retired().push_back(texture);
        texture = nullptr;
        key = 0;
      }
    };

    std::atomic<std::uint64_t> nextId{1};

    IDirect3DTexture9* CreatePreviewTexture(IDirect3DDevice9* device, const iwi::Image& image, View view)
    {
      if (!device || image.width == 0 || image.height == 0)
        return nullptr;
      IDirect3DTexture9* texture = nullptr;
      if (FAILED(device->CreateTexture(image.width, image.height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture, nullptr)))
        return nullptr;
      D3DLOCKED_RECT rect{};
      if (FAILED(texture->LockRect(0, &rect, nullptr, 0)))
      {
        texture->Release();
        return nullptr;
      }
      for (std::uint32_t y = 0; y < image.height; ++y)
      {
        auto* row = static_cast<std::uint8_t*>(rect.pBits) + static_cast<std::size_t>(y) * static_cast<std::size_t>(rect.Pitch);
        for (std::uint32_t x = 0; x < image.width; ++x)
        {
          const std::uint8_t* p = &image.rgba[(static_cast<std::size_t>(y) * image.width + x) * 4];
          std::uint8_t r = p[0], g = p[1], b = p[2], a = p[3];
          switch (view)
          {
          case View::Color: break;
          case View::Opaque: a = 255; break;
          case View::Alpha: r = g = b = a; a = 255; break;
          case View::Red: g = b = r; a = 255; break;
          case View::Green: r = b = g; a = 255; break;
          case View::Blue: r = g = b; a = 255; break;
          }
          row[x * 4 + 0] = b;
          row[x * 4 + 1] = g;
          row[x * 4 + 2] = r;
          row[x * 4 + 3] = a;
        }
      }
      texture->UnlockRect(0);
      return texture;
    }

    // ------------------------------------------------------------ page state

    // The selected texture as the game has it, and the installed replacement.
    struct Loaded
    {
      std::uint64_t id = nextId.fetch_add(1);
      std::string name;
      std::string from;                    // archive the game uses
      std::vector<std::string> alsoIn;     // other archives with the name
      std::size_t fileSize = 0;
      std::optional<iwi::Header> header;
      std::optional<iwi::Image> image;
      std::string error;
      std::optional<iwi::Header> installedHeader;
      std::optional<iwi::Image> installed;  // userraw\images\<name>.iwi
      std::string installedError;
    };

    // A picture prepared as the replacement of a texture (not installed yet).
    struct Pending
    {
      std::uint64_t id = nextId.fetch_add(1);
      std::string name;
      fs::path source;
      std::optional<tx::Replacement> replacement;
      iwi::Image display;  // the encoded file decoded again: what the game will show
      std::string error;
      bool fromEdit = false;
    };

    struct PageState
    {
      std::mutex mutex;  // results of the worker threads
      std::shared_ptr<Index> index;
      bool indexing = false;
      fs::path indexFolder;
      std::shared_ptr<Loaded> loaded;
      bool loading = false;
      std::shared_ptr<Pending> pending;
      bool preparing = false;
      int generation = 0;  // bumped when the selection changes
      std::vector<fs::path> dropped;

      // UI thread only.
      std::string query;
      tx::Group group = tx::Group::All;
      std::vector<int> filtered;
      bool filterDirty = true;
      std::string selected;  // texture name
      bool scrollToSelected = false;
      fs::path overridesFor;
      bool overridesReady = false;
      bool overridesDirty = true;
      std::vector<tx::OverrideRecord> overrides;
      std::set<std::string> ours;     // replaced by Texture Studio (lower case)
      std::set<std::string> foreign;  // other .iwi files in userraw\images
      std::string manifestProblem;
      View view = View::Color;
      int zoom = 0;  // fit, 100 %, 200 %, 400 %
      bool showReplacement = false;
      std::uint64_t shownFor = 0;  // the Loaded whose default view was chosen
      Preview originalPreview, replacementPreview;
      std::string status;
      bool statusIsError = false;
      bool installedSomething = false;
      fs::path editFile;
      std::string editFor;
      fs::file_time_type editTime{};
      double editPolledAt = 0.0;
    };

    PageState& Page()
    {
      static PageState page;
      return page;
    }

    void SetStatus(std::string text, bool isError = false)
    {
      Page().status = std::move(text);
      Page().statusIsError = isError;
    }

    void RefreshOverrides(const Context& ctx)
    {
      auto& p = Page();
      if (!p.overridesDirty && p.overridesFor == ctx.environment && p.overridesReady == ctx.environmentReady)
        return;
      p.overridesDirty = false;
      p.overridesFor = ctx.environment;
      p.overridesReady = ctx.environmentReady;
      p.ours.clear();
      p.foreign.clear();
      p.manifestProblem.clear();
      p.overrides = ctx.environmentReady ? LoadManifest(ctx.environment, &p.manifestProblem) : std::vector<tx::OverrideRecord>{};
      for (const auto& r : p.overrides)
        p.ours.insert(Lower(r.image));
      std::error_code ec;
      if (ctx.environmentReady)
        for (fs::directory_iterator it(OverridesFolder(ctx.environment), ec), end; it != end; it.increment(ec))
          if (Lower(Narrow(it->path().extension().wstring())) == ".iwi")
          {
            const std::string name = Lower(Narrow(it->path().stem().wstring()));
            if (!p.ours.count(name))
              p.foreign.insert(name);
          }
      p.filterDirty = true;
    }

    void ReleasePreviews()
    {
      auto& p = Page();
      p.originalPreview.Release();
      p.replacementPreview.Release();
    }

    // Loads the selected texture (and its installed replacement) in the background.
    void Select(const Context& ctx, const std::shared_ptr<Index>& index, const Entry& entry)
    {
      auto& p = Page();
      ReleasePreviews();
      p.selected = entry.name;
      p.showReplacement = false;
      int generation = 0;
      {
        std::lock_guard _(p.mutex);
        generation = ++p.generation;
        p.loaded.reset();
        p.pending.reset();
        p.loading = true;
      }
      const fs::path installedFile = ctx.environmentReady ? OverrideFile(ctx.environment, entry.name) : fs::path();
      std::thread([index, entry, generation, installedFile] {
        auto loaded = std::make_shared<Loaded>();
        loaded->name = entry.name;
        if (!entry.sources.empty())
        {
          const auto& source = entry.sources.front();
          loaded->from = index->archives[source.archive].name;
          for (std::size_t i = 1; i < entry.sources.size(); ++i)
            loaded->alsoIn.push_back(index->archives[entry.sources[i].archive].name);
          if (const auto bytes = texture_index::Read(*index, entry.name, source, &loaded->error))
          {
            loaded->fileSize = bytes->size();
            loaded->header = iwi::ParseHeader(*bytes, &loaded->error);
            if (loaded->header && iwi::IsDecodable(loaded->header->format))
              loaded->image = iwi::Decode(*bytes, &loaded->error);
            else if (loaded->header)
              loaded->error = iwi::FormatName(loaded->header->format) + " textures cannot be shown yet";
          }
        }
        std::error_code ec;
        if (!installedFile.empty() && fs::exists(installedFile, ec))
        {
          if (const auto bytes = ReadWholeFile(installedFile))
          {
            loaded->installedHeader = iwi::ParseHeader(*bytes, &loaded->installedError);
            if (loaded->installedHeader)
              loaded->installed = iwi::Decode(*bytes, &loaded->installedError);
          }
          else
            loaded->installedError = "could not read " + Narrow(installedFile.filename().wstring());
        }
        auto& page = Page();
        std::lock_guard _(page.mutex);
        if (page.generation == generation)
        {
          page.loaded = std::move(loaded);
          page.loading = false;
        }
      }).detach();
    }

    // Turns a picture into the pending replacement of the loaded texture.
    void Prepare(const fs::path& file, bool fromEdit)
    {
      auto& p = Page();
      std::shared_ptr<Loaded> loaded;
      int generation = 0;
      {
        std::lock_guard _(p.mutex);
        loaded = p.loaded;
        generation = p.generation;
        if (p.preparing)
          return;
        if (!loaded || !loaded->header)
        {
          SetStatus("Pick a texture first, then choose the picture that replaces it.", true);
          return;
        }
        p.preparing = true;
      }
      const auto original = tx::FromHeader(*loaded->header);
      const std::string name = loaded->name;
      SetStatus("Preparing " + Narrow(file.filename().wstring()) + " ...");
      std::thread([file, fromEdit, original, name, generation] {
        auto pending = std::make_shared<Pending>();
        pending->name = name;
        pending->source = file;
        pending->fromEdit = fromEdit;
        if (const auto bytes = ReadWholeFile(file))
        {
          if (const auto picture = picture::Decode(*bytes, &pending->error))
            if (auto r = tx::MakeReplacement(original, *picture, &pending->error))
            {
              pending->display = iwi::Decode(r->iwi).value_or(r->fitted);
              pending->replacement = std::move(*r);
            }
        }
        else
          pending->error = "could not read " + Narrow(file.filename().wstring());
        auto& page = Page();
        std::lock_guard _(page.mutex);
        page.preparing = false;
        if (page.generation == generation)
        {
          page.pending = std::move(pending);
          page.showReplacement = true;
          page.status.clear();
          page.statusIsError = false;
        }
      }).detach();
    }

    bool Install(const Context& ctx, const Pending& pending, const Loaded& loaded, std::string* error)
    {
      if (!pending.replacement || !loaded.header)
        return false;
      auto& p = Page();
      const auto target = OverrideFile(ctx.environment, pending.name);
      std::error_code ec;
      if (p.foreign.count(Lower(pending.name)) && fs::exists(target, ec))
      {
        *error = "userraw\\images\\" + pending.name + ".iwi was put there by hand; IW4Iris does not overwrite it";
        return false;
      }
      const std::string pictureName = pending.name + ".png";
      const auto png = picture::EncodePng(pending.replacement->fitted);
      if (png.empty() || !WriteFileAtomic(PicturesFolder(ctx.environment) / Utf8Path(pictureName), png, error))
        return false;
      if (!WriteFileAtomic(target, pending.replacement->iwi, error))
        return false;
      std::string problem;
      auto records = LoadManifest(ctx.environment, &problem);
      records.erase(std::remove_if(records.begin(), records.end(),
                                   [&](const tx::OverrideRecord& r) { return Lower(r.image) == Lower(pending.name); }),
                    records.end());
      tx::OverrideRecord record;
      record.image = pending.name;
      record.archive = loaded.from;
      record.picture = pictureName;
      record.installedAt = NowIso();
      record.sourceFile = Narrow(pending.source.filename().wstring());
      record.original = tx::FromHeader(*loaded.header);
      records.push_back(record);
      std::sort(records.begin(), records.end(), [](const auto& a, const auto& b) { return a.image < b.image; });
      if (!SaveManifest(ctx.environment, records, error))
        return false;
      ctx.log("Texture Studio: replaced " + pending.name + " with " + record.sourceFile + " (" +
              iwi::FormatName(pending.replacement->format) + ", " + Bytes(pending.replacement->iwi.size()) + ")");
      return true;
    }

    bool Restore(const Context& ctx, const std::string& name, std::string* error)
    {
      std::string problem;
      auto records = LoadManifest(ctx.environment, &problem);
      const auto it = std::find_if(records.begin(), records.end(),
                                   [&](const tx::OverrideRecord& r) { return Lower(r.image) == Lower(name); });
      if (it == records.end())
      {
        *error = name + " was not replaced by IW4Iris";
        return false;
      }
      std::error_code ec;
      const auto target = OverrideFile(ctx.environment, it->image);
      if (fs::exists(target, ec) && !DeleteFileW(target.wstring().c_str()))
      {
        *error = "could not delete " + Narrow(target.wstring()) + " (is IW4Iris running?)";
        return false;
      }
      fs::remove(PicturesFolder(ctx.environment) / Utf8Path(it->picture), ec);
      records.erase(it);
      if (!SaveManifest(ctx.environment, records, error))
        return false;
      ctx.log("Texture Studio: restored the original " + name);
      return true;
    }

    std::optional<fs::path> AskForPicture()
    {
      wchar_t file[4 * MAX_PATH] = L"";
      OPENFILENAMEW ofn{};
      ofn.lStructSize = sizeof(ofn);
      ofn.hwndOwner = GetActiveWindow();
      ofn.lpstrFilter = L"Pictures (PNG, JPEG, BMP, TGA)\0*.png;*.jpg;*.jpeg;*.bmp;*.tga\0All files\0*.*\0";
      ofn.lpstrFile = file;
      ofn.nMaxFile = static_cast<DWORD>(std::size(file));
      ofn.lpstrTitle = L"Choose the picture that replaces this texture";
      ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
      if (!GetOpenFileNameW(&ofn))
        return std::nullopt;
      return fs::path(file);
    }

    std::optional<fs::path> AskWhereToSave(const fs::path& folder, const std::string& name)
    {
      std::error_code ec;
      fs::create_directories(folder, ec);
      wchar_t file[4 * MAX_PATH] = L"";
      const std::wstring initial = Widen(name + ".png");
      wcsncpy_s(file, initial.c_str(), _TRUNCATE);
      const std::wstring dir = folder.wstring();
      OPENFILENAMEW ofn{};
      ofn.lStructSize = sizeof(ofn);
      ofn.hwndOwner = GetActiveWindow();
      ofn.lpstrFilter = L"PNG picture\0*.png\0";
      ofn.lpstrDefExt = L"png";
      ofn.lpstrFile = file;
      ofn.nMaxFile = static_cast<DWORD>(std::size(file));
      ofn.lpstrInitialDir = dir.c_str();
      ofn.lpstrTitle = L"Export the texture as PNG";
      ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
      if (!GetSaveFileNameW(&ofn))
        return std::nullopt;
      return fs::path(file);
    }

    void RevealFile(const fs::path& file)
    {
      const std::wstring args = L"/select,\"" + file.wstring() + L"\"";
      ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
    }

    // Opens the texture as a PNG in the user's picture editor and watches
    // the file: every save becomes the pending replacement.
    void EditExternally(const Context& ctx, const Loaded& loaded)
    {
      auto& p = Page();
      const iwi::Image* image = loaded.installed ? &*loaded.installed : loaded.image ? &*loaded.image : nullptr;
      if (!image)
        return;
      const auto file = WorkFolder(ctx.environment) / Utf8Path(loaded.name + ".png");
      std::error_code ec;
      if (!fs::exists(file, ec))
      {
        std::string error;
        if (!WriteFileAtomic(file, picture::EncodePng(*image), &error))
        {
          SetStatus(error, true);
          return;
        }
      }
      p.editFile = file;
      p.editFor = loaded.name;
      p.editTime = fs::last_write_time(file, ec);
      // "edit" opens Paint (or the editor the user chose for PNG); some
      // setups only know "open".
      if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"edit", file.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
        ShellExecuteW(nullptr, L"open", file.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      SetStatus("Opened " + Narrow(file.filename().wstring()) + " in your picture editor. Save it there and the new "
                "version appears here.");
    }

    void PollEdit()
    {
      auto& p = Page();
      if (p.editFile.empty() || p.editFor != p.selected || ImGui::GetTime() - p.editPolledAt < 0.7)
        return;
      p.editPolledAt = ImGui::GetTime();
      std::error_code ec;
      const auto time = fs::last_write_time(p.editFile, ec);
      if (ec || time == p.editTime)
        return;
      p.editTime = time;
      Prepare(p.editFile, true);
    }

    // ------------------------------------------------------------ drawing

    void Checkerboard(ImDrawList* dl, ImVec2 a, ImVec2 b)
    {
      const float cell = 12.0f;
      dl->AddRectFilled(a, b, IM_COL32(58, 58, 64, 255));
      dl->PushClipRect(a, b, true);
      for (float y = a.y; y < b.y; y += cell)
        for (float x = a.x + (static_cast<int>((y - a.y) / cell) % 2 ? cell : 0.0f); x < b.x; x += 2 * cell)
          dl->AddRectFilled(ImVec2(x, y), ImVec2(std::min(x + cell, b.x), std::min(y + cell, b.y)), IM_COL32(86, 86, 94, 255));
      dl->PopClipRect();
    }

    void DrawImage(const Context& ctx, Preview& preview, const iwi::Image& image, std::uint64_t key, View view, int zoom,
                   ImVec2 area)
    {
      if (preview.key != key || preview.view != view || !preview.texture)
      {
        preview.Release();
        preview.texture = CreatePreviewTexture(ctx.device, image, view);
        preview.key = key;
        preview.view = view;
      }
      if (!preview.texture)
      {
        ImGui::TextColored(kBad, "The preview could not be created (%u x %u).", image.width, image.height);
        return;
      }
      const float w = static_cast<float>(image.width), h = static_cast<float>(image.height);
      ImGui::BeginChild("##canvas", area, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
      float scale = 1.0f;
      if (zoom == 0)
      {
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        scale = std::min({avail.x / w, avail.y / h, 8.0f});
      }
      else
        scale = static_cast<float>(1 << (zoom - 1));
      const ImVec2 size(w * scale, h * scale);
      ImVec2 pos = ImGui::GetCursorScreenPos();
      if (zoom == 0)
      {
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        pos.x += std::max(0.0f, (avail.x - size.x) * 0.5f);
        pos.y += std::max(0.0f, (avail.y - size.y) * 0.5f);
        ImGui::SetCursorScreenPos(pos);
      }
      auto* dl = ImGui::GetWindowDrawList();
      const ImVec2 end(pos.x + size.x, pos.y + size.y);
      if (view == View::Color)
        Checkerboard(dl, pos, end);
      dl->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(preview.texture)), pos, end);
      ImGui::Dummy(size);
      if (ImGui::IsItemHovered())
      {
        const ImVec2 m = ImGui::GetIO().MousePos;
        const auto x = static_cast<std::uint32_t>(std::clamp((m.x - pos.x) / scale, 0.0f, w - 1));
        const auto y = static_cast<std::uint32_t>(std::clamp((m.y - pos.y) / scale, 0.0f, h - 1));
        const std::uint8_t* px = &image.rgba[(static_cast<std::size_t>(y) * image.width + x) * 4];
        ImGui::SetTooltip("x %u, y %u\nR %u  G %u  B %u  A %u", x, y, px[0], px[1], px[2], px[3]);
      }
      ImGui::EndChild();
    }

    void DrawInfo(const Loaded& loaded, const Pending* pending)
    {
      if (!loaded.header)
        return;
      const auto& h = *loaded.header;
      std::string kind = h.IsCubemap() ? "cube map (6 faces, face 1 shown)" : "2D";
      if (!h.HasMipmaps())
        kind += ", no mip levels";
      ImGui::TextDisabled("Size");
      ImGui::SameLine(110);
      ImGui::Text("%u x %u", h.width, h.height);
      ImGui::SameLine(260);
      ImGui::TextDisabled("Format");
      ImGui::SameLine(340);
      ImGui::Text("%s", iwi::FormatName(h.format).c_str());
      ImGui::SameLine(470);
      ImGui::TextDisabled("Kind");
      ImGui::SameLine(530);
      ImGui::Text("%s", kind.c_str());
      ImGui::TextDisabled("From");
      ImGui::SameLine(110);
      ImGui::Text("%s (%s%s)", loaded.from.c_str(), Bytes(loaded.fileSize).c_str(), h.version == 9 ? ", map pack" : "");
      if (!loaded.alsoIn.empty())
      {
        std::string others;
        for (const auto& a : loaded.alsoIn)
          others += (others.empty() ? "" : ", ") + a;
        ImGui::SameLine();
        ImGui::TextDisabled("(also in %s; the game uses the first)", others.c_str());
      }
      if (pending && pending->replacement)
      {
        const auto& r = *pending->replacement;
        ImGui::TextDisabled("New");
        ImGui::SameLine(110);
        ImGui::Text("%s, written as %s (%s)", Narrow(pending->source.filename().wstring()).c_str(),
                    iwi::FormatName(r.format).c_str(), Bytes(r.iwi.size()).c_str());
        if (r.resized)
          ImGui::TextColored(kWarn, "Scaled to %u x %u, the size of the game's texture.", h.width, h.height);
        if (r.transparencyDropped)
          ImGui::TextColored(kWarn, "The picture's transparency is not kept: this texture has none.");
      }
    }
  }  // namespace

  void DropFiles(const std::vector<fs::path>& files)
  {
    auto& p = Page();
    std::lock_guard _(p.mutex);
    p.dropped = files;
  }

  bool HasDroppedFiles()
  {
    auto& p = Page();
    std::lock_guard _(p.mutex);
    return !p.dropped.empty();
  }

  int CountOverrides(const fs::path& environment)
  {
    std::string problem;
    return static_cast<int>(LoadManifest(environment, &problem).size());
  }

  int ReapplyOverrides(const fs::path& environment, const LogFn& log)
  {
    std::string problem;
    const auto records = LoadManifest(environment, &problem);
    if (!problem.empty())
      log("Texture Studio: " + problem);
    int written = 0;
    std::error_code ec;
    for (const auto& r : records)
    {
      const auto target = OverrideFile(environment, r.image);
      if (fs::exists(target, ec))
        continue;
      std::string error;
      const auto bytes = ReadWholeFile(PicturesFolder(environment) / Utf8Path(r.picture));
      std::optional<iwi::Image> picture;
      std::optional<tx::Replacement> replacement;
      if (!bytes)
        error = "its picture " + r.picture + " is missing";
      else if ((picture = picture::Decode(*bytes, &error)))
        replacement = tx::MakeReplacement(r.original, *picture, &error);
      if (replacement && WriteFileAtomic(target, replacement->iwi, &error))
      {
        ++written;
        log("Texture Studio: put the replacement of " + r.image + " back");
      }
      else
        log("Texture Studio: could not put the replacement of " + r.image + " back: " + error);
    }
    return written;
  }

  void Shutdown()
  {
    ReleasePreviews();
    ReleaseRetired();
  }

  void Draw(const Context& ctx)
  {
    auto& p = Page();
    ReleaseRetired();  // what the previous frame drew is on screen by now
    ImGui::TextColored(kAccent, "Textures");
    ImGui::SameLine();
    ImGui::TextDisabled("Replace any texture of the game with your own picture, for IW4Iris only.");
    ImGui::Separator();

    std::error_code ec;
    const fs::path main = ctx.gameFolder / "main";
    if (ctx.gameFolder.empty() || !fs::is_directory(main, ec))
    {
      ImGui::TextWrapped("Choose the IW4x game folder on the Setup page first: the textures are read from its main folder.");
      return;
    }

    // Snapshot of the workers' results.
    std::shared_ptr<Index> index;
    std::shared_ptr<Loaded> loaded;
    std::shared_ptr<Pending> pending;
    bool loading = false, preparing = false;
    std::vector<fs::path> dropped;
    {
      std::lock_guard _(p.mutex);
      const fs::path game = ctx.gameFolder;
      if ((!p.index || p.index->gameFolder != game) && !p.indexing)
      {
        p.indexing = true;
        p.indexFolder = game;
        std::thread([game] {
          auto built = texture_index::Build(game);
          auto& page = Page();
          std::lock_guard lock(page.mutex);
          if (page.indexFolder == game)
            page.index = std::move(built);
          page.indexing = false;
          page.filterDirty = true;
        }).detach();
      }
      index = p.index && p.index->gameFolder == game ? p.index : nullptr;
      loaded = p.loaded;
      pending = p.pending;
      loading = p.loading;
      preparing = p.preparing;
      if (index)
        dropped.swap(p.dropped);
    }
    RefreshOverrides(ctx);
    if (!index)
    {
      ImGui::TextColored(kWarn, "Reading the game's texture archives ...");
      return;
    }
    if (!dropped.empty())
    {
      if (!ctx.environmentReady)
        SetStatus("Set up the cinematic environment first (Home: Install & Launch).", true);
      else
        Prepare(dropped.front(), false);
    }
    PollEdit();

    // Search and quick filters.
    ImGui::SetNextItemWidth(320);
    if (ImGui::InputTextWithHint("##search", "Search, e.g. cheytac, loadscreen, flag", &p.query))
      p.filterDirty = true;
    for (const auto g : tx::kGroups)
    {
      ImGui::SameLine();
      const bool active = p.group == g;
      if (active)
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.55f));
      if (ImGui::SmallButton(std::string(tx::Label(g)).c_str()))
      {
        p.group = g;
        p.filterDirty = true;
      }
      if (active)
        ImGui::PopStyleColor();
    }
    if (p.filterDirty)
    {
      p.filterDirty = false;
      p.filtered.clear();
      for (int i = 0; i < static_cast<int>(index->entries.size()); ++i)
      {
        const auto& name = index->entries[static_cast<std::size_t>(i)].name;
        const bool replaced = p.ours.count(name) || p.foreign.count(name);
        if (p.group == tx::Group::Replaced ? !replaced : !tx::InGroup(name, p.group))
          continue;
        if (tx::Matches(name, p.query))
          p.filtered.push_back(i);
      }
    }

    // List.
    const float listWidth = 330.0f;
    ImGui::BeginChild("##texlist", ImVec2(listWidth, 0), ImGuiChildFlags_Borders);
    ImGui::TextDisabled("%d of %d textures", static_cast<int>(p.filtered.size()), static_cast<int>(index->entries.size()));
    for (const auto& archive : index->unreadable)
      ImGui::TextColored(kWarn, "Could not read %s", archive.c_str());
    int move = 0;
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows))
    {
      if (ImGui::IsKeyPressed(ImGuiKey_DownArrow))
        move = 1;
      if (ImGui::IsKeyPressed(ImGuiKey_UpArrow))
        move = -1;
    }
    int current = -1;
    for (int i = 0; i < static_cast<int>(p.filtered.size()); ++i)
      if (index->entries[static_cast<std::size_t>(p.filtered[static_cast<std::size_t>(i)])].name == p.selected)
        current = i;
    int clicked = -1;
    if (move && !p.filtered.empty())
    {
      clicked = std::clamp(current + move, 0, static_cast<int>(p.filtered.size()) - 1);
      p.scrollToSelected = true;
    }
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(p.filtered.size()));
    if (p.scrollToSelected && (clicked >= 0 || current >= 0))
      clipper.IncludeItemByIndex(clicked >= 0 ? clicked : current);
    while (clipper.Step())
      for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
      {
        const auto& e = index->entries[static_cast<std::size_t>(p.filtered[static_cast<std::size_t>(row)])];
        ImGui::PushID(row);
        const bool isSelected = e.name == p.selected || row == clicked;
        if (ImGui::Selectable(e.name.c_str(), isSelected))
          clicked = row;
        if (p.ours.count(e.name))
        {
          ImGui::SameLine(listWidth - 90);
          ImGui::TextColored(kGood, "replaced");
        }
        else if (p.foreign.count(e.name))
        {
          ImGui::SameLine(listWidth - 90);
          ImGui::TextColored(kWarn, "userraw");
        }
        if (p.scrollToSelected && isSelected)
        {
          ImGui::SetScrollHereY(0.5f);
          p.scrollToSelected = false;
        }
        ImGui::PopID();
      }
    ImGui::EndChild();
    if (clicked >= 0)
    {
      const auto& e = index->entries[static_cast<std::size_t>(p.filtered[static_cast<std::size_t>(clicked)])];
      if (e.name != p.selected)
      {
        Select(ctx, index, e);
        loaded.reset();
        pending.reset();
        loading = true;
        SetStatus("");
      }
    }

    // Preview and actions.
    ImGui::SameLine();
    ImGui::BeginChild("##texpreview", ImVec2(0, 0), ImGuiChildFlags_None);
    if (p.selected.empty())
    {
      ImGui::Spacing();
      ImGui::TextColored(kAccent, "Make the game look the way your film needs");
      ImGui::TextWrapped("Pick a texture on the left (search helps: \"cheytac\", \"loadscreen\", \"flag\"). You can look at "
                         "it, save it as a PNG, and replace it with your own picture: a skin for a weapon, a poster on a "
                         "wall, a logo on a flag.");
      ImGui::Spacing();
      ImGui::BulletText("Replace with a picture: choose a PNG, JPEG, BMP or TGA, or drop one onto this window.");
      ImGui::BulletText("Edit in my picture editor: opens the texture in Paint (or your editor); every save shows up here.");
      ImGui::BulletText("Install puts it into IW4Iris' own copy of the game. Your normal game is never changed.");
      ImGui::BulletText("Restore original takes it out again.");
      ImGui::Spacing();
      ImGui::TextDisabled("Replacements are kept in %s", Narrow(TexturesFolder(ctx.environment).wstring()).c_str());
      ImGui::EndChild();
      return;
    }
    ImGui::TextColored(kAccent, "%s", p.selected.c_str());
    const bool ours = p.ours.count(p.selected) > 0;
    const bool foreign = p.foreign.count(p.selected) > 0;
    ImGui::SameLine();
    if (pending && pending->replacement)
      ImGui::TextColored(kWarn, "%s", pending->fromEdit ? "edited, not installed yet" : "new picture, not installed yet");
    else if (ours)
      ImGui::TextColored(kGood, "replaced in IW4Iris");
    else if (foreign)
      ImGui::TextColored(kWarn, "replaced by a file in userraw\\images (not made by IW4Iris)");
    else
      ImGui::TextDisabled("as in the game");

    if (loading || !loaded)
    {
      ImGui::TextDisabled("Loading ...");
      ImGui::EndChild();
      return;
    }
    // A texture that is replaced opens on its replacement: that is what
    // the game shows.
    if (p.shownFor != loaded->id)
    {
      p.shownFor = loaded->id;
      if (!(pending && pending->replacement))
        p.showReplacement = loaded->installed.has_value();
    }

    const iwi::Image* replacementImage = pending && pending->replacement ? &pending->display
                                         : loaded->installed            ? &*loaded->installed
                                                                        : nullptr;
    const std::uint64_t replacementKey = pending && pending->replacement ? pending->id * 2 : loaded->id * 2 + 1;
    // Toolbar: which picture, which channels, zoom.
    if (replacementImage)
    {
      if (ImGui::RadioButton("Game original", !p.showReplacement))
        p.showReplacement = false;
      ImGui::SameLine();
      if (ImGui::RadioButton(pending && pending->replacement ? "New picture" : "Replacement", p.showReplacement))
        p.showReplacement = true;
      ImGui::SetItemTooltip("Exactly what the game will show, compression included.");
      ImGui::SameLine();
      ImGui::TextDisabled("|");
      ImGui::SameLine();
    }
    else
      p.showReplacement = false;
    ImGui::SetNextItemWidth(200);
    int view = static_cast<int>(p.view);
    if (ImGui::Combo("##view", &view, kViewNames, IM_ARRAYSIZE(kViewNames)))
      p.view = static_cast<View>(view);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110);
    const char* zooms[] = {"Fit", "100 %", "200 %", "400 %"};
    ImGui::Combo("##zoom", &p.zoom, zooms, IM_ARRAYSIZE(zooms));

    const float infoHeight = 150.0f;
    const ImVec2 area(0, std::max(120.0f, ImGui::GetContentRegionAvail().y - infoHeight));
    if (p.showReplacement && replacementImage)
      DrawImage(ctx, p.replacementPreview, *replacementImage, replacementKey, p.view, p.zoom, area);
    else if (loaded->image)
      DrawImage(ctx, p.originalPreview, *loaded->image, loaded->id * 2, p.view, p.zoom, area);
    else
    {
      ImGui::BeginChild("##canvas", area, ImGuiChildFlags_Borders);
      ImGui::TextColored(kBad, "%s", loaded->error.empty() ? "This texture cannot be shown." : loaded->error.c_str());
      ImGui::EndChild();
    }

    DrawInfo(*loaded, pending.get());
    if (pending && !pending->error.empty())
      ImGui::TextColored(kBad, "%s: %s", Narrow(pending->source.filename().wstring()).c_str(), pending->error.c_str());
    if (!loaded->installedError.empty())
      ImGui::TextColored(kBad, "The installed replacement: %s", loaded->installedError.c_str());

    // Actions.
    const bool canReplace = ctx.environmentReady && loaded->header && tx::ReplacementFormat(tx::FromHeader(*loaded->header));
    if (pending && pending->replacement)
    {
      if (ImGui::Button("Install into IW4Iris", ImVec2(200, 32)))
      {
        std::string error;
        if (Install(ctx, *pending, *loaded, &error))
        {
          p.installedSomething = true;
          p.overridesDirty = true;
          SetStatus("Installed. IW4Iris loads textures when it starts a map: start IW4Iris, or restart it if it is open.");
          if (const auto* e = texture_index::Find(*index, p.selected))
            Select(ctx, index, *e);
          p.showReplacement = true;
        }
        else
          SetStatus("Not installed: " + error, true);
      }
      ImGui::SetItemTooltip("Writes userraw\\images\\%s.iwi into the cinematic environment.\nThe game folder is not touched.",
                            p.selected.c_str());
      ImGui::SameLine();
      if (ImGui::Button("Discard", ImVec2(100, 32)))
      {
        std::lock_guard _(p.mutex);
        p.pending.reset();
        p.showReplacement = loaded->installed.has_value();
        p.replacementPreview.Release();
      }
    }
    else
    {
      ImGui::BeginDisabled(!canReplace || preparing || foreign);
      if (ImGui::Button(preparing ? "Preparing ..." : "Replace with a picture ...", ImVec2(220, 32)))
        if (const auto file = AskForPicture())
          Prepare(*file, false);
      ImGui::SetItemTooltip("PNG, JPEG, BMP or TGA. It is scaled to the texture's size and compressed like the original.\n"
                            "You can also drop a picture onto this window.");
      ImGui::SameLine();
      if (ImGui::Button("Edit in my picture editor", ImVec2(220, 32)))
        EditExternally(ctx, *loaded);
      ImGui::SetItemTooltip("Saves the texture as a PNG and opens it in your picture editor.\nEvery time you save it there, the "
                            "new version appears here, ready to install.");
      ImGui::EndDisabled();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!loaded->image);
    if (ImGui::Button("Export PNG ...", ImVec2(140, 32)))
    {
      const iwi::Image* image = p.showReplacement && replacementImage ? replacementImage : &*loaded->image;
      if (const auto file = AskWhereToSave(ctx.environment / "iw4iris" / "exports" / "textures", p.selected))
      {
        std::string error;
        if (WriteFileAtomic(*file, picture::EncodePng(*image), &error))
        {
          SetStatus("Saved " + Narrow(file->wstring()));
          RevealFile(*file);
        }
        else
          SetStatus(error, true);
      }
    }
    ImGui::EndDisabled();
    if (ours && !(pending && pending->replacement))
    {
      ImGui::SameLine();
      if (ImGui::Button("Restore original", ImVec2(160, 32)))
      {
        std::string error;
        if (Restore(ctx, p.selected, &error))
        {
          p.overridesDirty = true;
          SetStatus("The original is back (from the next start of a map in IW4Iris).");
          if (const auto* e = texture_index::Find(*index, p.selected))
            Select(ctx, index, *e);
        }
        else
          SetStatus(error, true);
      }
    }
    if (!ctx.environmentReady)
      ImGui::TextColored(kWarn, "Set up the cinematic environment (Home: Install & Launch) to replace textures.");
    else if (loaded->header && !tx::ReplacementFormat(tx::FromHeader(*loaded->header)))
      ImGui::TextDisabled("Cube maps and wavelet-compressed textures cannot be replaced yet.");
    else if (foreign)
      ImGui::TextDisabled("userraw\\images\\%s.iwi was put there by hand; IW4Iris leaves it alone.", p.selected.c_str());
    if (!p.editFile.empty() && p.editFor == p.selected)
    {
      ImGui::TextDisabled("Watching %s for saves.", Narrow(p.editFile.filename().wstring()).c_str());
      ImGui::SameLine();
      if (ImGui::SmallButton("Stop watching"))
        p.editFile.clear();
    }
    if (!p.status.empty())
      ImGui::TextColored(p.statusIsError ? kBad : kGood, "%s", p.status.c_str());
    if (p.installedSomething && ctx.launch && ImGui::SmallButton("Launch IW4Iris to see it"))
      ctx.launch();
    if (!p.manifestProblem.empty())
      ImGui::TextColored(kWarn, "overrides.json: %s", p.manifestProblem.c_str());
    ImGui::EndChild();
  }
}  // namespace iris::launcher::texture_studio
