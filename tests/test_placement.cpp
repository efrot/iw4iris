#include <algorithm>
#include <cmath>
#include <vector>

#include "iris/placement.hpp"
#include "test.hpp"

using namespace iris;

namespace
{
    struct Box
    {
        Vec3 min, max;
    };

    // A world of an endless floor at z = 0 plus solid boxes; the trace
    // returns the nearest surface along the segment.
    WorldTrace World(std::vector<Box> boxes)
    {
        return [boxes](const Vec3& from, const Vec3& to) -> std::optional<WorldHit> {
            const Vec3 d = to - from;
            double best = 2.0;
            Vec3 normal;
            // Floor.
            if (from.z >= 0 && to.z < 0)
            {
                const double t = from.z / (from.z - to.z);
                if (t < best)
                {
                    best = t;
                    normal = {0, 0, 1};
                }
            }
            // Boxes (slab method; the face entered gives the normal).
            for (const auto& b : boxes)
            {
                double tmin = 0.0, tmax = 1.0;
                Vec3 n;
                bool ok = true;
                const double o[3] = {from.x, from.y, from.z}, dd[3] = {d.x, d.y, d.z};
                const double lo[3] = {b.min.x, b.min.y, b.min.z}, hi[3] = {b.max.x, b.max.y, b.max.z};
                for (int a = 0; a < 3 && ok; ++a)
                {
                    if (std::abs(dd[a]) < 1e-12)
                    {
                        if (o[a] < lo[a] || o[a] > hi[a])
                            ok = false;
                        continue;
                    }
                    double t1 = (lo[a] - o[a]) / dd[a], t2 = (hi[a] - o[a]) / dd[a];
                    double sign = -1.0;  // entering through the low face: normal points to -axis
                    if (t1 > t2)
                    {
                        std::swap(t1, t2);
                        sign = 1.0;
                    }
                    if (t1 > tmin)
                    {
                        tmin = t1;
                        n = Vec3{a == 0 ? sign : 0.0, a == 1 ? sign : 0.0, a == 2 ? sign : 0.0};
                    }
                    tmax = std::min(tmax, t2);
                    if (tmin > tmax)
                        ok = false;
                }
                if (ok && tmin > 0.0 && tmin < best)
                {
                    best = tmin;
                    normal = n;
                }
            }
            if (best > 1.0)
                return std::nullopt;
            return WorldHit{from + d * best, normal};
        };
    }

    Ray Aim(Vec3 from, Vec3 towards) { return {from, Normalize(towards - from)}; }
}  // namespace

TEST_CASE("placement: aiming at the floor, a wall, a roof, a ceiling and the sky")
{
    // A building, and an overhang (a slab from z = 200 to 220) to stand under.
    const auto world = World({{{500, -200, 0}, {700, 200, 300}}, {{-1000, -300, 200}, {-500, 300, 220}}});
    const Vec3 eye{0, 0, 64};

    // The floor: exactly where the ray meets it.
    const auto floor = PlaceOnGround(Aim(eye, {300, 50, 0}), world);
    CHECK(floor.has_value());
    CHECK_VEC_NEAR(*floor, Vec3(300, 50, 0), 1e-9);

    // The building's wall: on the floor right in front of it, not on the wall.
    const auto wall = PlaceOnGround(Aim(eye, {500, 20, 150}), world);
    CHECK(wall.has_value());
    CHECK_NEAR(wall->z, 0.0, 1e-9);
    CHECK_NEAR(wall->x, 500.0 - 16.0, 1e-9);
    CHECK_NEAR(wall->y, 20.0 * 500.0 / 500.0, 1e-6);

    // The roof, seen from above: on the roof.
    const auto roof = PlaceOnGround(Aim({600, 0, 900}, {620, 10, 0}), world);
    CHECK(roof.has_value());
    CHECK_NEAR(roof->z, 300.0, 1e-9);

    // The underside of the overhang: on the floor below it, not on top.
    const auto under = PlaceOnGround(Aim({-700, 0, 64}, {-700, 0, 500}), world);
    CHECK(under.has_value());
    CHECK_NEAR(under->z, 0.0, 1e-9);
    CHECK(under->x > -1000 && under->x < -500);

    // The sky: on the ground below a point along the ray.
    const auto sky = PlaceOnGround(Aim(eye, {0, -100, 2000}), world);
    CHECK(sky.has_value());
    CHECK_NEAR(sky->z, 0.0, 1e-9);
    // Level with the horizon (never reaches the floor): the ground ahead.
    const auto level = PlaceOnGround(Aim(eye, {-100, 0, 64}), world);
    CHECK(level.has_value());
    CHECK_NEAR(level->z, 0.0, 1e-9);
    CHECK_NEAR(level->x, -1500.0, 1e-6);

    // Ground below a point: the roof under a point above the building, the
    // floor beside it.
    CHECK_NEAR(GroundBelow({600, 0, 350}, world)->z, 300.0, 1e-9);
    CHECK_NEAR(GroundBelow({400, 0, 350}, world)->z, 0.0, 1e-9);
    // Dragging an actor from the floor towards the building: it does not jump
    // onto the roof (the search starts 72 above the actor, below the roof).
    CHECK_NEAR(GroundBelow({450, 0, 0}, world)->z, 0.0, 1e-9);

    // Nothing at all (no floor in this world): nothing.
    const WorldTrace empty = [](const Vec3&, const Vec3&) { return std::optional<WorldHit>(); };
    CHECK(!PlaceOnGround(Aim(eye, {300, 0, 0}), empty));
}
