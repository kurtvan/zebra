#include "app/nodes/NodeUi.hpp"

#include "app/Help.hpp"
#include "app/Widgets.hpp"

namespace gv::app::nodes {

namespace {

using model::VideoSourceParams;
using model::VideoSourceType;

constexpr const char* kTypes[] = {"File", "Syphon"};         // by VideoSourceType
constexpr const char* kFits[] = {"Fill", "Fit", "Stretch"}; // by model::VideoFit
constexpr double kMaxStartSeconds = 3600.0;

auto SourceOf(const model::Node& node) -> const model::VideoSource&
{
    return model::ParamsOf<VideoSourceParams>(node).source;
}

auto IsFile(const model::Node& node) -> bool
{
    return SourceOf(node).type == VideoSourceType::File;
}

/// True for a file source whose file isn't there.
auto Missing(const model::Node& node, NodeContext& context) -> bool
{
    const auto& source = SourceOf(node);
    return source.type == VideoSourceType::File && !source.path.empty() && !context.FileExists(source.path);
}

/// Points the node at `file`, under its own name.
void ChooseVideo(const model::Node& node, NodeContext& context, const std::filesystem::path& file)
{
    context.EditOnce(node, "Change Video", [&](model::Node& n) {
        auto& source = model::ParamsOf<VideoSourceParams>(n).source;
        source.path = file;
        source.name.clear();
    });
}

auto SyphonLabel(const model::VideoSource& source) -> std::string
{
    if (source.appName.empty() && source.serverName.empty())
        return "Any sender";
    return source.appName + (source.serverName.empty() ? "" : " / " + source.serverName);
}

void DrawFileChoice(const model::Node& node, NodeContext& context)
{
    const auto& source = SourceOf(node);
    if (ChoiceButton("##file", source.path.empty() ? "Choose a video" : source.DisplayName(), context.width))
        context.OpenPopup(node, context.control);
    context.Tooltip(source.path.empty() ? "The video file to play." : source.path.c_str());
}

/// The videos the show already plays, then any other file.
void DrawFileList(const model::Node& node, NodeContext& context)
{
    const auto& current = SourceOf(node).path;
    const auto files = context.Performance().VideoFiles();

    for (const auto& file : files)
    {
        ImGui::PushID(file.string().c_str());

        if (ImGui::Selectable(file.stem().string().c_str(), file == current) && file != current)
            ChooseVideo(node, context, file);

        const std::string path = file.string();
        ExplainItem({.what = "Plays this video.", .next = path});
        ImGui::PopID();
    }

    if (!files.empty())
        ImGui::Separator();

    const bool chooseFile = ImGui::Selectable("Choose File...");
    ExplainItemWithOption({.name = "Choose File", .what = "Picks another video from your Mac."});

    if (!chooseFile)
        return;

    ImGui::CloseCurrentPopup();

    if (auto file = context.ChooseFile("Choose a video", kVideoExtensions))
        ChooseVideo(node, context, *file);
}

void DrawSyphonChoice(const model::Node& node, NodeContext& context)
{
    if (ChoiceButton("##syphon", SyphonLabel(SourceOf(node)), context.width))
        context.OpenPopup(node, context.control);
    context.Tooltip("Which app's picture to show. It has to be running and sending Syphon.");
}

/// Shows the picture of `server` of `app`; both empty: any sender's.
void ChooseSyphonServer(const model::Node& node,
                        NodeContext& context,
                        const std::string& app,
                        const std::string& server)
{
    context.EditOnce(node, "Change Syphon Server", [&](model::Node& n) {
        auto& source = model::ParamsOf<VideoSourceParams>(n).source;
        source.appName = app;
        source.serverName = server;
    });
}

void DrawSyphonList(const model::Node& node, NodeContext& context)
{
    const std::string current = SyphonLabel(SourceOf(node));
    const bool anyChosen = ImGui::Selectable("Any sender", current == "Any sender");
    ExplainItemWithOption(
        {.name = "Any sender", .what = "Shows the picture of an app that's sending one."});

    if (anyChosen)
        ChooseSyphonServer(node, context, {}, {});

    const auto servers = context.SyphonServers();

    for (const auto& server : servers)
    {
        const bool named = !server.serverName.empty();
        const std::string label = server.appName + (named ? " / " + server.serverName : "");
        const bool chosen = ImGui::Selectable(label.c_str(), label == current);
        ExplainItemWithOption({.name = label, .what = "Shows the picture this app sends."});

        if (chosen)
            ChooseSyphonServer(node, context, server.appName, server.serverName);
    }

    if (servers.empty())
        ImGui::TextColored(kDim, "No Syphon servers are running.");
}

} // namespace

auto VideoSourceUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::VideoSource;
    ui.width = 240.f;
    ui.header = &Theme::nodeTitleVideo;
    ui.folder = AddFolder::Video;
    ui.title = [](const model::Node& node, NodeContext& context) -> std::string {
        const auto& source = SourceOf(node);
        if (source.type == VideoSourceType::Syphon)
            return "Syphon: " + SyphonLabel(source);
        return source.path.empty() ? "Video (none chosen)" : source.DisplayName();
    };
    ui.status = [](const model::Node& node, NodeContext& context) -> NodeStatus {
        if (IsFile(node))
        {
            if (SourceOf(node).path.empty())
                return {NodeState::Empty, "No video chosen."};
            if (Missing(node, context))
                return {NodeState::Missing, "File not found: " + SourceOf(node).path.string()};
        }
        if (context.Live())
        {
            if (!context.IsLiveVideo(node))
                return {NodeState::Ready, "Not on screen now."};
            if (const auto video = context.VideoState(node))
                return {video->first ? NodeState::Live : NodeState::Waiting, video->second};
            return {NodeState::Live, "The scene is live."};
        }
        return {NodeState::Ready, "Ready."};
    };

