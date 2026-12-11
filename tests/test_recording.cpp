#include <algorithm>
#include <array>
#include <cstdlib>
#include <numeric>
#include <string>
#include <string_view>
#include <vector>

#include "iris/recording.hpp"
#include "test.hpp"

using namespace iris;

namespace
{
    bool HasMessage(const std::vector<Issue>& issues, std::string_view needle)
    {
        return std::any_of(issues.begin(), issues.end(),
                           [&](const Issue& i) { return i.message.find(needle) != std::string::npos; });
    }
    bool Contains(const std::vector<std::string>& args, std::string_view a, std::string_view b)
    {
        for (std::size_t i = 0; i + 1 < args.size(); ++i)
            if (args[i] == a && args[i + 1] == b)
                return true;
        return false;
    }
}  // namespace

TEST_CASE("recording: a default PNG recording at game size is valid")
{
    RecordingSettings s;
    const auto issues = ValidateRecording(s, 1920, 1080, false);
    CHECK(!HasErrors(issues));
}

TEST_CASE("recording: validation errors")
{
    RecordingSettings s;
    s.format = OutputFormat::H264;
    auto issues = ValidateRecording(s, 1921, 1080, true);
    CHECK(HasErrors(issues));
    CHECK(HasMessage(issues, "even"));

    s.format = OutputFormat::ProRes422HQ;
    issues = ValidateRecording(s, 1920, 1080, false);
    CHECK(HasMessage(issues, "FFmpeg"));

    s = {};
    s.passes.push_back({PassKind::Depth, true, ""});
    issues = ValidateRecording(s, 1920, 1080, true);
    CHECK(HasMessage(issues, "depth"));

    s = {};
    s.width = 3840;
    s.height = 2160;
    issues = ValidateRecording(s, 1920, 1080, true);
    CHECK(HasMessage(issues, "Custom render sizes"));

    s = {};
    s.frameRate = {0, 1};
    CHECK(HasErrors(ValidateRecording(s, 1920, 1080, true)));
    s = {};
    s.range = RangeMode::Custom;
    s.customStart = 3;
    s.customEnd = 1;
    CHECK(HasErrors(ValidateRecording(s, 1920, 1080, true)));
}

TEST_CASE("recording: H.264 MP4 is written without FFmpeg, 4:2:0 only")
{
    CHECK(HasBuiltinEncoder(OutputFormat::H264));
    CHECK(HasBuiltinEncoder(OutputFormat::PngSequence));
    CHECK(!HasBuiltinEncoder(OutputFormat::H265));
    CHECK(!HasBuiltinEncoder(OutputFormat::ProRes422));

    RecordingSettings s;
    s.format = OutputFormat::H264;
    CHECK(!HasErrors(ValidateRecording(s, 1920, 1080, false)));
    // FFmpeg asked for but missing, or 4:4:4 (FFmpeg only): errors.
    s.useFfmpeg = true;
    CHECK(HasMessage(ValidateRecording(s, 1920, 1080, false), "FFmpeg"));
    CHECK(!HasErrors(ValidateRecording(s, 1920, 1080, true)));
    s.useFfmpeg = false;
    s.chroma444 = true;
    CHECK(HasMessage(ValidateRecording(s, 1920, 1080, true), "4:4:4"));
    s.useFfmpeg = true;
    CHECK(!HasErrors(ValidateRecording(s, 1920, 1080, true)));
}

TEST_CASE("recording: the built-in MP4 bitrate follows the CRF")
{
    const FrameRate fps60{60, 1};
    const auto crf16 = BuiltinH264Bitrate(1920, 1080, fps60, 16);
    CHECK(crf16 > 30000000u);
    CHECK(crf16 < 60000000u);
    // Six CRF steps halve it; lower CRF is more.
    const auto crf22 = BuiltinH264Bitrate(1920, 1080, fps60, 22);
    CHECK_NEAR(static_cast<double>(crf16) / crf22, 2.0, 0.01);
    CHECK(BuiltinH264Bitrate(1920, 1080, fps60, 10) > crf16);
    // More pixels or frames, more bits; clamped at both ends.
    CHECK(BuiltinH264Bitrate(1920, 1080, {30, 1}, 16) < crf16);
    CHECK(BuiltinH264Bitrate(3840, 2160, fps60, 0) == 160000000u);
    CHECK(BuiltinH264Bitrate(320, 240, {24, 1}, 51) == 2000000u);
    CHECK(BuiltinH264Bitrate(0, 0, {0, 0}, 16) == 2000000u);
}

