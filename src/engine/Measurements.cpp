#include "engine/Measurements.hpp"

#include "model/nodes/NodeDef.hpp"

#include <algorithm>
#include <array>

namespace gv::engine {

namespace {

/// Sets the warm-up or live time of `times`. True when that's the first warm-up over budget.
auto Record(double& ms, double frameMs) -> bool
{
    const bool first = ms < 0.0;
    ms = frameMs;
    return first && frameMs > kFrameBudgetMs;
}

/// "a shader", "2 shaders"; "" for none.
auto Count(int count, const char* one, const char* many) -> std::string
{
    if (count == 0)
        return {};

    return count == 1 ? std::string(one) : std::to_string(count) + " " + many;
}

} // namespace

auto Measurements::EntryKey(const std::string& scene, int item) -> std::string
{
    return scene + "#" + std::to_string(item);
}

auto Measurements::Measured(const std::string& entry, double frameMs, bool live, const std::string& preset) -> bool
{
    Times& times = m_entries[entry];
    if (!preset.empty())
        (live ? m_presets[preset].liveMs : m_presets[preset].warmMs) = frameMs;
    if (!live)
    {
        times.liveMs = -1.0; // prepared again, maybe drawing something else: its live time starts over
        return Record(times.warmMs, frameMs);
    }
    times.liveMs = frameMs;
    return frameMs > kFrameBudgetMs && m_heavyLive.insert(entry).second;
}

auto Measurements::Warmed(const std::string& preset, double frameMs) -> bool
{
    m_presetErrors.erase(preset);
    return Record(m_presets[preset].warmMs, frameMs);
}

void Measurements::EnteredLive()
{
    m_heavyLive.clear();
}

auto Measurements::Timing(const std::string& entry, const std::string& preset) const -> EntryTiming
{
    Times times;
    if (const auto it = m_entries.find(entry); it != m_entries.end())
        times = it->second;
    if (const auto it = m_presets.find(preset); times.warmMs < 0.0 && times.liveMs < 0.0 && !preset.empty() && it != m_presets.end())
        times = it->second;
    EntryTiming timing;
    timing.live = times.liveMs >= 0.0;
    timing.frameMs = timing.live ? times.liveMs : std::max(times.warmMs, 0.0);
    timing.heavy = timing.frameMs > kFrameBudgetMs;
    return timing;
}

void Measurements::NodeLoaded(const std::string& scene, const std::string& node, const std::string& file, const std::string& error)
{
    if (error.empty())
    {
        m_nodeErrors.erase({scene, node});
        m_presetErrors.erase(file);
        return;
    }
    if (!node.empty())
        m_nodeErrors[{scene, node}] = error;
    if (!file.empty())
        m_presetErrors[file] = error;
}

void Measurements::ShaderCompiled(const std::string& path, const std::string& error)
{
    if (error.empty())
        m_shaderErrors.erase(path);
    else
        m_shaderErrors[path] = error;
}

auto Measurements::NodeError(const std::string& scene, const model::Node& node) const -> std::string
{
    if (node.type == model::NodeType::IsfShader)
    {
        const auto it = m_shaderErrors.find(model::ParamsOf<model::IsfShaderParams>(node).path.string());
        return it != m_shaderErrors.end() ? it->second : std::string();
    }
    const auto it = m_nodeErrors.find({scene, node.id});
    return it != m_nodeErrors.end() ? it->second : std::string();
}

auto Measurements::EntryError(const model::Scene& scene, int item) const -> std::string
{
    if (item < 0 || item >= static_cast<int>(scene.entries.size()))
        return {};
    for (const auto& id : scene.entries[static_cast<size_t>(item)].nodes)
    {
        const model::Node* node = scene.graph.Find(id);
        if (node == nullptr)
            continue;
        if (const auto error = NodeError(scene.id, *node); !error.empty())
            return model::Label(*node) + ": " + error;
    }
    return {};
}

auto Measurements::Presets() const -> std::vector<PresetMeasurement>
{
    std::map<std::string, PresetMeasurement> byPath;
    for (const auto& [path, times] : m_presets)
        byPath[path] = {path, times.liveMs >= 0.0 ? times.liveMs : times.warmMs, {}};
    for (const auto& [path, error] : m_presetErrors)
        byPath[path] = {path, 0.0, error};
    std::vector<PresetMeasurement> result;
    for (auto& [path, measurement] : byPath)
        result.push_back(std::move(measurement));
    return result;
}

auto EntryContents(const model::Scene& scene, int item) -> std::string
{
    using model::NodeType;

    std::array<int, model::kNodeTypeCount> found{};
    const bool hasEntry = item >= 0 && item < static_cast<int>(scene.entries.size());

    if (hasEntry)
    {
        for (const auto& id : scene.entries[static_cast<size_t>(item)].nodes)
        {
            if (const model::Node* node = scene.graph.Find(id))
                found[static_cast<size_t>(node->type)]++;
        }
    }

    const auto countOf = [&](NodeType type) { return found[static_cast<size_t>(type)]; };
    const int fields = countOf(NodeType::DrawField) + countOf(NodeType::Raymarch);
    std::vector<std::string> parts;

    for (auto part :
         {Count(countOf(NodeType::MilkdropPreset), "a preset", "presets"),
          Count(countOf(NodeType::IsfShader), "a shader", "shaders"),
          Count(countOf(NodeType::VideoSource), "a video", "videos"),
          Count(countOf(NodeType::Image), "an image", "images"),
          Count(countOf(NodeType::Camera), "a 3D scene", "3D scenes"),
          Count(fields, "a field", "fields"), Count(countOf(NodeType::Text), "text", "texts")})
    {
        if (!part.empty())
            parts.push_back(std::move(part));
    }

    if (parts.empty())
        return "nothing";

    std::string words = parts.front();

    for (size_t i = 1; i < parts.size(); ++i)
        words += (i + 1 == parts.size() ? " and " : ", ") + parts[i];

    return words;
}

} // namespace gv::engine
