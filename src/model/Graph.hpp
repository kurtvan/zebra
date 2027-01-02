#pragma once

#include "model/Boxed.hpp"

#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace gv::model {

constexpr float kMaxContrast = 100.0f; //!< At ~50-100 the video becomes a hard split at mid-grey.
constexpr int kMaxPlaylistCount = 256; //!< Switcher inputs, and beat/bar interval counts.
constexpr double kMinPlaylistInterval = 1.0;
constexpr double kMaxPlaylistInterval = 3600.0;
constexpr double kMaxFadeSeconds = 60.0;
constexpr double kMaxFadeBeats = 64.0;
constexpr int kMaxGraphNodes = 256;

enum class VideoSourceType
{
    File,
    Syphon
};

/// How a file video's picture is fitted to the output canvas.
enum class VideoFit
{
    Fill,   //!< Covers the canvas, cropping the edges that don't fit.
    Fit,    //!< The whole picture, with black bars.
    Stretch //!< Stretched to the canvas shape.
};

constexpr double kMinVideoSpeed = 0.1;
constexpr double kMaxVideoSpeed = 4.0;

/// What a video source node shows. File sources with the same file, start and fit share one player, so a
/// scene switching to it carries on from where it was (its speed follows the scene on screen).
struct VideoSource
{
    VideoSourceType type{VideoSourceType::File};
    std::filesystem::path path; //!< File sources: the video file. While loading formats 2-6: a pool video's id.
    std::string name;           //!< File sources: a name given to the video; empty: the file name.
    std::string appName;        //!< Syphon sources: matched together with serverName (server UUIDs change per launch).
    std::string serverName;     //!< An empty name matches any; both empty connects to the first server found.
    double startSeconds{0.0};     //!< File sources: where playback starts, restarts and loops back to; >= 0.
    VideoFit fit{VideoFit::Fill}; //!< File sources.

    auto operator==(const VideoSource&) const -> bool = default;

    /// The video's name, else its file name.
    auto DisplayName() const -> std::string
    {
        return name.empty() ? path.stem().string() : name;
    }
};

/// What a switcher's (or old playlist's) interval counts.
enum class IntervalUnit
{
    Seconds,
    Beats, //!< MIDI clock beats.
    Bars,  //!< MIDI clock bars (4/4).
};

// --- Nodes ---------------------------------------------------------------------------------------

enum class NodeType
{
    VideoSource,
    Contrast,
    Saturation,
    LumaGate,
    Opacity,
    MilkdropPreset,
    Switcher,
    Viewport,
    IsfShader,
    Lfo,
    AudioIn,
    Envelope,
    Band,
    Math,
    Threshold,
    Logic,
    Box,
    Light,
    Camera,
    Position,
    Constant,
    FieldMath,
    Noise,
    DrawField,
    Octaves,
    Raymarch,
    FieldSpace,
    Expression,
    Group,
    Image,
    Beat,
    Invert,
    ColourKey,
    Blend,
    Sphere,
    Plane,
    Torus,
    Transform,
    JoinObjects,
    Particles,
    Text,
    Material,
    FieldShape,
    FieldGround,
    PlacePicture,
    Smooth,
    Speed,
    FieldDistance,
    Cells,
    Feedback,
    PushPicture,
    Count //!< Not a node type: how many there are. Add new types above it.
};
/// How many node types there are. Each has a definition (model/nodes/NodeDef.hpp).
constexpr int kNodeTypeCount = static_cast<int>(NodeType::Count);

/// What travels along a wire: a picture (a video's, an effect's, or a preset's finished frame), a number
/// (0..1 this frame, an LFO's, say) that moves a setting, or audio (the Setup panel's input, or one range of
/// it from a Band, for an Envelope to follow), or a 3D object (a Box, a Light, Particles) for a Camera. A wire joins two ports of the same kind; what the engine can't render yet is refused by the
/// picture rules in ValidateGraph.
enum class PortKind
{
    Picture,
    Number,
    Audio,
    /// A 3D object (a Box, or a Light: an object that gives off light, NodeDef::glows), for a Camera to see
    /// (scene3d/Scene3d.hpp describes what it sees).
    Scene3D,
    /// A field: a number at every point in space, as a recipe (field/FieldCompiler.hpp compiles it to a shader
    /// function), not data. Numbers never flow into it, only into its nodes' settings.
    Field
};

/// The video inputs of a preset node (Wire::toInput).
enum class PresetLayer
{
    Feedback = 0,        //!< Into the previous frame, before the preset's warp.
    BeforeComposite = 1, //!< After warp, waves and shapes; before the composite shader.
    OnTop = 2,           //!< Over the finished frame.
    Texture = 3,         //!< In place of one of the preset's textures (Wire::textureName).
};
constexpr int kPresetAudioInput = 4; //!< A preset's Audio input, after its layers: all it hears (nothing unwired).
constexpr int kPresetInputs = 5;