    Control type;
    type.kind = Control::Kind::Choice;
    type.id = "##type";
    type.radio = true;
    type.options = kTypes;
    type.get = [](const model::Node& node) { return static_cast<double>(SourceOf(node).type); };
    type.set = [](model::Node& node, double value) { model::ParamsOf<VideoSourceParams>(node).source.type = static_cast<VideoSourceType>(value); };
    type.undo = "Change Video Source";
    type.tooltip =
        "Where the pictures come from: a video file, or another app on this Mac, through Syphon.";

    Control file;
    file.id = "##file";
    file.draw = DrawFileChoice;
    file.popup = DrawFileList;
    file.visible = IsFile;
    Control syphon;
    syphon.id = "##syphon";
    syphon.draw = DrawSyphonChoice;
    syphon.popup = DrawSyphonList;
    syphon.visible = [](const model::Node& node) { return !IsFile(node); };

    Control missing;
    missing.kind = Control::Kind::Text;
    missing.warning = true;
    missing.visible = IsFile;
    missing.text = [](const model::Node& node, NodeContext& context) -> std::string {
        return Missing(node, context) ? "File not found." : "";
    };

    Control start;
    start.kind = Control::Kind::Slider;
    start.id = "##start";
    start.get = [](const model::Node& node) { return SourceOf(node).startSeconds; };
    start.set = [](model::Node& node, double value) { model::ParamsOf<VideoSourceParams>(node).source.startSeconds = std::max(value, 0.0); };
    start.max = kMaxStartSeconds;
    start.logarithmic = true;
    start.format = "start %.2f s";
    start.undo = "Change Video Start";
    start.field = "video-start";
    start.tooltip = "Where in the video it starts, in seconds, and where it comes back to when "
                    "it loops.\n"
                    "Cmd+click to type a number.";
    start.visible = IsFile;

    Control fit;
    fit.kind = Control::Kind::Choice;
    fit.id = "##fit";
    fit.radio = true;
    fit.options = kFits;
    fit.get = [](const model::Node& node) { return static_cast<double>(SourceOf(node).fit); };
    fit.set = [](model::Node& node, double value) { model::ParamsOf<VideoSourceParams>(node).source.fit = static_cast<model::VideoFit>(value); };
    fit.undo = "Change Video Fit";
    fit.tooltip = "What to do when the picture's shape is different from the screen's.\n"
                  "Fill: covers the screen and cuts off the edges.\n"
                  "Fit: shows all of it, with black bars.\n"
                  "Stretch: pulls it to the screen's shape.";
    fit.visible = IsFile;

    Control restart;
    restart.kind = Control::Kind::Checkbox;
    restart.id = "##restart";
    restart.label = "Restart on scene start";
    restart.get = ParamGet<VideoSourceParams, &VideoSourceParams::restartOnEnter>;
    restart.set = ParamSet<VideoSourceParams, &VideoSourceParams::restartOnEnter>;
    restart.undo = "Change Restart";
    restart.tooltip = "On: the video starts again whenever the scene goes live.\n"
                      "Off: it carries on from where it was.";

    Control loop;
    loop.kind = Control::Kind::Checkbox;
    loop.id = "##loop";
    loop.label = "Loop";
    loop.get = ParamGet<VideoSourceParams, &VideoSourceParams::loop>;
    loop.set = ParamSet<VideoSourceParams, &VideoSourceParams::loop>;
    loop.undo = "Loop Video";
    loop.undoOff = "Play Video Once";
    loop.tooltip = "On: at the end it starts again.\n"
                   "Off: it plays once and stops on its last picture.";
    loop.visible = IsFile;

    ui.controls = {type, file, syphon, missing, start, {Control::Kind::Params}, fit, restart, loop};
    ui.addItems = {
        {"Video file"},
        {"Syphon video", [](model::Node& node) { model::ParamsOf<VideoSourceParams>(node).source.type = VideoSourceType::Syphon; }},
    };
    return ui;
}

} // namespace gv::app::nodes
