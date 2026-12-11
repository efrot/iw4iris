// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "iris/rig.hpp"

#include <algorithm>
#include <cmath>

namespace iris
{
    namespace
    {
        double FovOf(const CameraDef& camera)
        {
            return camera.useLensFov ? camera.lens.HorizontalFov() : camera.horizontalFov;
        }

        CameraState FromTransform(const Vec3& position, const EulerAngles& angles, double fov, const CameraDef& camera)
        {
            CameraState s;
            s.position = position;
            s.angles = angles;
            s.orientation = AnglesToQuat(angles);
            s.horizontalFov = Clamp(fov, 1.0, 179.0);
            s.focusDistance = camera.lens.focusDistance;
            s.fNumber = camera.lens.fNumber;
            return s;
        }

        std::uint32_t Hash(std::uint32_t x)
        {
            x ^= x >> 16;
            x *= 0x7feb352dU;
            x ^= x >> 15;
            x *= 0x846ca68bU;
            x ^= x >> 16;
            return x;
        }
    }  // namespace

    double ShakeNoise(double t, std::uint32_t seed, int channel)
    {
        // Three octaves with irrational frequency ratios: smooth, non-repeating
        // in practice, cheap, and exactly reproducible.
        static constexpr double ratios[3] = {1.0, 2.1180339887, 4.3608058};
        static constexpr double weights[3] = {0.6, 0.3, 0.1};
        double v = 0.0;
        for (int o = 0; o < 3; ++o)
        {
            const std::uint32_t h = Hash(seed * 7919u + static_cast<std::uint32_t>(channel) * 104729u +
                                         static_cast<std::uint32_t>(o) * 1299709u);
            const double phase = (h & 0xFFFFFF) / static_cast<double>(0x1000000) * 2.0 * kPi;
            v += weights[o] * std::sin(2.0 * kPi * ratios[o] * t + phase);
        }
        return Clamp(v, -1.0, 1.0);
    }

    CameraState ApplyShake(const CameraState& state, const ShakeSettings& shake, double t)
    {
        static const std::vector<Marker> noMarkers;
        return ApplyShake(state, shake, t, shake.intensity, noMarkers);
    }

    CameraState ApplyShake(const CameraState& state, const ShakeSettings& shake, double t, double intensity,
                           const std::vector<Marker>& markers)
    {
        if (!shake.enabled)
            return state;
        intensity = Clamp(intensity, 0.0, 3.0);
        Vec3 offset;
        Vec3 rotation;  // pitch, yaw, roll
        const double ft = t * std::max(shake.frequency, 0.0);
        offset += Vec3{ShakeNoise(ft, shake.seed, 0), ShakeNoise(ft, shake.seed, 1), ShakeNoise(ft, shake.seed, 2)} *
                  shake.amplitudePosition;
        rotation += Vec3{ShakeNoise(ft, shake.seed, 3), ShakeNoise(ft, shake.seed, 4), ShakeNoise(ft, shake.seed, 5)} *
                    shake.amplitudeRotation;

        // Hits: each marker of a chosen kind starts a fast shake that dies out
        // exponentially; its noise channels depend on the marker's index so
        // two hits do not shake the same way.
        if ((shake.hitPosition > 0.0 || shake.hitRotation > 0.0) && !shake.hitMarkerKinds.empty())
        {
            const double decay = std::max(shake.hitDecay, 0.01);
            const double fh = std::max(shake.hitFrequency, 0.0);
            for (std::size_t i = 0; i < markers.size(); ++i)
            {
                const auto& m = markers[i];
                const double age = t - m.time;
                if (age < 0.0 || age > decay * 8.0)
                    continue;
                if (std::find(shake.hitMarkerKinds.begin(), shake.hitMarkerKinds.end(), m.kind) == shake.hitMarkerKinds.end())
                    continue;
                // Rises over the first 15 ms so the cut into the hit is not a jump.
                const double envelope = std::exp(-age / decay) * std::min(1.0, age / 0.015);
                const std::uint32_t seed = shake.seed * 31u + static_cast<std::uint32_t>(i) * 977u + 17u;
                const double ht = age * fh;
                offset += Vec3{ShakeNoise(ht, seed, 0), ShakeNoise(ht, seed, 1), ShakeNoise(ht, seed, 2)} *
                          (shake.hitPosition * envelope);
                rotation += Vec3{ShakeNoise(ht, seed, 3), ShakeNoise(ht, seed, 4), ShakeNoise(ht, seed, 5)} *
                            (shake.hitRotation * envelope);
            }
        }

        CameraState s = state;
        s.position += Vec3{offset.x * shake.positionAxes.x, offset.y * shake.positionAxes.y,
                           offset.z * shake.positionAxes.z} *
                      intensity;
        s.angles.pitch += rotation.x * shake.rotationAxes.x * intensity;
        s.angles.yaw += rotation.y * shake.rotationAxes.y * intensity;
        s.angles.roll += rotation.z * shake.rotationAxes.z * intensity;
        s.orientation = AnglesToQuat(s.angles);
        return s;
    }

