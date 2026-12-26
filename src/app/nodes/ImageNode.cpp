// The Image node on the canvas: its file choice, a warning when the file can't be shown, and its
// fit. Its model is model/nodes/ImageNode.cpp; the engine draws it (engine/ImageTextures).

#include "app/nodes/NodeUi.hpp"

#include "app/Help.hpp"
#include "app/Widgets.hpp"

#include <algorithm>
#include <iterator>
#include <set>

namespace gv::app::nodes {

namespace {

using model::ImageParams;

constexpr const char* kFits[] = {"Fill", "Fit", "Stretch"}; // by model::VideoFit

auto PathOf(const model::Node& node) -> const std::filesystem::path&
{
    return model::ParamsOf<ImageParams>(node).path;
}

/// What's wrong with the node's file, in a few words, or "" while it's fine (or not chosen).
auto FileProblem(const model::Node& node, NodeContext& context) -> std::string
{
    const auto& path = PathOf(node);

    if (path.empty())
        return {};

    if (!context.FileExists(path))
        return "File not found.";

    const std::string error = context.NodeError(node);
    return error.empty() ? std::string() : "Can't show this image: " + error + ".";
}

void ChooseImage(const model::Node& node, NodeContext& context, const std::filesystem::path& file)
{
    context.EditOnce(node, "Change Image",
                     [&](model::Node& n) { model::ParamsOf<ImageParams>(n).path = file; });
}

/// Every image the show already uses, sorted.
auto ShowImages(const model::Performance& performance) -> std::set<std::filesystem::path>
{
    std::set<std::filesystem::path> files;

    for (const auto& scene : performance.scenes)
    {
        for (auto& file : model::ImageFilesOf(scene.graph))
            files.insert(std::move(file));
    }

    return files;
}

void DrawFileChoice(const model::Node& node, NodeContext& context)
{
    const auto& path = PathOf(node);
    const std::string label = path.empty() ? "Choose an image" : path.stem().string();

    if (ChoiceButton("##file", label, context.width))
        context.OpenPopup(node, context.control);

    context.Tooltip(path.empty() ? "The picture file to show: a JPEG, PNG, BMP, TGA or GIF."
                                 : path.c_str());
}

void ChooseImageFile(const model::Node& node, NodeContext& context)
{
    ImGui::CloseCurrentPopup();

    const std::vector<std::string> extensions(std::begin(model::kImageExtensions),
                                              std::end(model::kImageExtensions));
    const auto file = context.ChooseFile("Choose an image", extensions);

    if (file)
        ChooseImage(node, context, *file);
}

/// The images the show already uses, then any other file.
void DrawFileList(const model::Node& node, NodeContext& context)
{
    const auto& current = PathOf(node);
    const auto files = ShowImages(context.Performance());

    for (const auto& file : files)
    {
        ImGui::PushID(file.string().c_str());
        const bool chosen = ImGui::Selectable(file.stem().string().c_str(), file == current);

        if (chosen && file != current)
            ChooseImage(node, context, file);

        const std::string path = file.string();
        ExplainItem({.what = "Shows this image.", .next = path});

        ImGui::PopID();
    }

    if (!files.empty())
        ImGui::Separator();

    const bool chooseFile = ImGui::Selectable("Choose File...");
    ExplainItemWithOption({.name = "Choose File", .what = "Picks another image from your Mac."});

    if (chooseFile)
        ChooseImageFile(node, context);
}

auto ImageStatus(const model::Node& node, NodeContext& context) -> NodeStatus
{
    if (PathOf(node).empty())
        return {NodeState::Empty, "No image chosen."};

    const std::string problem = FileProblem(node, context);

    if (!problem.empty())
        return {NodeState::Missing, problem};

    return {NodeState::Ready, "Ready."};
}

auto FileControl() -> Control
{
    Control file;
    file.id = "##file";
    file.draw = DrawFileChoice;
    file.popup = DrawFileList;
    return file;
}

auto ProblemControl() -> Control
{
    Control problem;
    problem.kind = Control::Kind::Text;
    problem.warning = true;
    problem.text = FileProblem;
    return problem;
}

auto FitControl() -> Control
{
    Control fit;
    fit.kind = Control::Kind::Choice;
    fit.id = "##fit";
    fit.radio = true;
    fit.options = kFits;
    fit.get = [](const model::Node& node) {
        return static_cast<double>(model::ParamsOf<ImageParams>(node).fit);
    };
    fit.set = [](model::Node& node, double value) {
        model::ParamsOf<ImageParams>(node).fit = static_cast<model::VideoFit>(value);
    };
    fit.undo = "Change Image Fit";
    fit.tooltip = "What to do when the picture's shape is different from the screen's.\n"
                  "Fill: covers the screen and cuts off the edges.\n"
                  "Fit: shows all of it, with bars.\n"
                  "Stretch: pulls it to the screen's shape.";
    return fit;
}

} // namespace

auto ImageUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Image;
    ui.width = 240.f;
    ui.header = &Theme::nodeTitleVideo;
    ui.folder = AddFolder::Video;
    ui.title = [](const model::Node& node, NodeContext&) -> std::string {
        const auto& path = PathOf(node);
        return path.empty() ? "Image (none chosen)" : path.stem().string();
    };
    ui.status = ImageStatus;
    ui.controls = {FileControl(), ProblemControl(), FitControl()};
    ui.addItems = {{"Image"}};
    return ui;
}

} // namespace gv::app::nodes
