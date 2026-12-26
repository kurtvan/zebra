#pragma once

// What a node is for, in plain words, for someone who has never used a visual tool. Each node type's texts are
// in its own file, beside its definition (NodeDef::help); the canvas's help box and the Add menu show them.
//
// How to write one: say what it does to the picture or the sound, in everyday words, one idea a sentence and
// about 25 words in all. tests/nodes/test_node_help.cpp checks every type, input and output has one.

#include <span>

namespace gv::model {

struct Node;

struct NodeHelp {
    const char* what{""}; //!< What it does: one or two short sentences.
    const char* next{""}; //!< What to wire into it, or it into: one sentence.
    /// What each input is for, by index. The last stands for every input after it.
    std::span<const char* const> inputs{};
    /// What comes out, in pin order. The last stands for every output after it.
    std::span<const char* const> outputs{};
    /// What each target input is for, from kFirstTargetInput on.
    std::span<const char* const> targets{};
};

/// `node`'s help: its type's, or the one for what the node is set to do (NodeDef::helpFor).
auto HelpFor(const Node& node) -> NodeHelp;
/// What input `input` is for, or "" if the type has no text for it.
auto InputHelp(const Node& node, int input) -> const char*;
/// What output `output` gives, or "" if the type has no text for it.
auto OutputHelp(const Node& node, int output = 0) -> const char*;

/// Outputs that say the same whichever node they're on.
inline constexpr const char* kPictureOutputHelp[] = {
    "The picture it makes. Wire it into the Viewport, an effect or a Blend."};
inline constexpr const char* kObjectOutputHelp[] = {
    "This 3D object. Wire it into a Camera, or into a Transform first to move it."};
inline constexpr const char* kFieldOutputHelp[] = {
    "A number at every point. Wire it into Draw field to see it as a picture."};
inline constexpr const char* kSwitchOutputHelp[] = {
    "On or off now. Wire it into a checkbox, a choice or a Particles' Burst."};

/// What an effect's input and output are for.
inline constexpr const char* kEffectInputHelp[] = {
    "The picture to change: a video, a preset, a Camera or any other."};
inline constexpr const char* kEffectOutputHelp[] = {
    "The changed picture. Wire it into the Viewport, another effect or a Blend."};

} // namespace gv::model
