#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

#include "iris/rig.hpp"
#include "test.hpp"

using namespace iris;

TEST_CASE("rig: orbit circles its target and looks at it")
{
    CameraDef cam;
    cam.mode = CameraMode::Orbit;
    cam.target = {TargetKind::Point, -1, {100, 200, 0}, {0, 0, 0}, {}};
    cam.orbitDistance = 50;
    cam.orbitHeight = 10;
    cam.orbitSpeed = 90;
    RigContext ctx;
    const auto s0 = EvaluateCamera(cam, 0.0, ctx);
    const auto s1 = EvaluateCamera(cam, 1.0, ctx);
    CHECK(s0 && s1);
    CHECK_VEC_NEAR(s0->position, Vec3(150, 200, 10), 1e-9);
    CHECK_VEC_NEAR(s1->position, Vec3(100, 250, 10), 1e-9);
    CHECK_VEC_NEAR(AnglesToForward(s1->angles), Normalize(Vec3(100, 200, 0) - s1->position), 1e-9);
}

TEST_CASE("rig: player targets resolve through the context")
{
    CameraDef cam;
    cam.mode = CameraMode::Follow;
    cam.target = {TargetKind::Player, 4, {}, {0, 0, 60}, {}};
    RigContext ctx;
    CHECK(!EvaluateCamera(cam, 0, ctx).has_value());
    ctx.resolveTarget = [](const TargetRef& t) -> std::optional<Vec3> {
        if (t.index == 4)
            return Vec3{0, 0, 60};
        return std::nullopt;
    };
    const auto s = EvaluateCamera(cam, 0, ctx);
    CHECK(s.has_value());
    CHECK_VEC_NEAR(AnglesToForward(s->angles), Normalize(Vec3(0, 0, 60) - s->position), 1e-9);
}

TEST_CASE("rig: static, free, dolly and first person")
{
    RigContext ctx;
    CameraDef cam;
    cam.mode = CameraMode::Static;
    cam.position = {1, 2, 3};
    cam.angles = {10, 20, 0};
    cam.horizontalFov = 75;
    auto s = EvaluateCamera(cam, 5.0, ctx);
    CHECK_VEC_NEAR(s->position, Vec3(1, 2, 3), 0);
    CHECK_NEAR(s->horizontalFov, 75, 0);
    cam.useLensFov = true;
    cam.lens.focalLengthMm = 18.0;
    cam.lens.sensor = {"FF", 36.0, 24.0};
    CHECK_NEAR(EvaluateCamera(cam, 0, ctx)->horizontalFov, 90.0, 1e-9);

    cam.mode = CameraMode::Dolly;
    CHECK(!EvaluateCamera(cam, 0, ctx).has_value());
    CameraKey k;
    k.position = {9, 9, 9};
    cam.path.AddKey(k);
    CHECK_VEC_NEAR(EvaluateCamera(cam, 0, ctx)->position, Vec3(9, 9, 9), 0);

    cam.mode = CameraMode::FirstPerson;
    CHECK(!EvaluateCamera(cam, 0, ctx).has_value());
    CameraState game;
    game.position = {7, 7, 7};
    ctx.gameView = game;
    CHECK_VEC_NEAR(EvaluateCamera(cam, 0, ctx)->position, Vec3(7, 7, 7), 0);
}

TEST_CASE("rig: shake is deterministic and bounded")
{
    ShakeSettings shake;
    shake.enabled = true;
    shake.amplitudePosition = 2.0;
    shake.amplitudeRotation = 1.0;
    CameraState base;
    for (double t = 0; t < 5; t += 0.137)
    {
        const auto a = ApplyShake(base, shake, t);
        const auto b = ApplyShake(base, shake, t);
        CHECK(a.position == b.position);
        CHECK(std::abs(a.position.x) <= 2.0 + 1e-12);
        CHECK(std::abs(a.angles.pitch) <= 1.0 + 1e-12);
    }
    shake.seed = 2;
    CHECK(ApplyShake(base, shake, 1.0).position != ApplyShake(base, ShakeSettings{true, 2.0, 1.0, 1.4, 1}, 1.0).position);
    shake.enabled = false;
    CHECK(ApplyShake(base, shake, 1.0).position == base.position);
}