    std::string ShakeIntensityProperty(std::string_view cameraId)
    {
        return "camera." + std::string(cameraId) + ".shake";
    }

    namespace
    {
        ShakeSettings MakeShake(double position, double rotation, double frequency, Vec3 positionAxes, Vec3 rotationAxes)
        {
            ShakeSettings s;
            s.enabled = true;
            s.amplitudePosition = position;
            s.amplitudeRotation = rotation;
            s.frequency = frequency;
            s.positionAxes = positionAxes;
            s.rotationAxes = rotationAxes;
            return s;
        }

        ShakeSettings MakeHit()
        {
            ShakeSettings s = MakeShake(0.0, 0.0, 1.4, {1, 1, 1}, {1, 1, 0.5});
            s.hitPosition = 6.0;
            s.hitRotation = 2.5;
            s.hitDecay = 0.45;
            s.hitFrequency = 10.0;
            return s;
        }

        const std::vector<ShakePreset>& Presets()
        {
            static const std::vector<ShakePreset> presets = {
                {"handheld", "Handheld", "A camera held by hand: slow, small drift on every axis.",
                 MakeShake(0.6, 0.35, 1.4, {1, 1, 1}, {1, 1, 0.5})},
                {"walk", "Walk", "Walking with the camera: an up-and-down step rhythm.",
                 MakeShake(0.8, 0.4, 1.9, {0.5, 0.5, 1}, {1, 0.6, 0.6})},
                {"run", "Run", "Running: stronger, faster steps.", MakeShake(2.0, 1.0, 2.8, {0.6, 0.6, 1}, {1, 0.8, 0.8})},
                {"breathe", "Breathe", "A camera on a tripod held by someone breathing: barely moves.",
                 MakeShake(0.25, 0.12, 0.3, {0.3, 0.3, 1}, {1, 0.4, 0.2})},
                {"vehicle", "Vehicle", "Mounted on a vehicle: a fine, fast rumble.",
                 MakeShake(0.5, 0.25, 7.0, {0.4, 0.4, 1}, {0.8, 0.4, 1})},
                {"earthquake", "Earthquake", "The ground shakes: large, fast movement.",
                 MakeShake(3.0, 0.8, 5.0, {1, 1, 0.6}, {0.8, 0.5, 1})},
                {"drone", "Drone", "A hovering drone: slow drift and a little roll.",
                 MakeShake(1.5, 0.3, 0.45, {1, 1, 0.5}, {0.3, 0.5, 1})},
                {"hit", "Explosion hit", "Still, but every kill marker (or the kinds you choose) jolts the camera.",
                 MakeHit()},
            };
            return presets;
        }
    }  // namespace

    std::span<const ShakePreset> ShakePresets() { return Presets(); }

