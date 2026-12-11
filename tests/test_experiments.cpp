#include "iris/experiments.hpp"
#include "test.hpp"

#include <cctype>
#include <cmath>
#include <cstring>
#include <limits>
#include <set>

#include <nlohmann/json.hpp>

using namespace iris;

TEST_CASE("experiments: the catalogue is complete and consistent")
{
    const auto& c = ExperimentCatalogue();
    CHECK(c.size() >= 10);
    std::set<std::string> ids;
    for (const auto& e : c)
    {
        CHECK(!e.id.empty());
        CHECK(ids.insert(e.id).second);  // unique
        CHECK(!e.title.empty());
        CHECK(!e.question.empty());
        CHECK(!e.planItems.empty());
        for (const auto& item : e.planItems)
            CHECK((item[0] == 'A' || item[0] == 'B'));
        for (const char ch : e.id)
            CHECK((std::isalnum(static_cast<unsigned char>(ch)) || ch == '-'));
        if (e.kind == ExperimentKind::Blocked)
            CHECK(!e.blockedReason.empty());
        else
            CHECK(e.blockedReason.empty());
        for (const auto& step : e.steps)
        {
            CHECK(!step.label.empty());
            CHECK(!step.set.empty());
            for (const auto& change : step.set)
                CHECK((!change.name.empty() && !change.value.empty()));
        }
        CHECK(FindExperiment(e.id) == &e);
    }
    CHECK(FindExperiment("no-such-experiment") == nullptr);
    // The ones the plan depends on.
    for (const char* id : {"dvars", "depth", "clear-colour", "draw-switches", "hud-parts", "hide-player", "lights",
                           "entities", "render-size", "reshade", "bones"})
        CHECK(FindExperiment(id) != nullptr);
    CHECK(FindExperiment("bones")->kind == ExperimentKind::Blocked);
    CHECK(FindExperiment("entities")->needsPlayback);
    CHECK(!FindExperiment("depth")->needsPlayback);
    // HUD parts start from a visible HUD.
    CHECK(FindExperiment("hud-parts")->base.size() == 1);
    CHECK(FindExperiment("hud-parts")->base[0].name == "cg_draw2D");
}

TEST_CASE("experiments: picture comparison")
{
    const int w = 4, h = 2;
    std::vector<std::uint8_t> a(static_cast<std::size_t>(w * h * 4), 100), b = a;
    auto d = CompareImages(a, b, w, h);
    CHECK(d.sameSize);
    CHECK(d.changedFraction == 0.0);
    CHECK(d.meanAbsolute == 0.0);
    CHECK(d.maxAbsolute == 0);
    CHECK(DescribeDifference(d).find("no visible change") == 0);

    // Alpha is ignored.
    for (std::size_t p = 3; p < b.size(); p += 4)
        b[p] = 0;
    CHECK(CompareImages(a, b, w, h).maxAbsolute == 0);

    // Small noise stays below the threshold.
    b = a;
    b[0] = 105;
    d = CompareImages(a, b, w, h);
    CHECK(d.changedFraction == 0.0);
    CHECK(d.maxAbsolute == 5);

    // Two of eight pixels changed by 60 in one channel.
    b = a;
    b[1] = 160;
    b[4 * 5 + 2] = 40;
    d = CompareImages(a, b, w, h);
    CHECK(std::abs(d.changedFraction - 0.25) < 1e-12);
    CHECK(d.maxAbsolute == 60);
    CHECK(std::abs(d.meanAbsolute - 120.0 / 24.0) < 1e-12);
    CHECK(DescribeDifference(d) == "25.0 % of the picture changed (mean 5.0 levels)");

    // Sizes that do not match.
    d = CompareImages(a, std::vector<std::uint8_t>(8, 0), w, h);
    CHECK(!d.sameSize);
    CHECK(DescribeDifference(d) == "the pictures differ in size");
    CHECK(!CompareImages(a, b, 0, 0).sameSize);
}

TEST_CASE("experiments: BGRA to RGBA")
{
    const std::vector<std::uint8_t> bgra = {1, 2, 3, 0, 10, 20, 30, 7};
    const auto rgba = BgraToOpaqueRgba(bgra);
    CHECK(rgba == std::vector<std::uint8_t>{3, 2, 1, 255, 30, 20, 10, 255});
}

TEST_CASE("experiments: depth statistics and picture")
{
    const float inf = std::numeric_limits<float>::infinity();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const std::vector<float> depth = {10.0f, 20.0f, 30.0f, 30.0f, inf, nan};
    const auto s = AnalyseDepth(depth);
    CHECK(s.total == 6);
    CHECK(s.finite == 4);
    CHECK(s.min == 10.0f);
    CHECK(s.max == 30.0f);
    CHECK(std::abs(s.mean - 22.5) < 1e-9);
    CHECK(s.distinct == 3);

    const auto grey = DepthToGreyRgba(depth, s);
    CHECK(grey.size() == depth.size() * 4);
    CHECK(grey[0] == 255);       // nearest: white
    CHECK(grey[4] == 128);       // half way
    CHECK(grey[8] == 0);         // farthest: black
    CHECK(grey[16] == 0);        // infinite: black
    CHECK(grey[20] == 0);        // NaN: black
    CHECK(grey[3] == 255);       // opaque
    CHECK(grey[1] == grey[0]);   // grey

    // A flat picture (one value) is mid grey, and counts one distinct value.
    const std::vector<float> flat(16, 5.0f);
    const auto fs = AnalyseDepth(flat);
    CHECK(fs.distinct == 1);
    CHECK(DepthToGreyRgba(flat, fs)[0] == 128);

    const auto empty = AnalyseDepth({});
    CHECK(empty.total == 0);
    CHECK(empty.finite == 0);
    CHECK(empty.distinct == 0);
}

TEST_CASE("experiments: half floats")
{
    CHECK(HalfToFloat(0x0000) == 0.0f);
    CHECK(std::signbit(HalfToFloat(0x8000)));
    CHECK(HalfToFloat(0x3C00) == 1.0f);
    CHECK(HalfToFloat(0xC000) == -2.0f);
    CHECK(HalfToFloat(0x3800) == 0.5f);
    CHECK(HalfToFloat(0x7BFF) == 65504.0f);                    // largest normal
    CHECK(HalfToFloat(0x0001) == std::ldexp(1.0f, -24));      // smallest subnormal
    CHECK(HalfToFloat(0x03FF) == std::ldexp(1023.0f, -24));   // largest subnormal
    CHECK(std::isinf(HalfToFloat(0x7C00)));
    CHECK(std::isnan(HalfToFloat(0x7E00)));
}

TEST_CASE("experiments: the game's dvar listing")
{
    const std::string text =
        "S     R  sv_hostname \"IW4x Default Server\"\r\n"
        "   A     r_mode \"1920x1080\"\n"
        "r_floatz \"1\"\n"
        "  C      cg_drawGun \"1\"\n"
        "         r_clearColor \"0 1 0 1\"\n"
        "         ui_empty \"\"\n"
        "\n"
        "1580 total dvars\n"
        "1580 dvar indexes\n"
        "not a \"dvar line\" 7x\n"
        "         bad-name \"1\"\n";
    const auto list = ParseDvarList(text);
    CHECK(list.size() == 6);
    CHECK(list[0].name == "sv_hostname");
    CHECK(list[0].flags == "SR");
    CHECK(list[0].value == "IW4x Default Server");
    CHECK(list[1].name == "r_mode");
    CHECK(list[1].flags == "A");
    CHECK(list[1].value == "1920x1080");
    CHECK(list[2].name == "r_floatz");
    CHECK(list[2].flags.empty());
    CHECK(list[3].flags == "C");
    CHECK(list[4].value == "0 1 0 1");
    CHECK(list[5].name == "ui_empty");
    CHECK(list[5].value.empty());
    CHECK(ParseDvarList("").empty());
}