namespace
{
    // One colour converted on a 2x2 frame: {Y, Cb, Cr}.
    std::array<int, 3> Nv12Of(std::uint8_t r, std::uint8_t g, std::uint8_t b)
    {
        std::vector<std::uint8_t> bgra;
        for (int i = 0; i < 4; ++i)
            bgra.insert(bgra.end(), {b, g, r, 255});
        std::vector<std::uint8_t> nv12(6, 0);
        BgraToNv12(bgra.data(), 2, 2, nv12.data());
        CHECK(nv12[0] == nv12[1]);
        CHECK(nv12[0] == nv12[3]);
        return {nv12[0], nv12[4], nv12[5]};
    }
}

TEST_CASE("recording: BGRA to NV12 uses BT.709 limited range")
{
    // Reference values: Y = 16 + 219 Y', Cb/Cr = 128 + 224 (B - Y') / 1.8556 and (R - Y') / 1.5748.
    const auto near = [](const std::array<int, 3>& got, std::array<int, 3> want) {
        for (int i = 0; i < 3; ++i)
            CHECK(std::abs(got[i] - want[i]) <= 1);
    };
    near(Nv12Of(0, 0, 0), {16, 128, 128});
    near(Nv12Of(255, 255, 255), {235, 128, 128});
    near(Nv12Of(128, 128, 128), {126, 128, 128});
    near(Nv12Of(255, 0, 0), {63, 102, 240});
    near(Nv12Of(0, 255, 0), {173, 42, 26});
    near(Nv12Of(0, 0, 255), {32, 240, 118});
    // Grey stays exactly neutral.
    for (int v : {0, 1, 64, 200, 255})
    {
        const auto g = Nv12Of(static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(v));
        CHECK(g[1] == 128);
        CHECK(g[2] == 128);
    }

    // Planes: luma per pixel, chroma from the average of each 2x2 block.
    const int w = 4, h = 2;
    std::vector<std::uint8_t> bgra(static_cast<std::size_t>(w * h * 4), 0);
    for (int y = 0; y < h; ++y)
        for (int x = 2; x < 4; ++x)
            bgra[static_cast<std::size_t>((y * w + x) * 4 + 2)] = 255;  // right block red
    std::vector<std::uint8_t> nv12(static_cast<std::size_t>(w * h * 3 / 2), 0);
    BgraToNv12(bgra.data(), w, h, nv12.data());
    CHECK(nv12[0] == 16);
    CHECK(std::abs(nv12[2] - 63) <= 1);
    CHECK(nv12[8] == 128);   // left block Cb, Cr
    CHECK(nv12[9] == 128);
    CHECK(std::abs(nv12[10] - 102) <= 1);  // right block Cb, Cr
    CHECK(std::abs(nv12[11] - 240) <= 1);
}

