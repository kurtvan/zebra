// Finds the right help text for a node and its pins (see NodeHelp.hpp).

#include "model/nodes/NodeHelp.hpp"

#include "model/nodes/NodeDef.hpp"

#include <algorithm>

namespace gv::model {

namespace {

auto TextAt(std::span<const char* const> texts, int index) -> const char*
{
    if (texts.empty() || index < 0)
        return "";

    return texts[std::min(static_cast<size_t>(index), texts.size() - 1)];
}

} // namespace

auto HelpFor(const Node& node) -> NodeHelp
{
    const NodeDef& def = Def(node.type);
    return def.helpFor != nullptr ? def.helpFor(node) : def.help;
}

auto InputHelp(const Node& node, int input) -> const char*
{
    if (input >= kFirstTargetInput)
        return TextAt(HelpFor(node).targets, input - kFirstTargetInput);

    return TextAt(HelpFor(node).inputs, input);
}

auto OutputHelp(const Node& node, int output) -> const char*
{
    return TextAt(HelpFor(node).outputs, output);
}

} // namespace gv::model
