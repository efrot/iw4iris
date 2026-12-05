// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
//
// Where an object lands when it is placed by aiming: characters, props and
// track points stand on the surface under the cursor, never in the air.
//
//   floor or slope under the ray       -> the point hit
//   wall or ceiling hit                -> the floor just in front of it
//   nothing hit (the sky)              -> the ground below a point along the ray
//
// The world is given as a trace function (the game's collision trace), so
// the rules are tested with synthetic geometry.
#pragma once

#include <functional>
#include <optional>

#include "iris/math.hpp"
#include "iris/projection.hpp"

namespace iris
{
    struct WorldHit
    {
        Vec3 position;
        Vec3 normal;  // unit
    };
    // A world trace from `from` to `to`: the first surface hit, if any.
    using WorldTrace = std::function<std::optional<WorldHit>(const Vec3& from, const Vec3& to)>;

    struct PlacementRules
    {
        double reach = 32768.0;         // how far the aiming ray looks
        double floorNormalZ = 0.6;      // surfaces at most ~53 degrees steep count as floor
        double wallClearance = 16.0;    // in front of a wall hit, the floor is searched this far out
        double skyDistance = 1500.0;    // aiming at the sky: the point this far along the ray
        double dropDepth = 16384.0;     // how far down the ground is searched
        double aboveStart = 72.0;       // ground below a point: searched from this high above it
    };

    // The surface under a point: the first floor below (point + aboveStart).
    std::optional<Vec3> GroundBelow(const Vec3& point, const WorldTrace& trace, const PlacementRules& rules = {});

    // Where an object aimed at along `ray` stands (see above); nothing when no
    // ground can be found at all.
    std::optional<Vec3> PlaceOnGround(const Ray& ray, const WorldTrace& trace, const PlacementRules& rules = {});
}  // namespace iris