TEST_CASE("recording: ffmpeg arguments per format")
{
    RecordingSettings s;
    s.frameRate = {24000, 1001};
    s.format = OutputFormat::ProRes4444XQ;
    auto a = BuildFfmpegArguments(s, 1920, 1080, "out.mov", 0);
    CHECK(Contains(a, "-f", "rawvideo"));
    CHECK(Contains(a, "-pix_fmt", "bgra"));
    CHECK(Contains(a, "-video_size", "1920x1080"));
    CHECK(Contains(a, "-framerate", "24000/1001"));
    CHECK(Contains(a, "-c:v", "prores_ks"));
    CHECK(Contains(a, "-profile:v", "5"));
    CHECK(a.back() == "out.mov");

    s.format = OutputFormat::H265;
    s.crf = 20;
    a = BuildFfmpegArguments(s, 1280, 720, "x.mp4", 0);
    CHECK(Contains(a, "-c:v", "libx265"));
    CHECK(Contains(a, "-crf", "20"));
    CHECK(Contains(a, "-pix_fmt", "yuv420p"));

    s.format = OutputFormat::PngSequence;
    a = BuildFfmpegArguments(s, 640, 360, "seq_%06d.png", 120);
    CHECK(Contains(a, "-start_number", "120"));
    CHECK(BuildOutputPath(s, "C:/renders", "shot") == "C:/renders/shot_%06d.png");
    s.format = OutputFormat::Ffv1Lossless;
    CHECK(BuildOutputPath(s, "out/", "shot") == "out/shot.mkv");
}

TEST_CASE("recording: windows command line quoting")
{
    CHECK(QuoteWindowsArgument("abc") == "abc");
    CHECK(QuoteWindowsArgument("") == "\"\"");
    CHECK(QuoteWindowsArgument("a b") == "\"a b\"");
    CHECK(QuoteWindowsArgument("a\"b") == "\"a\\\"b\"");
    CHECK(QuoteWindowsArgument("C:\\My Renders\\") == "\"C:\\My Renders\\\\\"");
    CHECK(QuoteWindowsArgument("C:\\path\\x") == "C:\\path\\x");
    CHECK(JoinWindowsCommandLine("C:\\ff mpeg\\ffmpeg.exe", {"-i", "pipe:0"}) == "\"C:\\ff mpeg\\ffmpeg.exe\" -i pipe:0");
}

TEST_CASE("recording: file names")
{
    CHECK(SanitizeFileName("con") == "_con");
    CHECK(SanitizeFileName("a:b*c?") == "a_b_c_");
    CHECK(SanitizeFileName("trailing. ") == "trailing");
    CHECK(SanitizeFileName("") == "render");
    RecordingSettings s;
    s.namePattern = "{project}-{camera}-{pass}-{w}x{h}@{fps}";
    CHECK(ExpandNamePattern(s, "My/Edit", "Dolly 1", "beauty", "2026", 1920, 1080) ==
          "My_Edit-Dolly 1-beauty-1920x1080@60");
}

TEST_CASE("recording: frame steps keep exact timing")
{
    TimeRemap remap;
    const auto steps = ComputeFrameSteps(remap, FrameRate{60, 1}, 0, 600);
    CHECK(steps.stepMs.size() == 600);
    CHECK(!steps.hasFreeze);
    const auto total = std::accumulate(steps.stepMs.begin(), steps.stepMs.end(), 0LL);
    CHECK(total == 10000);
    for (auto s : steps.stepMs)
        CHECK(s == 16 || s == 17);

    const auto ntsc = ComputeFrameSteps(remap, FrameRate{24000, 1001}, 0, 24000);
    const auto ntscTotal = std::accumulate(ntsc.stepMs.begin(), ntsc.stepMs.end(), 0LL);
    CHECK(ntscTotal == 1001000);

    remap.Speed().SetDefaultValue(0.0);
    CHECK(ComputeFrameSteps(remap, FrameRate{60, 1}, 0, 10).hasFreeze);
}

TEST_CASE("recording: disk estimate and ranges")
{
    RecordingSettings s;
    CHECK(EstimateDiskUsage(s, 1920, 1080, 60) > 0);
    s.format = OutputFormat::ProRes4444XQ;
    CHECK(EstimateBytesPerFrame(OutputFormat::ProRes4444XQ, 1920, 1080, 0) >
          EstimateBytesPerFrame(OutputFormat::ProRes422, 1920, 1080, 0));
    CHECK(FormatBytes(1536) == "1.5 KB");
    TimelineSettings t;
    t.inPoint = 1;
    t.outPoint = 3;
    s.range = RangeMode::InOut;
    CHECK_NEAR(ResolveRange(s, t).start, 1.0, 0);
    s.range = RangeMode::Full;
    CHECK_NEAR(ResolveRange(s, t).end, t.end, 0);
    for (auto f : {OutputFormat::PngSequence, OutputFormat::JpegSequence, OutputFormat::H264, OutputFormat::H265,
                   OutputFormat::ProRes422, OutputFormat::ProRes422HQ, OutputFormat::ProRes4444,
                   OutputFormat::ProRes4444XQ, OutputFormat::Ffv1Lossless})
        CHECK(OutputFormatFromString(ToString(f)) == f);
}