struct VideoSourceParams
{
    VideoSource source;
    bool restartOnEnter{true};
    bool loop{true}; //!< File sources. Off: plays to the end once and holds its last frame.
    double speed{1.0}; //!< File sources: kMinVideoSpeed..kMaxVideoSpeed, forward only. A param: wires move it.
    auto operator==(const VideoSourceParams&) const -> bool = default;
};
struct ContrastParams
{
    float contrast{1.0f}; //!< 0..kMaxContrast, 1 = unchanged.
    auto operator==(const ContrastParams&) const -> bool = default;
};
struct SaturationParams
{
    float saturation{1.0f}; //!< 0..2, 1 = unchanged, 0 = greyscale.
    auto operator==(const SaturationParams&) const -> bool = default;
};
struct LumaGateParams
{
    float threshold{0.0f}; //!< 0..1: pixels darker than this are cut (brighter ones when inverted).
    float softness{0.0f};  //!< 0..1: the edge's width, 0 = hard.
    bool invert{false};
    auto operator==(const LumaGateParams&) const -> bool = default;
};
/// Invert: flips a picture's colours (1 - rgb), its alpha kept.
struct InvertParams {
    float amount{1.0f}; //!< 0..1: 0 leaves the picture as it is, 1 fully inverts it.
    auto operator==(const InvertParams&) const -> bool = default;
};
/// Colour key: makes a range of colours transparent (or, inverted, keeps only it), picked by hue,
/// saturation and brightness (HSV). The defaults key out a green screen.
struct ColourKeyParams {
    float hue{1.0f / 3.0f};     //!< 0..1 around the colour wheel: the key colour (1/3 is green).
    float hueWidth{0.2f};       //!< 0..1 of the wheel: the band of hues around `hue` that's keyed.
    float saturationMin{0.25f}; //!< Greyer pixels aren't keyed: their hue is unsteady.
    float saturationMax{1.0f};
    float brightnessMin{0.15f}; //!< Darker pixels aren't keyed: in shadow every hue looks alike.
    float brightnessMax{1.0f};
    float softness{0.05f}; //!< 0..1: how far past each edge the key fades out; 0 = hard.
    bool invert{false};    //!< Keep only the range, cutting everything else.
    auto operator==(const ColourKeyParams&) const -> bool = default;
};
/// How a Blend node combines its two pictures. What each does: BlendModes (model/nodes/BlendNode.hpp).
enum class BlendMode
{
    Crossfade,
    OnTop,
    Add,
    Screen,
    Multiply,
    Difference,
    Subtract,
    Lighten,
    Darken,
    Overlay,
};
/// Blend: two pictures, A and B, made into one.
struct BlendParams {
    BlendMode mode{BlendMode::Crossfade};
    float amount{
        0.5f}; //!< 0..1: 0 shows A alone; Crossfade's 1 shows B alone, the others' all of B's effect.
    auto operator==(const BlendParams&) const -> bool = default;
};
/// How a Place picture node sizes what its crop leaves to the frame, before its scale.
enum class PlaceFit
{
    Off, //!< Left where it was, at its own size.
    Fill,
    Fit,
    Stretch,
};
/// Where a Place picture node puts its picture along one side of the frame.
enum class PlaceAlign
{
    Free,   //!< Where its scale leaves it.
    Low,    //!< Against the left or bottom edge.
    Middle, //!< In the centre.
    High,   //!< Against the right or top edge.
};
/// Place picture: a picture moved, scaled, turned and cropped on the frame, see-through round it.
/// What the settings do together: PlacePicture (model/PicturePlacement.hpp).
struct PlacePictureParams {
    PlaceFit fit{PlaceFit::Off};
    PlaceAlign alignX{PlaceAlign::Free};
    PlaceAlign alignY{PlaceAlign::Free};
    float moveX{0.0f};    //!< -1..1 frame widths to the right.
    float moveY{0.0f};    //!< -1..1 frame heights up.
    float scale{1.0f};    //!< 0..4: both ways.
    float width{1.0f};    //!< 0..4 times the scale, across only.
    float height{1.0f};   //!< 0..4 times the scale, up only.
    float angle{0.0f};    //!< -180..180 degrees anticlockwise.
    /// The point that stays put while it scales and turns, -0.5..0.5 of the frame from its middle.
    /// The picture fills the frame before that, so with Fit off these are its own edges too.
    float pivotX{0.0f};
    float pivotY{0.0f};
    float cropLeft{0.0f}; //!< 0..1 of the picture, cut off each side.
    float cropRight{0.0f};
    float cropTop{0.0f};
    float cropBottom{0.0f};
    auto operator==(const PlacePictureParams&) const -> bool = default;
};
/// What a Push picture shows where it would take its colour from past the picture's edge.
enum class PushEdges
{
    Stretch, //!< The colour at the edge.
    Wrap,    //!< The other side of the picture.
    Mirror,
    SeeThrough,
};
/// Push picture: a picture's pixels moved about, each by what two fields are there.
struct PushPictureParams {
    float sideways{0.0f}; //!< -1..1: the push to the right while no field is wired in.
    float up{0.0f};       //!< -1..1: likewise upwards.
    float amount{0.1f};   //!< 0..1: how far a push of 1 goes, in heights of the frame, both ways.
    PushEdges edges{PushEdges::Stretch};
    int block{0}; //!< Pixels: the side of the squares that move as one (kPushBlocks). 0: none.
    /// Not saved: which field inputs have a wire in, one bit each by input (FollowWires); their
    /// sliders are hidden.
    int wiredFields{0};
    auto operator==(const PushPictureParams&) const -> bool = default;
};
constexpr int kPushSidewaysInput = 1; //!< A Push picture's fields, after its picture.
constexpr int kPushUpInput = 2;
/// The sizes of PushPictureParams::block.
inline constexpr int kPushBlocks[] = {0, 4, 8, 16, 32, 64};
struct OpacityParams
{
    float opacity{1.0f}; //!< 0..1
    auto operator==(const OpacityParams&) const -> bool = default;
};
struct MilkdropPresetParams
{
    std::filesystem::path path;
    /// The library folder ◀ ▶ step through, with its subfolders: "Category", "Category/Subcategory", or "" for
    /// the whole library. Nullopt: the preset's own folder (not its subfolders).
    std::optional<std::string> folder;
    /// ◀ ▶ and Random go through this Mac's favourite presets instead. `folder` stays as it was: an older
    /// Zebra, which doesn't know this, still steps through it.
    bool favourites{false};
    auto operator==(const MilkdropPresetParams&) const -> bool = default;
};
struct SwitcherParams
{
    IntervalUnit unit{IntervalUnit::Seconds};
    double intervalSeconds{30.0}; //!< Unit Seconds: kMinPlaylistInterval..kMaxPlaylistInterval.
    int intervalCount{4};         //!< Units Beats/Bars: 1..kMaxPlaylistCount, changing on bar lines.
    bool shuffle{false};          //!< Random order, never the same input twice in a row.
    int inputCount{1};            //!< Always ends with one empty input (FollowWires).
    double fadeSeconds{0.0};      //!< Unit Seconds: how long a change takes; 0: a cut.
    double fadeBeats{0.0};        //!< Units Beats/Bars: the same, in beats.
    auto operator==(const SwitcherParams&) const -> bool = default;
};
struct ViewportParams
{
    auto operator==(const ViewportParams&) const -> bool = default;
};
/// How big an ISF shader renders, before it's scaled up to the canvas: smaller is lighter on the GPU.
enum class IsfResolution
{
    Full,
    Half,
    Quarter
};
struct IsfShaderParams
{
    std::filesystem::path path; //!< The .fs file; its header gives the node's inputs and controls.
    /// The controls' values, by ISF input name (1 number for float, bool and long). Values for inputs the file
    /// no longer has are kept but unused.
    std::map<std::string, std::vector<float>> values;
    IsfResolution resolution{IsfResolution::Full}; //!< Its passes and buffers render at this fraction of the canvas.
    /// Not saved: 1 + the highest wired input (FollowWires), so a missing or edited file keeps its wires.
    int wiredInputs{0};
    /// Not saved: the params its Number wires go to, by ISF input name (FollowWires). A wire into an input the
    /// file no longer has keeps a param of its own (ParamDef::lost), and works again if the input comes back.
    std::vector<std::string> wiredParams{};
    auto operator==(const IsfShaderParams&) const -> bool = default;
};
enum class LfoShape
{
    Sine,
    Triangle,
    Saw,
    Square
};
constexpr float kLfoBeats[] = {0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f}; //!< The cycle lengths an LFO offers, in beats.
struct LfoParams
{
    LfoShape shape{LfoShape::Sine};
    float beats{1.0f};         //!< One of kLfoBeats: the cycle's length in a tempo's beats.
    float phase{0.0f};         //!< 0..1: how far into its cycle the LFO starts.
    double periodSeconds{2.0}; //!< 0.1..60: the cycle's length without a running clock.
    float tempo{0.0f};         //!< Not saved: a Beat's Tempo wired in, this frame.
    float beatPhase{0.0f};     //!< Not saved: a Beat's Phase wired in, this frame.
    /// Not saved: which of Tempo and Beat phase have a wire in (kLfoTempoWired, kLfoBeatPhaseWired).
    int wiredInputs{0};
    auto operator==(const LfoParams&) const -> bool = default;
};
constexpr int kLfoTempoWired = 1 << 0;     //!< LfoParams::wiredInputs: Tempo has a wire in.
constexpr int kLfoBeatPhaseWired = 1 << 1; //!< LfoParams::wiredInputs: Beat phase has a wire in.
/// Not an output: what SignalInputs::levels holds under SignalKey(lfo, this) for an LFO with Tempo
/// wired in: the beats it has counted (engine/LfoBeatCounter.hpp), 0..8.
constexpr int kLfoCountedBeatsLevel = 1;

