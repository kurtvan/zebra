// The Group node's definition: nodes collapsed into one (model/Groups.hpp has the edits and the flat graph).
// Its pins are its inner nodes' ports, its params the inner settings it shows as sliders, and it saves its
// inner graph inside its own JSON, naming nothing outside it.

#include "model/GraphJson.hpp"
#include "model/Groups.hpp"
#include "model/nodes/NodeColours.hpp"
#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <cctype>
#include <deque>
#include <mutex>
#include <sstream>

namespace gv::model::nodes {

namespace {

auto Params(const Node& node) -> const GroupParams&
{
    return ParamsOf<GroupParams>(node);
}

/// One slider of a group: the inner node and its param the slider stands for (ParamDef::data).
struct ShownSetting {
    std::string node;
    const ParamDef* def{nullptr}; //!< The inner node's param. Null: it's gone.
};

/// The groups' outputs and params, made once per set of pins and kept: Outputs' and ParamsFor's spans, and the
/// canvas's sliders, point into it.
struct Pins {
    std::mutex mutex;
    std::deque<std::string> strings;
    std::deque<ShownSetting> settings;
    std::map<std::string, std::vector<OutputDef>> outputs;
    std::map<std::string, std::vector<ParamDef>> params;

    auto Keep(std::string text) -> const char*
    {
        return strings.emplace_back(std::move(text)).c_str();
    }
};

auto KeptPins() -> Pins&
{
    static Pins pins;
    return pins;
}

// --- Outputs ---

/// An output pin's name: the inner node's id, and its output's name if it has several.
auto OutputName(const GroupPort& port, const Node* inner) -> std::string
{
    const std::string output = inner != nullptr ? OutputNameOf(*inner, port.index) : "";
    return output.empty() ? port.node : port.node + "." + output;
}

auto GroupOutputs(const Node& node) -> std::span<const OutputDef>
{
    std::vector<std::pair<std::string, PortKind>> made;
    std::ostringstream key;

    for (const GroupPort& port : Params(node).outputs)
    {
        const Node* inner = InnerNode(node, port.node);
        const auto kind = inner != nullptr ? OutputKind(*inner, port.index) : std::nullopt;
        made.emplace_back(OutputName(port, inner), kind.value_or(PortKind::Picture));
        key << made.back().first << '\x1f' << static_cast<int>(made.back().second) << '\x1e';
    }

    Pins& pins = KeptPins();
    std::lock_guard<std::mutex> lock(pins.mutex);
    auto [kept, added] = pins.outputs.try_emplace(key.str());
    if (added)
    {
        for (const auto& [name, kind] : made)
            kept->second.push_back({pins.Keep(name), kind});
    }
    return kept->second;
}

// --- Inputs ---

auto GroupInputKind(const Node& node, int input) -> PortKind
{
    const GroupPort& port = Params(node).inputs.at(static_cast<size_t>(input));
    const Node* inner = InnerNode(node, port.node);
    const auto kind = inner != nullptr ? InputKind(*inner, port.index) : std::nullopt;
    return kind.value_or(PortKind::Picture);
}

// --- Params: the inner settings shown on the group ---

auto ShownOf(const ParamDef& def) -> const ShownSetting&
{
    return *static_cast<const ShownSetting*>(def.data);
}

auto GetShown(const Node& node, const ParamDef& def) -> float
{
    const ShownSetting& shown = ShownOf(def);
    const Node* inner = InnerNode(node, shown.node);
    if (inner == nullptr || shown.def == nullptr)
        return def.low;

    return shown.def->get(*inner, *shown.def);
}

void SetShown(Node& node, const ParamDef& def, float value)
{
    const ShownSetting& shown = ShownOf(def);
    Node* inner = InnerNode(node, shown.node);
    if (inner == nullptr || shown.def == nullptr)
        return;

    shown.def->set(*inner, *shown.def, value);
}

/// The inner param `setting` shows, or null if it's gone.
auto InnerParam(const Node& node, const GroupPort& setting) -> const ParamDef*
{
    const Node* inner = InnerNode(node, setting.node);
    const int param = inner != nullptr ? ParamIndex(*inner, setting.param) : -1;
    return param >= 0 ? &ParamsFor(*inner)[static_cast<size_t>(param)] : nullptr;
}

/// The group's slider for `setting`: the inner param's, reaching inside the group. One whose param is gone
/// keeps its wire and moves nothing.
auto ShownParam(Pins& pins, const GroupPort& setting, const ParamDef* inner) -> ParamDef
{
    ParamDef def;
    if (inner != nullptr)
        def = *inner;
    else
    {
        def.label = pins.Keep(setting.param);
        def.lost = true;
        def.tooltip = pins.Keep("'" + setting.param + "' isn't inside the group any more.");
        def.undo = "Change Setting";
    }

    def.name = pins.Keep(SettingName(setting));
    def.get = GetShown;
    def.set = SetShown;
    def.visible = nullptr;
    def.shownWithInput.reset(); // an input of the node inside, not of the group
    def.data = &pins.settings.emplace_back(ShownSetting{setting.node, inner});
    return def;
}

auto GroupParamsFor(const Node& node) -> std::span<const ParamDef>
{
    std::vector<const ParamDef*> inner;
    std::ostringstream key;

    for (const GroupPort& setting : Params(node).settings)
    {
        inner.push_back(InnerParam(node, setting));
        key << SettingName(setting) << '\x1f' << inner.back() << '\x1e';
    }

    Pins& pins = KeptPins();
    std::lock_guard<std::mutex> lock(pins.mutex);
    auto [kept, added] = pins.params.try_emplace(key.str());
    if (added)
    {
        const auto& settings = Params(node).settings;
        for (size_t i = 0; i < settings.size(); ++i)
            kept->second.push_back(ShownParam(pins, settings[i], inner[i]));
    }
    return kept->second;
}

/// The index of the group's setting that shows `param` of the node inside called `inner`, or -1.
auto ShownAs(const Node& group, const std::string& inner, const ParamDef& param) -> int
{
    const auto& settings = Params(group).settings;
    const auto found = std::ranges::find_if(settings, [&](const GroupPort& setting) {
        return setting.node == inner && setting.param == param.name;
    });
    return found != settings.end() ? static_cast<int>(found - settings.begin()) : -1;
}

/// `colour` of the node inside `inner` as the group has it. Nullopt: it doesn't show all of it.
auto ShownColour(const Node& group, const Node& inner, NodeColour colour)
    -> std::optional<NodeColour>
{
    if (colour.inList >= 0)
        return std::nullopt;

    const auto params = ParamsFor(inner);
    const auto shownAs = [&](int param) {
        return param >= 0 ? ShownAs(group, inner.id, params[static_cast<size_t>(param)]) : -1;
    };

    for (int& channel : colour.channels)
    {
        const bool isNeeded = channel >= 0;
        channel = shownAs(channel);
        if (isNeeded && channel < 0)
            return std::nullopt;
    }
    colour.name = inner.id + "/" + colour.name;
    colour.brightness = shownAs(colour.brightness);
    colour.opacity = shownAs(colour.opacity);
    return colour;
}

/// "Material colour", or "Material colour 2" where `taken` has one of that name.
auto NameOnGroup(const Node& inner, std::string label, const std::vector<NodeColour>& taken)
    -> std::string
{
    label[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(label[0])));
    const std::string name = Label(inner) + " " + label;
    std::string numbered = name;

