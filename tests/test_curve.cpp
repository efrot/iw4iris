#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>
#include <vector>

#include "iris/camera.hpp"
#include "iris/curve.hpp"
#include "iris/math.hpp"
#include "test.hpp"

using namespace iris;

namespace
{
    ScalarKey K(double t, double v, Interpolation i = Interpolation::Smooth)
    {
        ScalarKey k;
        k.time = t;
        k.value = v;
        k.interpolation = i;
        return k;
    }
}  // namespace

TEST_CASE("curve: empty and single-key curves")
{
    ScalarCurve c(3.5);
    CHECK_NEAR(c.Evaluate(-10), 3.5, 0);
    c.AddKey(K(1.0, 7.0));
    CHECK_NEAR(c.Evaluate(0.0), 7.0, 0);
    CHECK_NEAR(c.Evaluate(5.0), 7.0, 0);
}

TEST_CASE("curve: keys stay sorted and same-time keys replace")
{
    ScalarCurve c;
    c.AddKey(K(2, 2));
    c.AddKey(K(0, 0));
    c.AddKey(K(1, 1));
    c.AddKey(K(1, 5));
    CHECK(c.Size() == 3);
    CHECK_NEAR(c.Keys()[1].value, 5, 0);
    const auto idx = c.MoveKey(0, 3.0);
    CHECK(idx == 2);
    CHECK_NEAR(c.Keys().front().time, 1.0, 0);
}

TEST_CASE("curve: linear, hold and end behaviour")
{
    ScalarCurve c;
    c.AddKey(K(0, 0, Interpolation::Linear));
    c.AddKey(K(2, 10, Interpolation::Hold));
    c.AddKey(K(4, 20));
    CHECK_NEAR(c.Evaluate(1.0), 5.0, 1e-12);
    CHECK_NEAR(c.Evaluate(2.0), 10.0, 1e-12);
    CHECK_NEAR(c.Evaluate(3.999), 10.0, 1e-12);
    CHECK_NEAR(c.Evaluate(4.0), 20.0, 1e-12);
    CHECK_NEAR(c.Evaluate(100.0), 20.0, 1e-12);
    CHECK_NEAR(c.Evaluate(-1.0), 0.0, 1e-12);
}

TEST_CASE("curve: smooth passes through keys and is C1 at inner keys")
{
    ScalarCurve c;
    c.AddKey(K(0, 0));
    c.AddKey(K(1, 3));
    c.AddKey(K(3, 4));
    c.AddKey(K(4, 10));
    for (const auto& k : c.Keys())
        CHECK_NEAR(c.Evaluate(k.time), k.value, 1e-12);
    for (double t : {1.0, 3.0})
    {
        const double h = 1e-6;
        const double left = (c.Evaluate(t) - c.Evaluate(t - h)) / h;
        const double right = (c.Evaluate(t + h) - c.Evaluate(t)) / h;
        CHECK_NEAR(left, right, 1e-3);
    }
}

TEST_CASE("curve: smooth does not overshoot at a local extremum")
{
    ScalarCurve c;
    c.AddKey(K(0, 0));
    c.AddKey(K(1, 10));
    c.AddKey(K(2, 0));
    for (double t = 0; t <= 2.0; t += 0.01)
        CHECK(c.Evaluate(t) <= 10.0 + 1e-9);
}

TEST_CASE("curve: bezier with one-third handles equals a straight line")
{
    ScalarCurve c;
    ScalarKey a = K(0, 0, Interpolation::Bezier);
    a.tangentMode = TangentMode::Free;
    a.outHandle = {1.0 / 3.0, 10.0 / 3.0};
    ScalarKey b = K(1, 10, Interpolation::Bezier);
    b.tangentMode = TangentMode::Free;
    b.inHandle = {-1.0 / 3.0, -10.0 / 3.0};
    c.AddKey(a);
    c.AddKey(b);
    for (double t = 0; t <= 1.0; t += 0.05)
        CHECK_NEAR(c.Evaluate(t), 10.0 * t, 1e-9);
}

TEST_CASE("curve: bezier flat handles ease in and out")
{
    ScalarCurve c;
    ScalarKey a = K(0, 0, Interpolation::Bezier);
    a.tangentMode = TangentMode::Free;
    a.outHandle = {0.5, 0.0};
    ScalarKey b = K(1, 1, Interpolation::Bezier);
    b.tangentMode = TangentMode::Free;
    b.inHandle = {-0.5, 0.0};
    c.AddKey(a);
    c.AddKey(b);
    CHECK_NEAR(c.Evaluate(0.5), 0.5, 1e-9);
    CHECK(c.Evaluate(0.1) < 0.1);
    CHECK(c.Evaluate(0.9) > 0.9);
    double previous = -1;
    for (double t = 0; t <= 1.0; t += 0.01)
    {
        const double v = c.Evaluate(t);
        CHECK(v >= previous - 1e-12);
        previous = v;
    }
}