/// Where an Audio In's audio comes from.
enum class AudioSource
{
    Live,  //!< The Setup panel's input.
    Track, //!< The timeline's audio while it plays (silent while it doesn't).
    Both,  //!< The input plus the timeline's audio, summed.
};
struct AudioInParams
{
    AudioSource source{AudioSource::Live};
    std::string track; //!< Track and Both: the timeline track it follows, by id; empty: the mix of all tracks.
    auto operator==(const AudioInParams&) const -> bool = default;
};
struct EnvelopeParams
{
    double attack{0.01};   //!< 0.001..1 s: how fast it rises when the audio gets louder.
    double release{0.25};  //!< 0.01..5 s: how fast it falls when the audio gets quieter.
    double gain{1.0};      //!< 0.1..20: without auto-level, the level is the audio's times this.
    double threshold{0.0}; //!< 0..0.99: levels below this are 0, the rest spread over 0..1.
    bool autoLevel{true};  //!< The loudest of the last few seconds is 1, so quiet and loud passages use 0..1.
    auto operator==(const EnvelopeParams&) const -> bool = default;
};
/// One frequency range of the audio: what a Band lets through (model/nodes/BandNode.hpp has its presets).
struct BandParams
{
    double low{20.0};   //!< 20..20000 Hz, at most `high`: below this is cut.
    double high{250.0}; //!< 20..20000 Hz: above this is cut.
    auto operator==(const BandParams&) const -> bool = default;
};
/// What a math node does with its numbers (model/nodes/MathNode.hpp).
enum class MathOp
{
    Sum,        //!< a + b + ..., growing an input as the last is wired.
    Difference, //!< a - b
    Multiply,   //!< a * b * ..., growing like Sum.
    Divide,     //!< a / b
    Log,        //!< A log-shaped curve from 0..1 to 0..1.
    Absolute,   //!< |a|
    Sine,       //!< A Sine LFO's wave: a counts turns, the answer is 0..1.
};
constexpr int kMaxMathInputs = 8;
struct MathParams
{
    MathOp op{MathOp::Sum};
    /// One number per input, used while it's unwired (a wired input's is the wire's this frame). Its size is
    /// the node's input count: Sum and Multiply keep one empty input after the last wired (FollowWires).
    std::vector<float> values{0.0f, 0.0f};
    float curve{0.5f}; //!< Log: 0..1, how strongly it bends; 0 is a straight line.
    float turns{1.0f}; //!< Sine: 0..16, times round for each 1 that comes in.
    float phase{0.0f}; //!< Sine: 0..1, where in the turn it starts.
    auto operator==(const MathParams&) const -> bool = default;
};
/// A Threshold: on (1) once its input is above `level`, off (0) again once it falls below level - hysteresis
/// (model/nodes/ThresholdNode.hpp). Whether it's on is kept between frames (SignalInputs::previous).
struct ThresholdParams
{
    float input{0.0f};      //!< 0..1: the number used while nothing is wired in.
    float level{0.5f};      //!< 0..1
    float hysteresis{0.1f}; //!< 0..0.5: how far below the level it has to fall to turn off.
    auto operator==(const ThresholdParams&) const -> bool = default;
};
/// A Smooth: its number glides to its input's, like a spring (model/nodes/SmoothNode.hpp). Where
/// the glide has got to is kept between frames (SignalInputs::glides).
struct SmoothParams {
    float input{0.0f};     //!< 0..1: the number used while nothing is wired in.
    float timeUp{0.5f};    //!< 0..5 seconds to get there, rising (or going forwards). 0: at once.
    float timeDown{0.5f};  //!< 0..5 seconds, falling (or going backwards).
    float bounce{0.0f};    //!< 0..1: 0 never overshoots; higher swings past and back.
    bool goesRound{false}; //!< 0 and 1 are the same place (a turn), and it takes the short way.
    auto operator==(const SmoothParams&) const -> bool = default;
};
/// What a Speed node does at the end of its 0..1 (model/nodes/SpeedNode.hpp).
enum class SpeedEnd
{
    GoRound,      //!< Back to the other end: 0 and 1 are the same place (a turn).
    ThereAndBack, //!< Turns round and comes back.
    Stop,         //!< Stays there.
};
/// A Speed: its number keeps moving, adding its speed up frame by frame. Where it has got to is
/// kept between frames (SignalInputs::travels).
struct SpeedParams {
    float speed{0.25f}; //!< -4..4 turns a second; below 0 goes backwards.
    SpeedEnd atEnd{SpeedEnd::GoRound};
    float startAgain{0.0f}; //!< Not a setting: 1 as Start again's wire turns on.
    auto operator==(const SpeedParams&) const -> bool = default;
};
/// What a logic node does with its on/off inputs (model/nodes/LogicNode.hpp).
enum class LogicOp
{
    And,     //!< On while every input is on, growing an input as the last is wired.
    Or,      //!< On while any input is on, growing like And.
    Not,     //!< On while its input is off.
    Toggle,  //!< Flips on each rise of its input.
    Counter, //!< Counts rises of its input, wrapping at `count`: step / (count - 1).
};
constexpr int kMaxLogicInputs = 8;
constexpr int kMinLogicCount = 2;
constexpr int kMaxLogicCount = 32;
struct LogicParams
{
    LogicOp op{LogicOp::And};
    /// One on/off (0 or 1) per input, used while unwired (a wired input's is its wire's, on from 0.5). Its
    /// size is the node's input count: And and Or keep one empty input after the last wired (FollowWires).
    std::vector<float> values{1.0f, 1.0f};
    int count{4}; //!< Counter: how many steps before it wraps to 0, 2..32.
    auto operator==(const LogicParams&) const -> bool = default;
};