    for (int number = 2; std::ranges::find(taken, numbered, &NodeColour::label) != taken.end();
         ++number)
        numbered = name + " " + std::to_string(number);

    return numbered;
}

/// The colours inside it that it shows whole. Of any other, it has the settings it shows.
auto GroupColours(const Node& node) -> std::vector<NodeColour>
{
    std::vector<NodeColour> colours;

    for (const Node& inner : Params(node).inner->nodes)
    {
        for (const NodeColour& colour : ColoursOf(inner))
        {
            auto shown = ShownColour(node, inner, colour);
            if (!shown)
                continue;

            shown->label = NameOnGroup(inner, shown->label, colours);
            colours.push_back(std::move(*shown));
        }
    }
    return colours;
}

// --- Validation ---

/// "Group: an input leads to "contrast-1", which isn't inside it." for each pin leading nowhere.
void CheckPins(const Node& node, std::vector<GraphError>& errors)
{
    const auto check = [&](const std::vector<GroupPort>& ports, const char* what) {
        for (const GroupPort& port : ports)
        {
            if (InnerNode(node, port.node) == nullptr)
                errors.push_back({node.id, Label(node) + ": " + what + " leads to \"" + port.node +
                                               "\", which isn't inside it."});
        }
    };
    check(Params(node).inputs, "an input");
    check(Params(node).outputs, "an output");
    check(Params(node).settings, "a slider");
}

/// Each inner node's own checks against the show, named by the inner node.
void CheckInsideInShow(const Performance& performance,
                       const Node& node,
                       std::vector<ShowProblem>& problems)
{
    for (const Node& inner : Params(node).inner->nodes)
    {
        const auto check = Def(inner.type).checkInShow;
        if (check == nullptr)
            continue;

        std::vector<ShowProblem> found;
        check(performance, inner, found);
        for (ShowProblem& problem : found)
            problem.message = "\"" + inner.id + "\" inside it: " + problem.message;
        problems.insert(problems.end(), found.begin(), found.end());
    }
}

// --- Show files ---

auto PortJson(const GroupPort& port, const char* index) -> nlohmann::json
{
    nlohmann::json object = {{"node", port.node}};
    if (!port.param.empty())
        object["param"] = port.param;
    else
        object[index] = port.index;

    if (!port.texture.empty())
        object["texture"] = port.texture;
    return object;
}

void WriteGroup(const Node& node, nlohmann::json& object)
{
    const auto writePorts = [&](const std::vector<GroupPort>& ports, const char* key,
                                const char* index) {
        nlohmann::json list = nlohmann::json::array();
        for (const GroupPort& port : ports)
            list.push_back(PortJson(port, index));
        object[key] = list;
    };

    object["inner"] = GraphJson(*Params(node).inner);
    writePorts(Params(node).inputs, "inputs", "input");
    writePorts(Params(node).outputs, "outputs", "output");
    writePorts(Params(node).settings, "settings", "param");
}

auto ReadPorts(const nlohmann::json& object,
               const char* key,
               const char* index,
               const std::string& path,
               std::vector<Issue>& issues) -> std::vector<GroupPort>
{
    std::vector<GroupPort> ports;
    const auto list = object.find(key);
    if (list == object.end() || !list->is_array())
        return ports;

    for (size_t i = 0; i < list->size(); ++i)
    {
        const std::string portPath = path + "/" + key + "/" + std::to_string(i);
        const auto& entry = (*list)[i];
        GroupPort port;
        if (!entry.is_object())
        {
            issues.push_back(JsonWarning(portPath, "a group's pin must be an object"));
            continue;
        }
        ReadField(entry, "node", port.node, portPath, issues);
        if (index != nullptr)
            ReadField(entry, index, port.index, portPath, issues);
        ReadField(entry, "texture", port.texture, portPath, issues);
        ReadField(entry, "param", port.param, portPath, issues);
        ports.push_back(std::move(port));
    }
    return ports;
}

void ReadGroup(const nlohmann::json& object,
               Node& node,
               const std::string& path,
               std::vector<Issue>& issues)
{
    auto& params = ParamsOf<GroupParams>(node);
    const auto inner = object.find("inner");
    if (inner != object.end() && inner->is_object())
        params.inner = ParseGraph(*inner, path + "/inner", issues);

    params.inputs = ReadPorts(object, "inputs", "input", path, issues);
    params.outputs = ReadPorts(object, "outputs", "output", path, issues);
    params.settings = ReadPorts(object, "settings", nullptr, path, issues);
}

} // namespace