TEST_CASE("rig: shake axes and intensity; the defaults shake exactly as before")
{
    ShakeSettings shake;
    shake.enabled = true;
    shake.amplitudePosition = 2.0;
    shake.amplitudeRotation = 1.0;
    CameraState base;
    base.position = {10, 20, 30};
    for (double t = 0; t < 3; t += 0.29)
    {
        // The formula of 0.6 (no axes, no intensity, roll at half strength).
        const double ft = t * shake.frequency;
        const auto now = ApplyShake(base, shake, t);
        CHECK(now.position == base.position + Vec3{ShakeNoise(ft, 1, 0), ShakeNoise(ft, 1, 1), ShakeNoise(ft, 1, 2)} * 2.0);
        CHECK(now.angles.pitch == ShakeNoise(ft, 1, 3) * 1.0);
        CHECK(now.angles.yaw == ShakeNoise(ft, 1, 4) * 1.0);
        CHECK(now.angles.roll == ShakeNoise(ft, 1, 5) * 1.0 * 0.5);

        ShakeSettings vertical = shake;
        vertical.positionAxes = {0, 0, 1};
        vertical.rotationAxes = {0, 0, 0};
        const auto v = ApplyShake(base, vertical, t);
        CHECK(v.position.x == base.position.x);
        CHECK(v.position.y == base.position.y);
        CHECK(v.position.z == now.position.z);
        CHECK(v.angles.pitch == 0.0);

        ShakeSettings none = shake;
        none.intensity = 0.0;
        CHECK(ApplyShake(base, none, t).position == base.position);
        ShakeSettings twice = shake;
        twice.intensity = 2.0;
        CHECK_VEC_NEAR(ApplyShake(base, twice, t).position - base.position, (now.position - base.position) * 2.0, 1e-9);
    }
}

TEST_CASE("rig: shake hits start at markers of the chosen kinds and die out")
{
    ShakeSettings shake;
    shake.enabled = true;
    shake.amplitudePosition = 0.0;
    shake.amplitudeRotation = 0.0;
    shake.hitPosition = 6.0;
    shake.hitRotation = 2.0;
    shake.hitDecay = 0.4;
    std::vector<Marker> markers;
    markers.push_back({"m1", 1.0, "Kill", "#F75E5E", "kill"});
    markers.push_back({"m2", 10.0, "Note", "#8B7CF6", "note"});  // past the kill's tail (8 x decay)
    CameraState base;
    auto strongest = [&](double from, double to) {
        double most = 0.0;
        for (double t = from; t < to; t += 0.004)
            most = std::max(most, Length(ApplyShake(base, shake, t, 1.0, markers).position - base.position));
        return most;
    };
    CHECK(strongest(0.0, 0.999) == 0.0);       // nothing before the hit
    CHECK(strongest(1.0, 1.3) > 1.0);          // a jolt right after it
    CHECK(strongest(1.0, 1.3) <= 6.0 * std::sqrt(3.0) + 1e-9);
    CHECK(strongest(1.0 + 0.4 * 5, 1.0 + 0.4 * 7) < 0.05 * 6.0 * std::sqrt(3.0));  // died out
    CHECK(strongest(1.0 + 0.4 * 8 + 0.01, 9.99) == 0.0);  // and is over
    CHECK(strongest(10.0, 10.3) == 0.0);       // a note is not a hit kind
    shake.hitMarkerKinds = {"kill", "note"};
    CHECK(strongest(10.0, 10.3) > 1.0);
    // Deterministic.
    CHECK(ApplyShake(base, shake, 1.1, 1.0, markers).position == ApplyShake(base, shake, 1.1, 1.0, markers).position);
}

TEST_CASE("rig: a camera's shake intensity is keyable")
{
    CameraDef cam;
    cam.id = "cam-1";
    cam.mode = CameraMode::Static;
    cam.position = {5, 5, 5};
    cam.shake.enabled = true;
    cam.shake.amplitudePosition = 3.0;
    RigContext ctx;
    CHECK(EvaluateCamera(cam, 1.0, ctx)->position != cam.position);

    Project p;
    PropertyTrack track;
    track.property = ShakeIntensityProperty("cam-1");
    ScalarKey k;
    k.time = 0.0;
    k.value = 0.0;
    track.curve.AddKey(k);
    p.tracks.push_back(track);
    ctx.project = &p;
    CHECK(EvaluateCamera(cam, 1.0, ctx)->position == cam.position);
    CHECK(ShakeIntensityProperty("cam-1") == "camera.cam-1.shake");
}

TEST_CASE("rig: shake presets")
{
    std::vector<std::string_view> ids;
    for (const auto& p : ShakePresets())
    {
        CHECK(!p.name.empty());
        CHECK(!p.description.empty());
        CHECK(FindShakePreset(p.id) == &p);
        CHECK(std::find(ids.begin(), ids.end(), p.id) == ids.end());
        ids.push_back(p.id);
    }
    for (const char* id : {"handheld", "walk", "run", "breathe", "vehicle", "earthquake", "drone", "hit"})
        CHECK(FindShakePreset(id) != nullptr);
    // The handheld preset is the shake every camera had so far.
    const ShakeSettings old;
    const auto& handheld = FindShakePreset("handheld")->settings;
    CHECK(handheld.amplitudePosition == old.amplitudePosition);
    CHECK(handheld.amplitudeRotation == old.amplitudeRotation);
    CHECK(handheld.frequency == old.frequency);
    CHECK(handheld.rotationAxes == old.rotationAxes);

    ShakeSettings s;
    s.seed = 42;
    s.intensity = 0.5;
    s.hitMarkerKinds = {"beat"};
    ApplyShakePreset(s, *FindShakePreset("hit"));
    CHECK(s.enabled);
    CHECK(s.seed == 42u);
    CHECK(s.intensity == 0.5);
    CHECK(s.hitMarkerKinds == std::vector<std::string>{"beat"});
    CHECK(s.preset == "hit");
    CHECK(s.amplitudePosition == 0.0);
    CHECK(s.hitPosition > 0.0);
}