/// A box, centred on the origin: the first 3D object. Its settings are params.
struct BoxParams
{
    float sizeX{1.0f}; //!< 0.01..100 world units, each.
    float sizeY{1.0f};
    float sizeZ{1.0f};
    auto operator==(const BoxParams&) const -> bool = default;
};
/// A ball, centred on the origin. Its settings are params.
struct SphereParams {
    float radius{1.0f};  //!< 0.01..100 world units.
    float detail{48.0f}; //!< 3..128 faces round it, half as many from bottom to top.
    auto operator==(const SphereParams&) const -> bool = default;
};
/// A flat sheet lying level at the origin, seen from both sides. Its settings are params.
struct PlaneParams {
    float sizeX{10.0f};    //!< 0.01..1000 world units, each: left to right.
    float sizeZ{10.0f};    //!< Front to back.
    float divisions{1.0f}; //!< 1..128 faces along each side.
    auto operator==(const PlaneParams&) const -> bool = default;
};
/// A ring standing around the origin, facing the default camera. Its settings are params.
struct TorusParams {
    float ringRadius{1.0f}; //!< 0.01..100 world units: from its centre to the middle of the tube.
    float tubeRadius{0.3f}; //!< 0.01..100 world units: how thick the tube is.
    float detail{64.0f};    //!< 3..128 faces round the ring, half as many round the tube.
    auto operator==(const TorusParams&) const -> bool = default;
};
/// Where a Transform puts the 3D object wired into it: scaled, then rotated, then moved. Its settings are
/// params.
struct TransformParams {
    float moveX{0.0f}; //!< -100..100 world units, each.
    float moveY{0.0f};
    float moveZ{0.0f};
    float rotateX{0.0f}; //!< -180..180 degrees about each axis, X first, then Y, then Z.
    float rotateY{0.0f};
    float rotateZ{0.0f};
    float scale{1.0f};  //!< 0.01..100: every way at once, times...
    float scaleX{1.0f}; //!< ...0.01..100 along each axis.
    float scaleY{1.0f};
    float scaleZ{1.0f};
    auto operator==(const TransformParams&) const -> bool = default;
};
/// Several 3D objects handed on as one.
struct JoinObjectsParams {
    int slots{1}; //!< Its inputs, always one free, as CameraParams::slots.
    auto operator==(const JoinObjectsParams&) const -> bool = default;
};
/// A Material's inputs, by index.
constexpr int kMaterialObjectInput = 0;
constexpr int kMaterialPictureInput = 1;
/// How the 3D objects wired into a Material look. Its settings are params.
struct MaterialParams {
    float red{1.0f}; //!< 0..1, each: its colour.
    float green{1.0f};
    float blue{1.0f};
    float glow{0.0f};  //!< 0..5: how much of its colour it adds to the light falling on it.
    bool unlit{false}; //!< Lights leave it as it is: it shows its colour evenly.
    float tileX{1.0f}; //!< 0.1..100: how many times its picture fits across a shape.
    float tileY{1.0f};
    float offsetX{0.0f}; //!< -1..1: how far its picture is moved, in widths of it.
    float offsetY{0.0f};
    auto operator==(const MaterialParams&) const -> bool = default;
};
enum class LightKind
{
    Sun,   //!< Parallel light from a direction, as from very far away.
    Point, //!< Light from a point, in every direction.
};
/// A 3D object that gives off light, for the objects a Camera sees. Its settings are params.
struct LightParams
{
    LightKind kind{LightKind::Sun};
    float red{1.0f}; //!< 0..1, each: its colour.
    float green{1.0f};
    float blue{1.0f};
    float brightness{1.0f}; //!< 0..10
    float turn{150.0f};     //!< Sun: -180..180 degrees round from straight ahead (-z), clockwise seen from above. 150: behind the default camera, over its right shoulder.
    float tilt{45.0f};      //!< Sun: -90..90 degrees above the horizon.
    float x{0.0f};          //!< Point: -100..100 world units, each.
    float y{3.0f};
    float z{0.0f};
    auto operator==(const LightParams&) const -> bool = default;
};
constexpr int kMaxCameraObjects = 64; //!< The 3D objects one Camera takes.
/// From here on, inputs are a node's targets (NodeDef::targetInputs): far past its other inputs, so
/// they keep their numbers in show files however many objects are wired in.
constexpr int kFirstTargetInput = 1000;
constexpr int kCameraLookAtInput = kFirstTargetInput;
constexpr int kCameraRideOnInput = kFirstTargetInput + 1;
constexpr int kMaxCameraLights = 8;   //!< The lights a Camera draws with; those after them (in input order) are ignored.
/// Every ray asks each object made by a field how near it is, so a Camera draws only this many.
constexpr int kMaxCameraFieldObjects = 16;
/// What a Camera sees, and the picture it draws of it. Its settings are params, but for the resolution.
struct CameraParams
{
    float x{0.0f}; //!< -100..100 world units, each: where it starts.
    float y{1.0f};
    float z{5.0f};
    float turn{0.0f};         //!< -180..180 degrees round from looking along -z, clockwise seen from above.
    float tilt{0.0f};         //!< -89..89 degrees up.
    float fieldOfView{60.0f}; //!< 20..120 degrees, top to bottom.
    float speed{0.0f};        //!< 0..20 world units a second, flying forward the way it looks.
    float red{0.0f};          //!< 0..1, each: the background's colour.
    float green{0.0f};
    float blue{0.0f};
    float fog{0.0f};        //!< 0..1: how thick the fog is, in the background's colour.
    float shadowSteps{32.0f};   //!< 0..200, whole numbers: a shadow's most steps. 0: no shadows.
    float shadowSoftness{0.1f}; //!< 0..1: how blurred a shadow's edge gets with distance.
    float maxSteps{150.0f}; //!< 20..1000, whole numbers: a ray's most steps to a field's surface.
    float maxDistance{200.0f}; //!< 10..1000 world units: how far it sees surfaces made from fields.
    float lookAtAmount{1.0f};  //!< 0..1: from its own Turn and Tilt to facing what's in Look at.
    bool turnWithIt{true}; //!< Riding: it turns as what's in Ride on turns, not only moves with it.
    IsfResolution resolution{IsfResolution::Half}; //!< It draws at this fraction of the canvas.
    /// Its Objects inputs: 1 + the highest wired one (FollowWires), so there's always a free one. Saved, so the
    /// modulation inputs after them are where the file's wires expect them while it's read.
    int slots{1};
    auto operator==(const CameraParams&) const -> bool = default;
};

