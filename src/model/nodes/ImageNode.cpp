// The Image node: a still picture from a file (JPEG, PNG, BMP, TGA or GIF), one Picture output.
// The engine decodes and draws it (engine/ImageTextures); its canvas UI is app/nodes/ImageNode.cpp.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

/// An Image with no file yet is unfinished: a warning. (A file that isn't there: the node says so.)
void CheckImageInShow(const Performance&, const Node& node, std::vector<ShowProblem>& problems)
{
    if (ParamsOf<ImageParams>(node).path.empty())
        problems.push_back({false, "no image chosen"});
}

void WriteImage(const Node& node, nlohmann::json& object)
{
    const auto& params = ParamsOf<ImageParams>(node);

    if (!params.path.empty())
        object["path"] = params.path.string();

    object["fit"] = VideoFitName(params.fit);
}

void ReadImage(const nlohmann::json& object,
               Node& node,
               const std::string& path,
               std::vector<Issue>& issues)
{
    auto& params = ParamsOf<ImageParams>(node);
    std::string file;

    ReadField(object, "path", file, path, issues);
    params.path = file;
    ReadVideoFit(object, params.fit, path, issues);
}

} // namespace

constexpr NodeHelp kHelp{
    .what = "Shows a picture from a file, such as a photo or a logo.",
    .next = "Choose a file, then wire this into the Viewport or a Blend.",
    .outputs = kPictureOutputHelp,
};

/// An image file shown as a still picture: one Picture output, fitted to the canvas like a video.
auto ImageDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Image;
    def.jsonName = "image";
    def.idPrefix = "image";
    def.displayName = "Image";
    def.help = kHelp;
    def.defaults = ImageParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Picture; };
    def.checkInShow = CheckImageInShow;
    def.write = WriteImage;
    def.read = ReadImage;
    return def;
}

} // namespace gv::model::nodes