TEST_CASE("recording: destination presets set format, rate and quality and keep the rest")
{
    std::vector<std::string_view> ids;
    for (const auto& d : DestinationPresets())
    {
        CHECK(!d.name.empty());
        CHECK(!d.description.empty());
        CHECK(FindDestinationPreset(d.id) == &d);
        CHECK(std::find(ids.begin(), ids.end(), d.id) == ids.end());
        ids.push_back(d.id);
    }
    for (const char* id : {"youtube-4k", "youtube-1440p", "youtube-1080p", "vertical", "prores-master", "ffv1-archive",
                           "compositing"})
        CHECK(FindDestinationPreset(id) != nullptr);
    CHECK(FindDestinationPreset("nope") == nullptr);

    RecordingSettings s;
    s.outputDirectory = "D:/Renders";
    s.namePattern = "{project}_x";
    s.range = RangeMode::Custom;
    s.customStart = 2.0;
    s.customEnd = 4.0;
    s.includeAudio = false;
    s.chroma444 = true;
    s.useFfmpeg = true;
    const auto before = s;
    const auto& yt = *FindDestinationPreset("youtube-4k");
    ApplyDestination(s, yt);
    CHECK(s.format == OutputFormat::H264);
    CHECK(s.frameRate == (FrameRate{60, 1}));
    CHECK(s.crf == yt.crf);
    CHECK(!s.chroma444);  // the built-in MP4 writer: 4:2:0
    CHECK(!s.useFfmpeg);
    CHECK(s.width == 0);  // recordings keep the game's size
    CHECK(s.height == 0);
    CHECK(s.outputDirectory == before.outputDirectory);
    CHECK(s.namePattern == before.namePattern);
    CHECK(s.range == before.range);
    CHECK(s.customStart == before.customStart);
    CHECK(s.customEnd == before.customEnd);
    CHECK(s.includeAudio == before.includeAudio);
    CHECK(s.passes == before.passes);

    // The YouTube presets record without FFmpeg; the master and archive
    // ones need it, and validation says so.
    CHECK(!HasErrors(ValidateRecording(s, 3840, 2160, false)));
    auto master = s;
    ApplyDestination(master, *FindDestinationPreset("prores-master"));
    CHECK(master.format == OutputFormat::ProRes422HQ);
    CHECK(HasErrors(ValidateRecording(master, 1920, 1080, false)));
    CHECK(!HasErrors(ValidateRecording(master, 1920, 1080, true)));
}

TEST_CASE("recording: a destination's size is advice about the game's size")
{
    const auto& yt = *FindDestinationPreset("youtube-4k");
    CHECK(!DestinationSizeNote(yt, 3840, 2160).has_value());
    const auto note = DestinationSizeNote(yt, 1920, 1080);
    CHECK(note.has_value());
    CHECK(note->find("1920 x 1080") != std::string::npos);
    CHECK(note->find("3840 x 2160") != std::string::npos);
    const auto vertical = DestinationSizeNote(*FindDestinationPreset("vertical"), 1920, 1080);
    CHECK(vertical.has_value());
    CHECK(vertical->find("crop") != std::string::npos);
    CHECK(!DestinationSizeNote(*FindDestinationPreset("ffv1-archive"), 1280, 720).has_value());
    CHECK(DestinationSizeNote(yt, 0, 0)->find("unknown") != std::string::npos);
}