/// Which coordinate a Position field is.
enum class Axis
{
    X,
    Y,
    Z, //!< Makes the field 3D.
};
/// A field whose number at each point is that point's x, y or z.
struct PositionParams
{
    Axis axis{Axis::X}; //!< Not a param: changing it rewires the field.
    auto operator==(const PositionParams&) const -> bool = default;
};
/// The same number at every point. Its value is a param, so a Number wire moves it.
struct ConstantParams
{
    float value{1.0f}; //!< -10..10
    auto operator==(const ConstantParams&) const -> bool = default;
};
/// What a field maths node does at each point (model/nodes/FieldMathNode.hpp).
enum class FieldOp
{
    Add,        //!< a + b
    Subtract,   //!< a - b
    Multiply,   //!< a * b
    Mix,        //!< From a (by 0) to b (by 1); by is a field too.
    Remap,      //!< Its input from one range onto another, in a straight line (not clamped).
    Clamp,      //!< Its input kept between low and high.
    Smoothstep, //!< 0 below low, 1 above high, a smooth S between.
    Abs,        //!< a without its sign.
    Sign,       //!< -1 where a is negative, 1 where positive, 0 at 0.
    Floor,      //!< a rounded down to a whole number.
    Fract,      //!< What Floor takes off: 0..1.
    Mod,        //!< a wrapped round every b: a - b floor(a / b).
    Step,       //!< 0 below the edge, 1 from it up.
    Min,        //!< The lower of a and b.
    Max,        //!< The higher of a and b.
    SmoothMin,  //!< Min, blended softly where a and b are within smoothness of each other.
    SmoothMax,  //!< Max, blended softly likewise.
    Pow,        //!< a (without its sign) to the power b.
    Exp,        //!< e to the power a.
    Log,        //!< The natural log of a.
    Sqrt,       //!< The square root of a.
    Sin,        //!< The sine of a, in radians.
    Cos,        //!< The cosine of a, in radians.
    Atan2,      //!< The angle of the point (x, y), -pi..pi: a is y and b is x.
    Length,     //!< The length of (a, b, c): the distance from 0 of the point they make.
};
/// Its settings are params. a, b and by are the field inputs' numbers while nothing is wired into them.
struct FieldMathParams
{
    FieldOp op{FieldOp::Add};
    float a{0.0f}; //!< -10..10, each.
    float b{0.0f};
    float by{0.5f};    //!< Mix: 0..1.
    float c{0.0f};     //!< Length's z: -10..10.
    float low{0.0f};   //!< -10..10, each. Remap: from low..high. Others: their range, or edge.
    float high{1.0f};
    float toLow{0.0f}; //!< Remap: onto toLow..toHigh.
    float toHigh{1.0f};
    float smoothness{0.25f}; //!< 0..10: Smooth min and max blend where a and b are this close.
    /// Not saved: which field inputs have a wire in, one bit each (FollowWires); their numbers are hidden.
    int wiredFields{0};
    auto operator==(const FieldMathParams&) const -> bool = default;
};
/// What a field space node does to the space its input field is looked up in (field/FieldSpace.hpp).
enum class SpaceOp
{
    Move,     //!< Slides the field by x, y, z.
    Rotate,   //!< Turns the field by x, y, z degrees about each axis.
    Scale,    //!< Stretches the field by x, y, z times.
    Offset,   //!< Pushes each point along by amount times three offset fields: warps the field.
    Repeat,   //!< Tiles the field every x, y, z (0: not along that axis), optionally mirrored.
    Periodic, //!< Blends the field into itself so it joins up every x, y, z (0: not along that axis).
    Polar,    //!< Looks the field up by angle and distance from the z axis instead of x and y.
};
/// Its settings are params. x, y, z are the offset fields' numbers while nothing is wired into them (Offset).
struct FieldSpaceParams {
    SpaceOp op{SpaceOp::Move};
    float x{0.0f}; //!< -10..10 (Rotate -180..180, Scale 0.01..10, Repeat and Periodic 0..10).
    float y{0.0f};
    float z{0.0f};
    float amount{
        1.0f}; //!< Offset: -10..10, how far the offset fields push. Polar: 1..16 copies round.
    float mirror{0.0f}; //!< Repeat: 0 or 1, every other tile flipped.
    /// Not saved: which field inputs have a wire in, one bit each (FollowWires); their numbers are hidden.
    int wiredFields{0};
    auto operator==(const FieldSpaceParams&) const -> bool = default;
};
/// The shape a distance shape node measures from (field/FieldDistance.hpp).
enum class DistanceShape
{
    Sphere,
    Box,      //!< Its edges as round as `rounding`.
    Cylinder, //!< Standing up.
    Plane,    //!< Endless and flat; everything behind it is inside.
};
/// How far every point is from a shape's surface: 0 on it, below 0 inside. Its settings are params,
/// each shape showing its own. A new one is as big as the 3D object of the same name.
struct FieldDistanceParams {
    DistanceShape shape{DistanceShape::Sphere};
    float x{0.0f}, y{0.0f}, z{0.0f};             //!< -10..10: its centre (not Plane).
    float sizeX{1.0f}, sizeY{1.0f}, sizeZ{1.0f}; //!< 0.01..100: Box; sizeY is Cylinder's height.
    float radius{1.0f};                          //!< 0.01..100: Sphere and Cylinder.
    float rounding{0.0f}; //!< 0..10: Box; past half its shortest side, no rounder.
    float faceX{0.0f}, faceY{1.0f}, faceZ{0.0f}; //!< -1..1: the way Plane faces (all 0: up).
    float along{0.0f}; //!< -10..10: how far Plane is from the origin, the way it faces.
    auto operator==(const FieldDistanceParams&) const -> bool = default;
};
/// Expression: a formula of x, y, z and the three field inputs a, b, c (field/FieldExpression.hpp).
struct ExpressionParams {
    std::string formula{"x"};
    float a{0.0f}; //!< -10..10, each: the field inputs' numbers while nothing is wired into them.
    float b{0.0f};
    float c{0.0f};
    /// Not saved: which field inputs have a wire in, one bit each (FollowWires); their numbers are hidden.
    int wiredFields{0};
    auto operator==(const ExpressionParams&) const -> bool = default;
};
/// The image files an Image node reads, by extension in lower case without the dot.
inline constexpr const char* kImageExtensions[] = {"jpg", "jpeg", "png", "bmp", "tga", "gif"};
/// A still picture from a file (JPEG, PNG...), fitted to the canvas as a video file is.
struct ImageParams {
    std::filesystem::path path; //!< The image file; empty: none chosen yet.
    VideoFit fit{VideoFit::Fill};
    auto operator==(const ImageParams&) const -> bool = default;
};
/// How a Text node's lines sit against each other.
enum class TextAlign
{
    Left,
    Centre,
    Right,
};
/// The font files a Text node reads, by extension in lower case without the dot.
inline constexpr const char* kFontExtensions[] = {"ttf", "otf"};
/// Lines of text drawn as a picture, transparent where there's no ink. Its size and margins are
/// fractions of the frame's width, so they fit a frame of any shape, and CSS pixels turn into them.
struct TextParams {
    std::string text{"Text"};     //!< UTF-8; "\n" starts a new line.
    std::filesystem::path font{}; //!< A .ttf or .otf file; empty: the bundled Fira Mono.
    TextAlign align{TextAlign::Left};
    float size{0.08f};       //!< 0..0.5: the letters' size (CSS's font-size).
    float anchorX{0.5f};     //!< 0..1: from the frame's left edge to its right.
    float anchorY{0.5f};     //!< 0..1: from the frame's bottom edge to its top.
    float marginX{0.04f};    //!< 0..0.5: kept clear at the sides.
    float marginY{0.04f};    //!< 0..0.5: kept clear at the top and bottom.
    float lineSpacing{1.2f}; //!< 0.5..3 times the size, from line to line (CSS's line-height).
    float red{1.0f};         //!< 0..1, each.
    float green{1.0f};
    float blue{1.0f};
    auto operator==(const TextParams&) const -> bool = default;
};
/// How a Beat node's pulse falls after each beat (engine/BeatPulse.hpp).
enum class PulseShape
{
    Exponential, //!< A sharp hit that dies away.
    Linear,      //!< A straight ramp down.
    Gate,        //!< Holds at full, then drops: good for strobes.
};
/// Beat: follows the beat of the audio wired in; puts out its pulse, phase and tempo.
struct BeatParams {
    PulseShape shape{PulseShape::Exponential};
    double decayBeats{0.25}; //!< 0.05..1 beat: how long the pulse falls (or the gate stays open).
    bool followStrength{false}; //!< The pulse jumps as high as the beat is strong, not always to 1.
    bool measuredLead{true};    //!< Lead by the measured audio delay (40 ms until it's measured).
    double leadMs{40.0};        //!< 0..200 ms without measuredLead: how early a locked beat fires.
    auto operator==(const BeatParams&) const -> bool = default;
};
/// A Beat node's outputs, in pin order (Outputs).
constexpr int kBeatPulseOutput = 0; //!< 0..1: jumps on each beat, then falls.
constexpr int kBeatPhaseOutput = 1; //!< 0..1 from one beat to the next.
constexpr int kBeatTempoOutput = 2; //!< The tempo, 60..200 BPM spread over 0..1.
constexpr double kBeatTempoLowBpm = 60.0;   //!< The Tempo output's 0.
constexpr double kBeatTempoHighBpm = 200.0; //!< Its 1.
/// `bpm` on the Tempo output's scale: 60..200 BPM spread over 0..1, clamped (so 0 before any tempo).
auto BeatTempoFromBpm(double bpm) -> float;
/// The BPM a Tempo output's `tempo` stands for: 0..1 back onto 60..200 BPM, clamped.
auto BpmFromBeatTempo(float tempo) -> double;
/// Not outputs, for the canvas's readout: what SignalInputs::levels holds under these SignalKeys.
constexpr int kBeatBpmLevel = 3;    //!< The tempo in BPM; 0 before any.
constexpr int kBeatLockedLevel = 4; //!< 1 while the beat is locked, else 0.
/// Which noise a Noise node makes (field/FieldNoise.hpp).
enum class NoiseKind
{
    Value,    //!< A random number at each grid corner, blended smoothly: soft, blobby.
    Gradient, //!< A random slope at each grid corner (Perlin's): smoother, less grid-like.
};
/// A Cells node's outputs, in pin order (field/FieldCells.hpp). Lengths are in the world's units.
enum class CellsOutput
{
    ToPoint, //!< The distance to the nearest point.
    ToEdge,  //!< The distance to the nearest edge between two cells.
    Random1, //!< 0..1, the same all over a cell.
    Random2,
};
/// Space split into cells, each the space nearest to one point of a jittered grid. 3D changes the
/// shader, so it isn't a param.
struct CellsParams {
    bool threeD{false};   //!< Cells differ along z too.
    float cellSize{1.0f}; //!< 0.01..10.
    float jitter{1.0f};   //!< 0..1: 0 is a regular grid, 1 puts a point anywhere in its cell.
    float seed{1.0f};     //!< 0..9999, whole numbers: which cells.
    auto operator==(const CellsParams&) const -> bool = default;
};
/// Feedback: the picture wired into it, from one frame ago. It has no settings.
struct FeedbackParams {
    auto operator==(const FeedbackParams&) const -> bool = default;
};
/// Smooth randomness, -1..1. Scale and seed are params; kind and 3D change the shader, so they aren't.
struct NoiseParams
{
    NoiseKind kind{NoiseKind::Gradient};
    bool threeD{false}; //!< Changes along z too, making the field 3D.
    float scale{0.25f}; //!< 0.01..10: the size of its blobs.
    /// 0..9999, whole numbers: which noise. Saved and never derived from anything else, so a show always looks the same.
    float seed{1.0f};
    auto operator==(const NoiseParams&) const -> bool = default;
};
/// Octaves: the field wired in, added up at finer and finer scales (field/FieldOctaves.hpp).
struct OctavesParams
{
    float count{5.0f};     //!< 0..12: how many copies. A fraction fades the last one in.
    float scaleStep{2.0f}; //!< 1..4: each copy is this many times finer than the one before.
    float gain{0.5f};      //!< 0..1: each copy is this many times fainter than the one before.
    float first{0.0f};     //!< 0..8, whole numbers: the coarsest copies left out, so it can be a band.
    auto operator==(const OctavesParams&) const -> bool = default;
};

