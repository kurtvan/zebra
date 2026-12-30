#pragma once

// The prototype's made-up graph: a landscape scene with a group in it, and a group in that. Pure.

#include "graphview/Graph.hpp"

namespace gv::prototype {

/// Places in Graph::settings. The landscape reads the first ones. Groups have sliders of their own,
/// which they pass on inside.
enum SettingPlace
{
    kSpeed,
    kHeight,
    kHaze,
    kNoiseScale,
    kOctaves,
    kContrast,
    kSunTurn,
    kSunTilt,
    kCameraHeight,
    kLfoRate,
    kBandLevel,
    kGroupSpeed,
    kGroupHeight,
    kGroupHaze,
    kGroupTilt,
    kSettingCount
};

auto MakeLandscapeGraph() -> graphview::Graph;

/// Adds `count` plain wired nodes under the scene's own, to measure a big graph.
void AddExtraNodes(graphview::Graph& graph, int count);

} // namespace gv::prototype
