// How a Number wire moves a param (model::Modulate): evenly along its slider's track, so a logarithmic slider
// (Contrast, the LFO's cycle, the Envelope's times) swings by ratio, the way it's drawn.

#include "nodes/NodeTestKit.hpp"

#include <catch2/catch_approx.hpp>

#include <cmath>

using namespace gv;
using Catch::Approx;
using model::NodeType;

namespace {

/// A node of `type` with `set` applied and its param `name`'s depth at `depth`.
struct Wired
{
    Wired(NodeType type, const char* name, float depth, const std::function<void(model::Node&)>& set)
    {
        id = scene.Add(type, set);
        param = model::ParamIndex(Node(), name);
        REQUIRE(param >= 0);
        Node().depths[name] = depth;
    }
    auto Node() -> model::Node& { return scene.Node(id); }
    auto Def() -> const model::ParamDef& { return model::ParamsFor(Node())[static_cast<size_t>(param)]; }
    auto At(float signal) -> float { return model::Modulate(Node(), param, signal); }
    test::NodeScene scene;
    std::string id;
    int param{-1};
};

auto Contrast(float value, float depth) -> Wired
{
    return Wired(NodeType::Contrast, "contrast", depth, [value](model::Node& n) { model::ParamsOf<model::ContrastParams>(n).contrast = value; });
}

} // namespace

TEST_CASE("modulation: Contrast at 1.00 swings by equal ratios either side", "[modulation]")
{
    // The track runs 0.01..100 by ratio while it shows two decimals, so 1.00 is its middle and a quarter of
    // the track is ten times.
    auto full = Contrast(1.0f, 1.0f);
    CHECK(model::SliderFloor(full.Def(), 1.0f) == Approx(0.01));
    CHECK(model::SliderPosition(full.Def(), 1.0f, 1.0f) == Approx(0.5f));
    CHECK(full.At(0.5f) == 1.0f);
    CHECK(full.At(0.75f) == Approx(10.0f));
    CHECK(full.At(0.25f) == Approx(0.1f));
    CHECK(full.At(1.0f) == 100.0f);
    CHECK(full.At(0.0f) == 0.0f); // only the track's bottom is 0

    // A depth of log10(2) / 4 of the track is twice and half at a full signal.
    auto twice = Contrast(1.0f, 2.0f * std::log10(2.0f) / 4.0f);
    CHECK(twice.At(1.0f) == Approx(2.0f));
    CHECK(twice.At(0.0f) == Approx(0.5f));
    CHECK(twice.At(0.75f) * twice.At(0.25f) == Approx(1.0f));
}

TEST_CASE("modulation: Contrast never reaches 0 short of the track's bottom", "[modulation]")
{
    // The report: LFO -> Sum -> Divide by 2 -> Contrast. A signal a little under the middle used to take it
    // straight to 0 (flat grey).
    auto m = Contrast(1.0f, 1.0f);
    for (float signal = 0.01f; signal < 0.5f; signal += 0.01f)
    {
        INFO("signal " << signal);
        CHECK(m.At(signal) > 0.0f);
        CHECK(m.At(signal) < 1.0f);
    }
    CHECK(m.At(0.4f) == Approx(std::pow(10.0f, -0.4f))); // a tenth of the track down: 0.40, not 0
}

TEST_CASE("modulation: position and value round trip", "[modulation]")
{
    auto contrast = Contrast(1.0f, 1.0f);
    for (const float value : {0.02f, 0.5f, 1.0f, 3.3f, 9.5f, 25.0f, 99.0f})
    {
        INFO("contrast " << value);
        const auto& def = contrast.Def();
        CHECK(model::ValueAtPosition(def, model::SliderPosition(def, value, value), value) == Approx(value).epsilon(1e-5));
    }
    Wired attack(NodeType::Envelope, "attack", 1.0f, [](model::Node&) {});
    for (const float value : {0.001f, 0.004f, 0.1f, 0.7f})
    {
        INFO("attack " << value);
        const auto& def = attack.Def();
        CHECK(model::ValueAtPosition(def, model::SliderPosition(def, value, value), value) == Approx(value).epsilon(1e-5));
    }
    // The ends are exact.
    CHECK(model::ValueAtPosition(contrast.Def(), 0.0f, 1.0f) == 0.0f);
    CHECK(model::ValueAtPosition(contrast.Def(), 1.0f, 1.0f) == 100.0f);
}

TEST_CASE("modulation: the track's floor is ImGui's, from the low end and the format", "[modulation]")
{
    auto contrast = Contrast(1.0f, 1.0f);
    CHECK(model::SliderFloor(contrast.Def(), 5.0f) == Approx(0.01)); // "%.2f"
    CHECK(model::SliderFloor(contrast.Def(), 20.0f) == Approx(1.0));  // "%.0f": ImGui's track starts at 1 here
    Wired attack(NodeType::Envelope, "attack", 1.0f, [](model::Node&) {});
    CHECK(model::SliderFloor(attack.Def(), 0.01f) == Approx(0.001)); // its low, under the old fixed 0.01
    Wired lfo(NodeType::Lfo, "periodSeconds", 1.0f, [](model::Node&) {});
    CHECK(model::SliderFloor(lfo.Def(), 1.0f) == Approx(0.1)); // its low

    // A signal at the middle leaves a value below the floor alone.
    auto tiny = Contrast(0.005f, 1.0f);
    CHECK(tiny.At(0.5f) == 0.005f);
}

TEST_CASE("modulation: the LFO's cycle swings evenly by ratio", "[modulation]")
{
    Wired m(NodeType::Lfo, "periodSeconds", 0.5f, [](model::Node& n) { model::ParamsOf<model::LfoParams>(n).periodSeconds = 4.0; });
    const float up = m.At(1.0f);
    const float down = m.At(0.0f);
    CHECK(up > 4.0f);
    CHECK(down < 4.0f);
    CHECK(up / 4.0f == Approx(4.0f / down));
    // A quarter of the track from 0.1 to 60 s.
    CHECK(up / 4.0f == Approx(std::pow(600.0f, 0.25f)));
}

TEST_CASE("modulation: linear sliders move by the range, as before", "[modulation]")
{
    Wired m(NodeType::Opacity, "opacity", 0.5f, [](model::Node& n) { model::ParamsOf<model::OpacityParams>(n).opacity = 0.4f; });
    CHECK(m.At(1.0f) == Approx(0.65f));
    CHECK(m.At(0.0f) == Approx(0.15f));
    CHECK(m.At(0.5f) == 0.4f);
    m.Node().depths["opacity"] = 1.0f;
    CHECK(m.At(1.0f) == Approx(0.9f));
    CHECK(m.At(0.0f) == 0.0f); // clamped
    CHECK(model::SliderPosition(m.Def(), 0.4f, 0.4f) == Approx(0.4f));
    CHECK(model::ValueAtPosition(m.Def(), 0.4f, 0.4f) == Approx(0.4f));
}