/// One colour of a Draw field's ramp: where it sits along the ramp's range (0 its low end, 1 its high end).
struct ColourStop
{
    float at{0.0f}; //!< 0..1
    float red{0.0f}; //!< 0..1, each.
    float green{0.0f};
    float blue{0.0f};
    auto operator==(const ColourStop&) const -> bool = default;
};
constexpr int kMaxColourStops = 8; //!< The colours one ramp takes; it needs at least 2.
/// A field drawn as a picture: a window onto the field, and a colour ramp from its numbers. Its window and
/// range are params, so Number wires move them; its colours and resolution aren't.
struct DrawFieldParams
{
    float scale{1.0f};   //!< 0.1..10: how big the field is drawn. 1 spans -1..1 top to bottom.
    float offsetX{0.0f}; //!< -10..10, each: the point at the picture's centre.
    float offsetY{0.0f};
    float depth{0.0f}; //!< -10..10: the slice of a 3D field drawn (its z). A 2D field is the same at every depth.
    float low{-1.0f};  //!< -10..10, each: the numbers the ramp spans, from its first colour to its last.
    float high{1.0f};
    std::vector<ColourStop> stops{{0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}}; //!< 2..8, in any order.
    IsfResolution resolution{IsfResolution::Full}; //!< It draws at this fraction of the canvas.
    auto operator==(const DrawFieldParams&) const -> bool = default;
};

/// A field drawn as a 3D landscape seen from a camera, by raymarching (engine/FieldTerrain): the field is the
/// ground's height. Its settings are params, but for the resolution.
struct RaymarchParams
{
    float heightScale{1.0f}; //!< 0..10: the ground's height is the field's number times this.
    float ceiling{3.0f};     //!< 0..100: the highest the ground reaches; rays start below it, and above it is sky.
    float x{0.0f}, y{3.0f}, z{0.0f}; //!< -100..100 world units, each: where the camera starts.
    float turn{0.0f};         //!< -180..180 degrees round from looking along -z, clockwise seen from above.
    float tilt{-15.0f};       //!< -89..89 degrees up.
    float fieldOfView{60.0f}; //!< 20..120 degrees, top to bottom.
    float speed{0.0f};        //!< 0..20 world units a second, flying level, steered by turn.
    float sunTurn{150.0f}, sunTilt{30.0f};               //!< Degrees, as a Light's: -180..180 round, -90..90 up.
    float sunRed{1.0f}, sunGreen{0.9f}, sunBlue{0.75f};  //!< 0..1, each: the sun's colour.
    float sunStrength{1.5f};                             //!< 0..10
    float skyRed{0.55f}, skyGreen{0.7f}, skyBlue{0.9f};  //!< 0..1, each: the sky, the light from it, and the fog.
    float fog{0.02f};                                    //!< 0..1: how thick the fog is.
    float low{-1.0f}, high{1.0f}; //!< -100..100, each: the heights the ground goes from the Low to the High colour over.
    float lowRed{0.25f}, lowGreen{0.4f}, lowBlue{0.15f};     //!< 0..1, each: the ground's colour at Low.
    float highRed{0.9f}, highGreen{0.9f}, highBlue{0.95f};   //!< 0..1, each: at High.
    float steepRed{0.45f}, steepGreen{0.38f}, steepBlue{0.32f}; //!< 0..1, each: steep ground's, as rock.
    float steepness{0.5f};     //!< 0..1: how steep ground must be for the steep colour, 0 flat, 1 a cliff.
    float maxSteps{300.0f};    //!< 20..1000, whole numbers: how many steps a ray takes at most.
    float maxDistance{200.0f}; //!< 10..1000 world units: how far it sees.
    IsfResolution resolution{IsfResolution::Half}; //!< It draws at this fraction of the canvas.
    auto operator==(const RaymarchParams&) const -> bool = default;
};

/// Where new particles start.
enum class EmitShape
{
    Point,  //!< All at one place.
    Box,    //!< Anywhere inside a box.
    Sphere, //!< Anywhere inside a ball (an egg when its sizes differ).
};

constexpr int kMostParticles = 500000; //!< The highest ParticlesParams::mostAtOnce.
/// A Particles node's input for the 3D objects its particles come off, in place of the shape.
constexpr int kEmitFromInput = 0;
/// Its input for the field that pushes its particles about.
constexpr int kPushInput = 1;
/// Its input for the field that says where its particles may start.
constexpr int kWhereInput = 2;

/// How the field wired into kPushInput moves particles.
enum class PushMode
{
    Downhill, //!< A force along its slope, towards its low values, where they gather.
    Swirl,    //!< A current round its slope, which carries them without bunching them up.
};

/// Glowing dots that stream from a place in a 3D scene, drift under forces, fade and go. Everything
/// but the shape they start in is a param, so Number wires move it. scene3d/ParticleSystem moves them.
struct ParticlesParams
{
    EmitShape shape{EmitShape::Box};
    float flow{500.0f};         //!< 0..100000: how many start each second.
    float burst{0.0f};          //!< Not a setting: 1 as Burst's wire turns on (ParamKind::Event).
    float burstSize{1000.0f};   //!< 0..100000, whole: how many start at once each time it does.
    float mostAtOnce{50000.0f}; //!< 1..kMostParticles, whole: past it, the oldest go early.
    float x{0.0f}, y{0.0f}, z{0.0f};             //!< -100..100 world units: the shape's centre.
    float sizeX{1.0f}, sizeY{0.1f}, sizeZ{1.0f}; //!< 0..100 world units: how big the shape is.
    float speed{0.5f};   //!< 0..20 world units a second: how fast they start, upwards or straight
                         //!< out of the surface they come off.
    float spread{30.0f}; //!< 0..180 degrees from that way they may start; 180 is every way.
    float life{4.0f};    //!< 0.1..60 seconds.
    float lifeVariation{0.5f}; //!< 0..1: how much shorter some live; at 1, down to nothing.
    float startSize{0.06f}, endSize{0.02f}; //!< 0..5 world units across, over a life.
    float startRed{1.0f}, startGreen{0.6f}, startBlue{0.2f}; //!< 0..1, each.
    float endRed{0.9f}, endGreen{0.15f}, endBlue{0.05f};     //!< 0..1, each.
    float brightness{1.0f};                                  //!< 0..10
    float fadeIn{0.1f}, fadeOut{0.5f}; //!< 0..1: the share of a life spent fading in, and out.
    float gravity{0.0f}; //!< -20..20 world units a second, each second: down; below 0 they rise.
    float windX{0.0f}, windY{0.0f}, windZ{0.0f}; //!< -20..20: a steady push, as gravity is.
    float drag{0.3f};            //!< 0..10: a second leaves them e^-drag of their speed.
    float turbulence{0.5f};      //!< 0..20: how hard swirling air pushes them, as gravity does.
    float turbulenceSize{1.0f};  //!< 0.05..20 world units: how big the swirls are.
    float turbulenceSpeed{0.3f}; //!< 0..10: how fast the swirls change; 0 holds them still.
    float seed{0.0f};            //!< 0..9999, whole: which random starts, lives and swirls.
    PushMode pushMode{PushMode::Downhill};
    float pushAmount{1.0f}; //!< -20..20: how hard the field pushes where its slope is 1.
    bool isPushed{false};   //!< Not saved: a field is wired into Push (FollowWires).
    auto operator==(const ParticlesParams&) const -> bool = default;
};

