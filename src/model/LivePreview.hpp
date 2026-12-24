#pragma once

// Live web preview: the scene being edited laid out as an export folder (WebExport.hpp) but read
// from where its files are, how one version of it differs from the next (only setting values, or
// more), and the events that tell the web player so. app/AppLivePreview.cpp publishes these and
// io/LivePreviewServer.cpp serves them.

#include "model/Performance.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gv::model {

/// The edited scene as the live preview serves it.
struct LiveScene {
    /// scene.json, as an export writes it, plus "live": the session and revision the player
    /// compares with the event stream's (LiveFeed stamps them), and each file's version
    /// ("fileVersion") in its node, so the player knows which pictures it can keep.
    nlohmann::json scene;
    /// The only files served: each media file by its path in the folder ("media/presets/a.milk").
    std::map<std::string, std::filesystem::path> files;
    std::vector<std::string> refusals; //!< ListWebRefusals: what the player won't draw.
    Graph graph; //!< The nodes feeding the Viewport, with the show's own paths: for comparing.
};

/// Scene `sceneId` of `show` for the live preview. Unlike an export it's never refused: the player
/// leaves out what it can't draw, and `refusals` names it. Nullopt if there's no such scene.
auto PlanLiveScene(const Performance& show, const std::string& sceneId) -> std::optional<LiveScene>;

/// One setting the player changes in place (Player.setValue): a node's param by its name.
struct LiveValue {
    std::string node;
    std::string setting; //!< ParamDef::name, as a wire into it names it.
    /// As ParamDef::get gives it: a choice's index, not its value. Not rounded, or setting it
    /// would give another value than the slider did.
    float value;

    auto operator==(const LiveValue&) const -> bool = default;
};

enum class LiveChangeKind
{
    None,   //!< Nothing the player sees: a node moved on the canvas, say.
    Values, //!< Only settings moved: the player sets them without rebuilding.
    Graph,  //!< Nodes, wires, files or other settings: the player rebuilds the scene.
};

struct LiveChange {
    LiveChangeKind kind{LiveChangeKind::None};
    std::vector<LiveValue> values; //!< Only for Values.
};

/// How the player has to follow the step from `before` to `after` (LiveScene::graph): Values when
/// setting the changed params in `before` makes it read the same as `after`.
auto CompareLiveScenes(const Graph& before, const Graph& after) -> LiveChange;

/// The versions of the live scene, numbered, and the events that tell the player each step.
class LiveFeed
{
public:
    /// `session` tells this run of Zebra from the last, so a page reloads when Zebra restarts.
    explicit LiveFeed(std::string session);

    /// Serves `next` from now on, stamping its scene.json. Returns the events for the step: a
    /// "values" or "graph" event if the player has to follow it, then "refusal" if what it can't
    /// draw changed. None for the first scene: pages load it themselves.
    auto Publish(LiveScene next) -> std::vector<std::string>;

    /// The scene served; null before the first Publish.
    auto Current() const -> const LiveScene*;

    /// The "hello" event a page gets when it connects: the session, revision and refusals, so it
    /// reloads if its scene.json is out of date.
    auto MakeHello() const -> std::string;

private:
    std::string m_session;
    int m_revision{0}; //!< Counts the steps the player had to follow.
    std::optional<LiveScene> m_current;
};

/// What a request for a path under /live/ gets.
enum class LiveTargetKind
{
    Page,
    Scene,
    Player,
    Events,
    Media,
    PresetJson,
    NotFound
};

struct LiveTarget {
    LiveTargetKind kind{LiveTargetKind::NotFound};
    std::filesystem::path file; //!< Media: the file; PresetJson: the .milk to convert.
};

/// The live folder's address on the server.
inline constexpr const char* kLiveFolder = "/live/";

/// Where the request for `urlPath` ("/live/media/presets/a%20b.json?x") goes, given the scene's
/// `files`. Only those files, and each preset's JSON beside it, are ever served.
auto ResolveLivePath(const std::map<std::string, std::filesystem::path>& files,
                     const std::string& urlPath) -> LiveTarget;

/// The page the live folder opens with: the scene filling the window.
auto MakeLivePage() -> std::string;

} // namespace gv::model
