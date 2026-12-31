// The words for a node over a wire. See WireInWords.hpp.

#include "app/WireInWords.hpp"

namespace gv::app {

namespace {

auto InputLabel(const model::Node& node, int input, NodeContext& context) -> std::string
{
    const int param = input - model::ParamInput(node, 0);
    if (param >= 0)
        return model::ParamsFor(node)[static_cast<std::size_t>(param)].label;

    std::string label;
    for (const InputSpec& spec : NodeInputs(node, context))
    {
        if (spec.input == input)
            label = spec.label;
    }
    return label.empty() ? "its input" : label;
}

} // namespace

auto WordsForWiringIn(const model::Node& node,
                      const model::Insertion& pins,
                      NodeContext& context,
                      bool isNew) -> std::string
{
    const auto& output = model::Outputs(node)[static_cast<std::size_t>(pins.output)];
    const std::string justDo = isNew ? "add" : "move";

    return "Let go to wire it in between: into " + InputLabel(node, pins.input, context) +
           ", out of " + OutputLabel(output.name) + ". Hold Cmd to just " + justDo + " it.";
}

} // namespace gv::app
