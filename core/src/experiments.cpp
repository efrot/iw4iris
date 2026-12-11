// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "iris/experiments.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <nlohmann/json.hpp>

namespace iris
{
    namespace
    {
        // Steps that change one dvar each: "name value" pairs.
        std::vector<ExperimentStep> OneEach(std::initializer_list<std::pair<const char*, const char*>> changes)
        {
            std::vector<ExperimentStep> steps;
            for (const auto& [name, value] : changes)
                steps.push_back({std::string(name) + " " + value, {{name, value}}});
            return steps;
        }

        std::vector<ExperimentDefinition> MakeCatalogue()
        {
            std::vector<ExperimentDefinition> c;

            {
                ExperimentDefinition e;
                e.id = "dvars";
                e.title = "Settings inventory (dvars)";
                e.question = "Which renderer, HUD, effect, light and window settings does this game have, with their "
                             "types, ranges, values and flags? Later experiments and features use only names found here.";
                e.needs = "Anything: the main menu, a demo or a film set.";
                e.planItems = {"A7.2", "A7.3", "A6.3", "A5.4", "A4.7"};
                e.kind = ExperimentKind::DvarInventory;
                c.push_back(std::move(e));
            }
            {
                ExperimentDefinition e;
                e.id = "depth";
                e.title = "Depth (float Z)";
                e.question = "Does the renderer keep a readable float depth picture of the frame (its FLOATZ code "
                             "image) when the frame is finished? Which size, format and range? Does r_showFloatZDebug "
                             "show it on screen?";
                e.needs = "A demo or film set with near and far things in view; the camera still.";
                e.planItems = {"A7.3", "A4.7", "A6.4", "A4.6", "B1.2"};
                e.kind = ExperimentKind::Depth;
                e.watch = {"r_floatz", "r_zfeather", "r_showFloatZDebug", "r_depthPrepass", "r_znear",
                           "r_znear_depthhack", "r_dof_enable", "r_dof_tweak"};
                e.steps = OneEach({{"r_showFloatZDebug", "1"}, {"r_zfeather", "0"}});
                c.push_back(std::move(e));
            }
            {
                ExperimentDefinition e;
                e.id = "clear-colour";
                e.title = "Clear colour and green background";
                e.question = "Can the frame be cleared to a flat colour, and does skipping the world (visibility or "
                             "drawing) leave players and weapons on that colour (a green screen)?";
                e.needs = "A demo or film set with players in view; the camera still.";
                e.planItems = {"A7.3", "A6.4", "A5.1"};
                e.watch = {"r_clear", "r_clearColor", "r_clearColor2", "r_skipPvs", "r_lockPvs", "r_drawWorld"};
                e.steps = {
                    {"Clear to green (r_clear 3, r_clearColor 0 1 0 1)", {{"r_clear", "3"}, {"r_clearColor", "0 1 0 1"}}},
                    {"World visibility skipped (r_skipPvs 1)", {{"r_skipPvs", "1"}}},
                    {"Green and world visibility skipped",
                     {{"r_clear", "3"}, {"r_clearColor", "0 1 0 1"}, {"r_skipPvs", "1"}}},
                    {"Green and world not drawn (r_drawWorld 0)",
                     {{"r_clear", "3"}, {"r_clearColor", "0 1 0 1"}, {"r_drawWorld", "0"}}},
                };
                c.push_back(std::move(e));
            }
            {
                ExperimentDefinition e;
                e.id = "draw-switches";
                e.title = "Draw switches";
                e.question = "Which settings switch parts of the picture off (world, models, effects, decals, sun) or "
                             "change how it is shaded (flat colour, lighting, normals)? The basis of render passes.";
                e.needs = "A demo or film set with players, effects and the sky in view; the camera still.";
                e.planItems = {"A7.3", "A5.1", "A6.4"};
                // Candidate names from the id Tech 3 / Call of Duty family; the
                // game reports the ones it does not have.
                e.steps = OneEach({{"r_drawWorld", "0"},
                                   {"r_drawEntities", "0"},
                                   {"r_drawXModels", "0"},
                                   {"r_drawBModels", "0"},
                                   {"r_drawSModels", "0"},
                                   {"r_drawStaticModels", "0"},
                                   {"r_drawDecals", "0"},
                                   {"r_drawSun", "0"},
                                   {"fx_draw", "0"},
                                   {"fx_enable", "0"},
                                   {"r_fullbright", "1"},
                                   {"r_colorMap", "White"},
                                   {"r_lightMap", "White"},
                                   {"r_normalMap", "Flat"},
                                   {"r_specularMap", "Black"},
                                   {"r_debugShader", "normal"},
                                   {"r_glow", "0"},
                                   {"r_fog", "0"}});
                for (auto& s : e.steps)
                    e.watch.push_back(s.set.front().name);
                c.push_back(std::move(e));
            }
            {
                ExperimentDefinition e;
                e.id = "hud-parts";
                e.title = "HUD parts";
                e.question = "Which settings hide single parts of the HUD (crosshair, kill feed, chat, compass, names, "
                             "damage and flash effects) instead of all of it?";
                e.needs = "A demo in the recording player's own view (camera: Game first person) with the HUD showing.";
                e.planItems = {"A6.3", "B2.5"};
                e.base = {{"cg_draw2D", "1"}};
                e.steps = OneEach({{"cg_draw2D", "0"},
                                   {"cg_drawCrosshair", "0"},
                                   {"cg_drawGun", "0"},
                                   {"hud_enable", "0"},
                                   {"ui_hud_hardcore", "1"},
                                   {"cg_drawCrosshairNames", "0"},
                                   {"cg_drawFriendlyNames", "0"},
                                   {"cg_overheadNamesSize", "0"},
                                   {"con_gameMsgWindow0LineCount", "0"},
                                   {"con_gameMsgWindow1LineCount", "0"},
                                   {"cg_chatHeight", "0"},
                                   {"compassSize", "0"},
                                   {"cg_drawShellshock", "0"},
                                   {"cg_drawDamageDirection", "0"},
                                   {"cg_blood", "0"},
                                   {"cg_brass", "0"}});
                for (auto& s : e.steps)
                    e.watch.push_back(s.set.front().name);
                c.push_back(std::move(e));
            }
            {
                ExperimentDefinition e;
                e.id = "hide-player";
                e.title = "Hide one player";
                e.question = "Does marking one player's entity as not drawn (EF_NODRAW, a flag IW4x declares) hide that "
                             "player in a demo? Do the name, the shadow or the weapon stay?";
                e.needs = "A demo with another player near the middle of the view.";
                e.planItems = {"A3.3", "A5.1", "A7.3"};
                e.kind = ExperimentKind::HidePlayer;
                c.push_back(std::move(e));
            }
            {
                ExperimentDefinition e;
                e.id = "lights";
                e.title = "Lights";
                e.question = "Which primary lights does the map have (type, colour, radius, cone, shadows), and which "
                             "light settings exist? Shows IW4x's own light view (r_drawLights).";
                e.needs = "A film set (IW4x draws its light view on a local server only) or a demo.";
                e.planItems = {"A5.4", "A6.4"};
                e.kind = ExperimentKind::Lights;
                e.watch = {"r_drawLights", "r_lightTweakSunLight", "r_lightTweakSunColor", "r_lightTweakSunDirection",
                           "r_lightTweakAmbient", "r_dlightLimit", "r_diffuseColorScale", "r_specularColorScale",
                           "r_lightMap"};
                e.steps = OneEach({{"r_drawLights", "1"}});
                c.push_back(std::move(e));
            }
            {
                ExperimentDefinition e;
                e.id = "entities";
                e.title = "Projectiles and entity types";
                e.question = "Which entity types does a demo's snapshot carry, and are thrown and fired things "
                             "(grenades, knives, rockets) in it with a position every frame?";
                e.needs = "A demo playing at a moment where grenades, knives or rockets fly (about 5 seconds).";
                e.planItems = {"A4.2", "B2.3"};
                e.kind = ExperimentKind::Entities;
                e.needsPlayback = true;
                c.push_back(std::move(e));
            }
            {
                ExperimentDefinition e;
                e.id = "render-size";
                e.title = "Render size";
                e.question = "How big is the back buffer the recording reads, in which format and multisampling, and "
                             "which window and video settings decide it?";
                e.needs = "A demo or film set.";
                e.planItems = {"A7.2"};
                e.kind = ExperimentKind::RenderSize;
                e.watch = {"r_mode", "r_fullscreen", "r_aspectRatio", "r_customMode", "vid_width", "vid_height",
                           "r_monitor", "r_vsync", "r_aaSamples", "r_aaAlpha", "r_displayRefresh", "r_noborder",
                           "vid_xpos", "vid_ypos", "r_picmip"};
                c.push_back(std::move(e));
            }
            {
                ExperimentDefinition e;
                e.id = "reshade";
                e.title = "ReShade";
                e.question = "Is ReShade installed in the cinematic copy and loaded, and do recordings show its effects? "
                             "(Run once with ReShade's effects on and once off: equal pictures mean the recording reads "
                             "the frame before ReShade.)";
                e.needs = "A demo or film set; ReShade only if you use it.";
                e.planItems = {"A1.5"};
                e.kind = ExperimentKind::ReShade;
                c.push_back(std::move(e));
            }
            {
                ExperimentDefinition e;
                e.id = "bones";
                e.title = "Bone positions in demos";
                e.question = "Can a player's bones (head, hands, weapon) be read in a demo, for bone cameras and "
                             "trackers?";
                e.needs = "-";
                e.planItems = {"A4.2", "A4.7", "B1.2"};
                e.kind = ExperimentKind::Blocked;
                e.blockedReason =
                    "IW4x declares Com_GetClientDObj and DObjGetBoneIndex but uses neither, and DObjGetBoneIndex's "
                    "parameters are unnamed. The project only uses bindings IW4x itself uses, so this stays blocked "
                    "until Roman decides (DEVELOPMENT_STATUS.md, Decisions needed). Film sets get bones from the "
                    "Director Mod's tag reports instead.";
                c.push_back(std::move(e));
            }
            return c;
        }

        bool IsDvarName(std::string_view s)
        {
            if (s.empty() || !(std::isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_'))
                return false;
            return std::all_of(s.begin(), s.end(),
                               [](char ch) { return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_'; });
        }

        nlohmann::json ChangesJson(const std::vector<DvarChange>& changes)
        {
            auto j = nlohmann::json::array();
            for (const auto& c : changes)
                j.push_back({{"name", c.name}, {"value", c.value}});
            return j;
        }
    }  // namespace

    const std::vector<ExperimentDefinition>& ExperimentCatalogue()
    {
        static const std::vector<ExperimentDefinition> catalogue = MakeCatalogue();
        return catalogue;
    }

    const ExperimentDefinition* FindExperiment(std::string_view id)
    {
        for (const auto& e : ExperimentCatalogue())
            if (e.id == id)
                return &e;
        return nullptr;
    }

    ImageDifference CompareImages(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b, int width,
                                  int height, int threshold)
    {
        ImageDifference d;
        const std::size_t pixels = width > 0 && height > 0
                                       ? static_cast<std::size_t>(width) * static_cast<std::size_t>(height)
                                       : 0;
        if (pixels == 0 || a.size() != pixels * 4 || b.size() != pixels * 4)
        {
            d.sameSize = false;
            return d;
        }
        std::uint64_t sum = 0;
        std::size_t changed = 0;
        for (std::size_t p = 0; p < pixels; ++p)
        {
            int largest = 0;
            for (std::size_t ch = 0; ch < 3; ++ch)
            {
                const int diff = std::abs(static_cast<int>(a[p * 4 + ch]) - static_cast<int>(b[p * 4 + ch]));
                sum += static_cast<std::uint64_t>(diff);
                largest = std::max(largest, diff);
            }
            d.maxAbsolute = std::max(d.maxAbsolute, largest);
            if (largest > threshold)
                ++changed;
        }
        d.meanAbsolute = static_cast<double>(sum) / static_cast<double>(pixels * 3);
        d.changedFraction = static_cast<double>(changed) / static_cast<double>(pixels);
        return d;
    }

    std::string DescribeDifference(const ImageDifference& d)
    {
        if (!d.sameSize)
            return "the pictures differ in size";
        if (d.changedFraction < 0.0005)
            return "no visible change (largest difference " + std::to_string(d.maxAbsolute) + " levels)";
        char text[96];
        std::snprintf(text, sizeof(text), "%.1f %% of the picture changed (mean %.1f levels)", d.changedFraction * 100.0,
                      d.meanAbsolute);
        return text;
    }

    std::vector<std::uint8_t> BgraToOpaqueRgba(std::span<const std::uint8_t> bgra)
    {
        std::vector<std::uint8_t> rgba(bgra.size() / 4 * 4);
        for (std::size_t p = 0; p + 3 < bgra.size(); p += 4)
        {
            rgba[p] = bgra[p + 2];
            rgba[p + 1] = bgra[p + 1];
            rgba[p + 2] = bgra[p];
            rgba[p + 3] = 255;
        }
        return rgba;
    }

    DepthStats AnalyseDepth(std::span<const float> values)
    {
        DepthStats s;
        s.total = values.size();
        double sum = 0.0;
        std::vector<float> sample;
        for (const float v : values)
        {
            if (!std::isfinite(v))
                continue;
            if (s.finite == 0)
                s.min = s.max = v;
            s.min = std::min(s.min, v);
            s.max = std::max(s.max, v);
            sum += static_cast<double>(v);
            ++s.finite;
            if (sample.size() < 65536)
                sample.push_back(v);
        }
        if (s.finite > 0)
            s.mean = sum / static_cast<double>(s.finite);
        std::sort(sample.begin(), sample.end());
        s.distinct = static_cast<std::size_t>(std::unique(sample.begin(), sample.end()) - sample.begin());
        return s;
    }

    std::vector<std::uint8_t> DepthToGreyRgba(std::span<const float> values, const DepthStats& stats)
    {
        std::vector<std::uint8_t> rgba(values.size() * 4, 0);
        const double range = static_cast<double>(stats.max) - static_cast<double>(stats.min);
        for (std::size_t i = 0; i < values.size(); ++i)
        {
            std::uint8_t grey = 0;
            if (std::isfinite(values[i]))
            {
                const double t = range > 0.0 ? (static_cast<double>(values[i]) - stats.min) / range : 0.5;
                grey = static_cast<std::uint8_t>(std::clamp((1.0 - t) * 255.0 + 0.5, 0.0, 255.0));
            }
            rgba[i * 4] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = grey;
            rgba[i * 4 + 3] = 255;
        }
        return rgba;
    }

    float HalfToFloat(std::uint16_t half)
    {
        const std::uint32_t sign = static_cast<std::uint32_t>(half & 0x8000u) << 16;
        std::uint32_t exponent = (half >> 10) & 0x1Fu;
        std::uint32_t mantissa = half & 0x3FFu;
        std::uint32_t bits = 0;
        if (exponent == 0)
        {
            if (mantissa != 0)
            {
                // Subnormal: normalise.
                exponent = 1;
                while ((mantissa & 0x400u) == 0)
                {
                    mantissa <<= 1;
                    --exponent;
                }
                mantissa &= 0x3FFu;
                bits = sign | ((exponent + 127 - 15) << 23) | (mantissa << 13);
            }
            else
            {
                bits = sign;
            }
        }
        else if (exponent == 31)
        {
            bits = sign | 0x7F800000u | (mantissa << 13);
        }
        else
        {
            bits = sign | ((exponent + 127 - 15) << 23) | (mantissa << 13);
        }
        float f = 0.0f;
        std::memcpy(&f, &bits, sizeof(f));
        return f;
    }

    std::vector<DvarListEntry> ParseDvarList(std::string_view text)
    {
        std::vector<DvarListEntry> entries;
        std::size_t start = 0;
        while (start < text.size())
        {
            auto end = text.find('\n', start);
            if (end == std::string_view::npos)
                end = text.size();
            std::string_view line = text.substr(start, end - start);
            start = end + 1;
            if (!line.empty() && line.back() == '\r')
                line.remove_suffix(1);
            const auto open = line.find('"');
            const auto close = line.rfind('"');
            if (open == std::string_view::npos || close == open)
                continue;
            std::string_view head = line.substr(0, open);
            while (!head.empty() && std::isspace(static_cast<unsigned char>(head.back())))
                head.remove_suffix(1);
            const auto space = head.find_last_of(" \t");
            const std::string_view name = space == std::string_view::npos ? head : head.substr(space + 1);
            if (!IsDvarName(name))
                continue;
            // Flags are single letters separated by spaces; anything longer
            // before the name means this is not a dvar line.
            DvarListEntry e;
            e.name = std::string(name);
            bool flagsOk = true;
            char previous = ' ';
            if (space != std::string_view::npos)
                for (const char ch : head.substr(0, space))
                {
                    const bool blank = std::isspace(static_cast<unsigned char>(ch)) != 0;
                    if (!blank && !std::isspace(static_cast<unsigned char>(previous)))
                        flagsOk = false;
                    if (!blank)
                        e.flags.push_back(ch);
                    previous = ch;
                }
            if (!flagsOk)
                continue;
            e.value = std::string(line.substr(open + 1, close - open - 1));
            entries.push_back(std::move(e));
        }
        return entries;
    }

    nlohmann::json DvarDescriptionJson(const DvarDescription& d)
    {
        nlohmann::json j = {{"name", d.name}, {"exists", d.exists}};
        if (!d.exists)
            return j;
        j["type"] = d.type;
        j["value"] = d.value;
        j["reset"] = d.reset;
        if (d.latched != d.value)
            j["latched"] = d.latched;
        if (!d.domain.empty())
            j["domain"] = d.domain;
        j["flags"] = d.flags;
        if (!d.description.empty())
            j["description"] = d.description;
        return j;
    }

    std::string StepFinding(const ExperimentStepResult& step)
    {
        const auto join = [](const std::vector<std::string>& items) {
            std::string text;
            for (const auto& item : items)
                text += (text.empty() ? "" : ", ") + item;
            return text;
        };
        const std::string head = step.label + ": ";
        if (!step.set.empty() && step.missing.size() == step.set.size())
            return head + "the game has no such setting (" + join(step.missing) + ")";
        std::vector<std::string> parts;
        if (!step.missing.empty())
            parts.push_back("the game has no " + join(step.missing));
        for (const auto& f : step.failed)
            parts.push_back("refused " + f);
        if (step.difference)
            parts.push_back(DescribeDifference(*step.difference));
        else if (step.picture.empty())
            parts.push_back("no picture");
        if (parts.empty())
            parts.push_back("picture taken");
        std::string text = head;
        for (std::size_t i = 0; i < parts.size(); ++i)
            text += (i ? "; " : "") + parts[i];
        return text;
    }

    nlohmann::json ExperimentResultJson(const ExperimentResult& r, const nlohmann::json& extra)
    {
        nlohmann::json j = {{"format", "iw4iris-experiment"},
                            {"version", 1},
                            {"id", r.id},
                            {"title", r.title},
                            {"startedAt", r.startedAt},
                            {"finishedAt", r.finishedAt},
                            {"iw4iris", r.version},
                            {"map", r.map},
                            {"source", r.source},
                            {"completed", r.completed}};
        if (const auto* def = FindExperiment(r.id))
        {
            j["question"] = def->question;
            j["planItems"] = def->planItems;
        }
        if (!r.error.empty())
            j["error"] = r.error;
        j["dvars"] = nlohmann::json::array();
        for (const auto& d : r.dvars)
            j["dvars"].push_back(DvarDescriptionJson(d));
        j["steps"] = nlohmann::json::array();
        for (const auto& s : r.steps)
        {
            nlohmann::json step = {{"label", s.label}, {"set", ChangesJson(s.set)}};
            if (!s.missing.empty())
                step["missing"] = s.missing;
            if (!s.failed.empty())
                step["failed"] = s.failed;
            if (!s.picture.empty())
                step["picture"] = s.picture;
            if (s.difference)
                step["difference"] = {{"meanAbsolute", s.difference->meanAbsolute},
                                      {"changedFraction", s.difference->changedFraction},
                                      {"maxAbsolute", s.difference->maxAbsolute},
                                      {"sameSize", s.difference->sameSize},
                                      {"summary", DescribeDifference(*s.difference)}};
            if (!s.notes.empty())
                step["notes"] = s.notes;
            j["steps"].push_back(std::move(step));
        }
        j["findings"] = r.findings;
        if (!extra.is_null())
            j["data"] = extra;
        return j;
    }

    std::string ExperimentFolderName(std::string_view isoTime, std::string_view id)
    {
        std::string out;
        for (const char ch : isoTime)
        {
            if (ch == 'Z' || ch == '.' || ch == '+')
                break;
            out.push_back(ch == 'T' ? '_' : ch == ':' ? '-' : ch);
        }
        out.push_back('-');
        for (const char ch : id)
            out.push_back(std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' ? ch : '_');
        return out;
    }
}  // namespace iris