constexpr const char* kInputHelp[] = {
    "Goes to the node inside that this is named after.",
};

constexpr const char* kOutputHelp[] = {
    "What a node inside the group makes, passed on to the outside.",
};

constexpr NodeHelp kHelp{
    .what = "Several nodes packed into one, to keep the graph tidy.",
    .next = "Click Choose sliders to bring the settings you need to the outside.",
    .inputs = kInputHelp,
    .outputs = kOutputHelp,
};

auto GroupDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Group;
    def.jsonName = "group";
    def.idPrefix = "group";
    def.displayName = "Group";
    def.help = kHelp;
    def.defaults = GroupParams{};
    def.outputsFor = GroupOutputs;
    def.inputCount = [](const Node& node) { return static_cast<int>(Params(node).inputs.size()); };
    def.inputKind = GroupInputKind;
    def.paramsFor = GroupParamsFor;
    def.coloursFor = GroupColours;
    def.followWires = [](const Graph&, Node& node) {
        FollowWires(*ParamsOf<GroupParams>(node).inner);
    };
    def.checkParams = CheckPins;
    def.checkInShow = CheckInsideInShow;
    def.write = WriteGroup;
    def.read = ReadGroup;
    return def;
}

} // namespace gv::model::nodes

namespace gv::model {

auto SettingName(const GroupPort& setting) -> std::string
{
    return setting.node + "." + setting.param;
}

auto InnerNode(const Node& group, const std::string& id) -> const Node*
{
    return ParamsOf<GroupParams>(group).inner->Find(id);
}

auto InnerNode(Node& group, const std::string& id) -> Node*
{
    return ParamsOf<GroupParams>(group).inner->Find(id);
}

namespace {

template<typename AnyGraph>
auto FindInside(AnyGraph& graph, std::span<const std::string> path) -> AnyGraph*
{
    AnyGraph* inside = &graph;

    for (const std::string& id : path)
    {
        auto* group = inside->Find(id);
        if (group == nullptr || group->type != NodeType::Group)
            return nullptr;

        inside = &*ParamsOf<GroupParams>(*group).inner;
    }
    return inside;
}

} // namespace

auto GraphInside(const Graph& graph, std::span<const std::string> path) -> const Graph*
{
    return FindInside(graph, path);
}

auto GraphInside(Graph& graph, std::span<const std::string> path) -> Graph*
{
    return FindInside(graph, path);
}

} // namespace gv::model