TEST_CASE("curve: ease mapping")
{
    CHECK_NEAR(ApplyEase(0.0, 0.5, 0.5), 0.0, 1e-12);
    CHECK_NEAR(ApplyEase(1.0, 0.5, 0.5), 1.0, 1e-12);
    CHECK_NEAR(ApplyEase(0.3, 0.0, 0.0), 0.3, 1e-12);
    CHECK(ApplyEase(0.1, 0.8, 0.0) < 0.1);
    double previous = 0.0;
    for (double x = 0.0; x <= 1.0; x += 0.01)
    {
        const double y = ApplyEase(x, 0.7, 0.4);
        CHECK(y >= previous - 1e-12);
        previous = y;
    }
}

TEST_CASE("curve: integration")
{
    ScalarCurve constant(2.0);
    CHECK_NEAR(constant.Integrate(0, 3), 6.0, 1e-12);

    ScalarCurve ramp;
    ramp.AddKey(K(0, 0, Interpolation::Linear));
    ramp.AddKey(K(1, 1, Interpolation::Linear));
    CHECK_NEAR(ramp.Integrate(0, 1), 0.5, 1e-9);
    CHECK_NEAR(ramp.Integrate(0, 2), 1.5, 1e-9);  // holds 1 after the last key

    ScalarCurve hold;
    hold.AddKey(K(0, 1, Interpolation::Hold));
    hold.AddKey(K(1, 3, Interpolation::Hold));
    CHECK_NEAR(hold.Integrate(0, 2), 1.0 + 3.0, 1e-9);
    CHECK_NEAR(hold.Integrate(0.5, 0.5), 0.0, 0);
}

TEST_CASE("curve: auto handles follow the neighbours")
{
    ScalarCurve c;
    c.AddKey(K(0, 0));
    c.AddKey(K(1, 1));
    c.AddKey(K(2, 2));
    c.UpdateAutoHandles();
    const auto& mid = c.Keys()[1];
    CHECK_NEAR(mid.outHandle.dv / mid.outHandle.dt, 1.0, 1e-12);
    CHECK_NEAR(mid.inHandle.dv / mid.inHandle.dt, 1.0, 1e-12);
}

TEST_CASE("curve: string conversions round-trip")
{
    for (auto i : {Interpolation::Hold, Interpolation::Linear, Interpolation::Smooth, Interpolation::CatmullRom,
                   Interpolation::Bezier})
        CHECK(InterpolationFromString(ToString(i)) == i);
    for (auto m : {TangentMode::Auto, TangentMode::Aligned, TangentMode::Free, TangentMode::Flat})
        CHECK(TangentModeFromString(ToString(m)) == m);
    CHECK(!InterpolationFromString("nope").has_value());
}

// ------------------------------------------------------------ ease shapes

TEST_CASE("ease shapes: start at 0, end exactly at 1, no jumps")
{
    for (auto shape : {EaseShape::Curve, EaseShape::Overshoot, EaseShape::Bounce, EaseShape::Spring})
        for (double amount : {0.0, 0.25, 0.5, 1.0})
        {
            CHECK_NEAR(EaseShapeTiming(shape, amount, 0.0), 0.0, 1e-12);
            CHECK_NEAR(EaseShapeTiming(shape, amount, 1.0), 1.0, 1e-12);
            CHECK_NEAR(EaseShapeTiming(shape, amount, 1.0 - 1e-9), 1.0, 1e-6);
            CHECK_NEAR(EaseShapeTiming(shape, amount, 1e-9), 0.0, 1e-6);
            double previous = 0.0;
            for (int i = 1; i <= 2000; ++i)
            {
                const double v = EaseShapeTiming(shape, amount, i / 2000.0);
                CHECK(std::abs(v - previous) < 0.05);
                previous = v;
            }
        }
    CHECK(ToString(EaseShape::Bounce) == "bounce");
    for (auto shape : {EaseShape::Curve, EaseShape::Overshoot, EaseShape::Bounce, EaseShape::Spring})
        CHECK(EaseShapeFromString(ToString(shape)) == shape);
    CHECK(!EaseShapeFromString("wobble").has_value());
}