TEST_CASE("experiments: result file and folder name")
{
    ExperimentResult r;
    r.id = "clear-colour";
    r.title = "Clear colour and green background";
    r.startedAt = "2026-12-11T14:03:22Z";
    r.finishedAt = "2026-12-11T14:03:40Z";
    r.version = "0.6.1";
    r.map = "mp_favela";
    r.source = "demo";
    r.completed = true;
    DvarDescription d;
    d.name = "r_clear";
    d.exists = true;
    d.type = "enum";
    d.value = "never";
    d.reset = "never";
    d.latched = "never";
    d.domain = "never | dev-only blink | blink | steady | fog color";
    r.dvars.push_back(d);
    DvarDescription absent;
    absent.name = "r_drawWorld";
    r.dvars.push_back(absent);
    ExperimentStepResult s;
    s.label = "Clear to green";
    s.set = {{"r_clear", "3"}};
    s.picture = "01-clear-to-green.png";
    s.difference = ImageDifference{2.0, 0.1, 200, true};
    r.steps.push_back(s);
    ExperimentStepResult missing;
    missing.label = "World not drawn";
    missing.set = {{"r_drawWorld", "0"}};
    missing.missing = {"r_drawWorld"};
    r.steps.push_back(missing);
    r.findings = {"r_drawWorld: the game has no such setting."};

    const auto j = ExperimentResultJson(r, nlohmann::json{{"depth", 1}});
    CHECK(j["format"] == "iw4iris-experiment");
    CHECK(j["version"] == 1);
    CHECK(j["id"] == "clear-colour");
    CHECK(j["completed"] == true);
    CHECK(j["planItems"].size() == FindExperiment("clear-colour")->planItems.size());
    CHECK(j["question"] == FindExperiment("clear-colour")->question);
    CHECK(!j.contains("error"));
    CHECK(j["dvars"].size() == 2);
    CHECK(j["dvars"][0]["domain"] == d.domain);
    CHECK(!j["dvars"][0].contains("latched"));  // only when it differs
    CHECK(j["dvars"][1]["exists"] == false);
    CHECK(!j["dvars"][1].contains("type"));
    CHECK(j["steps"].size() == 2);
    CHECK(j["steps"][0]["picture"] == "01-clear-to-green.png");
    CHECK(j["steps"][0]["difference"]["summary"] == "10.0 % of the picture changed (mean 2.0 levels)");
    CHECK(j["steps"][0]["set"][0]["value"] == "3");
    CHECK(j["steps"][1]["missing"][0] == "r_drawWorld");
    CHECK(!j["steps"][1].contains("difference"));
    CHECK(j["findings"].size() == 1);
    CHECK(j["data"]["depth"] == 1);
    CHECK(!ExperimentResultJson(r, nlohmann::json()).contains("data"));

    CHECK(ExperimentFolderName("2026-12-11T14:03:22Z", "depth") == "2026-12-11_14-03-22-depth");
    CHECK(ExperimentFolderName("2026-12-11T14:03:22.123Z", "clear-colour") == "2026-12-11_14-03-22-clear-colour");
    CHECK(ExperimentFolderName("2026-12-11T14:03:22Z", "a/b") == "2026-12-11_14-03-22-a_b");
}

TEST_CASE("experiments: one finding per step")
{
    ExperimentStepResult s;
    s.label = "As it is";
    s.picture = "00-as-it-is.png";
    CHECK(StepFinding(s) == "As it is: picture taken");

    s.label = "r_skipPvs 1";
    s.set = {{"r_skipPvs", "1"}};
    s.picture = "01.png";
    s.difference = ImageDifference{12.0, 0.642, 255, true};
    CHECK(StepFinding(s) == "r_skipPvs 1: 64.2 % of the picture changed (mean 12.0 levels)");

    s.set = {{"r_clear", "3"}, {"r_clearColor", "0 1 0 1"}};
    s.missing = {"r_clearColor"};
    s.failed = {"r_clear: '3' is not one of its choices"};
    s.difference.reset();
    s.picture.clear();
    CHECK(StepFinding(s) ==
          "r_skipPvs 1: the game has no r_clearColor; refused r_clear: '3' is not one of its choices; no picture");

    ExperimentStepResult none;
    none.label = "r_drawWorld 0";
    none.set = {{"r_drawWorld", "0"}};
    none.missing = {"r_drawWorld"};
    CHECK(StepFinding(none) == "r_drawWorld 0: the game has no such setting (r_drawWorld)");
}