    const ShakePreset* FindShakePreset(std::string_view id)
    {
        for (const auto& p : Presets())
            if (p.id == id)
                return &p;
        return nullptr;
    }

    void ApplyShakePreset(ShakeSettings& shake, const ShakePreset& preset)
    {
        const auto seed = shake.seed;
        const auto intensity = shake.intensity;
        const auto kinds = shake.hitMarkerKinds;
        shake = preset.settings;
        shake.seed = seed;
        shake.intensity = intensity;
        shake.hitMarkerKinds = kinds;
        shake.enabled = true;
        shake.preset = std::string(preset.id);
    }

    std::optional<CameraState> EvaluateCamera(const CameraDef& camera, double t, const RigContext& context)
    {
        std::optional<CameraState> out;
        auto target = [&]() -> std::optional<Vec3> {
            if (camera.target.kind == TargetKind::None)
                return std::nullopt;
            if (camera.target.kind == TargetKind::Point)
                return camera.target.point + camera.target.offset;
            if (context.resolveTarget)
                return context.resolveTarget(camera.target);
            return std::nullopt;
        };

        switch (camera.mode)
        {
            case CameraMode::FirstPerson:
            case CameraMode::ThirdPerson:
                out = context.gameView;
                break;
            case CameraMode::Free:
                out = FromTransform(camera.position, camera.angles, FovOf(camera), camera);
                break;
            case CameraMode::Static:
            {
                EulerAngles angles = camera.angles;
                if (const auto tp = target())
                    angles = LookAt(camera.position, *tp, camera.angles.roll);
                out = FromTransform(camera.position, angles, FovOf(camera), camera);
                break;
            }
            case CameraMode::Dolly:
            {
                out = camera.path.Evaluate(t);
                if (out && camera.useLensFov)
                    out->horizontalFov = camera.lens.HorizontalFov();
                break;
            }
            case CameraMode::Orbit:
            {
                const auto tp = target();
                if (!tp)
                    break;
                const double a = (camera.orbitStartAngle + camera.orbitSpeed * t) * kDegToRad;
                const Vec3 pos = *tp + Vec3{std::cos(a) * camera.orbitDistance, std::sin(a) * camera.orbitDistance,
                                            camera.orbitHeight};
                out = FromTransform(pos, LookAt(pos, *tp, camera.angles.roll), FovOf(camera), camera);
                break;
            }
            case CameraMode::PlayerEyes:
            {
                // The recording player's eyes are the game's own view (exact,
                // with its recorded field of view); any other player's are
                // reconstructed from their entity: origin, stance, view angles.
                const auto pv = context.resolvePlayer ? context.resolvePlayer(camera.target) : std::nullopt;
                if (!pv)
                    break;
                if (pv->exact && context.gameView)
                    out = context.gameView;
                else
                {
                    // A few units in front of the eyes, out of the player's
                    // own head model (the engine still draws it).
                    const EulerAngles view{pv->angles.pitch, pv->angles.yaw, 0.0};
                    out = FromTransform(pv->eye + AnglesToForward(view) * 6.0, view, FovOf(camera), camera);
                }
                break;
            }
            case CameraMode::Chase:
            {
                // Behind the player (orbitStartAngle turns around them),
                // turning with their yaw; looks just ahead of their eyes.
                const auto pv = context.resolvePlayer ? context.resolvePlayer(camera.target) : std::nullopt;
                if (!pv)
                    break;
                const double yaw = (pv->angles.yaw + camera.orbitStartAngle) * kDegToRad;
                const Vec3 forward{std::cos(yaw), std::sin(yaw), 0.0};
                const Vec3 right{std::sin(yaw), -std::cos(yaw), 0.0};
                const Vec3 pos = pv->eye - forward * camera.orbitDistance + right * camera.chaseShoulder +
                                 Vec3{0.0, 0.0, camera.orbitHeight};
                const double facing = pv->angles.yaw * kDegToRad;
                const Vec3 look = pv->eye + Vec3{std::cos(facing), std::sin(facing), 0.0} * 48.0;
                out = FromTransform(pos, LookAt(pos, look, camera.angles.roll), FovOf(camera), camera);
                break;
            }
            case CameraMode::Follow:
            {
                const auto tp = target();
                if (!tp)
                    break;
                const double a = camera.orbitStartAngle * kDegToRad;
                const Vec3 pos = *tp + Vec3{std::cos(a) * camera.orbitDistance, std::sin(a) * camera.orbitDistance,
                                            camera.orbitHeight};
                out = FromTransform(pos, LookAt(pos, *tp, camera.angles.roll), FovOf(camera), camera);
                break;
            }
        }
        if (out && camera.shake.enabled && camera.mode != CameraMode::FirstPerson && camera.mode != CameraMode::ThirdPerson)
            out = context.project
                      ? ApplyShake(*out, camera.shake, t,
                                   context.project->PropertyValue(ShakeIntensityProperty(camera.id), t, camera.shake.intensity),
                                   context.project->markers)
                      : ApplyShake(*out, camera.shake, t);
        return out;
    }

