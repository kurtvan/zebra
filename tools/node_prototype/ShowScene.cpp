// Reads a show's scene through a NodeContext with no app behind it. See ShowScene.hpp.

#include "ShowScene.hpp"

#include "app/ReadSceneBlocks.hpp"
#include "app/nodes/ColourPicker.hpp"
#include "graphview/LayOut.hpp"
#include "model/PerformanceJson.hpp"

#include <cstdio>
#include <random>
#include <utility>

namespace gv::prototype {

namespace {

/// What nodes hear when nothing plays, no window is open and there's no library.
class QuietContext final : public app::NodeContext
{
public:
    QuietContext(const model::Performance& show, double seconds)
        : m_show(show)
        , m_inputs{.seconds = seconds}
    {
    }

    using Node = model::Node;
    using Path = std::filesystem::path;
    using VideoIs = std::optional<std::pair<bool, std::string>>;

    // Kept short, as LevelContext is: one answer a line.
    // clang-format off
    auto Performance() const -> const model::Performance& override { return m_show; }
    auto SceneGraph() const -> const model::Graph& override { return m_show.scenes[0].graph; }
    auto Signals() const -> model::SignalValues override
    { return model::EvaluateSignals(SceneGraph(), m_inputs); }
    auto SignalInputs() const -> model::SignalInputs override { return m_inputs; }

    auto Live() const -> bool override { return false; }
    auto IsLivePreset(const Node&) const -> bool override { return false; }
    auto IsLiveVideo(const Node&) const -> bool override { return false; }
    auto SceneReady() const -> bool override { return true; }
    auto VideoState(const Node&) const -> VideoIs override { return std::nullopt; }
    auto Switcher(const Node&) const -> std::optional<engine::SwitcherState> override
    { return std::nullopt; }
    auto ParticlesAlive(const Node&) const -> std::optional<int> override { return std::nullopt; }
    auto FileExists(const Path& path) const -> bool override
    { return std::filesystem::exists(path); }
    auto NodeError(const Node&) const -> std::string override { return {}; }
    auto TexturesOf(const Path&) -> const std::vector<std::string>& override { return m_none; }
    auto NodePicture(const Node&) const -> std::optional<app::NodePictureView> override
    { return std::nullopt; }
    auto Thumbnail(const Path&, ImVec2, ImVec2) -> unsigned int override { return 0; }
    auto IsFavourite(const Path&) const -> std::optional<bool> override { return std::nullopt; }
    auto FavouriteIds() const -> const std::set<std::string>& override { return m_noIds; }
    auto PresetLibrary() const -> const library::Library* override { return nullptr; }
    auto Random() -> std::mt19937& override { return m_random; }
    auto SyphonServers() -> std::vector<app::SyphonServer> override { return {}; }
    auto PresetBrowser(const Node&) -> app::PresetBrowserState& override { return m_browser; }
    auto IsFoldOpen(const Node&, const std::string&) const -> bool override { return false; }
    auto ShowsColourRows() const -> bool override { return false; }
    auto ColourPicker() -> app::ColourPickerState& override { return m_colourPicker; }

    // Edits, playing and drawing: there are none.
    void Edit(const Node&, const char*, const char*, const std::function<void(Node&)>&) override {}
    void EditOnce(const Node&, const char*, const std::function<void(Node&)>&) override {}
    void EndEditIfReleased() override {}
    void EndEdit() override {}
    void EditGraph(const std::function<void(model::Graph&)>&, const char*) override {}
    void ShowErrors(std::vector<model::GraphError>) override {}
    void EditPerformance(const std::function<void(model::Performance&, model::Graph&)>&,
                         const char*) override {}
    void ToggleFavourite(const Path&) override {}
    auto ChooseFile(const char*, const std::vector<std::string>&) -> std::optional<Path> override
    { return std::nullopt; }
    void Reveal(const Path&) override {}
    void ToggleSwitcherHold(const Node&, int) override {}
    void ResumeSwitcher(const Node&) override {}
    void GoLiveOnInput(const Node&, int) override {}
    void ResetShader(const Node&) override {}
    auto InputRow(const Node&, const app::InputSpec&) -> app::RowClick override
    { return app::RowClick::None; }
    void ParamPin(const Node&, const app::InputSpec&) override {}
    void OpenPopup(const Node&, int) override {}
    void Explain(const app::HelpText&) override {}
    auto Wheel(ImVec2, ImVec2) -> float override { return 0.f; }
    void ToggleFold(const Node&, const std::string&) override {}
    void NoteClosedFoldRow(const Node&, const std::string&) override {}
    // clang-format on

private:
    const model::Performance& m_show;
    model::SignalInputs m_inputs;
    std::vector<std::string> m_none{};
    std::set<std::string> m_noIds{};
    std::mt19937 m_random{1};
    app::PresetBrowserState m_browser{};
    app::ColourPickerState m_colourPicker{};
};

} // namespace

ShowScene::ShowScene(model::Performance show)
    : m_show(std::move(show))
{
}

auto ShowScene::Open(const std::filesystem::path& file, int place) -> std::optional<ShowScene>
{
    auto read = model::LoadPerformance(file);
    const bool hasScene = place >= 0 && place < static_cast<int>(read.performance.scenes.size());
    if (!read.ok || !hasScene)
    {
        std::fprintf(stderr, "gv_node_prototype: can't open scene %d of %s\n", place, file.c_str());
        return std::nullopt;
    }

    model::Scene scene = std::move(read.performance.scenes[static_cast<std::size_t>(place)]);
    read.performance.scenes = {std::move(scene)};
    return ShowScene(std::move(read.performance));
}

auto ShowScene::At(double seconds) const -> graphview::Graph
{
    QuietContext context(m_show, seconds);
    return graphview::LayOut(app::ReadSceneBlocks(context));
}

} // namespace gv::prototype
