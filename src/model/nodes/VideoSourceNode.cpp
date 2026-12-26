#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"
#include "model/Performance.hpp"

namespace gv::model::nodes {

namespace {

auto SourceJson(const VideoSource& source) -> nlohmann::json
{
    if (source.type == VideoSourceType::File)
    {
        nlohmann::json object = {{"type", "file"}, {"path", source.path.string()}};
        if (!source.name.empty())
            object["name"] = source.name;
        return object;
    }
    return {{"type", "syphon"}, {"appName", source.appName}, {"serverName", source.serverName}};
}

auto IsFile(const Node& node) -> bool
{
    return ParamsOf<VideoSourceParams>(node).source.type == VideoSourceType::File;
}

constexpr ParamDef kParams[] = {
    {.name = "speed",
     .label = "Speed",
     .low = static_cast<float>(kMinVideoSpeed),
     .high = static_cast<float>(kMaxVideoSpeed),
     .get = [](const Node& node, const ParamDef&) { return static_cast<float>(ParamsOf<VideoSourceParams>(node).speed); },
     .set = [](Node& node, const ParamDef&, float value) { ParamsOf<VideoSourceParams>(node).speed = ParamToDouble(value); },
     .format = "speed %.2fx",
     .logarithmic = true,
     .tooltip = "How fast the video plays. 1 is its own speed, 2 is twice as fast. Double-click "
                "to type a number.",
     .undo = "Change Video Speed",
     .visible = IsFile},
};

constexpr NodeHelp kFileHelp{
    .what = "Plays a video file.",
    .next = "Choose a file, then wire this into the Viewport, an effect or a preset.",
    .outputs = kPictureOutputHelp,
};

constexpr NodeHelp kSyphonHelp{
    .what = "Shows live pictures from another app on this Mac, sent with Syphon.",
    .next = "Start the other app, then choose it here.",
    .outputs = kPictureOutputHelp,
};

} // namespace

/// A video file, or a Syphon sender: one video output. A file's start, speed and fit are the
/// node's own; its speed is a param, so a wire can move it.
auto VideoSourceDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::VideoSource;
    def.jsonName = "videoSource";
    def.idPrefix = "video";
    def.displayName = "Video source";
    def.helpFor = [](const Node& node) { return IsFile(node) ? kFileHelp : kSyphonHelp; };
    def.defaults = VideoSourceParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Picture; };
    def.params = kParams;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        const auto& params = ParamsOf<VideoSourceParams>(node);
        CheckRange(errors, node, "the speed", params.speed, kMinVideoSpeed, kMaxVideoSpeed, "0.1 and 4");
        if (!(params.source.startSeconds >= 0.0))
            errors.push_back({node.id, Label(node) + ": the start can't be negative."});
    };
    // A file source with no video yet is unfinished: a warning. (A file that isn't there: CheckFiles.)
    def.checkInShow = [](const Performance&, const Node& node, std::vector<ShowProblem>& problems) {
        const auto& source = ParamsOf<VideoSourceParams>(node).source;
        if (source.type == VideoSourceType::File && source.path.empty())
            problems.push_back({false, "no video chosen"});
    };
    def.write = [](const Node& node, nlohmann::json& object) {
        const auto& params = ParamsOf<VideoSourceParams>(node);
        object["source"] = SourceJson(params.source);
        object["restartOnEnter"] = params.restartOnEnter;
        object["loop"] = params.loop;
        if (params.source.type != VideoSourceType::File)
            return;
        object["startSeconds"] = params.source.startSeconds;
        object["speed"] = params.speed;
        object["fit"] = VideoFitName(params.source.fit);
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        auto& params = ParamsOf<VideoSourceParams>(node);
        if (auto source = object.find("source"); source != object.end() && source->is_object())
            params.source = ParseVideoSource(*source, path + "/source", issues);
        ReadField(object, "restartOnEnter", params.restartOnEnter, path, issues);
        ReadField(object, "loop", params.loop, path, issues);
        ReadField(object, "startSeconds", params.source.startSeconds, path, issues);
        ReadField(object, "speed", params.speed, path, issues);
        ReadVideoFit(object, params.source.fit, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes
