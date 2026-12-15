// Tests only: an LFO that gives two Number outputs, "low" (0.25) and "high" (0.75), for trying nodes
// with several outputs before a real node type has them. Swapped in for the LFO's definition while alive.
#pragma once

#include "model/nodes/NodeDef.hpp"

#include <array>
#include <span>
#include <utility>

namespace gv::model::testing {

constexpr float kLowValue = 0.25f;
constexpr float kHighValue = 0.75f;

/// The outputs, in pin order; `swapped` puts "high" first, as if a newer version reordered them.
inline auto TwoOutputs(bool swapped) -> std::span<const OutputDef>
{
    static constexpr std::array<OutputDef, 2> kInOrder{
        {{"low", PortKind::Number}, {"high", PortKind::Number}}};
    static constexpr std::array<OutputDef, 2> kSwapped{
        {{"high", PortKind::Number}, {"low", PortKind::Number}}};
    return swapped ? std::span<const OutputDef>(kSwapped) : std::span<const OutputDef>(kInOrder);
}

/// While alive, LFO nodes have the "low" and "high" outputs (or only "low" with `onlyLow`).
class TwoOutputLfo
{
public:
    explicit TwoOutputLfo(bool swapped = false, bool onlyLow = false)
    {
        NodeDef def = Def(NodeType::Lfo);
        def.outputsFor = swapped ? +[](const Node&) { return TwoOutputs(true); }
                                 : +[](const Node&) { return TwoOutputs(false); };
        if (onlyLow)
            def.outputsFor = [](const Node&) { return TwoOutputs(false).first(1); };
        def.outputSignal = [](const Node& node, const SignalInputs&, int output) {
            const bool low =
                Outputs(node)[static_cast<size_t>(output)].name == std::string_view("low");
            return low ? kLowValue : kHighValue;
        };
        m_original = SwapDefForTests(std::move(def));
    }
    ~TwoOutputLfo()
    {
        SwapDefForTests(std::move(m_original));
    }

    TwoOutputLfo(const TwoOutputLfo&) = delete;
    auto operator=(const TwoOutputLfo&) -> TwoOutputLfo& = delete;

private:
    NodeDef m_original;
};

} // namespace gv::model::testing