/// A solid 3D object made by a field: it fills the space where the field is below `level`, so a signed
/// distance field makes its shape at 0. A Camera finds its surface by marching rays (scene3d/FieldSurfaces).
struct FieldShapeParams {
    float level{0.0f}; //!< -10..10, in the field's own numbers.
    auto operator==(const FieldShapeParams&) const -> bool = default;
};

/// An endless ground made by a field: at each point, as high as the field's number there. The field's x and y
/// run across it. A Camera finds it by marching rays (scene3d/FieldSurfaces).
struct FieldGroundParams {
    float heightScale{1.0f}; //!< 0..10: the ground's height is the field's number times this.
    float ceiling{3.0f};     //!< 0..100: the highest the ground reaches; it's cut off flat above.
    float low{-1.0f},
        high{1.0f}; //!< -100..100: the heights it goes from the Low to the High colour over.
    float lowRed{0.25f}, lowGreen{0.4f}, lowBlue{0.15f};   //!< 0..1, each: its colour at Low.
    float highRed{0.9f}, highGreen{0.9f}, highBlue{0.95f}; //!< 0..1, each: at High.
    float steepRed{0.45f}, steepGreen{0.38f},
        steepBlue{0.32f};  //!< 0..1, each: where it's steep, as rock.
    float steepness{0.5f}; //!< 0..1: how steep it must be for the steep colour, 0 flat, 1 a cliff.
    auto operator==(const FieldGroundParams&) const -> bool = default;
};

struct Graph;

/// One pin on a Group node's edge, and the inner node's port it stands for (model/Groups.hpp).
struct GroupPort {
    std::string node;      //!< The inner node's id.
    int index{0};          //!< Inputs: the inner node's input (Wire::toInput). Outputs: its output.
    std::string texture{}; //!< Into a preset's texture input: the texture (Wire::textureName).
    std::string param{};   //!< Settings: the inner node's param (ParamDef::name).

    auto operator==(const GroupPort&) const -> bool = default;
};

/// Nodes collapsed into one (model/Groups.hpp). The inner graph stands alone: its wires and ports name only
/// nodes inside it, so a group can be copied anywhere. Its ports' kinds are the inner ports' kinds.
struct GroupParams {
    Boxed<Graph> inner;              //!< Positions are from the group node's.
    std::vector<GroupPort> inputs;   //!< The group's inputs, in pin order.
    std::vector<GroupPort> outputs;  //!< Its outputs, in pin order.
    std::vector<GroupPort> settings; //!< Inner settings shown as sliders on the group: its params.

    auto operator==(const GroupParams&) const -> bool = default;
};

using NodeParams = std::variant<VideoSourceParams,
                                ContrastParams,
                                SaturationParams,
                                LumaGateParams,
                                OpacityParams,
                                MilkdropPresetParams,
                                SwitcherParams,
                                ViewportParams,
                                IsfShaderParams,
                                LfoParams,
                                AudioInParams,
                                EnvelopeParams,
                                BandParams,
                                MathParams,
                                ThresholdParams,
                                LogicParams,
                                BoxParams,
                                LightParams,
                                CameraParams,
                                PositionParams,
                                ConstantParams,
                                FieldMathParams,
                                NoiseParams,
                                DrawFieldParams,
                                OctavesParams,
                                RaymarchParams,
                                FieldSpaceParams,
                                ExpressionParams,
                                GroupParams,
                                ImageParams,
                                BeatParams,
                                InvertParams,
                                ColourKeyParams,
                                BlendParams,
                                SphereParams,
                                PlaneParams,
                                TorusParams,
                                TransformParams,
                                JoinObjectsParams,
                                ParticlesParams,
                                TextParams,
                                MaterialParams,
                                FieldShapeParams,
                                FieldGroundParams,
                                PlacePictureParams,
                                SmoothParams,
                                SpeedParams,
                                FieldDistanceParams,
                                CellsParams,
                                FeedbackParams, PushPictureParams>;

struct Node
{
    std::string id; //!< Unique within the scene's graph; never reused there.
    NodeType type{NodeType::Viewport};
    float x{0.0f}; //!< Canvas position.
    float y{0.0f};
    bool expanded{true}; //!< False: shown as its title bar only.
    NodeParams params{ViewportParams{}};
    /// How far each modulation input moves its setting, by ParamDef name: -1..1, missing is 1 (NodeDef::params).
    std::map<std::string, float> depths;
    bool preview{true}; //!< False: its preview is off (if it has one). Saved only when off.

    auto operator==(const Node&) const -> bool = default;
};

struct Wire
{
    std::string fromNode;
    std::string toNode;
    int toInput{0};          //!< Preset: a PresetLayer or kPresetAudioInput. Switcher: the input index. Others: 0.
    std::string textureName; //!< Preset texture inputs only: the texture it replaces.
    /// Modulation inputs only: the param's name (ParamDef::name). The wire follows it: FollowWires moves
    /// `toInput` to that param's input when the node's params or inputs change, and drops the wire if the
    /// param is gone (unless the node keeps it: NodeDef::keepsLostParams). Show files save the wire by this name.
    std::string param{};
    int fromOutput{0}; //!< Which of fromNode's outputs (Outputs): 0, the first, for most nodes.
    /// Nodes with several outputs only: the output's name (OutputDef::name). Like `param`, the wire follows
    /// it: FollowWires moves `fromOutput` to it, and drops the wire if the output is gone. Show files save it.
    std::string outputName{};

    auto operator==(const Wire&) const -> bool = default;
};

struct Graph
{
    std::vector<Node> nodes;
    std::vector<Wire> wires;

    /// The files its nodes draw from that aren't there, by the last CheckFiles; not saved.
    std::set<std::filesystem::path> missingFiles;

    /// Same nodes in the same order, the same wires in any order (saving sorts them), and the same
    /// missing files.
    auto operator==(const Graph& other) const -> bool;

    auto Find(const std::string& id) const -> const Node*;
    auto Find(const std::string& id) -> Node*;
    auto Viewport() const -> const Node*;
    /// The wire into `node`'s input (`textureName` for preset texture inputs), if any.
    auto WireInto(const std::string& node, int input, const std::string& textureName = {}) const -> const Wire*;
    /// The node wired into `node`'s input, if any.
    auto Upstream(const std::string& node, int input, const std::string& textureName = {}) const -> const Node*;
};

