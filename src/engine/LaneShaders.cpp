// The ISF and field shaders on a lane: compiled once for every hosted scene's plan that draws them,
// reported back to the engine, kept as a last good version while an edit doesn't compile, then
// dropped when no hosted scene draws them.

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
            const bool needsCompiling = step.isf && !m_programs.contains(step.isf->shader);

            if (needsCompiling)
                CompileIsfShader(*step.isf);
        }
    }
}

void Lane::CompileIsfShader(const IsfStep& isf)
{
    const auto start = Clock::now();

    LaneEvent event;
    event.type = LaneEvent::Type::ShaderCompiled;
    event.lane = m_id;
    event.shaderPath = isf.path.string();
    event.error = CompileIsf(m_programs, isf.shader, LastGoodShader(isf.path));
    event.ok = event.error.empty();
    event.prepareMs = MillisecondsSince(start);

    if (!event.ok)
    {
        GV_LOG_WARN(kLogCategory, "lane %d: ISF shader didn't compile: %s: %s", m_id,
                    event.shaderPath.c_str(), event.error.c_str());
    }

    m_sink(std::move(event));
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
            {
                GV_LOG_WARN(kLogCategory, "lane %d: field node %s didn't compile: %s", m_id,
                            step.field->node.c_str(), shader->Error().c_str());
            }

            buffers.fields[step.field->node].Use(std::move(shader));
        }
    }
}

void Lane::CompileCameraShaders(const LanePlan& plan, IsfNodeBuffers& buffers)
{
    for (const std::vector<VideoStep>* steps : AllSteps(plan))
    {
        for (const auto& step : *steps)
        {
            if (!step.camera)
                continue;

            const CameraStep& camera = *step.camera;
            auto shader = scene3d::FieldSurfacesShaderFor(m_cameraShaders, camera.scene);
            const bool failed = shader != nullptr && !shader->Ok();

            if (failed)
            {
                GV_LOG_WARN(kLogCategory,
                            "lane %d: Camera %s: its field objects didn't compile: %s", m_id,
                            camera.node.c_str(), shader->Error().c_str());
            }

            buffers.cameras[camera.node].UseFieldShader(std::move(shader));
            CompilePushShaders(camera, buffers);
        }
    }
}

void Lane::CompilePushShaders(const CameraStep& camera, IsfNodeBuffers& buffers)
{
    for (const scene3d::ParticleStream& stream : camera.scene.particles)
    {
        auto shader = scene3d::ParticlePushShaderFor(m_pushShaders, stream);
        const bool failed = shader != nullptr && !shader->Ok();

        if (failed)
        {
            GV_LOG_WARN(kLogCategory,
                        "lane %d: Particles %s: the field in Push didn't compile, so it doesn't "
                        "push them",
                        m_id, stream.nodeId.c_str());
        }

        buffers.particles[stream.nodeId].PushWith(std::move(shader), stream);
    }
}

void Lane::CompilePicturePushShaders(const LanePlan& plan, IsfNodeBuffers& buffers)
{
    for (const std::vector<VideoStep>* steps : AllSteps(plan))
    {
        for (const auto& step : *steps)
        {
            if (!step.push)
                continue;

            auto shader = PicturePushShaderFor(m_picturePushShaders, *step.push);

            if (!shader->Ok())
            {
                GV_LOG_WARN(kLogCategory, "lane %d: Push picture %s didn't compile: %s", m_id,
                            step.push->node.c_str(), shader->Error().c_str());
                continue;
            }

            buffers.pushes[step.push->node] = std::move(shader);
        }
    }
}

auto Lane::LastGoodShader(const std::filesystem::path& path) const
    -> std::shared_ptr<const isf::IsfShader>
{
    for (const auto& [id, hosted] : m_instances)
    {
        for (const std::vector<VideoStep>* steps : AllSteps(hosted.plan))
        {
            for (const auto& step : *steps)
            {
                const bool sameFile = step.isf && step.isf->path == path;

                if (!sameFile)
                    continue;

                const auto program = m_programs.find(step.isf->shader);
                const bool works = program != m_programs.end() && program->second->Ok();

                if (works)
                    return step.isf->shader;
            }
        }
    }

    return nullptr;
}

void Lane::DropUnusedPrograms()
{
    // A shader only the cache holds is drawn by no node.
    const auto onlyCached = [](const auto& entry) { return entry.second.use_count() == 1; };
    std::erase_if(m_fieldShaders, onlyCached);
    std::erase_if(m_cameraShaders, onlyCached);
    std::erase_if(m_pushShaders, onlyCached);
    std::erase_if(m_picturePushShaders, onlyCached);

    std::erase_if(m_programs,
                  [&](const auto& entry) { return !AnyInstanceDrawsShader(entry.first); });
}

auto Lane::AnyInstanceDrawsShader(const std::shared_ptr<const isf::IsfShader>& shader) const -> bool
{
    const auto drawsShader = [&](const IsfStep& isf) { return isf.shader == shader; };

    for (const auto& [id, hosted] : m_instances)
    {
        const auto all = AllSteps(hosted.plan);
        const bool draws =
            std::any_of(all.begin(), all.end(), [&](const std::vector<VideoStep>* steps) {
                return DrawsIsf(*steps, drawsShader);
            });

        if (draws)
            return true;
    }

    return false;
}

} // namespace gv::engine
