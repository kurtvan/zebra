// Follows a wire back to the node that makes what it carries. See WireSource.hpp.

#include "app/WireSource.hpp"

#include "app/BlockRows.hpp"
#include "app/Graph3DWires.hpp"
#include "app/ReadSceneBlocks.hpp"
#include "thumbnails/PreviewTriggers.hpp"

namespace gv::app {

using graphview::PinName;

namespace {

/// An output of a node, which can be a group, in the groups `path`.
struct OutputPlace {
    std::vector<std::string> path{};
    const model::Node* node{nullptr};
    int output{0};
};

/// What a wire outside brings to the group's own pin `from`.
auto FindOutsideGroup(const model::Graph& scene, const PinName& from) -> std::optional<OutputPlace>
{
    const std::vector<std::string>& path = from.node.path;
    if (path.empty())
        return std::nullopt;

    const std::vector<std::string> around(path.begin(), path.end() - 1);
    const model::Wire* wire = WireInto(scene, {{around, path.back()}, from.pin, true});
    if (wire == nullptr)
        return std::nullopt;

    const model::Graph* level = model::GraphInside(scene, around);
    return OutputPlace{around, level->Find(wire->fromNode), wire->fromOutput};
}

auto FindOutput(const model::Graph& scene, const PinName& from) -> std::optional<OutputPlace>
{
    if (from.node.node == graphview::kInputsNode)
        return FindOutsideGroup(scene, from);

    const model::Graph* level = model::GraphInside(scene, from.node.path);
    const model::Node* node = level != nullptr ? level->Find(from.node.node) : nullptr;
    const auto pin = node != nullptr ? FindPin(*node, from.pin, false) : std::nullopt;
    if (!pin)
        return std::nullopt;

    return OutputPlace{from.node.path, node, pin->index};
}

/// From a group's output to the one inside that it stands for.
auto GoInside(const OutputPlace& place) -> std::optional<OutputPlace>
{
    const auto& outputs = model::ParamsOf<model::GroupParams>(*place.node).outputs;
    const bool exists = place.output >= 0 && place.output < static_cast<int>(outputs.size());
    if (!exists)
        return std::nullopt;

    const model::GroupPort& port = outputs[static_cast<size_t>(place.output)];
    OutputPlace inside{place.path, model::InnerNode(*place.node, port.node), port.index};
    inside.path.push_back(place.node->id);
    return inside;
}

/// The id of the picture that shows just this output. Empty: there's none.
auto PictureOf(const WireSource& source, model::PortKind kind) -> std::string
{
    const model::Node& node = *source.node;
    const int output = source.output;
    if (kind == model::PortKind::Field)
        return output == thumbnails::PreviewedOutput(node) ? source.id
                                                           : PictureOfOutput(source.id, output);

    const bool isPicture = kind == model::PortKind::Picture && thumbnails::HasPicturePreview(node);
    const bool isObject = kind == model::PortKind::Scene3D && thumbnails::HasObjectPreview(node);
    const bool isShown = (isPicture && output == thumbnails::PicturedOutput(node)) ||
                         (isObject && output == thumbnails::ObjectOutput(node));
    return isShown ? source.id : "";
}

auto ValueAt(const model::SignalValues& values, const std::string& key) -> std::optional<float>
{
    const auto found = values.find(key);
    return found != values.end() ? std::optional(found->second) : std::nullopt;
}

} // namespace

auto FindWireSource(const model::Graph& scene, const model::FlatGraph& flat, const PinName& from)
    -> std::optional<WireSource>
{
    std::optional<OutputPlace> place = FindOutput(scene, from);
    while (place && place->node != nullptr && place->node->type == model::NodeType::Group)
        place = GoInside(*place);
    if (!place || place->node == nullptr)
        return std::nullopt;

    std::vector<std::string> path = place->path;
    path.push_back(place->node->id);
    const bool isInGroup = path.size() > 1;
    const std::string id = isInGroup ? model::FlatIdOf(flat, path) : place->node->id;
    return WireSource{place->node, id, place->output};
}

auto ReadContents(const WireSource& source, const ValuesNow& now) -> WireContents
{
    const std::optional<model::PortKind> kind = model::OutputKind(*source.node, source.output);
    if (!kind)
        return {};

    if (*kind == model::PortKind::Audio)
        return {.level = ValueAt(now.levels, source.id)};
    if (*kind != model::PortKind::Number)
        return {.picture = now.hasPictures ? PictureOf(source, *kind) : ""};

    return {.number = ValueAt(now.signals, model::SignalKey(source.id, source.output)),
            .recent = now.recentOf ? now.recentOf(source.id, source.output) : std::vector<float>{}};
}

} // namespace gv::app