TEST_CASE("ease shapes: overshoot passes the key, bounce stays below it, spring swings around it")
{
    auto extremes = [](EaseShape shape, double amount) {
        double hi = -1e9;
        int crossings = 0;
        bool above = false;
        for (int i = 1; i < 4000; ++i)
        {
            const double v = EaseShapeTiming(shape, amount, i / 4000.0);
            hi = std::max(hi, v);
            if ((v > 1.0) != above)
            {
                above = v > 1.0;
                ++crossings;
            }
        }
        return std::pair{hi, crossings};
    };
    // Overshoot: past the key once; more amount, further; amount 0 is a
    // plain ease-out that never passes it.
    CHECK(extremes(EaseShape::Overshoot, 0.5).first > 1.05);
    CHECK(extremes(EaseShape::Overshoot, 1.0).first > extremes(EaseShape::Overshoot, 0.5).first);
    CHECK(extremes(EaseShape::Overshoot, 0.0).first <= 1.0 + 1e-12);
    CHECK(extremes(EaseShape::Overshoot, 0.5).second == 1);
    // Bounce: never past the key, but it reaches it and leaves it again.
    CHECK(extremes(EaseShape::Bounce, 1.0).first <= 1.0 + 1e-12);
    int touches = 0;
    double low = 1.0;
    for (int i = 1; i < 4000; ++i)
    {
        const double v = EaseShapeTiming(EaseShape::Bounce, 0.5, i / 4000.0);
        if (v > 0.9)
            low = std::min(low, v);
        if (std::abs(v - 1.0) < 1e-3 && EaseShapeTiming(EaseShape::Bounce, 0.5, (i + 40) / 4000.0) < 1.0 - 1e-3)
            ++touches;
    }
    CHECK(touches >= 2);
    CHECK(low < 0.99);
    // Spring: above and below the key more than once.
    CHECK(extremes(EaseShape::Spring, 0.5).first > 1.05);
    CHECK(extremes(EaseShape::Spring, 0.5).second >= 3);
}

TEST_CASE("ease shapes: the curve shape is the classic ease; out still softens a shaped start")
{
    Ease leaving{0.4, 0.6};
    Ease arriving{0.7, 0.1};
    for (int i = 0; i <= 20; ++i)
        CHECK_NEAR(ApplyEase(i / 20.0, leaving, arriving), ApplyEase(i / 20.0, 0.6, 0.7), 0);
    // A shaped segment ignores the next key's ease in, and with `out` it
    // starts slower than without.
    Ease shaped{0.0, 0.0, EaseShape::Overshoot, 0.5};
    CHECK_NEAR(ApplyEase(0.3, shaped, arriving), ApplyEase(0.3, shaped, Ease{}), 0);
    Ease softStart = shaped;
    softStart.out = 0.8;
    CHECK(ApplyEase(0.05, softStart, Ease{}) < ApplyEase(0.05, shaped, Ease{}));
    CHECK(IsDefaultEase(Ease{}));
    CHECK(!IsDefaultEase(shaped));
    CHECK(!IsDefaultEase(Ease{0.2, 0.0}));
}

TEST_CASE("ease shapes: curves and camera paths use them")
{
    ScalarCurve c;
    auto a = K(0.0, 0.0, Interpolation::Linear);
    a.ease = {0.0, 0.0, EaseShape::Overshoot, 1.0};
    c.AddKey(a);
    c.AddKey(K(1.0, 10.0, Interpolation::Linear));
    double hi = 0.0;
    for (int i = 0; i <= 100; ++i)
        hi = std::max(hi, c.Evaluate(i / 100.0));
    CHECK(hi > 10.5);
    CHECK_NEAR(c.Evaluate(1.0), 10.0, 1e-9);
    CHECK_NEAR(c.Evaluate(0.0), 0.0, 1e-9);

    CameraPath path;
    CameraKey k0;
    k0.time = 0.0;
    k0.position = {0, 0, 0};
    k0.interpolation = Interpolation::Linear;
    k0.ease = {0.0, 0.0, EaseShape::Bounce, 0.5};
    CameraKey k1 = k0;
    k1.time = 2.0;
    k1.position = {100, 0, 0};
    k1.ease = {};
    path.AddKey(k0);
    path.AddKey(k1);
    double maxX = 0.0;
    bool cameBack = false;
    bool reached = false;
    for (int i = 0; i <= 400; ++i)
    {
        const double x = path.Evaluate(i * 2.0 / 400.0)->position.x;
        maxX = std::max(maxX, x);
        if (x > 99.9)
            reached = true;
        else if (reached && x < 99.0)
            cameBack = true;
    }
    CHECK(maxX <= 100.0 + 1e-9);
    CHECK(reached);
    CHECK(cameBack);
    CHECK_VEC_NEAR(path.Evaluate(2.0)->position, (Vec3{100, 0, 0}), 1e-9);

    // Reversing keeps the shape on the same segment.
    path.Reverse();
    CHECK(path.Keys()[0].ease.shape == EaseShape::Bounce);
}

TEST_CASE("ease presets: unique ids, findable, linear is no easing")
{
    std::vector<std::string_view> ids;
    for (const auto& p : EasePresets())
    {
        CHECK(!p.name.empty());
        CHECK(!p.description.empty());
        CHECK(FindEasePreset(p.id) == &p);
        CHECK(std::find(ids.begin(), ids.end(), p.id) == ids.end());
        ids.push_back(p.id);
    }
    CHECK(EasePresets().size() >= 8);
    CHECK(IsDefaultEase(FindEasePreset("linear")->ease));
    CHECK(FindEasePreset("bounce")->ease.shape == EaseShape::Bounce);
    CHECK(FindEasePreset("nope") == nullptr);
}
