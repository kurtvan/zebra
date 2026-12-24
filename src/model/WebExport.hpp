#pragma once

// Export for web: one scene's graph and its media laid out as a folder the web player (web/) loads.
// PlanSceneExportForWeb works out what goes where (pure); WriteWebExport writes the folder. File >
// Export Scene for Web… (app/AppWebExport.cpp) calls both.

#include "model/Graph.hpp"
#include "model/Performance.hpp"
#include "model/WebExportFolder.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace gv::model {

/// scene.json's "version". Change it only with the web player's reader (web/src/graph.ts).
inline constexpr int kWebExportFormatVersion = 1;

/// scene.json's "tempo": the beat the player makes up before any audio plays, in beats per minute.
/// 0 is silence: an exported scene doesn't pulse to a beat nobody hears until the visitor gives it
/// sound. Presets still move on their own clock.
inline constexpr double kWebExportTempo = 0.0;

/// The node types the web player draws: the one list of them. The player has one file per type in
/// web/src/nodes/, and its docs list the same types by their show-file names (NodeDef::jsonName).
/// A scene that reaches any other node isn't exported.
inline constexpr NodeType kWebPlayerNodeTypes[] = {
    NodeType::Viewport,  NodeType::MilkdropPreset, NodeType::Image,     NodeType::VideoSource,
    NodeType::Contrast,  NodeType::Saturation,     NodeType::Opacity,   NodeType::LumaGate,
    NodeType::Lfo,       NodeType::Constant,       NodeType::Math,      NodeType::AudioIn,
    NodeType::Band,      NodeType::Envelope,       NodeType::IsfShader, NodeType::Invert,
    NodeType::ColourKey,
};

/// An input of a supported node that the web player ignores.
struct WebPlayerIgnoredInput {
    NodeType type;
    int input;         //!< Wire::toInput.
    const char* label; //!< As the node shows it.
};

/// A scene with a wire into one of these isn't exported. Remove an entry once the player uses it.
inline constexpr WebPlayerIgnoredInput kWebPlayerIgnoredInputs[] = {
    {NodeType::MilkdropPreset, static_cast<int>(PresetLayer::BeforeComposite), "Before composite"},
    {NodeType::MilkdropPreset, static_cast<int>(PresetLayer::Texture), "Texture"},
};

/// True if `type` is in kWebPlayerNodeTypes.
auto WebPlayerDraws(NodeType type) -> bool;

/// One media file to copy into the export folder.
struct WebExportCopy {
    std::filesystem::path from; //!< The file the show uses.
    std::string to; //!< Where it goes, relative to the folder: "media/presets/clock.milk".

    auto operator==(const WebExportCopy&) const -> bool = default;
};

/// Everything an export writes, worked out before anything is written.
struct WebExportPlan {
    /// Why the scene can't be exported, naming each node in the way; empty if it can. When set,
    /// there's nothing else in the plan.
    std::string refusal;
    nlohmann::json scene;              //!< scene.json: version, name, tempo and the graph.
    std::vector<WebExportCopy> copies; //!< Each media file once, in the order the nodes use them.
    /// The videos browsers can't play (only .mp4 and .mov are sure to), by file name, and Syphon
    /// feeds.
    std::vector<std::string> unplayableVideos;
};

/// `graph` with its groups laid out, keeping only its Viewport, the nodes feeding it (walked back
/// along every wire) and their wires: what the web player gets of a scene.
auto KeepNodesFeedingViewport(const Graph& graph) -> Graph;

/// One sentence per reason the web player can't play all of `graph`, a graph
/// KeepNodesFeedingViewport made: the nodes it can't draw, then the inputs it ignores.
auto ListWebRefusals(const Graph& graph) -> std::vector<std::string>;

/// The plan for `scene` with `kept`, its graph after KeepNodesFeedingViewport: scene.json, the
/// copies and the unplayable videos, whatever ListWebRefusals says (the refusal stays empty).
auto PlanWebScene(const Scene& scene, Graph kept) -> WebExportPlan;

/// What exporting scene `sceneId` of `show` for the web writes: the nodes feeding its Viewport
/// (groups laid out, walked back from the Viewport along every wire), their wires, and their files,
/// renamed to paths under media/ (a clashing file name gets "-2", "-3"...). Nullopt if there's no
/// such scene. If the web player can't play all of them, only the plan's refusal is set.
auto PlanSceneExportForWeb(const Performance& show, const std::string& sceneId)
    -> std::optional<WebExportPlan>;

/// How writing an export went, in plain sentences.
struct WebExportResult {
    std::string failure; //!< Why the scene wasn't exported at all; empty if it was.
    /// One per file that couldn't be copied, converted or written.
    std::vector<std::string> missingFiles;
};

/// Writes `plan`, which wasn't refused, into `folder`, made if needed: each media file (pictures
/// made lighter by `tools.writeImage`, which may change their extension), scene.json naming them,
/// then what makes it ready to upload (FinishWebFolder: presets converted, the player script,
/// embed.html), replacing files already there. Slow for big videos, so the app calls it off the
/// frame loop.
auto WriteWebExport(const WebExportPlan& plan,
                    const std::filesystem::path& folder,
                    const WebExportTools& tools) -> WebExportResult;

/// The message after an export to `folder`: where it went, the two lines to paste into a page,
/// what browsers won't play, and what's missing. Only the reason, if the scene wasn't exported.
auto DescribeWebExport(const WebExportPlan& plan,
                       const std::filesystem::path& folder,
                       const WebExportResult& result) -> std::string;

} // namespace gv::model
