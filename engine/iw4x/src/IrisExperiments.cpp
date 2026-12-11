// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// Experiments runner (A0); see Experiments.hpp for the order of work and
// core/include/iris/experiments.hpp for the catalogue.
#include "Experiments.hpp"
#include "Capture.hpp"
#include "DemoControl.hpp"
#include "Director.hpp"
#include "Engine.hpp"
#include "Log.hpp"
#include "OfflineGuard.hpp"
#include "Runtime.hpp"
#include "Session.hpp"

#include <iris/picture.hpp>
#include <iris/version.hpp>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <format>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <tuple>

#include <nlohmann/json.hpp>

namespace IW4Iris::Experiments
{
  namespace
  {
    constexpr int kSettleFrames = 8;            // the renderer runs a frame or two behind; settings settle
    constexpr int kPictureTimeoutFrames = 180;  // no picture after this: the frame is not being presented
    constexpr int kSampleFrames = 300;          // entities: about 5 s at 60 FPS
    constexpr std::size_t kMaxMissileSamples = 400;

    std::string NowIso()
    {
      const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
      std::tm tm{};
      gmtime_s(&tm, &now);
      char text[32];
      std::strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%SZ", &tm);
      return text;
    }

    std::string Slug(const std::string& label)
    {
      std::string out;
      for (const char ch : label)
      {
        const auto c = static_cast<unsigned char>(ch);
        if (std::isalnum(c))
          out.push_back(static_cast<char>(std::tolower(c)));
        else if (!out.empty() && out.back() != '-')
          out.push_back('-');
        if (out.size() >= 40)
          break;
      }
      while (!out.empty() && out.back() == '-')
        out.pop_back();
      return out.empty() ? "picture" : out;
    }

    // "maps/mp/mp_favela.d3dbsp" -> "mp_favela"
    std::string MapBase(std::string map)
    {
      if (const auto slash = map.find_last_of("/\\"); slash != std::string::npos)
        map = map.substr(slash + 1);
      if (map.size() > 7 && map.compare(map.size() - 7, 7, ".d3dbsp") == 0)
        map.resize(map.size() - 7);
      return map;
    }

    const char* EntityTypeName(int type)
    {
      static constexpr const char* names[] = {"general",      "player",        "player corpse",  "item",
                                              "missile",      "invisible",     "script mover",   "sound blend",
                                              "fx",           "loop fx",       "primary light",  "turret",
                                              "helicopter",   "plane",         "vehicle",        "vehicle collmap",
                                              "vehicle corpse", "vehicle spawner", "events"};
      if (type >= 0 && type < static_cast<int>(std::size(names)))
        return names[type];
      return type >= Game::ET_EVENTS ? "event" : "unknown";
    }

    const char* FormatName(D3DFORMAT format)
    {
      switch (format)
      {
      case D3DFMT_R32F: return "R32F";
      case D3DFMT_R16F: return "R16F";
      case D3DFMT_G16R16F: return "G16R16F";
      case D3DFMT_A16B16G16R16F: return "A16B16G16R16F";
      case D3DFMT_G32R32F: return "G32R32F";
      case D3DFMT_A32B32G32R32F: return "A32B32G32R32F";
      case D3DFMT_A8R8G8B8: return "A8R8G8B8";
      case D3DFMT_X8R8G8B8: return "X8R8G8B8";
      case D3DFMT_D24S8: return "D24S8";
      case D3DFMT_D16: return "D16";
      default: return "other";
      }
    }

    // ------------------------------------------------------------ pictures (render thread)

    struct Picture
    {
      std::vector<std::uint8_t> bgra;
      int width = 0;
      int height = 0;
      std::string backBuffer;  // "1920 x 1080, X8R8G8B8, no multisampling"
      bool depthWanted = false;
      std::vector<float> depth;
      int depthWidth = 0;
      int depthHeight = 0;
      nlohmann::json depthInfo = nlohmann::json::object();
    };

    std::mutex pictureMutex;
    bool pictureWanted = false;  // guarded by pictureMutex
    bool pictureDepth = false;
    std::optional<Picture> pictureReady;
    std::atomic<bool> pictureRequested{false};  // a cheap check for the render thread