    // ------------------------------------------------------------ free camera

    void FreeCameraController::SetState(const CameraState& state)
    {
        state_ = state;
        state_.orientation = AnglesToQuat(state_.angles);
        velocity_ = {};
        smoothedLook_ = {};
    }

    void FreeCameraController::Update(const FreeCameraInput& in, double dt)
    {
        dt = Clamp(dt, 0.0, 0.25);
        const auto& s = settings_;

        // Look, with optional exponential smoothing of the per-frame deltas.
        const double smoothing = Clamp(s.lookSmoothing, 0.0, 0.95);
        const double keep = dt > 0.0 ? std::pow(smoothing, dt * 60.0) : 1.0;
        smoothedLook_.x = smoothedLook_.x * keep + in.lookPitch * (1.0 - keep);
        smoothedLook_.y = smoothedLook_.y * keep + in.lookYaw * (1.0 - keep);
        const double pitchDelta = smoothing > 0.0 ? smoothedLook_.x : in.lookPitch;
        const double yawDelta = smoothing > 0.0 ? smoothedLook_.y : in.lookYaw;

        state_.angles.pitch = Clamp(state_.angles.pitch + pitchDelta, -89.9, 89.9);
        state_.angles.yaw = WrapDegrees(state_.angles.yaw + yawDelta);
        state_.angles.roll = WrapDegrees(state_.angles.roll + in.roll * s.rollSpeed * dt);
        state_.horizontalFov = Clamp(state_.horizontalFov + in.fovDelta, s.minFov, s.maxFov);

        // Move, accelerating towards the wanted velocity.
        double speed = s.speed;
        if (in.fast)
            speed *= s.fastMultiplier;
        if (in.slow)
            speed *= s.slowMultiplier;
        const Mat3 axis = AnglesToAxis(state_.angles);
        Vec3 forward = axis.col[0];
        if (!s.flyInViewDirection)
            forward = Normalize(Vec3{forward.x, forward.y, 0.0});
        const Vec3 left = Normalize(Vec3{axis.col[1].x, axis.col[1].y, s.flyInViewDirection ? axis.col[1].z : 0.0});
        Vec3 wish = forward * Clamp(in.forward, -1.0, 1.0) - left * Clamp(in.right, -1.0, 1.0) +
                    Vec3{0, 0, 1} * Clamp(in.up, -1.0, 1.0);
        if (Length(wish) > 1.0)
            wish = Normalize(wish);
        const Vec3 target = wish * speed;
        const double blend = 1.0 - std::exp(-std::max(s.acceleration, 0.1) * dt);
        velocity_ = Lerp(velocity_, target, blend);
        state_.position += velocity_ * dt;
        state_.orientation = AnglesToQuat(state_.angles);
    }
}  // namespace iris
