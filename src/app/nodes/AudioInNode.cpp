#include "app/Help.hpp"
#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

namespace {

using model::AudioInParams;
using model::AudioSource;

constexpr const char* kSources[] = {"Live audio", "Track audio", "Both mixed"};

auto TrackLabel(const model::Performance& performance, const std::string& id) -> std::string
{
    if (id.empty())
        return "All tracks";
    const model::Track* track = performance.timeline.FindTrack(id);
    return track == nullptr ? "Missing track" : track->name.empty() ? track->id : track->name;
}

void DrawTrackChoice(const model::Node& node, NodeContext& context)
{
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.f, 0.5f));
    const std::string label = TrackLabel(context.Performance(), model::ParamsOf<AudioInParams>(node).track) + "  v##track";
    if (ImGui::Button(label.c_str(), ImVec2(context.width, 0.f)))
        context.OpenPopup(node, context.control);
    ImGui::PopStyleVar();
    context.Tooltip("Which timeline track to listen to, or all of them mixed.\n"
                    "It's silent while the timeline is stopped or the track is muted.");
}

void DrawTrackList(const model::Node& node, NodeContext& context)
{
    const auto choose = [&](const std::string& id) {
        context.EditOnce(node, "Change Audio In Track",
                         [&](model::Node& n) { model::ParamsOf<AudioInParams>(n).track = id; });
    };
    const std::string& current = model::ParamsOf<AudioInParams>(node).track;

    if (ImGui::Selectable("All tracks", current.empty()))
        choose({});

    ExplainItemWithOption(
        {.name = "All tracks", .what = "Listens to the timeline's tracks mixed together."});

    for (const auto& track : context.Performance().timeline.tracks)
    {
        const std::string& name = track.name.empty() ? track.id : track.name;
        ImGui::PushID(track.id.c_str());

        if (ImGui::Selectable(name.c_str(), track.id == current))
            choose(track.id);

        ExplainItemWithOption({.name = name, .what = "Listens to this track only."});
        ImGui::PopID();
    }
}

auto FollowsTracks(const model::Node& node) -> bool
{
    return model::ParamsOf<AudioInParams>(node).source != AudioSource::Live;
}

} // namespace

auto AudioInUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::AudioIn;
    ui.width = 160.f;
    ui.header = &Theme::nodeTitleAudio;
    ui.folder = AddFolder::Audio;

    Control source;
    source.kind = Control::Kind::Choice;
    source.id = "##source";
    source.options = kSources;
    source.get = [](const model::Node& node) { return static_cast<double>(model::ParamsOf<AudioInParams>(node).source); };
    source.set = [](model::Node& node, double value) { model::ParamsOf<AudioInParams>(node).source = static_cast<AudioSource>(value); };
    source.undo = "Change Audio In Source";
    source.tooltip = "What to listen to. Live audio is the input chosen in Setup. Track audio "
                     "is the timeline while it plays. Both mixed is the two together.";

    Control track;
    track.kind = Control::Kind::Custom;
    track.id = "##track";
    track.draw = DrawTrackChoice;
    track.popup = DrawTrackList;
    track.visible = FollowsTracks;

    Control missing;
    missing.kind = Control::Kind::Text;
    missing.warning = true;
    missing.visible = FollowsTracks;
    missing.text = [](const model::Node& node, NodeContext& context) -> std::string {
        const std::string& id = model::ParamsOf<AudioInParams>(node).track;
        return id.empty() || context.Performance().timeline.FindTrack(id) != nullptr ? "" : "That track was deleted: it's silent.";
    };

    ui.controls = {source, track, missing};
    ui.addItems = {{"Audio In"}};
    return ui;
}

} // namespace gv::app::nodes
