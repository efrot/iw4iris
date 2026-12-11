// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// Experiments (Help → Diagnostics → Experiments): short, safe runs in the
// cinematic copy that answer the engine questions several planned features
// depend on (docs/CINEMATIC_PLAN.md, A0). Each experiment changes only live
// settings through the game's own dvars, takes pictures of the frame with
// the recording's own read-back, and writes everything it saw into
// iw4iris/experiments/<time>-<id>/ (result.json, pictures, raw data).
//
// This part is game independent: the catalogue (what each experiment
// changes and why), picture comparison, depth statistics, the parser for
// the game's dvar listing and the result file. The component runs them.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

namespace iris
{
    // One dvar set from text, typed by the dvar at run time ("1", "0.5",
    // "0 1 0 1", an enum name or index).
    struct DvarChange
    {
        std::string name;
        std::string value;
    };

    // A picture of the frame after the step's changes, compared with the
    // experiment's first picture. Each step starts from the experiment's
    // base state: the changes of one step never carry into the next.
    struct ExperimentStep
    {
        std::string label;
        std::vector<DvarChange> set;
    };

    enum class ExperimentKind
    {
        Pictures,       // the steps, one picture each
        DvarInventory,  // the game's dvar listing, every dvar described
        Depth,          // the renderer's float depth image read back
        HidePlayer,     // one player's entity hidden for a picture
        Lights,         // the map's primary lights
        Entities,       // snapshot entity types and projectile paths while playing
        RenderSize,     // window, back buffer and video dvars
        ReShade,        // ReShade files and modules in the cinematic copy
        Blocked,        // cannot run under the project's rules (see blockedReason)
    };

    struct ExperimentDefinition
    {
        std::string id;        // folder and file name part: "clear-colour"
        std::string title;     // "Clear colour and green background"
        std::string question;  // what the experiment finds out
        std::string needs;     // what must be on screen before running it
        std::vector<std::string> planItems;  // "A7.3", ... (docs/CINEMATIC_PLAN.md)
        ExperimentKind kind = ExperimentKind::Pictures;
        std::vector<std::string> watch;      // dvars described in the result
        std::vector<DvarChange> base;        // applied for the whole run, first picture included
        std::vector<ExperimentStep> steps;   // after the first picture ("as it is")
        bool needsPlayback = false;          // runs while the demo plays (else it is paused)
        std::string blockedReason;           // Blocked: why, and whose decision it is
    };

    const std::vector<ExperimentDefinition>& ExperimentCatalogue();
    const ExperimentDefinition* FindExperiment(std::string_view id);

    // ------------------------------------------------------------ pictures

    struct ImageDifference
    {
        double meanAbsolute = 0.0;    // mean |a - b| over R, G and B, in levels (0..255)
        double changedFraction = 0.0; // pixels where a channel differs by more than the threshold
        int maxAbsolute = 0;
        bool sameSize = true;
    };

    // Two BGRA pictures (4 bytes per pixel, rows of width * 4 bytes); alpha
    // is ignored. A pixel counts as changed when R, G or B differs by more
    // than `threshold` levels (compression and dithering noise stays below).
    ImageDifference CompareImages(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b, int width,
                                  int height, int threshold = 8);
    // "no visible change", "12.3 % of the picture changed (mean 4.1 levels)".
    std::string DescribeDifference(const ImageDifference& difference);

    // BGRA (as read from the back buffer) to RGBA with opaque alpha.
    std::vector<std::uint8_t> BgraToOpaqueRgba(std::span<const std::uint8_t> bgra);

    // ------------------------------------------------------------ depth

    struct DepthStats
    {
        std::size_t total = 0;
        std::size_t finite = 0;   // not NaN, not infinite
        float min = 0.0f, max = 0.0f;
        double mean = 0.0;
        std::size_t distinct = 0; // distinct values among the first 65,536 finite ones (1 = flat)
    };
    DepthStats AnalyseDepth(std::span<const float> values);
    // An 8-bit grey picture of the depth: near = white, far = black, from the
    // finite range (min .. max); non-finite values are black. RGBA.
    std::vector<std::uint8_t> DepthToGreyRgba(std::span<const float> values, const DepthStats& stats);
    // IEEE 754 half precision to single (for 16-bit float render targets).
    float HalfToFloat(std::uint16_t half);

    // ------------------------------------------------------------ dvars

    struct DvarListEntry
    {
        std::string name;
        std::string flags;  // the flag letters the listing prints before the name
        std::string value;
    };
    // The game's "dvarlist" output: one dvar per line, single flag letters
    // separated by spaces, the name, then the value in quotes. Lines that do
    // not look like that (totals, blank lines) are skipped. The raw listing
    // is kept next to the result, so nothing is lost if the game prints
    // another layout.
    std::vector<DvarListEntry> ParseDvarList(std::string_view text);

    struct DvarDescription
    {
        std::string name;
        bool exists = false;
        std::string type;     // bool, float, float2, float3, float4, int, enum, string, color, float3color
        std::string value;    // current, as text that sets it back exactly
        std::string reset;
        std::string latched;  // differs from value when a change waits for a restart
        std::string domain;   // "0 .. 1", "never | blink | steady"
        unsigned int flags = 0;
        std::string description;
    };
    nlohmann::json DvarDescriptionJson(const DvarDescription& d);

    // ------------------------------------------------------------ results

    struct ExperimentStepResult
    {
        std::string label;
        std::vector<DvarChange> set;
        std::vector<std::string> missing;  // dvars of the step the game does not have
        std::vector<std::string> failed;   // dvars it has but would not take the value
        std::string picture;               // file name in the experiment's folder, if one was taken
        std::optional<ImageDifference> difference;  // against the first picture
        std::vector<std::string> notes;
    };

    struct ExperimentResult
    {
        std::string id;
        std::string title;
        std::string startedAt;   // UTC, ISO 8601
        std::string finishedAt;
        std::string version;     // IW4Iris version
        std::string map;         // "mp_favela"
        std::string source;      // "demo", "film set"
        bool completed = false;  // false while running or after a failure
        std::string error;
        std::vector<DvarDescription> dvars;
        std::vector<ExperimentStepResult> steps;
        std::vector<std::string> findings;  // plain sentences for Roman and the plan
    };

    // One plain sentence per step: what the game does not have, what it
    // refused, how much of the picture changed.
    std::string StepFinding(const ExperimentStepResult& step);

    // The result file (format "iw4iris-experiment", version 1). `extra` is
    // the kind's own data (depth statistics, lights, entity counts).
    nlohmann::json ExperimentResultJson(const ExperimentResult& result, const nlohmann::json& extra);

    // "2026-12-11T14:03:22Z" + "depth" -> "2026-12-11_14-03-22-depth".
    std::string ExperimentFolderName(std::string_view isoTime, std::string_view id);
}  // namespace iris
