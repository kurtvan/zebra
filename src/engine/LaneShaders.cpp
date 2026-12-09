// The ISF and field shaders on a lane: compiled once for every hosted scene's plan that draws them,
// reported back to the engine, kept as a last good version while an edit doesn't compile, then dropped.

#include "engine/Lane.hpp"

#include "common/log.hpp"
#include "engine/LaneShared.hpp"

#include <algorithm>

namespace gv::engine {

void Lane::CompileShaders(const LanePlan& plan)
{
    for (const std::vector<VideoStep>* steps : AllSteps(plan))
    {
        for (const auto& step : *steps)
        {
            if (!step.isf || m_programs.contains(step.isf->shader))
                continue;
            const auto start = Clock::now();
            LaneEvent event;
            event.type = LaneEvent::Type::ShaderCompiled;
            event.lane = m_id;
            event.shaderPath = step.isf->path.string();
            event.error = CompileIsf(m_programs, step.isf->shader, LastGoodShader(step.isf->path));
            event.ok = event.error.empty();
            event.prepareMs = MillisecondsSince(start);
            if (!event.ok)
                GV_LOG_WARN(kLogCategory, "lane %d: ISF shader didn't compile: %s: %s", m_id, event.shaderPath.c_str(), event.error.c_str());
            m_sink(std::move(event));
        }
    }
}

void Lane::CompileFieldShaders(const LanePlan& plan, IsfNodeBuffers& buffers)
{
    for (const std::vector<VideoStep>* steps : AllSteps(plan))
    {
        for (const auto& step : *steps)
        {
            if (!step.field)
                continue;
            auto shader = FieldShaderFor(m_fieldShaders, *step.field);
            if (!shader->Ok())
                GV_LOG_WARN(kLogCategory, "lane %d: field node %s didn't compile: %s", m_id, step.field->node.c_str(), shader->Error().c_str());
            buffers.fields[step.field->node].Use(std::move(shader));
        }
    }
}

auto Lane::LastGoodShader(const std::filesystem::path& path) const -> std::shared_ptr<const isf::IsfShader>
{
    for (const auto& [id, hosted] : m_instances)
    {
        for (const std::vector<VideoStep>* steps : AllSteps(hosted.plan))
        {
            for (const auto& step : *steps)
            {
                const auto program = step.isf && step.isf->path == path ? m_programs.find(step.isf->shader) : m_programs.end();
                if (program != m_programs.end() && program->second->Ok())
                    return step.isf->shader;
            }
        }
    }
    return nullptr;
}

void Lane::DropUnusedPrograms()
{
    // A field shader only the cache holds is drawn by no Draw field.
    std::erase_if(m_fieldShaders, [](const auto& entry) { return entry.second.use_count() == 1; });
    std::erase_if(m_programs, [&](const auto& entry) {
        return std::none_of(m_instances.begin(), m_instances.end(), [&](const auto& hosted) {
            const auto all = AllSteps(hosted.second.plan);
            return std::any_of(all.begin(), all.end(), [&](const std::vector<VideoStep>* steps) {
                return DrawsIsf(*steps, [&](const IsfStep& isf) { return isf.shader == entry.first; });
            });
        });
    });
}

} // namespace gv::engine
