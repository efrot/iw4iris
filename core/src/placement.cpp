// IW4Iris — Cinematic Studio for IW4x
// Copyright (C) 2026 IW4Iris contributors. Licensed under GPL-3.0-or-later.
#include "iris/placement.hpp"

namespace iris
{
    std::optional<Vec3> GroundBelow(const Vec3& point, const WorldTrace& trace, const PlacementRules& rules)
    {
        Vec3 from = point + Vec3{0, 0, rules.aboveStart};
        const Vec3 to = point - Vec3{0, 0, rules.dropDepth};
        // Skip anything that is not floor (an overhang's edge, a steep slope):
        // a few steps down through it.
        for (int i = 0; i < 4; ++i)
        {
            const auto hit = trace(from, to);
            if (!hit)
                return std::nullopt;
            if (hit->normal.z >= rules.floorNormalZ)
                return hit->position;
            from = hit->position - Vec3{0, 0, 1.0};
            if (from.z <= to.z)
                return std::nullopt;
        }
        return std::nullopt;
    }

    std::optional<Vec3> PlaceOnGround(const Ray& ray, const WorldTrace& trace, const PlacementRules& rules)
    {
        const Vec3 dir = Normalize(ray.direction);
        const auto hit = trace(ray.origin, ray.origin + dir * rules.reach);
        if (!hit)
            return GroundBelow(ray.origin + dir * rules.skyDistance, trace, rules);
        if (hit->normal.z >= rules.floorNormalZ)
            return hit->position;
        // A wall or a ceiling: the floor in front of it (out along the
        // surface's normal, flattened to horizontal).
        Vec3 out{hit->normal.x, hit->normal.y, 0.0};
        if (Length(out) < 1e-6)
            out = Vec3{-dir.x, -dir.y, 0.0};  // a ceiling: back towards the camera
        if (Length(out) < 1e-6)
            out = Vec3{1, 0, 0};
        const Vec3 start = hit->position + Normalize(out) * rules.wallClearance;
        // From just below the hit point: a ceiling's floor is below it, not
        // above.
        PlacementRules below = rules;
        below.aboveStart = 0.0;
        if (const auto ground = GroundBelow(start - Vec3{0, 0, 1.0}, trace, below))
            return ground;
        return std::nullopt;
    }
}  // namespace iris
