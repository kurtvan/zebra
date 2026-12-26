// The Smooth node: its number glides to its input's instead of jumping, as a spring solved exactly
// for the time gone by. Its canvas UI is app/nodes/SmoothNode.cpp.

#include "model/nodes/SmoothNode.hpp"

#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <cmath>

namespace gv::model {

namespace {

/// How many times 1/omega a spring with no bounce takes to get within 1% from rest:
/// (1 + x) e^-x = 0.01.
constexpr double kSettled = 6.638;
/// The damping left at full bounce (1 is none of it lost: no overshoot).
constexpr double kBounciestDamping = 0.15;

/// How far a spring is from its target, and how fast it's moving.
struct Swing {
    double offset{0.0};
    double speed{0.0};
};

/// A critically damped spring `seconds` on: it settles without swinging past from rest.
auto SettleSpring(Swing from, double omega, double seconds) -> Swing
{
    const double push = from.speed + omega * from.offset;
    const double decay = std::exp(-omega * seconds);

    return {decay * (from.offset + push * seconds), decay * (from.speed - omega * push * seconds)};
}

/// An underdamped spring `seconds` on: it swings past and back.
auto SwingSpring(Swing from, double omega, double damping, double seconds) -> Swing
{
    const double decayRate = damping * omega;
    const double swingRate = omega * std::sqrt(1.0 - damping * damping);
    const double decay = std::exp(-decayRate * seconds);
    const double cosine = std::cos(swingRate * seconds);
    const double sine = std::sin(swingRate * seconds) / swingRate;

    const double offset = from.offset * cosine + (from.speed + decayRate * from.offset) * sine;
    const double speed =
        from.speed * cosine - (decayRate * from.speed + omega * omega * from.offset) * sine;

    return {decay * offset, decay * speed};
}

/// The spring `seconds` on, arriving (within about 1%) in `time` seconds.
auto SpringOn(Swing from, double time, double bounce, double seconds) -> Swing
{
    const double damping = 1.0 - std::clamp(bounce, 0.0, 1.0) * (1.0 - kBounciestDamping);
    const double omega = std::max(kSettled, std::log(100.0) / damping) / time;
    const bool swings = damping < 0.9999;

    return swings ? SwingSpring(from, omega, damping, seconds) : SettleSpring(from, omega, seconds);
}

/// `value` round a turn, from 0 up to 1.
auto Wrapped(double value) -> double
{
    return value - std::floor(value);
}

/// How far `value` is from `target`. Going round, the short way, and forwards when both are as
/// short.
auto OffsetFrom(double target, double value, bool goesRound) -> double
{
    const double offset = value - target;

    if (!goesRound)
        return offset;

    return offset - std::floor(offset + 0.5);
}

} // namespace

auto GlideOn(const std::optional<Glide>& from, const SmoothParams& params, double seconds) -> Glide
{
    double target = params.input;

    if (!from)
    {
        if (!std::isfinite(target))
            target = 0.0;

        return {params.goesRound ? Wrapped(target) : target, 0.0, seconds};
    }

    if (!std::isfinite(target))
        target = from->value;

    const Swing now{OffsetFrom(target, from->value, params.goesRound), from->speed};
    const bool rising = now.offset < 0.0 || (now.offset == 0.0 && now.speed > 0.0);
    const double time = rising ? params.timeUp : params.timeDown;

    if (!(time > 0.0))
        return {params.goesRound ? Wrapped(target) : target, 0.0, seconds};

    const double elapsed = std::max(0.0, seconds - from->seconds);
    const Swing next = SpringOn(now, time, params.bounce, elapsed);
    const double value = target + next.offset;

    return {params.goesRound ? Wrapped(value) : value, next.speed, seconds};
}

auto LastGlide(const SignalInputs& inputs, const std::string& node) -> std::optional<Glide>
{
    const auto last = inputs.glides.find(node);

    if (last == inputs.glides.end())
        return std::nullopt;

    return last->second;
}

auto HasSmooth(const Graph& graph) -> bool
{
    return std::ranges::any_of(graph.nodes,
                               [](const Node& node) { return node.type == NodeType::Smooth; });
}

} // namespace gv::model