TEST_CASE("rig: free camera accelerates along the view and clamps pitch")
{
    FreeCameraController fc;
    CameraState start;
    start.angles = {0, 90, 0};  // facing +Y
    fc.SetState(start);
    FreeCameraInput in;
    in.forward = 1.0;
    for (int i = 0; i < 120; ++i)
        fc.Update(in, 1.0 / 60.0);
    CHECK(fc.State().position.y > 150.0);
    CHECK_NEAR(fc.State().position.x, 0.0, 1e-6);
    CHECK_NEAR(Length(fc.Velocity()), fc.Settings().speed, fc.Settings().speed * 0.01);

    FreeCameraInput look;
    look.lookPitch = 500.0;
    fc.Update(look, 1.0 / 60.0);
    CHECK(fc.State().angles.pitch <= 89.9 + 1e-12);

    FreeCameraInput strafe;
    strafe.right = 1.0;
    fc.SetState(start);
    for (int i = 0; i < 60; ++i)
        fc.Update(strafe, 1.0 / 60.0);
    CHECK(fc.State().position.x > 50.0);  // facing +Y, right is +X

    FreeCameraInput zoom;
    zoom.fovDelta = -1000.0;
    fc.Update(zoom, 0.016);
    CHECK_NEAR(fc.State().horizontalFov, fc.Settings().minFov, 0);
}

TEST_CASE("rig: player eyes and chase cameras follow the player's view")
{
    PlayerView pv;
    pv.eye = {100, 0, 60};
    pv.angles = {10, 90, 0};
    RigContext ctx;
    ctx.resolvePlayer = [&](const TargetRef& t) -> std::optional<PlayerView> {
        if (t.kind == TargetKind::Player && t.name == "Bob")
            return pv;
        return std::nullopt;
    };

    CameraDef eyes;
    eyes.mode = CameraMode::PlayerEyes;
    eyes.target.kind = TargetKind::Player;
    eyes.target.name = "Bob";
    eyes.horizontalFov = 80;
    auto st = EvaluateCamera(eyes, 0.0, ctx);
    CHECK(st.has_value());
    CHECK_NEAR(st->angles.pitch, 10.0, 1e-9);
    CHECK_NEAR(st->angles.yaw, 90.0, 1e-9);
    CHECK_NEAR(st->angles.roll, 0.0, 1e-9);
    // Just in front of the eyes, looking where the player looks.
    CHECK(Distance(st->position, pv.eye) < 8.0);
    CHECK(Dot(st->position - pv.eye, AnglesToForward(pv.angles)) > 0.0);
    CHECK_NEAR(st->horizontalFov, 80.0, 1e-9);

    // Somebody else (or nobody): nothing, never another player's view.
    eyes.target.name = "Carol";
    CHECK(!EvaluateCamera(eyes, 0.0, ctx));

    // The recording player's eyes are the game's own view.
    pv.exact = true;
    CameraState game;
    game.position = {1, 2, 3};
    game.horizontalFov = 65;
    ctx.gameView = game;
    eyes.target.name = "Bob";
    st = EvaluateCamera(eyes, 0.0, ctx);
    CHECK(st.has_value());
    CHECK_NEAR(st->position.x, 1.0, 1e-9);
    CHECK_NEAR(st->horizontalFov, 65.0, 1e-9);
    pv.exact = false;

    // Chase: behind the player (yaw 90 means facing +y, so behind is -y),
    // above by the height, shifted to the right shoulder (+x when facing +y).
    CameraDef chase;
    chase.mode = CameraMode::Chase;
    chase.target.kind = TargetKind::Player;
    chase.target.name = "Bob";
    chase.orbitDistance = 100;
    chase.orbitHeight = 10;
    chase.chaseShoulder = 20;
    st = EvaluateCamera(chase, 0.0, ctx);
    CHECK(st.has_value());
    CHECK_NEAR(st->position.x, 120.0, 1e-6);
    CHECK_NEAR(st->position.y, -100.0, 1e-6);
    CHECK_NEAR(st->position.z, 70.0, 1e-6);
    // Looking forward with the player (towards +y).
    CHECK(AnglesToForward(st->angles).y > 0.9);
    // In front of the player instead (start angle 180).
    chase.orbitStartAngle = 180;
    chase.chaseShoulder = 0;
    st = EvaluateCamera(chase, 0.0, ctx);
    CHECK(st.has_value());
    CHECK_NEAR(st->position.y, 100.0, 1e-6);
}

TEST_CASE("rig: player modes and the player name survive saving")
{
    CHECK(CameraModeFromString("playerEyes") == CameraMode::PlayerEyes);
    CHECK(CameraModeFromString("chase") == CameraMode::Chase);
    CHECK(ToString(CameraMode::Chase) == "chase");
}
