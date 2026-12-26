// The Scene pane: the selected scene's Go Live button, name, MIDI CC value and beat hits. Its presets, video and
// wiring are edited on the Graph instead.

#include "app/Help.hpp"
#include "app/PaneHelp.hpp"
#include "app/Shell.hpp"

#include "app/ShellPanels.hpp"
#include "app/Widgets.hpp"
#include "app/nodes/ValueSlider.hpp"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <string>

namespace gv::app {

namespace {

/// Edits one field of one scene: copies the show, changes the scene and hands it to the document. Edits to the
/// same scene and field coalesce until EndIfReleased (or an explicit EndEdit) closes them.
class SceneFieldEditor
{
public:
    SceneFieldEditor(const model::Performance& performance, int index, AppActions& actions)
        : m_performance(performance), m_index(index), m_key(performance.scenes[static_cast<size_t>(index)].id), m_actions(actions)
    {
    }

    template <typename ChangeScene>
    void Change(const char* label, const char* field, ChangeScene&& change) const
    {
        auto edited = m_performance;
        change(edited.scenes[static_cast<size_t>(m_index)]);
        m_actions.Edit(std::move(edited), label, std::string(field) + ":" + m_key);
    }

    /// Ends the coalesced edit once the last item (a field or slider) is let go.
    void EndIfReleased() const
    {
        if (ImGui::IsItemDeactivatedAfterEdit())
            m_actions.EndEdit();
    }