    void ReadBackBuffer(IDirect3DDevice9* device, Picture& p)
    {
      IDirect3DSurface9* back = nullptr;
      if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back)
      {
        p.backBuffer = "the back buffer could not be read";
        return;
      }
      D3DSURFACE_DESC desc{};
      back->GetDesc(&desc);
      p.backBuffer = std::format("{} x {}, {} (format {}), {}", desc.Width, desc.Height, FormatName(desc.Format),
                                 static_cast<int>(desc.Format),
                                 desc.MultiSampleType == D3DMULTISAMPLE_NONE
                                     ? std::string("no multisampling")
                                     : std::format("{}x multisampling", static_cast<int>(desc.MultiSampleType)));
      if (desc.Format != D3DFMT_X8R8G8B8 && desc.Format != D3DFMT_A8R8G8B8)
      {
        back->Release();
        return;
      }
      IDirect3DSurface9* resolve = nullptr;
      IDirect3DSurface9* system = nullptr;
      IDirect3DSurface9* source = back;
      if (desc.MultiSampleType != D3DMULTISAMPLE_NONE &&
          SUCCEEDED(device->CreateRenderTarget(desc.Width, desc.Height, desc.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &resolve, nullptr)) &&
          SUCCEEDED(device->StretchRect(back, nullptr, resolve, nullptr, D3DTEXF_NONE)))
        source = resolve;
      if (SUCCEEDED(device->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, &system, nullptr)) &&
          SUCCEEDED(device->GetRenderTargetData(source, system)))
      {
        D3DLOCKED_RECT locked{};
        if (SUCCEEDED(system->LockRect(&locked, nullptr, D3DLOCK_READONLY)))
        {
          const std::size_t row = static_cast<std::size_t>(desc.Width) * 4;
          p.width = static_cast<int>(desc.Width);
          p.height = static_cast<int>(desc.Height);
          p.bgra.resize(row * desc.Height);
          const auto* bits = static_cast<const std::uint8_t*>(locked.pBits);
          for (UINT y = 0; y < desc.Height; ++y)
            std::memcpy(p.bgra.data() + y * row, bits + static_cast<std::size_t>(y) * static_cast<std::size_t>(locked.Pitch), row);
          system->UnlockRect();
        }
      }
      if (system)
        system->Release();
      if (resolve)
        resolve->Release();
      back->Release();
    }

    // The float depth image, first channel of each texel, as floats.
    bool ConvertDepth(const D3DSURFACE_DESC& desc, const D3DLOCKED_RECT& locked, Picture& p)
    {
      const auto* bits = static_cast<const std::uint8_t*>(locked.pBits);
      std::size_t texel = 0;
      bool half = false;
      switch (desc.Format)
      {
      case D3DFMT_R32F: texel = 4; break;
      case D3DFMT_G32R32F: texel = 8; break;
      case D3DFMT_A32B32G32R32F: texel = 16; break;
      case D3DFMT_R16F: texel = 2; half = true; break;
      case D3DFMT_G16R16F: texel = 4; half = true; break;
      case D3DFMT_A16B16G16R16F: texel = 8; half = true; break;
      default: return false;
      }
      p.depthWidth = static_cast<int>(desc.Width);
      p.depthHeight = static_cast<int>(desc.Height);
      p.depth.resize(static_cast<std::size_t>(desc.Width) * desc.Height);
      for (UINT y = 0; y < desc.Height; ++y)
      {
        const auto* row = bits + static_cast<std::size_t>(y) * static_cast<std::size_t>(locked.Pitch);
        for (UINT x = 0; x < desc.Width; ++x)
        {
          const auto* t = row + x * texel;
          float v = 0.0f;
          if (half)
          {
            std::uint16_t h = 0;
            std::memcpy(&h, t, 2);
            v = iris::HalfToFloat(h);
          }
          else
          {
            std::memcpy(&v, t, 4);
          }
          p.depth[static_cast<std::size_t>(y) * desc.Width + x] = v;
        }
      }
      return true;
    }

    void ReadDepth(IDirect3DDevice9* device, Picture& p)
    {
      auto& info = p.depthInfo;
      const auto image = Engine::RendererCodeImage(Engine::kCodeImageFloatZ);
      if (!image)
      {
        info["found"] = false;
        info["note"] = "The renderer's FLOATZ code image is empty when the frame is presented.";
        return;
      }
      info["found"] = true;
      info["name"] = image->name;
      info["imageWidth"] = image->width;
      info["imageHeight"] = image->height;
      if (!image->texture)
      {
        info["note"] = "The FLOATZ image has no texture.";
        return;
      }
      IDirect3DTexture9* texture = nullptr;
      if (FAILED(image->texture->QueryInterface(__uuidof(IDirect3DTexture9), reinterpret_cast<void**>(&texture))) || !texture)
      {
        info["note"] = "The FLOATZ image is not a 2D texture.";
        return;
      }
      D3DSURFACE_DESC desc{};
      texture->GetLevelDesc(0, &desc);
      info["format"] = static_cast<int>(desc.Format);
      info["formatName"] = FormatName(desc.Format);
      info["width"] = desc.Width;
      info["height"] = desc.Height;
      info["renderTarget"] = (desc.Usage & D3DUSAGE_RENDERTARGET) != 0;
      info["pool"] = static_cast<int>(desc.Pool);
      IDirect3DSurface9* level = nullptr;
      IDirect3DSurface9* system = nullptr;
      bool read = false;
      if (SUCCEEDED(texture->GetSurfaceLevel(0, &level)) && level && desc.Pool == D3DPOOL_DEFAULT &&
          (desc.Usage & D3DUSAGE_RENDERTARGET) != 0 &&
          SUCCEEDED(device->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, &system, nullptr)) &&
          SUCCEEDED(device->GetRenderTargetData(level, system)))
      {
        D3DLOCKED_RECT locked{};
        if (SUCCEEDED(system->LockRect(&locked, nullptr, D3DLOCK_READONLY)))
        {
          read = true;
          if (!ConvertDepth(desc, locked, p))
            info["note"] = std::string("The FLOATZ image was copied, but its format (") + FormatName(desc.Format) +
                           ") is not read as depth here.";
          system->UnlockRect();
        }
      }
      if (!read)
        info["note"] = "The FLOATZ image could not be copied (not a render target in video memory, or the copy failed).";
      info["read"] = read && !p.depth.empty();
      if (system)
        system->Release();
      if (level)
        level->Release();
      texture->Release();
    }

    // ------------------------------------------------------------ the run (main thread)

    struct Before
    {
      std::string value;
      bool overridden = false;
    };

    // What a worker thread hands back for a step.
    struct Outcome
    {
      int step = -1;
      std::optional<iris::ImageDifference> difference;
      std::string error;
      nlohmann::json depthStats;
    };

    enum class Phase
    {
      Settle,
      WaitPicture,
      Sample,
      Finish,
    };

    struct Run
    {
      const iris::ExperimentDefinition* def = nullptr;
      iris::ExperimentResult result;
      nlohmann::json extra = nlohmann::json::object();
      std::filesystem::path folder;
      std::string folderName;
      std::vector<iris::ExperimentStep> steps;  // the definition's, or the kind's own
      Phase phase = Phase::Settle;
      int step = -1;  // -1: the first picture, "as it is"
      int frames = 0;
      bool demo = false;
      bool wasPaused = false;
      bool pictures = true;
      bool depthOnFirst = false;
      std::map<std::string, Before> before;  // every dvar the run changed, as it was
      std::vector<std::string> stepChanged;  // changed by the current step
      std::shared_ptr<const std::vector<std::uint8_t>> first;
      int firstWidth = 0;
      int firstHeight = 0;
      std::vector<std::future<Outcome>> writers;
      int hideEntity = -1;
      int hideStep = -1;
      bool hiding = false;
      // Entities
      std::map<int, int> typeMax;
      std::map<int, nlohmann::json> missiles;
      int sampled = 0;
      bool cancelled = false;
    };

    std::unique_ptr<Run> run;                      // main thread
    std::vector<std::future<Outcome>> orphans;     // writers of a run that failed, left to finish
    std::atomic<bool> running{false};
    std::mutex statusMutex;
    Status status;

    void SetStatus(const Run& r, std::string step)
    {
      std::lock_guard _(statusMutex);
      status.running = true;
      status.id = r.def->id;
      status.title = r.def->title;
      status.step = std::move(step);
      status.stepIndex = std::max(0, r.step + 1);
      status.stepCount = static_cast<int>(r.steps.size()) + (r.pictures ? 1 : 0);
    }

    void WriteText(const std::filesystem::path& file, const std::string& text)
    {
      std::ofstream out(file, std::ios::binary);
      out << text;
    }

    void WriteResult(const Run& r)
    {
      WriteText(r.folder / "result.json", iris::ExperimentResultJson(r.result, r.extra).dump(2));
    }

    void Remember(Run& r, const std::string& name)
    {
      if (r.before.contains(name))
        return;
      r.before.emplace(name, Before{Engine::DescribeDvar(name.c_str()).value, Engine::IsOverridden(name.c_str())});
    }

    void Apply(Run& r, const std::vector<iris::DvarChange>& set, iris::ExperimentStepResult* step)
    {
      for (const auto& c : set)
      {
        if (!Engine::HasDvar(c.name.c_str()))
        {
          if (step)
            step->missing.push_back(c.name);
          else
            r.result.findings.push_back("Base setting " + c.name + ": the game has no such setting.");
          continue;
        }
        Remember(r, c.name);
        std::string error;
        if (!Engine::OverrideFromText(c.name.c_str(), c.value, &error))
        {
          if (step)
            step->failed.push_back(c.name + ": " + error);
          else
            r.result.findings.push_back("Base setting " + c.name + " refused: " + error);
          continue;
        }
        if (step)
          r.stepChanged.push_back(c.name);
      }
    }

    void PutBack(const Run& r, const std::string& name)
    {
      const auto it = r.before.find(name);
      if (it == r.before.end())
        return;
      if (it->second.overridden)
        Engine::OverrideFromText(name.c_str(), it->second.value);  // the editor's own override stays
      else
        Engine::Restore(name.c_str());
    }

    void Unhide(Run& r)
    {
      if (r.hiding && r.hideEntity >= 0)
        Engine::SetEntityHidden(r.hideEntity, false);
      r.hiding = false;
    }

    // Back to the experiment's base state after a step.
    void UndoStep(Run& r)
    {
      for (const auto& name : r.stepChanged)
        PutBack(r, name);
      r.stepChanged.clear();
      Unhide(r);
      Apply(r, r.def->base, nullptr);
    }

    void RestoreEverything(Run& r)
    {
      r.stepChanged.clear();
      Unhide(r);
      for (const auto& [name, b] : r.before)
        PutBack(r, name);
      if (r.demo && Engine::IsDemoPlaying())
        DemoControl::SetPaused(r.wasPaused);
    }

    void End(Run& r, std::string outcome)
    {
      r.result.finishedAt = NowIso();
      WriteResult(r);
      Log::Info("Experiment '{}' {}: {}", r.def->id, outcome, r.folder.string());
      {
        std::lock_guard _(statusMutex);
        status = {};
        status.lastFolder = "experiments/" + r.folderName;
        status.lastOutcome = std::move(outcome);
      }
      for (auto& w : r.writers)
        orphans.push_back(std::move(w));
      run.reset();
      running = false;
    }

    void Fail(Run& r, const std::string& reason)
    {
      RestoreEverything(r);
      r.result.error = reason;
      r.result.completed = false;
      End(r, "failed: " + reason);
    }

    void RequestPicture(bool depth)
    {
      std::lock_guard _(pictureMutex);
      pictureReady.reset();
      pictureWanted = true;
      pictureDepth = depth;
      pictureRequested = true;
    }

    void CancelPicture()
    {
      std::lock_guard _(pictureMutex);
      pictureWanted = false;
      pictureRequested = false;
      pictureReady.reset();
    }

    // Moves to the next step that changes something, or to the end.
    void Next(Run& r)
    {
      if (r.step >= 0)
        UndoStep(r);
      WriteResult(r);
      ++r.step;
      while (r.step < static_cast<int>(r.steps.size()))
      {
        const auto& def = r.steps[static_cast<std::size_t>(r.step)];
        iris::ExperimentStepResult sr;
        sr.label = def.label;
        sr.set = def.set;
        Apply(r, def.set, &sr);
        bool active = sr.set.empty() || sr.missing.size() + sr.failed.size() < sr.set.size();
        if (r.step == r.hideStep)
        {
          r.hiding = Engine::SetEntityHidden(r.hideEntity, true);
          active = r.hiding;
          if (!r.hiding)
            sr.notes.push_back("The player's entity was no longer in the snapshot.");
        }
        r.result.steps.push_back(std::move(sr));
        if (active)
        {
          r.phase = Phase::Settle;
          r.frames = 0;
          SetStatus(r, def.label);
          return;
        }
        UndoStep(r);
        ++r.step;
      }
      r.phase = Phase::Finish;
      SetStatus(r, "writing the pictures");
    }

    void TakePicture(Run& r, Picture&& p)
    {
      if (r.step < 0)
      {
        iris::ExperimentStepResult first;
        first.label = r.def->base.empty() ? "As it is" : "Base state";
        first.set = r.def->base;
        r.result.steps.push_back(std::move(first));
        r.extra["backBuffer"] = p.backBuffer;
      }
      auto& step = r.result.steps.back();
      const int index = static_cast<int>(r.result.steps.size()) - 1;
      if (p.bgra.empty())
      {
        step.notes.push_back("No picture: " + p.backBuffer);
      }
      else
      {
        step.picture = std::format("{:02}-{}.png", index, Slug(step.label));
        auto pixels = std::make_shared<const std::vector<std::uint8_t>>(std::move(p.bgra));
        const bool isFirst = r.step < 0;
        if (isFirst)
        {
          r.first = pixels;
          r.firstWidth = p.width;
          r.firstHeight = p.height;
        }
        r.writers.push_back(std::async(std::launch::async, [folder = r.folder, file = step.picture, pixels, first = r.first,
                                                            w = p.width, h = p.height, isFirst, index] {
          Outcome o;
          o.step = index;
          if (!isFirst && first)
            o.difference = iris::CompareImages(*first, *pixels, w, h);
          iris::iwi::Image image;
          image.width = static_cast<std::uint32_t>(w);
          image.height = static_cast<std::uint32_t>(h);
          image.rgba = iris::BgraToOpaqueRgba(*pixels);
          const auto png = iris::picture::EncodePng(image);
          std::ofstream out(folder / file, std::ios::binary);
          out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
          if (png.empty() || !out)
            o.error = "could not write " + file;
          return o;
        }));
      }
      if (p.depthWanted)
      {
        r.extra["depth"] = p.depthInfo;
        if (!p.depth.empty())
        {
          auto depth = std::make_shared<const std::vector<float>>(std::move(p.depth));
          r.writers.push_back(std::async(std::launch::async, [folder = r.folder, depth, w = p.depthWidth, h = p.depthHeight, index] {
            Outcome o;
            o.step = index;
            const auto stats = iris::AnalyseDepth(*depth);
            o.depthStats = {{"width", w},       {"height", h},           {"total", stats.total},
                            {"finite", stats.finite}, {"min", stats.min}, {"max", stats.max},
                            {"mean", stats.mean}, {"distinct", stats.distinct}};
            iris::iwi::Image image;
            image.width = static_cast<std::uint32_t>(w);
            image.height = static_cast<std::uint32_t>(h);
            image.rgba = iris::DepthToGreyRgba(*depth, stats);
            const auto png = iris::picture::EncodePng(image);
            std::ofstream grey(folder / "depth.png", std::ios::binary);
            grey.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
            // Raw little-endian 32-bit floats, row by row (width and height in result.json).
            std::ofstream raw(folder / "depth.f32", std::ios::binary);
            raw.write(reinterpret_cast<const char*>(depth->data()), static_cast<std::streamsize>(depth->size() * sizeof(float)));
            if (!grey || !raw)
              o.error = "could not write the depth files";
            return o;
          }));
        }
      }
    }

    // ------------------------------------------------------------ kinds

    void Inventory(Run& r)
    {
      const std::string listing = Engine::ExecuteCaptured("dvarlist");
      const auto entries = iris::ParseDvarList(listing);
      nlohmann::json all = nlohmann::json::array();
      std::map<std::string, int> prefixes;
      for (const auto& e : entries)
      {
        auto j = iris::DvarDescriptionJson(Engine::DescribeDvar(e.name.c_str()));
        j["listedFlags"] = e.flags;
        all.push_back(std::move(j));
        const auto underscore = e.name.find('_');
        ++prefixes[underscore == std::string::npos ? std::string("(none)") : e.name.substr(0, underscore + 1)];
      }
      // Every name the catalogue uses: which ones the game has.
      std::set<std::string> candidates;
      for (const auto& e : iris::ExperimentCatalogue())
      {
        candidates.insert(e.watch.begin(), e.watch.end());
        for (const auto& c : e.base)
          candidates.insert(c.name);
        for (const auto& s : e.steps)
          for (const auto& c : s.set)
            candidates.insert(c.name);
      }
      nlohmann::json found = nlohmann::json::object();
      std::vector<std::string> missing;
      for (const auto& name : candidates)
      {
        const bool exists = Engine::HasDvar(name.c_str());
        found[name] = exists;
        if (!exists)
          missing.push_back(name);
      }
      r.extra = {{"listed", entries.size()}, {"listingBytes", listing.size()}, {"byPrefix", prefixes}, {"candidates", found}};
      r.result.findings.push_back(entries.empty()
                                      ? "The dvarlist command printed no dvars (its raw output is in dvarlist.txt)."
                                      : std::format("{} dvars listed (dvars.json describes each one).", entries.size()));
      std::string missingText;
      for (const auto& m : missing)
        missingText += (missingText.empty() ? "" : ", ") + m;
      r.result.findings.push_back(std::format("Names the experiments use: {} of {} exist{}", candidates.size() - missing.size(),
                                              candidates.size(), missing.empty() ? "." : "; missing: " + missingText + "."));
      r.writers.push_back(std::async(std::launch::async, [folder = r.folder, listing, all = std::move(all)] {
        WriteText(folder / "dvarlist.txt", listing);
        WriteText(folder / "dvars.json", all.dump(1));
        return Outcome{};
      }));
    }

    void Lights(Run& r)
    {
      const auto lights = Engine::PrimaryLights();
      nlohmann::json list = nlohmann::json::array();
      std::map<int, int> types;
      int shadows = 0;
      for (const auto& l : lights)
      {
        list.push_back({{"index", l.index},
                        {"type", l.type},
                        {"shadows", l.shadows},
                        {"origin", {l.origin.x, l.origin.y, l.origin.z}},
                        {"direction", {l.direction.x, l.direction.y, l.direction.z}},
                        {"colour", {l.colour.x, l.colour.y, l.colour.z}},
                        {"radius", l.radius},
                        {"cosHalfFovOuter", l.cosHalfFovOuter},
                        {"cosHalfFovInner", l.cosHalfFovInner},
                        {"definition", l.definition}});
        ++types[l.type];
        shadows += l.shadows ? 1 : 0;
      }
      r.extra["lights"] = std::move(list);
      std::string byType;
      for (const auto& [type, count] : types)
        byType += std::format("{}{} of type {}", byType.empty() ? "" : ", ", count, type);
      r.result.findings.push_back(lights.empty()
                                      ? "No primary lights found for this map (or its world asset is not loaded)."
                                      : std::format("{} primary lights ({}); {} may cast shadows.", lights.size(), byType, shadows));
    }

    void ReShade(Run& r)
    {
      const std::filesystem::path base = Engine::BasePath();
      nlohmann::json files = nlohmann::json::object();
      std::vector<std::string> present;
      for (const char* name : {"d3d9.dll", "dxgi.dll", "opengl32.dll", "ReShade.ini", "ReShade32.dll", "ReShade.log",
                               "reshade-shaders"})
      {
        std::error_code ec;
        const bool exists = std::filesystem::exists(base / name, ec);
        files[name] = exists;
        if (exists)
          present.push_back(name);
      }
      nlohmann::json modules = nlohmann::json::object();
      bool proxy = false;
      for (const char* name : {"d3d9.dll", "dxgi.dll", "ReShade32.dll"})
      {
        const HMODULE module = GetModuleHandleA(name);
        if (!module)
          continue;
        wchar_t path[MAX_PATH]{};
        GetModuleFileNameW(module, path, MAX_PATH);
        const std::filesystem::path loaded(path);
        std::error_code ec;
        const bool inGame = std::filesystem::equivalent(loaded.parent_path(), base, ec);
        const auto u8 = loaded.u8string();
        modules[name] = {{"path", std::string(u8.begin(), u8.end())}, {"fromGameFolder", inGame}};
        proxy = proxy || inGame;
      }
      r.extra["files"] = files;
      r.extra["modules"] = modules;
      std::string presentText;
      for (const auto& p : present)
        presentText += (presentText.empty() ? "" : ", ") + p;
      r.result.findings.push_back(present.empty() ? "No ReShade files in the cinematic copy."
                                                  : "Files in the cinematic copy: " + presentText + ".");
      r.result.findings.push_back(proxy ? "A graphics DLL is loaded from the game folder: a proxy such as ReShade is active."
                                        : "The graphics DLLs are Windows' own: no proxy is loaded.");
      r.result.findings.push_back("Compare this run's picture with one where ReShade's effects are toggled: equal "
                                  "pictures mean recordings read the frame before ReShade.");
    }

    void ChoosePlayerToHide(Run& r)
    {
      const auto camera = Runtime::LastAppliedCamera();
      const auto players = Engine::ObservePlayers();
      const auto entities = Engine::SnapshotEntities();
      const int local = Engine::LocalClientNum();
      double bestAngle = 30.0 * 3.14159265358979 / 180.0;
      const iris::PlayerObservation* best = nullptr;
      for (const auto& p : players)
      {
        if (!p.visible || p.dead || p.recording || p.clientNum == local)
          continue;
        double angle = 0.0;
        if (camera)
        {
          const iris::Vec3 chest = p.origin + iris::Vec3{0.0, 0.0, 40.0};
          const iris::Vec3 to = iris::Normalize(chest - camera->position);
          angle = std::acos(std::clamp(iris::Dot(to, iris::AnglesToForward(camera->angles)), -1.0, 1.0));
        }
        if (angle < bestAngle || (!camera && !best))
        {
          bestAngle = angle;
          best = &p;
        }
      }
      if (!best)
      {
        r.result.findings.push_back("No other living player near the middle of the view: nothing was hidden. Run it "
                                    "again with a player in front of the camera.");
        return;
      }
      // A player's entity number is their client number; check it in the snapshot.
      const auto entity = std::find_if(entities.begin(), entities.end(), [&](const Engine::SnapshotEntity& e) {
        return e.number == best->clientNum && e.type == Game::ET_PLAYER;
      });
      if (entity == entities.end())
      {
        r.result.findings.push_back("The chosen player's entity is not in the snapshot: nothing was hidden.");
        return;
      }
      if ((entity->flags & Game::EF_NODRAW) != 0)
      {
        r.result.findings.push_back("The chosen player is already marked not drawn by the game: nothing was changed.");
        return;
      }
      r.hideEntity = entity->number;
      r.extra["player"] = {{"name", best->name}, {"clientNum", best->clientNum}, {"entity", entity->number}};
      r.steps.push_back({"Player '" + best->name + "' hidden (EF_NODRAW)", {}});
      r.hideStep = static_cast<int>(r.steps.size()) - 1;
    }

    void SampleEntities(Run& r)
    {
      const auto entities = Engine::SnapshotEntities();
      std::map<int, int> counts;
      const double t = DemoControl::SceneTime();
      for (const auto& e : entities)
      {
        ++counts[e.type];
        if (e.type != Game::ET_MISSILE)
          continue;
        auto& samples = r.missiles[e.number];
        if (samples.is_null())
          samples = nlohmann::json::array();
        if (samples.size() < kMaxMissileSamples)
          samples.push_back({t, e.origin.x, e.origin.y, e.origin.z});
      }
      for (const auto& [type, count] : counts)
        r.typeMax[type] = std::max(r.typeMax[type], count);
      ++r.sampled;
      SetStatus(r, std::format("watching the snapshot ({} of {} frames)", r.sampled, kSampleFrames));
      if (r.sampled < kSampleFrames)
        return;

      nlohmann::json types = nlohmann::json::array();
      for (const auto& [type, count] : r.typeMax)
        types.push_back({{"type", type}, {"name", EntityTypeName(type)}, {"mostAtOnce", count}});
      nlohmann::json missiles = nlohmann::json::array();
      std::size_t moving = 0;
      for (auto& [number, samples] : r.missiles)
      {
        std::set<std::tuple<double, double, double>> positions;
        for (const auto& s : samples)
          positions.insert({s[1].get<double>(), s[2].get<double>(), s[3].get<double>()});
        moving += positions.size() > 1 ? 1 : 0;
        missiles.push_back({{"entity", number}, {"frames", samples.size()}, {"distinctPositions", positions.size()},
                            {"samples", std::move(samples)}});
      }
      r.extra = {{"frames", r.sampled}, {"types", std::move(types)}, {"missiles", std::move(missiles)}};
      r.result.findings.push_back(
          r.missiles.empty()
              ? "No projectile (missile entity) in the snapshot during the run: run it again where grenades, knives or "
                "rockets fly."
              : std::format("{} projectile entities seen in {} frames; {} of them moved (positions in result.json).",
                            r.missiles.size(), r.sampled, moving));
      r.phase = Phase::Finish;
      SetStatus(r, "writing the result");
    }

    void Finish(Run& r)
    {
      for (auto& w : r.writers)
        if (w.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
          return;  // next frame
      for (auto& w : r.writers)
      {
        Outcome o = w.get();
        if (o.step < 0 || o.step >= static_cast<int>(r.result.steps.size()))
          continue;
        auto& step = r.result.steps[static_cast<std::size_t>(o.step)];
        if (o.difference)
          step.difference = o.difference;
        if (!o.error.empty())
          step.notes.push_back(o.error);
        if (!o.depthStats.is_null())
        {
          r.extra["depth"]["stats"] = o.depthStats;
          const auto distinct = o.depthStats["distinct"].get<std::size_t>();
          r.result.findings.push_back(std::format(
              "The FLOATZ image was read: {} x {}, values {:.3g} to {:.3g} ({} distinct in the first 65,536){}.",
              o.depthStats["width"].get<int>(), o.depthStats["height"].get<int>(), o.depthStats["min"].get<double>(),
              o.depthStats["max"].get<double>(), distinct,
              distinct <= 1 ? ": flat, so it holds no depth at present time" : ""));
        }
      }
      r.writers.clear();
      if (r.def->kind == iris::ExperimentKind::Depth && r.extra.contains("depth") && r.extra["depth"].contains("note"))
        r.result.findings.push_back(r.extra["depth"]["note"].get<std::string>());
      if (r.def->kind == iris::ExperimentKind::RenderSize)
      {
        r.extra["renderWidth"] = Engine::RenderWidth();
        r.extra["renderHeight"] = Engine::RenderHeight();
        r.result.findings.push_back("Recordings read a back buffer of " + r.extra.value("backBuffer", std::string("?")) + ".");
      }
      for (std::size_t i = 1; i < r.result.steps.size(); ++i)
        r.result.findings.push_back(iris::StepFinding(r.result.steps[i]));
      RestoreEverything(r);
      r.result.completed = true;
      End(r, "finished");
    }
  }  // namespace

  bool Start(Session& s, const std::string& id, std::string* error)
  {
    const auto fail = [&](std::string reason) {
      {
        std::lock_guard _(statusMutex);
        status.lastOutcome = "not started: " + reason;
      }
      if (error)
        *error = std::move(reason);
      return false;
    };
    const auto* def = iris::FindExperiment(id);
    if (!def)
      return fail("unknown experiment '" + id + "'");
    if (def->kind == iris::ExperimentKind::Blocked)
      return fail(def->blockedReason);
    if (run)
      return fail("another experiment is running");
    if (Capture::IsActive())
      return fail("a recording is running");
    if (!OfflineGuard::SessionAllowed())
      return fail("the offline guard is not active");
    const bool demo = Engine::IsDemoPlaying();
    const bool filmSet = Director::InFilmSet();
    const bool scene = Engine::IsCgameReady() && (demo || filmSet);
    if (def->kind == iris::ExperimentKind::DvarInventory)
    {
      if (Engine::IsCgameReady() && !scene)
        return fail("only in the main menu, a demo or a film set");
    }
    else if (!scene)
    {
      return fail("play a demo or open a film set first (" + def->needs + ")");
    }
    if (def->needsPlayback && !demo)
      return fail("this one needs a demo playing (" + def->needs + ")");
    if (demo && DemoControl::IsSeeking())
      return fail("wait for the seek to finish");

    auto r = std::make_unique<Run>();
    r->def = def;
    r->steps = def->steps;
    r->demo = demo;
    r->result.id = def->id;
    r->result.title = def->title;
    r->result.startedAt = NowIso();
    r->result.version = std::string(iris::kVersionString);
    r->result.map = Engine::IsCgameReady() ? MapBase(Engine::MapName()) : std::string();
    r->result.source = demo ? "demo" : filmSet ? "film set" : "main menu";
    r->folderName = iris::ExperimentFolderName(r->result.startedAt, def->id);
    r->folder = s.baseDirectory / "experiments" / r->folderName;
    std::error_code ec;
    std::filesystem::create_directories(r->folder, ec);
    if (ec)
      return fail("cannot create the experiment folder: " + ec.message());
    for (const auto& name : def->watch)
      r->result.dvars.push_back(Engine::DescribeDvar(name.c_str()));
    if (demo)
    {
      r->wasPaused = DemoControl::IsPaused();
      DemoControl::SetPaused(!def->needsPlayback);
    }
    Apply(*r, def->base, nullptr);

    switch (def->kind)
    {
    case iris::ExperimentKind::DvarInventory:
      Inventory(*r);
      r->pictures = false;
      r->phase = Phase::Finish;
      break;
    case iris::ExperimentKind::Entities:
      r->pictures = false;
      r->phase = Phase::Sample;
      break;
    case iris::ExperimentKind::Depth:
      r->depthOnFirst = true;
      break;
    case iris::ExperimentKind::Lights:
      Lights(*r);
      break;
    case iris::ExperimentKind::ReShade:
      ReShade(*r);
      break;
    case iris::ExperimentKind::HidePlayer:
      ChoosePlayerToHide(*r);
      break;
    default:
      break;
    }

    Log::Info("Experiment '{}' started ({}): {}", def->id, r->result.source, r->folder.string());
    WriteResult(*r);
    run = std::move(r);
    running = true;
    SetStatus(*run, run->pictures ? "the first picture" : run->phase == Phase::Sample ? "watching the snapshot" : "writing");
    {
      std::lock_guard _(statusMutex);
      status.lastOutcome.clear();
    }
    return true;
  }

  void Cancel()
  {
    if (run)
      run->cancelled = true;
  }

  void MainFrame(Session&)
  {
    std::erase_if(orphans, [](std::future<Outcome>& f) { return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; });
    if (!run)
      return;
    auto& r = *run;
    if (r.cancelled)
    {
      CancelPicture();
      Fail(r, "cancelled");
      return;
    }
    if (r.def->kind != iris::ExperimentKind::DvarInventory && (!Engine::IsCgameReady() || Capture::IsActive()))
    {
      CancelPicture();
      Fail(r, "the demo or film set ended (or a recording started) during the experiment");
      return;
    }
    if (r.hiding && r.hideEntity >= 0)
      Engine::SetEntityHidden(r.hideEntity, true);  // a new snapshot would bring the flag back

    switch (r.phase)
    {
    case Phase::Settle:
      if (++r.frames < kSettleFrames)
        return;
      RequestPicture(r.depthOnFirst && r.step < 0);
      r.phase = Phase::WaitPicture;
      r.frames = 0;
      return;
    case Phase::WaitPicture:
    {
      std::optional<Picture> picture;
      {
        std::lock_guard _(pictureMutex);
        if (pictureReady)
        {
          picture = std::move(pictureReady);
          pictureReady.reset();
        }
      }
      if (!picture)
      {
        if (++r.frames > kPictureTimeoutFrames)
        {
          CancelPicture();
          Picture none;
          none.backBuffer = "the frame was not read (is the game minimised?)";
          TakePicture(r, std::move(none));
          Next(r);
        }
        return;
      }
      TakePicture(r, std::move(*picture));
      Next(r);
      return;
    }
    case Phase::Sample:
      SampleEntities(r);
      return;
    case Phase::Finish:
      Finish(r);
      return;
    }
  }

  bool IsRunning()
  {
    return running.load();
  }

  Status GetStatus()
  {
    std::lock_guard _(statusMutex);
    return status;
  }

  void BackendFrame(IDirect3DDevice9* device)
  {
    if (!device || !pictureRequested.load())
      return;
    bool depth = false;
    {
      std::lock_guard _(pictureMutex);
      if (!pictureWanted)
        return;
      depth = pictureDepth;
    }
    Picture p;
    p.depthWanted = depth;
    ReadBackBuffer(device, p);
    if (depth)
      ReadDepth(device, p);
    std::lock_guard _(pictureMutex);
    if (!pictureWanted)
      return;  // cancelled meanwhile
    pictureReady = std::move(p);
    pictureWanted = false;
    pictureRequested = false;
  }

  std::vector<PastRun> PastRuns(const std::filesystem::path& baseDirectory, std::size_t limit)
  {
    std::vector<PastRun> runs;
    std::error_code ec;
    const auto dir = baseDirectory / "experiments";
    if (!std::filesystem::is_directory(dir, ec))
      return runs;
    std::vector<std::filesystem::path> folders;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
      if (entry.is_directory(ec))
        folders.push_back(entry.path());
    std::sort(folders.begin(), folders.end(), std::greater<>());  // names start with the time: newest first
    for (const auto& folder : folders)
    {
      if (runs.size() >= limit)
        break;
      std::ifstream in(folder / "result.json", std::ios::binary);
      if (!in)
        continue;
      const auto j = nlohmann::json::parse(in, nullptr, false);
      if (j.is_discarded() || j.value("format", "") != "iw4iris-experiment")
        continue;
      PastRun p;
      p.folder = folder.filename().string();
      p.id = j.value("id", "");
      p.title = j.value("title", p.id);
      p.startedAt = j.value("startedAt", "");
      p.completed = j.value("completed", false);
      p.error = j.value("error", "");
      if (j.contains("findings") && j["findings"].is_array())
        for (const auto& f : j["findings"])
          if (f.is_string())
            p.findings.push_back(f.get<std::string>());
      runs.push_back(std::move(p));
    }
    return runs;
  }

  nlohmann::json LatestResults(const std::filesystem::path& baseDirectory)
  {
    nlohmann::json out = nlohmann::json::array();
    std::set<std::string> seen;
    for (const auto& p : PastRuns(baseDirectory, 200))
    {
      if (!seen.insert(p.id).second)
        continue;
      std::ifstream in(baseDirectory / "experiments" / p.folder / "result.json", std::ios::binary);
      auto j = nlohmann::json::parse(in, nullptr, false);
      if (j.is_discarded())
        continue;
      if (j.contains("data") && j["data"].contains("missiles"))
        for (auto& m : j["data"]["missiles"])
          m.erase("samples");  // the bundle keeps the counts, not every position
      j["folder"] = p.folder;
      out.push_back(std::move(j));
    }
    return out;
  }
}
