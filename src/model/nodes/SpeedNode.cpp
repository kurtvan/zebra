// The Speed node: a number that keeps moving, adding its speed up frame by frame, so the speed can
// change without a jump. Its canvas UI is app/nodes/SpeedNode.cpp.

#include "model/nodes/SpeedNode.hpp"

#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <cmath>

namespace gv::model {

namespace {

/// `value` brought into 0 up to `span`.
auto WrappedTo(double value, double span) -> double
{
    const double wrapped = value - std::floor(value / span) * span;

    // A hair below 0 rounds up to `span` itself, which is 0 again.
    return wrapped < span ? wrapped : 0.0;
}

/// There and back is a circle twice as long: 0..1 on the way there, 1..2 on the way back.
auto BounceOn(Travel from, double distance) -> Travel
{
    const double along = from.turnedBack ? 2.0 - from.place : from.place;
    const double moved = WrappedTo(along + distance, 2.0);

    from.turnedBack = moved >= 1.0;
    from.place = from.turnedBack ? 2.0 - moved : moved;

    return from;
}

/// Where a Speed node starts: at 0, or for Stop going backwards at the other end.
auto StartTravel(const SpeedParams& params, double seconds) -> Travel
{
    const bool stopsBackwards = params.atEnd == SpeedEnd::Stop && params.speed < 0.0f;

    return {stopsBackwards ? 1.0 : 0.0, false, seconds};
}

} // namespace

auto MoveOn(const Travel& from, double speed, double step, SpeedEnd end) -> Travel
{
    const double distance = speed * step;
    Travel next = from;
    next.seconds += step;

    // Standing still changes nothing at all, not even by rounding.
    if (distance == 0.0 || !std::isfinite(distance))
        return next;

    if (end == SpeedEnd::ThereAndBack)
        return BounceOn(next, distance);

    const double moved = from.place + distance;
    next.place = end == SpeedEnd::Stop ? std::clamp(moved, 0.0, 1.0) : WrappedTo(moved, 1.0);
    next.turnedBack = false;

    return next;
}

auto TravelOn(const std::optional<Travel>& last, const SpeedParams& params, double seconds)
    -> Travel
{
    if (!last || params.startAgain >= 0.5f)
        return StartTravel(params, seconds);

    const double step = std::max(0.0, seconds - last->seconds);
    Travel next = MoveOn(*last, params.speed, step, params.atEnd);
    next.seconds = seconds;

    return next;
}

auto LastTravel(const SignalInputs& inputs, const std::string& node) -> std::optional<Travel>
{
    const auto last = inputs.travels.find(node);

    if (last == inputs.travels.end())
        return std::nullopt;

    return last->second;
}

} // namespace gv::model

namespace gv::model::nodes {

namespace {

constexpr float kFastest = 4.0f;
constexpr const char* kEndNames[] = {"goRound", "thereAndBack", "stop"}; // by SpeedEnd
constexpr const char* kEndLabels[] = {"Go round", "There and back", "Stop"};

auto GetSpeed(const Node& node, const ParamDef&) -> float
{
    return ParamsOf<SpeedParams>(node).speed;
}

void SetSpeed(Node& node, const ParamDef&, float value)
{
    ParamsOf<SpeedParams>(node).speed = value;
}

auto GetAtEnd(const Node& node, const ParamDef&) -> float
{
    return static_cast<float>(ParamsOf<SpeedParams>(node).atEnd);
}

void SetAtEnd(Node& node, const ParamDef&, float value)
{
    ParamsOf<SpeedParams>(node).atEnd = static_cast<SpeedEnd>(std::lround(value));
}

auto GetStartAgain(const Node& node, const ParamDef&) -> float
{
    return ParamsOf<SpeedParams>(node).startAgain;
}

void SetStartAgain(Node& node, const ParamDef&, float value)
{
    ParamsOf<SpeedParams>(node).startAgain = value;
}

constexpr ParamDef kParams[] = {
    {.name = "speed",
     .label = "Speed",
     .low = -kFastest,
     .high = kFastest,
     .get = GetSpeed,
     .set = SetSpeed,
     .format = "%.2f turns/s",
     .tooltip = "Turns a second; below 0 goes backwards. Faster when loud, never backwards: "
                "wire in an Envelope, set 1, amount 0.25, for 0 to 2 turns.",
     .undo = "Change Speed"},
    {.name = "atEnd",
     .label = "At the end",
     .high = 2.0f,
     .get = GetAtEnd,
     .set = SetAtEnd,
     .integer = true,
     .tooltip = "Go round jumps back to the other end, for turns. There and back turns round. "
                "Stop stays at the end.",
     .undo = "Change Speed At The End",
     .kind = ParamKind::Choice,
     .options = kEndLabels},
    {.name = "startAgain",
     .label = "Start again",
     .get = GetStartAgain,
     .set = SetStartAgain,
     .tooltip = "Wire a Threshold or a Beat's Pulse in: each time it turns on, it goes back to "
                "the start.",
     .undo = "Change Speed Start Again",
     .kind = ParamKind::Event},
};

constexpr const char* kOutputHelp[] = {
    "Where it has got to, from 0 to 1. Wire it into a Transform's Rotate, at amount 1, to spin."};

constexpr NodeHelp kHelp{
    .what = "A number that keeps moving, at a speed you can change without a jump.",
    .next = "Wire this into a Transform's Rotate Y to spin. Hover Speed for more.",
    .outputs = kOutputHelp,
};

auto SpeedSignal(const Node& node, const SignalInputs& inputs) -> float
{
    const Travel now =
        TravelOn(LastTravel(inputs, node.id), ParamsOf<SpeedParams>(node), inputs.seconds);

    return static_cast<float>(now.place);
}

void CheckSpeed(const Node& node, std::vector<GraphError>& errors)
{
    const auto& params = ParamsOf<SpeedParams>(node);

    CheckRange(errors, node, "the speed", params.speed, -kFastest, kFastest,
               "-4 and 4 turns a second");
}

void WriteSpeed(const Node& node, nlohmann::json& object)
{
    const auto& params = ParamsOf<SpeedParams>(node);

    object["speed"] = params.speed;
    object["atEnd"] = kEndNames[static_cast<size_t>(params.atEnd)];
}

void ReadAtEnd(const nlohmann::json& object,
               SpeedEnd& atEnd,
               const std::string& path,
               std::vector<Issue>& issues)
{
    std::string name = kEndNames[0];
    ReadField(object, "atEnd", name, path, issues);
    const auto* found = std::ranges::find(kEndNames, name);

    if (found == std::end(kEndNames))
    {
        issues.push_back(
            JsonError(path + "/atEnd",
                      "unknown ending \"" + name + "\" (expected goRound, thereAndBack or stop)"));
        return;
    }

    atEnd = static_cast<SpeedEnd>(found - std::begin(kEndNames));
}

void ReadSpeed(const nlohmann::json& object,
               Node& node,
               const std::string& path,
               std::vector<Issue>& issues)
{
    auto& params = ParamsOf<SpeedParams>(node);

    ReadField(object, "speed", params.speed, path, issues);
    ReadAtEnd(object, params.atEnd, path, issues);
}

} // namespace

auto SpeedDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Speed;
    def.jsonName = "speed";
    def.idPrefix = "speed";
    def.displayName = "Speed";
    def.help = kHelp;
    def.defaults = SpeedParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Number; };
    def.params = kParams;
    def.checkParams = CheckSpeed;
    def.signal = SpeedSignal;
    def.write = WriteSpeed;
    def.read = ReadSpeed;

    return def;
}

} // namespace gv::model::nodes