namespace gv::model::nodes {

namespace {

/// A ParamDef's get and set for one of the Smooth's numbers.
template<float SmoothParams::* Member>
constexpr auto Get =
    [](const Node& node, const ParamDef&) { return ParamsOf<SmoothParams>(node).*Member; };
template<float SmoothParams::* Member>
constexpr auto Set =
    [](Node& node, const ParamDef&, float value) { ParamsOf<SmoothParams>(node).*Member = value; };

auto GetGoesRound(const Node& node, const ParamDef&) -> float
{
    return ParamsOf<SmoothParams>(node).goesRound ? 1.0f : 0.0f;
}

void SetGoesRound(Node& node, const ParamDef&, float value)
{
    ParamsOf<SmoothParams>(node).goesRound = value >= 0.5f;
}

constexpr float kLongestTime = 5.0f;

constexpr ParamDef kParams[] = {
    {.name = "input",
     .label = "Input",
     .get = Get<&SmoothParams::input>,
     .set = Set<&SmoothParams::input>,
     .format = "in %.2f",
     .tooltip = "Wire a number in, like a Counter or a Threshold. The output glides to it.",
     .undo = "Change Smooth Input",
     .passThrough = true},
    {.name = "timeUp",
     .label = "Time up",
     .high = kLongestTime,
     .get = Get<&SmoothParams::timeUp>,
     .set = Set<&SmoothParams::timeUp>,
     .format = "up %.2f s",
     .tooltip = "Seconds until it looks like it's arrived, going up or forwards. 0 follows at "
                "once.",
     .undo = "Change Smooth Time Up"},
    {.name = "timeDown",
     .label = "Time down",
     .high = kLongestTime,
     .get = Get<&SmoothParams::timeDown>,
     .set = Set<&SmoothParams::timeDown>,
     .format = "down %.2f s",
     .tooltip = "Seconds until it looks like it's arrived, going down or backwards. 0 follows at "
                "once.",
     .undo = "Change Smooth Time Down"},
    {.name = "bounce",
     .label = "Bounce",
     .get = Get<&SmoothParams::bounce>,
     .set = Set<&SmoothParams::bounce>,
     .format = "bounce %.2f",
     .tooltip = "0 stops without going past. Higher swings past and back, like a spring.",
     .undo = "Change Smooth Bounce"},
    {.name = "goesRound",
     .label = "Goes round",
     .get = GetGoesRound,
     .set = SetGoesRound,
     .format = "goes round %.0f",
     .integer = true,
     .tooltip = "For turns, where 0 and 1 are the same place: it takes the short way there.",
     .undo = "Turn On Goes Round",
     .kind = ParamKind::Checkbox,
     .undoOff = "Turn Off Goes Round"},
};

constexpr const char* kOutputHelp[] = {
    "The number on its way there. Wire it into a slider, like a Camera's Turn."};

constexpr NodeHelp kHelp{
    .what = "Makes a number glide to its new value instead of jumping there.",
    .next = "Wire a Counter in, and this into a setting, to move it on each beat.",
    .outputs = kOutputHelp,
};

/// The number this frame: where last frame's glide has got to, so it follows its input with no lag.
auto SmoothSignal(const Node& node, const SignalInputs& inputs) -> float
{
    const Glide now =
        GlideOn(LastGlide(inputs, node.id), ParamsOf<SmoothParams>(node), inputs.seconds);
    return static_cast<float>(now.value);
}

void CheckSmooth(const Node& node, std::vector<GraphError>& errors)
{
    const auto& params = ParamsOf<SmoothParams>(node);

    CheckRange(errors, node, "the input's number", params.input, 0.0, 1.0, "0 and 1");
    CheckRange(errors, node, "the time up", params.timeUp, 0.0, kLongestTime, "0 and 5 seconds");
    CheckRange(errors, node, "the time down", params.timeDown, 0.0, kLongestTime,
               "0 and 5 seconds");
    CheckRange(errors, node, "the bounce", params.bounce, 0.0, 1.0, "0 and 1");
}

void WriteSmooth(const Node& node, nlohmann::json& object)
{
    const auto& params = ParamsOf<SmoothParams>(node);

    object["input"] = params.input;
    object["timeUp"] = params.timeUp;
    object["timeDown"] = params.timeDown;
    object["bounce"] = params.bounce;
    object["goesRound"] = params.goesRound;
}

void ReadSmooth(const nlohmann::json& object,
                Node& node,
                const std::string& path,
                std::vector<Issue>& issues)
{
    auto& params = ParamsOf<SmoothParams>(node);

    ReadField(object, "input", params.input, path, issues);
    ReadField(object, "timeUp", params.timeUp, path, issues);
    ReadField(object, "timeDown", params.timeDown, path, issues);
    ReadField(object, "bounce", params.bounce, path, issues);
    ReadField(object, "goesRound", params.goesRound, path, issues);
}

} // namespace

auto SmoothDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Smooth;
    def.jsonName = "smooth";
    def.idPrefix = "smooth";
    def.displayName = "Smooth";
    def.help = kHelp;
    def.defaults = SmoothParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Number; };
    def.params = kParams;
    def.checkParams = CheckSmooth;
    def.signal = SmoothSignal;
    def.write = WriteSmooth;
    def.read = ReadSmooth;
    return def;
}

} // namespace gv::model::nodes
