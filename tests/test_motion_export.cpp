#include <cmath>
#include <filesystem>
#include <fstream>
#include <random>

#include <nlohmann/json.hpp>

#include "iris/motion_export.hpp"
#include "test.hpp"

using namespace iris;

namespace
{
    CameraState Cam(Vec3 p, EulerAngles a, double fov)
    {
        CameraState s;
        s.position = p;
        s.angles = a;
        s.orientation = AnglesToQuat(a);
        s.horizontalFov = fov;
        s.focusDistance = 250;
        return s;
    }

    // AE's camera model: looks along its local +Z, X right, Y down; a point
    // reaches the picture at centre + zoom * (x / z, y / z).
    std::optional<Vec2> AeProject(const AeCameraRig& rig, const Vec3& aePoint, int w, int h)
    {
        const Mat3 r = AeRigAxes(rig);
        const Vec3 d = aePoint - rig.position;
        const Vec3 local{Dot(d, r.col[0]), Dot(d, r.col[1]), Dot(d, r.col[2])};
        if (local.z <= 1e-9)
            return std::nullopt;
        return Vec2{w * 0.5 + rig.zoom * local.x / local.z, h * 0.5 + rig.zoom * local.y / local.z};
    }
}  // namespace

TEST_CASE("motion export: the AE camera rig reproduces the camera's axes")
{
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> pitch(-89.0, 89.0), yaw(-180.0, 180.0), roll(-180.0, 180.0);
    for (int i = 0; i < 500; ++i)
    {
        const EulerAngles a{pitch(rng), yaw(rng), i % 3 == 0 ? 0.0 : roll(rng)};
        const auto rig = ToAeRig(Cam({10, 20, 30}, a, 75.0), 1920, 1.0);
        const Mat3 axis = AnglesToAxis(a);
        const Mat3 r = AeRigAxes(rig);
        CHECK_VEC_NEAR(r.col[0], ToAeSpace(-axis.col[1], 1.0), 1e-9);  // right
        CHECK_VEC_NEAR(r.col[1], ToAeSpace(-axis.col[2], 1.0), 1e-9);  // down
        CHECK_VEC_NEAR(r.col[2], ToAeSpace(axis.col[0], 1.0), 1e-9);   // forward
    }
    // Level camera along IW4 +X: AE forward is +X, so yaw 90, no pitch or roll.
    const auto level = ToAeRig(Cam({0, 0, 0}, {0, 0, 0}, 90.0), 1920, 1.0);
    CHECK_NEAR(level.yaw, 90.0, 1e-9);
    CHECK_NEAR(level.pitch, 0.0, 1e-9);
    CHECK_NEAR(level.roll, 0.0, 1e-9);
    CHECK_NEAR(level.zoom, 960.0, 1e-9);
    // Looking down (IW4 pitch +) tilts the AE camera towards +Y (down).
    const auto down = ToAeRig(Cam({0, 0, 0}, {30, 0, 0}, 90.0), 1920, 1.0);
    CHECK(AeRigAxes(down).col[2].y > 0.4);
}

TEST_CASE("motion export: the 3D camera and nulls land on the exact 2D tracks")
{
    std::mt19937 rng(11);
    std::uniform_real_distribution<double> u(-1.0, 1.0);
    const int w = 1920, h = 1080;
    int compared = 0;
    for (int i = 0; i < 400; ++i)
    {
        const EulerAngles a{u(rng) * 80.0, u(rng) * 180.0, u(rng) * 40.0};
        const auto cam = Cam({u(rng) * 2000, u(rng) * 2000, 100 + u(rng) * 300}, a, 50.0 + 60.0 * (u(rng) + 1.0) * 0.5);
        const Mat3 axis = AnglesToAxis(a);
        // A point somewhere in front of the camera.
        const Vec3 world = cam.position + axis.col[0] * (300 + 500 * (u(rng) + 1.0)) + axis.col[1] * (u(rng) * 200) +
                           axis.col[2] * (u(rng) * 150);
        const auto exact = PictureTrackPoint(cam, world, w, h);
        const auto rig = ToAeRig(cam, w, 1.0);
        const auto viaAe = AeProject(rig, ToAeSpace(world, 1.0), w, h);
        CHECK(exact.has_value() && viaAe.has_value());
        CHECK_NEAR(exact->x, viaAe->x, 1e-6);
        CHECK_NEAR(exact->y, viaAe->y, 1e-6);
        ++compared;
    }
    CHECK(compared == 400);
    // Behind the camera: no 2D position.
    const auto cam = Cam({0, 0, 0}, {0, 0, 0}, 90.0);
    CHECK(!PictureTrackPoint(cam, {-100, 0, 0}, w, h));
    // Straight ahead: the picture's centre.
    const auto centre = PictureTrackPoint(cam, {500, 0, 0}, w, h);
    CHECK(centre && std::abs(centre->x - 960) < 1e-9 && std::abs(centre->y - 540) < 1e-9);
}