/// The params of `node`, which must be of the matching type.
template <class Params>
auto ParamsOf(const Node& node) -> const Params&
{
    return std::get<Params>(node.params);
}
template <class Params>
auto ParamsOf(Node& node) -> Params&
{
    return std::get<Params>(node.params);
}

// Shorthands for the node type's definition (model/nodes/NodeDef.hpp), which has the rest.

/// Default params for a node type.
auto DefaultParams(NodeType type) -> NodeParams;
/// Short id prefix and display name, e.g. "gate" / "Luma gate".
auto IdPrefix(NodeType type) -> const char*;
auto DisplayName(NodeType type) -> const char*;

/// One output of a node: the name its pin and show files use, and what it carries (NodeDef::outputsFor).
struct OutputDef {
    const char* name{""}; //!< "phase": unique in the node. A single output is named after its kind.
    PortKind kind{PortKind::Picture};
};

/// A node's outputs, in pin order: none for the viewport, one for most nodes.
auto Outputs(const Node& node) -> std::span<const OutputDef>;
/// The kind `node`'s output `output` carries, or nullopt if it has no such output.
auto OutputKind(const Node& node, int output = 0) -> std::optional<PortKind>;
/// The name a wire from `from`'s output `output` keeps (Wire::outputName): empty when `from` has one output.
auto OutputNameOf(const Node& from, int output) -> std::string;
/// The index in Outputs(node) of the output called `name`, or -1.
auto OutputIndex(const Node& node, std::string_view name) -> int;
/// Where a Number or Field output's value is kept (SignalValues): the node's id for its first output, so
/// single-output nodes are keyed as they always were, and "<id>.<index>" for the others.
auto SignalKey(const std::string& node, int output) -> std::string;
/// SignalKey of the output `wire` comes from.
auto SignalKey(const Wire& wire) -> std::string;
/// How many inputs a node has (preset: kPresetInputs, with texture inputs keyed by name), its modulation
/// inputs (one Number input per NodeDef::params entry, after the others) included.
auto InputCount(const Node& node) -> int;
/// The modulation input of `node`'s param `param` (an index into NodeDef::params).
auto ParamInput(const Node& node, int param) -> int;
/// The input `wire` goes into now: a modulation wire's param's input, found by name (its toInput may be from
/// before the node's params changed, until FollowWires), else its toInput.
auto WireInput(const Graph& graph, const Wire& wire) -> int;
/// The kind input `input` of `node` takes, or nullopt if out of range.
auto InputKind(const Node& node, int input) -> std::optional<PortKind>;

/// True for Contrast, Saturation, LumaGate, Opacity, Invert and ColourKey: one picture input, one
/// picture output.
auto IsEffect(NodeType type) -> bool;
/// True for a node that changes the picture on its first input: an effect, an ISF shader or a Blend.
/// The main path to a node goes through it; its other picture inputs have paths of their own.
auto ChangesPicture(NodeType type) -> bool;

// --- Validation ----------------------------------------------------------------------------------

struct GraphError
{
    std::string nodeId; //!< The node the error is about; may be empty.
    std::string message; //!< Written for the artist.

    auto operator==(const GraphError&) const -> bool = default;
};

/// Every rule the graph breaks (technical doc §1, implementation plan §N1.4), each listed once. Unfinished
/// graphs (nothing wired into the viewport, loose nodes, effect chains without a source) are valid,
/// and so are loops that go through a Feedback node.
auto ValidateGraph(const Graph& graph) -> std::vector<GraphError>;

// --- Edits (pure; validation is the caller's job, see TryEditGraph) -------------------------------

/// A node id not used in `graph`, like "gate-3".
auto UniqueNodeId(const Graph& graph, NodeType type) -> std::string;
/// Adds a node with default params. Returns its id.
auto AddNode(Graph& graph, NodeType type, float x, float y) -> std::string;
/// Removes a node and its wires. Refuses the viewport. Returns false if refused or not found.
auto RemoveNode(Graph& graph, const std::string& id) -> bool;
/// Copies nodes `ids` (the viewport and missing ids are skipped), placed `dx`, `dy` from the originals, and
/// returns the copies' ids in the same order. Wires between the copied nodes are copied between the copies;
/// wires into a copied node from a node that isn't copied are kept too, so a copy still hears the same audio
/// and follows the same LFOs. Wires out to nodes that aren't copied are left out (an input takes one wire).
auto DuplicateNodes(Graph& graph, const std::vector<std::string>& ids, float dx, float dy) -> std::vector<std::string>;
/// Wires `from`'s output `fromOutput` into `to`'s input, replacing a wire already there. Returns false if a node
/// is missing.
auto Connect(Graph& graph,
             const std::string& from,
             const std::string& to,
             int input,
             const std::string& textureName = {},
             int fromOutput = 0) -> bool;
/// Removes the wire into `to`'s input. Returns false if there was none.
auto Disconnect(Graph& graph, const std::string& to, int input, const std::string& textureName = {}) -> bool;
/// Updates every node's settings that follow its wires (NodeDef::followWires): a switcher keeps exactly one
/// empty input after its last wired one (inputs are never renumbered). Then wires follow their param and their
/// output by name, and are dropped when either is gone.
void FollowWires(Graph& graph);

/// What a node's picture is made from, for the rules the engine can't render yet: a video (sources, effects,
/// shaders), a preset, or both or neither (a switcher, from what's wired into it).
struct PictureFrom
{
    bool video{false};
    bool preset{false};
};
auto PictureOf(const Graph& graph, const Node& node) -> PictureFrom;
/// True for a switcher that switches videos: one with a video wired in or, with nothing wired in, one that
/// feeds something other than the viewport or a switcher.
auto SwitchesVideos(const Graph& graph, const Node& node) -> bool;
/// Every error wiring `from` into `to`'s input would cause (Connect on a copy, then FollowWires and
/// ValidateGraph), or none if the wire can be made. For an already valid graph, these are the wire's errors only.
auto ConnectErrors(const Graph& graph,
                   const std::string& from,
                   const std::string& to,
                   int input,
                   const std::string& textureName = {},
                   int fromOutput = 0) -> std::vector<GraphError>;

// --- Queries used by the rest of the app ----------------------------------------------------------

/// The paths of every preset node, in node order.
auto PresetsOf(const Graph& graph) -> std::vector<std::filesystem::path>;
/// The files of every file video source node with one, in node order.
auto VideoFilesOf(const Graph& graph) -> std::vector<std::filesystem::path>;
/// The files of every Image node with one, in node order.
auto ImageFilesOf(const Graph& graph) -> std::vector<std::filesystem::path>;
/// Which player a video source uses: sources with the same key share one, so a scene switching to it carries
/// on from where it was. "file:<path>\n<start>\n<fit>" for a video file, "syphon:<app>\n<server>"; empty for a
/// file source with no video.
auto PlayerKey(const VideoSource& source) -> std::string;

/// Wires preset `preset`'s Audio input to the graph's Audio In (the first), adding one above the preset when
/// there's none. Returns the Audio In's id.
auto WireToAudioIn(Graph& graph, const std::string& preset) -> std::string;
/// Adds a preset node that already hears the scene's audio (WireToAudioIn), so a new preset isn't silently deaf.
/// Returns its id.
auto AddPreset(Graph& graph, float x, float y, const std::filesystem::path& path = {}) -> std::string;
/// For shows from before presets had an Audio input, when every preset heard the input: wires every preset
/// with nothing in its Audio input to one Audio In, added above the presets if the graph has none.
/// Returns the number of wires added.
auto WireUpAudio(Graph& graph) -> int;

} // namespace gv::model