    void End() const { m_actions.EndEdit(); }

private:
    const model::Performance& m_performance;
    int m_index;
    std::string m_key; //!< Coalescing keys are per scene and field.
    AppActions& m_actions;
};

/// Go Live (disabled while live) and "Scene 3 of 12".
void DrawGoLiveRow(const ShellState& state, AppActions& actions, int index)
{
    const bool isLive = state.engine->LiveScene() == index;
    ImGui::BeginDisabled(isLive);
    if (ImGui::Button(isLive ? "Live" : "Go Live", ImVec2(110, 0)))
        actions.Trigger(index);

    ImGui::EndDisabled();
    ExplainItem(help::WithNow(help::kGoLive, isLive ? "It's live already." : ""));

    ImGui::SameLine();
    ImGui::TextColored(kDim, "Scene %d of %zu", index + 1, state.document->Get().scenes.size());
    ExplainItemWithOption(help::kScenePosition);
}

/// The scene's name and CC value, with a warning when another scene has the same CC value.
void DrawSceneNameAndCc(const model::Performance& performance, int index, const SceneFieldEditor& editor)
{
    const auto& scene = performance.scenes[static_cast<size_t>(index)];
    ImGui::SeparatorText("Scene");
    std::string name = scene.name;
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##name", scene.id.c_str(), &name))
        editor.Change("Rename Scene", "name", [&](model::Scene& s) { s.name = name; });
    editor.EndIfReleased();
    ExplainItemWithOption(help::kSceneName);

    int cc = scene.cc20Value;
    ImGui::SetNextItemWidth(120);
    if (ImGui::InputInt("MIDI CC 20 value", &cc))
    {
        cc = std::clamp(cc, 0, 127);
        editor.Change("Change CC Value", "cc", [&](model::Scene& s) { s.cc20Value = cc; });
    }
    editor.EndIfReleased();
    ExplainItem(help::kSceneCc);
    for (int other = 0; other < static_cast<int>(performance.scenes.size()); ++other)
    {
        if (other != index && performance.scenes[static_cast<size_t>(other)].cc20Value == scene.cc20Value)
        {
            ImGui::TextColored(kRed, "Also used by \"%s\": change one before saving.", performance.scenes[static_cast<size_t>(other)].DisplayName().c_str());
            break;
        }
    }
}

/// Which beats get a hit.
void DrawBeatHitTiming(const model::BeatHit& hit, const SceneFieldEditor& editor)
{
    constexpr const char* kNames[] = {"Every beat", "Every 2 beats", "Every bar"};
    constexpr HelpText kHelp[] = {help::kEveryBeat, help::kEveryTwoBeats, help::kEveryBar};
    int every = static_cast<int>(hit.every);
    ImGui::SetNextItemWidth(-90);

    const bool changed = ChooseFromList("When", every, kNames, kHelp, help::kBeatHitWhen);

    if (!changed)
        return;

    editor.Change("Change Beat Hit Timing", "beat-hit-every", [&](model::Scene& s) {
        s.beatHit.every = static_cast<model::BeatHitEvery>(every);
    });
    editor.End();
}

/// Which part of the sound a hit stands in for.
void DrawBeatHitSound(const model::BeatHit& hit, const SceneFieldEditor& editor)
{
    constexpr const char* kNames[] = {"Kick (bass)", "Snare (mid and treble)",
                                      "Burst (every band)"};
    constexpr HelpText kHelp[] = {help::kKickHit, help::kSnareHit, help::kBurstHit};
    int sound = static_cast<int>(hit.sound);
    ImGui::SetNextItemWidth(-90);

    const bool changed = ChooseFromList("Sound", sound, kNames, kHelp, help::kBeatHitSound);

    if (!changed)
        return;

    editor.Change("Change Beat Hit Sound", "beat-hit-sound", [&](model::Scene& s) {
        s.beatHit.sound = static_cast<model::BeatHitSound>(sound);
    });
    editor.End();
}

/// How strong each hit is.
void DrawBeatHitStrength(const model::BeatHit& hit, const SceneFieldEditor& editor)
{
    float strength = hit.strength;
    ImGui::SetNextItemWidth(-90);

    if (DrawValueSlider("Strength", strength, 0.f, 1.f, "%.2f"))
        editor.Change("Change Beat Hit Strength", "beat-hit-strength",
                      [&](model::Scene& s) { s.beatHit.strength = strength; });

    editor.EndIfReleased();

    ExplainItem(help::kBeatHitStrength);
}

/// When the hit lands, which sound and how strong.
void DrawBeatHitChoices(const model::BeatHit& hit, const SceneFieldEditor& editor)
{
    DrawBeatHitTiming(hit, editor);
    DrawBeatHitSound(hit, editor);
    DrawBeatHitStrength(hit, editor);
}

/// Why no hits land right now, if they don't.
void DrawBeatHitClockNote(const ShellState& state, const model::BeatHit& hit)
{
    const auto clock = state.midi != nullptr ? state.midi->Clock() : io::ClockState();
    if (!clock.receiving || !clock.running)
        ImGui::TextColored(kDim, "No hits now: the MIDI clock isn't running.");
    else if (hit.every != model::BeatHitEvery::Beat && !clock.positionKnown)
        ImGui::TextColored(kDim, "Counting from the clock's start: no song position, so hits may not land on the bar's first beat.");
}

void DrawBeatHits(const ShellState& state,
                  const model::BeatHit& hit,
                  const SceneFieldEditor& editor)
{
    ImGui::SeparatorText("Beat hits");
    bool hitEnabled = hit.enabled;
    const bool toggled = ImGui::Checkbox("Add a hit on the clock's beats", &hitEnabled);
    ExplainItem(help::kBeatHits);

    if (toggled)
    {
        const char* undo = hitEnabled ? "Enable Beat Hits" : "Disable Beat Hits";
        editor.Change(undo, "beat-hit", [&](model::Scene& s) { s.beatHit.enabled = hitEnabled; });
        editor.End();
    }

    if (!hit.enabled)
        return;
    DrawBeatHitChoices(hit, editor);
    DrawBeatHitClockNote(state, hit);
}

} // namespace

void Shell::DrawSceneProperties(ShellState& state, AppActions& actions)
{
    ImGui::Begin(kProperties);
    ExplainPane(help::kScenePane);
    const auto& performance = state.document->Get();
    const int index = *state.selectedScene;
    if (index < 0 || index >= static_cast<int>(performance.scenes.size()))
    {
        ImGui::TextColored(kDim, "Select a scene to edit it.");
        ImGui::End();
        return;
    }
    const SceneFieldEditor editor(performance, index, actions);
    DrawGoLiveRow(state, actions, index);
    DrawSceneNameAndCc(performance, index, editor);
    DrawBeatHits(state, performance.scenes[static_cast<size_t>(index)].beatHit, editor);
    ImGui::Spacing();
    DimTextWrapped("Presets, video and how they're wired: the Graph panel.");
    ImGui::End();
}

} // namespace gv::app