TEST_CASE("motion export: documents with tracks")
{
    MotionExport m;
    m.info.name = "Shot \"1\"";
    m.info.projectName = "test";
    m.info.frameRate = FrameRate{30, 1};
    m.info.width = 1280;
    m.info.height = 720;
    for (int f = 100; f < 160; ++f)
        m.camera.push_back({f, f / 30.0, Cam({f * 4.0, -50.0, 64.0}, {5.0, f * 3.0 - 180.0, f % 7 - 3.0}, 70.0)});
    Track eyes{"Zorm eyes", "player-eyes", {}};
    for (int f = 100; f < 160; f += 2)
        eyes.frames.push_back({f, {600.0, 100.0 + f, 60.0}});
    // Behind the camera at frames 100 and 101.
    const Vec3 behindPoint = m.camera[0].state.position - AnglesToAxis(m.camera[0].state.angles).col[0] * 500.0;
    Track behind{"Behind", "point", {{100, behindPoint}}};
    // Always in view: 300 units in front of each frame's camera, a bit off-centre.
    Track target{"Target", "actor", {}};
    for (const auto& c : m.camera)
    {
        const Mat3 ax = AnglesToAxis(c.state.angles);
        target.frames.push_back({c.frame, c.state.position + ax.col[0] * 300.0 + ax.col[1] * 40.0 + ax.col[2] * 25.0});
    }
    Track outside{"Outside", "point", {{50, {0, 0, 0}}}};  // before the export: dropped
    m.tracks = {eyes, behind, target, outside};
    m.footage = "C:/Recordings/shot_000100.png";
    m.footageIsSequence = LooksLikeImageSequence(m.footage);
    CHECK(m.footageIsSequence);
    CHECK(!LooksLikeImageSequence("C:/Recordings/shot.mp4"));
    CHECK(!LooksLikeImageSequence("C:/Recordings.v2/shot"));

    const auto jsx = ExportMotionJsx(m);
    CHECK(jsx.find("IW4Iris camera yaw") != std::string::npos);
    CHECK(jsx.find("AutoOrientType.NO_AUTO_ORIENT") != std::string::npos);
    CHECK(jsx.find("\"Zorm eyes\"") != std::string::npos);
    CHECK(jsx.find("\"Outside\"") == std::string::npos);
    CHECK(jsx.find("firstFrame = 100") != std::string::npos);
    CHECK(jsx.find("fps = 30") != std::string::npos);
    CHECK(jsx.find("duration = 2") != std::string::npos);
    CHECK(jsx.find("\"Shot \\\"1\\\"\"") != std::string::npos);  // quoted safely
    // Left for tests/js/test_ae_export.js, which runs it against a model of
    // After Effects' scripting objects.
    std::ofstream(std::filesystem::temp_directory_path() / "iw4iris-sample-motion.jsx", std::ios::binary) << jsx;

    const auto blender = nlohmann::json::parse(ExportMotionBlenderJson(m));
    CHECK(blender["format"] == "iw4iris-camera");
    CHECK(blender["frames"].size() == 60);
    CHECK(blender["tracks"].size() == 4);
    CHECK(blender["tracks"][0]["name"] == "Zorm eyes");
    CHECK(blender["tracks"][0]["frames"].size() == 30);
    CHECK_NEAR(blender["tracks"][0]["frames"][0]["location"][2].get<double>(), 60.0 / 39.37007874, 1e-9);
    CHECK(blender["footage"] == m.footage);
    std::ofstream(std::filesystem::temp_directory_path() / "iw4iris-sample-motion.iw4cam.json", std::ios::binary)
        << blender.dump(1);

    const auto csv = ExportTracksCsv(m);
    CHECK(csv.rfind("frame,track,x,y,z,screen_x,screen_y\n", 0) == 0);
    CHECK(std::count(csv.begin(), csv.end(), '\n') == 1 + 30 + 1 + 60 + 1);
    // Behind the camera: no screen position (the line ends in two empty fields).
    const auto behindLine = csv.find("100,\"Behind\",");
    CHECK(behindLine != std::string::npos);
    CHECK(csv.find(",,\n", behindLine) + 2 == csv.find('\n', behindLine));

    // The camera-only export (Export panel) uses the same rig.
    const auto cameraOnly = ExportAfterEffectsJsx(m.info, m.camera);
    CHECK(cameraOnly.find("IW4Iris camera pitch") != std::string::npos);
    CHECK(cameraOnly.find("var tracks = [\n  ];") != std::string::npos);
}
