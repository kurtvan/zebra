#pragma once

// The prototype's made-up graph: a landscape scene with a group in it, and a group in that. Pure.

#include "DemoWiring.hpp"

#include "graphview/Hands.hpp"

namespace gv::prototype {

/// Places in Graph::settings: the order LayOut finds them in, level by level. Groups have sliders
/// of their own, which they pass on inside.
enum SettingPlace
{
    // The scene.
    kBandLevel,
    kNoiseScale,
    kOctaves,
    kGroupSpeed,
    kGroupHeight,
    kGroupHaze,
    kContrast,

    // In Landscape.
    kHeight,
    kGroupTilt,
    kSpeed,
    kCameraHeight,
    kHaze,

    // In Sun.
    kLfoRate,
    kSunTurn,
    kSunTilt,
    kSettingCount
};

/// Node::picture of the nodes that show the landscape. The noises' own aren't made here.
inline constexpr const char* kLandscapePicture = "landscape";

auto MakeLandscapeGraph() -> graphview::Graph;

/// Changes the made-up graph as the hands wish: it's the only truth there is. And says which pins
/// would take the wire they hold.
void CarryOut(graphview::Graph& graph, graphview::Hands& hands);
/// Puts a slider, or its amount, this share of the way along.
void SetShare(graphview::Setting& setting, bool isAmount, float share);

/// Gives the displays a few seconds of made-up sound and LFO, up to the graph's own time.
void RecordDemoSamples(graphview::Graph& graph);

/// Adds `count` plain wired nodes under the scene's own, to measure a big graph.
void AddExtraNodes(graphview::Graph& graph, int count);

} // namespace gv::prototype
