#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>

namespace gv::model::nodes {

namespace {

constexpr std::pair<AudioSource, const char*> kSourceNames[] = {
    {AudioSource::Live, "live"},
    {AudioSource::Track, "track"},
    {AudioSource::Both, "both"},
};

} // namespace

constexpr const char* kOutputHelp[] = {
    "The sound. Wire it into an Envelope, a Beat, a Band or a preset's Audio.",
};

constexpr NodeHelp kHelp{
    .what = "The sound the show listens to: live from your audio input, or from the timeline's "
            "tracks.",
    .next = "Wire it into an Envelope or a Beat to make things move with the music.",
    .outputs = kOutputHelp,
};

/// The audio coming in: the Setup panel's input (after its gain), the timeline's tracks while they play, or
/// both. An Envelope follows it.
auto AudioInDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::AudioIn;
    def.jsonName = "audioIn";
    def.idPrefix = "audio";
    def.displayName = "Audio In";
    def.help = kHelp;
    def.defaults = AudioInParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Audio; };
    def.write = [](const Node& node, nlohmann::json& object) {
        const auto& params = ParamsOf<AudioInParams>(node);
        if (params.source == AudioSource::Live)
            return; // as older shows have it
        for (const auto& [source, name] : kSourceNames)
        {
            if (source == params.source)
                object["source"] = name;
        }
        if (!params.track.empty())
            object["track"] = params.track;
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        auto& params = ParamsOf<AudioInParams>(node);
        std::string source = "live";
        ReadField(object, "source", source, path, issues);
        const auto* known = std::ranges::find(kSourceNames, source, &std::pair<AudioSource, const char*>::second);
        if (known != std::end(kSourceNames))
            params.source = known->first;
        else
            issues.push_back(JsonError(path + "/source", "unknown source \"" + source + "\" (expected \"live\", \"track\" or \"both\")"));
        ReadField(object, "track", params.track, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes
