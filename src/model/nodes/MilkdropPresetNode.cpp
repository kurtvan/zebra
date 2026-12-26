#include "model/nodes/IsfShaderNode.hpp"
#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"
#include "model/Performance.hpp"


namespace gv::model::nodes {

namespace {

// Show-file names of the inputs, by PresetLayer, then the Audio input.
constexpr const char* kInputNames[] = {"feedback", "beforeComposite", "onTop", "texture", "audio"};
static_assert(std::size(kInputNames) == kPresetInputs);

constexpr const char* kFormerJsonNames[] = {"preset"};

} // namespace

constexpr const char* kInputHelp[] = {
    "Mixes a picture into the preset's trails, so it smears and swirls with them.",
    "Adds a picture to the preset's own shapes, before its finishing colours.",
    "Lays a picture over the finished preset. Where it's see-through, the preset shows.",
    "Uses this picture in place of one the preset asks for.",
    "All the sound the preset hears, from Audio In or a Band. With nothing wired in it hears "
    "silence.",
};

constexpr NodeHelp kHelp{
    .what = "Plays a Milkdrop preset: patterns that move with the music.",
    .next = "Pick a preset with Browse or Random, or drag one in from the Library. Wire this "
            "into the Viewport.",
    .inputs = kInputHelp,
    .outputs = kPictureOutputHelp,
};

/// A MilkDrop preset: video inputs into its layers (and textures), the audio it hears, and its finished frame as
/// output.
auto MilkdropPresetDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::MilkdropPreset;
    def.jsonName = "milkdropPreset";
    def.formerJsonNames = kFormerJsonNames;
    def.idPrefix = "milkdrop";
    def.displayName = "Milkdrop preset";
    def.help = kHelp;
    def.defaults = MilkdropPresetParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Picture; };
    def.inputCount = [](const Node&) { return kPresetInputs; };
    def.inputKind = [](const Node&, int input) {
        return input == kPresetAudioInput ? PortKind::Audio : PortKind::Picture;
    };
    def.textureInput = static_cast<int>(PresetLayer::Texture);
    def.inputNames = kInputNames;
    def.checkInShow = [](const Performance&, const Node& node, std::vector<ShowProblem>& problems) {
        if (ParamsOf<MilkdropPresetParams>(node).path.empty())
            problems.push_back({false, "no preset file chosen"});
    };
    def.write = [](const Node& node, nlohmann::json& object) {
        const auto& params = ParamsOf<MilkdropPresetParams>(node);
        object["path"] = params.path.string();
        if (params.folder)
            object["folder"] = *params.folder;
        if (params.favourites)
            object["favourites"] = true;
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path,
                  std::vector<Issue>& issues) {
        std::string presetPath;
        ReadField(object, "path", presetPath, path, issues);
        ParamsOf<MilkdropPresetParams>(node).path = presetPath;
        ReadField(object, "favourites", ParamsOf<MilkdropPresetParams>(node).favourites, path,
                  issues);
        // Older files have no folder: ◀ ▶ step through the preset's own.
        const auto it = object.find("folder");
        if (it != object.end() && !it->is_null())
        {
            std::string folder;
            const size_t before = issues.size();
            ReadField(object, "folder", folder, path, issues);
            if (issues.size() == before)
                ParamsOf<MilkdropPresetParams>(node).folder = folder;
        }
    };
    return def;
}

} // namespace gv::model::nodes
