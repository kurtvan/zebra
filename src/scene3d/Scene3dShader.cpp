#include "scene3d/Scene3dShader.hpp"

#include <cstdio>
#include <map>
#include <utility>

namespace gv::scene3d {

namespace {

using model::Node;
using model::NodeType;

// Before the scene's own functions: noise, the path, the terrain's ground, sky and fog.
constexpr const char* kLibrary = R"(
const float kTile = 64.0;
const float kFar = 60.0;
const float kFog = 0.4;
const float kSunAngle = 0.15;
const float TAU = 6.2831853;

int gTile;        // the camera's tile, as a whole number (0 when looping)
int gPeriod;      // the loop in world units, or 0 for endless
float gPathLen;   // what the path's curves and the noise lattices repeat over: the tile, or the loop
float gHeight;    // the scene's tallest ground, in world units
float gWater;     // the water level
bool gHasWater;
float gSway, gRide, gPitch, gYaw, gFov; // the camera's settings

int Wrap(int z, int m)
{
    int r = z % m;
    return r < 0 ? r + m : r;
}

float Hash(int x, int z, uint seed)
{
    uint h = uint(x) * 0x8da6b343u ^ uint(z) * 0xd8163841u ^ seed * 0xcb1ab31fu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return float(h) * (2.0 / 4294967295.0) - 1.0;
}

// The lattice frequency nearest `s` that fits a whole number of times into the tile and the loop, so crossing
// into the next tile, or wrapping the loop, is invisible.
float Lattice(float s)
{
    return max(1.0, floor(gPathLen * s + 0.5)) / gPathLen;
}

// Value noise in -1..1 and its gradient, at p in tile-relative world units, `s` (from Lattice) cells per unit.
vec3 Noised(vec2 p, float s, uint seed)
{
    vec2 x = p * s;
    vec2 i = floor(x);
    vec2 f = x - i;
    vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    vec2 du = 30.0 * f * f * (f * (f - 2.0) + 1.0);
    int cx = int(i.x);
    int z0 = int(i.y) + gTile * int(kTile * s + 0.5);
    int z1 = z0 + 1;
    if (gPeriod > 0)
    {
        int m = int(float(gPeriod) * s + 0.5);
        z0 = Wrap(z0, m);
        z1 = Wrap(z1, m);
    }
    float a = Hash(cx, z0, seed);
    float b = Hash(cx + 1, z0, seed);
    float c = Hash(cx, z1, seed);
    float d = Hash(cx + 1, z1, seed);
    float k1 = b - a;
    float k2 = c - a;
    float k4 = a - b - c + d;
    return vec3(a + k1 * u.x + k2 * u.y + k4 * u.x * u.y, du * vec2(k1 + k4 * u.y, k2 + k4 * u.x));
}

// The camera's path: x at tile-relative z.
float Path(float z)
{
    float k1 = max(1.0, floor(gPathLen / 16.0 + 0.5));
    float k2 = max(1.0, floor(gPathLen * 3.0 / 64.0 + 0.5));
    return gSway * 2.0 * (sin(TAU * k1 * z / gPathLen) + 0.45 * sin(TAU * k2 * z / gPathLen + 1.3));
}

float TerrainTop(float height)
{
    return 0.15 + 2.4 * height;
}

// Eroded fractal mountains, `lod` octaves (the last faded in), in a valley along the path.
float TerrainGround(vec2 p, float lod, float height, float roughness, float scale, float seed)
{
    float gain = mix(0.4, 0.62, roughness);
    float erosion = mix(1.2, 0.15, roughness);
    uint base = uint(floor(seed + 0.5)) * 16u;
    float total = 0.0;
    float amplitude = 0.5;
    float s = 0.25 / scale;
    vec2 slope = vec2(0.0);
    for (int i = 0; i < 9; i++)
    {
        float weight = clamp(lod - float(i), 0.0, 1.0);
        if (weight <= 0.0)
            break;
        vec3 n = Noised(p + vec2(float(i) * 7.31, 0.0), Lattice(s), base + uint(i));
        slope += n.yz;
        total += weight * amplitude * n.x / (1.0 + erosion * dot(slope, slope));
        amplitude *= gain;
        s *= 2.0;
    }
    float valley = smoothstep(0.4, 3.0, abs(p.x - Path(p.y)));
    return TerrainTop(height) * (0.45 + 1.2 * total) * mix(0.12, 1.0, valley);
}
)";

// After the scene's own functions: marching, shading and the picture.
constexpr const char* kRender = R"(
// The ground's height under xz: the scene is a heightfield for now (its distance is the height above it).
float Ground(vec2 xz, float lod)
{
    return -Scene(vec3(xz.x, 0.0, xz.y), lod);
}

float Lod(float t)
{
    return clamp(log2(RENDERSIZE.y * 0.4 / max(t, 0.01)), 3.0, 9.0);
}

vec3 SunDirection()
{
    float elevation = mix(-0.03, 1.3, kSunAngle);
    return normalize(vec3(0.45 * cos(elevation), sin(elevation), 0.9 * cos(elevation)));
}

vec3 SunColour(vec3 sun)
{
    return mix(vec3(1.0, 0.42, 0.18), vec3(1.0, 0.9, 0.78), smoothstep(-0.02, 0.5, sun.y)) * 2.4;
}

vec3 Haze(vec3 sun)
{
    return mix(vec3(0.8, 0.5, 0.48), vec3(0.55, 0.66, 0.82), smoothstep(0.0, 0.6, sun.y));
}

vec3 Sky(vec3 ro, vec3 rd, vec3 sun)
{
    float day = smoothstep(0.0, 0.6, sun.y);
    vec3 colour = mix(Haze(sun), mix(vec3(0.1, 0.12, 0.36), vec3(0.1, 0.26, 0.62), day), pow(max(rd.y, 0.0), 0.4));
    float toSun = max(dot(rd, sun), 0.0);
    vec3 sunColour = SunColour(sun);
    colour += sunColour * (0.18 * pow(toSun, 5.0) + 0.2 * pow(toSun, 90.0));
    colour += sunColour * 3.0 * smoothstep(0.9994, 0.9997, toSun);
    if (rd.y > 0.01) // a cloud deck far above, lit from the sun's side
    {
        float tc = (gHeight + 3.0 - ro.y) / rd.y;
        vec2 pc = ro.xz + rd.xz * tc;
        float n = 0.0;
        float a = 0.5;
        float s = 0.25;
        for (int i = 0; i < 4; i++)
        {
            n += a * Noised(pc, Lattice(s), uint(40 + i)).x;
            a *= 0.5;
            s *= 2.0;
        }
        float cover = smoothstep(0.0, 0.45, n) * exp(-tc * 0.025);
        colour = mix(colour, mix(Haze(sun) * 1.1, sunColour * 0.55, 0.4 + 0.6 * pow(toSun, 3.0)), cover * 0.8);
    }
    return colour;
}

// Height fog, thickest at the water: its density at the camera, and how fast it thins with height.
vec2 FogAt(vec3 ro)
{
    float falloff = 1.1 / max(gHeight, 0.3);
    return vec2((0.01 + 0.3 * kFog * kFog) * exp(-(ro.y - gWater) * falloff), falloff);
}

float FogDepth(vec3 ro, vec3 rd, float t)
{
    vec2 fog = FogAt(ro);
    float a = rd.y * fog.y;
    return abs(a) < 1e-4 ? fog.x * t : fog.x * (1.0 - exp(-t * a)) / a;
}

// Where the fog has hidden everything (optical depth 5), so rays can stop early.
float FogFar(vec3 ro, vec3 rd)
{
    vec2 fog = FogAt(ro);
    float a = rd.y * fog.y;
    if (abs(a) < 1e-4)
        return min(kFar, 5.0 / fog.x);
    float x = 5.0 * a / fog.x;
    return x >= 1.0 ? kFar : min(kFar, -log(1.0 - x) / a);
}

vec3 Fog(vec3 colour, vec3 ro, vec3 rd, float t, vec3 sun)
{
    vec3 glow = mix(Haze(sun), SunColour(sun) * 0.6, pow(max(dot(rd, sun), 0.0), 8.0));
    return mix(colour, glow, 1.0 - exp(-FogDepth(ro, rd, t)));
}

float Shadow(vec3 p, vec3 sun)
{
    float light = 1.0;
    float t = 0.03;
    for (int i = 0; i < 16; i++)
    {
        vec3 q = p + sun * t;
        float h = Scene(q, 3.0);
        light = min(light, 10.0 * h / t);
        if (light < 0.01 || q.y > gHeight * 1.7)
            break;
        t += clamp(h, 0.05, 0.8);
    }
    return clamp(light, 0.0, 1.0);
}

// Rock, meadow and snow, lit by the sun, the sky and light bounced off the valley.
vec3 Shade(vec3 p, float t, vec3 sun)
{
    float lod = Lod(t) + 0.5;
    float e = 0.0015 + 0.0012 * t;
    float h = Ground(p.xz, lod);
    vec3 n = normalize(vec3(h - Ground(p.xz + vec2(e, 0.0), lod), e, h - Ground(p.xz + vec2(0.0, e), lod)));
    float rise = clamp((p.y - gWater) / max(gHeight, 0.01), 0.0, 1.0);
    float strata = 0.5 + 0.35 * Noised(p.xz, Lattice(1.0), 20u).x + 0.15 * Noised(p.xz, Lattice(4.0), 21u).x;
    vec3 rock = mix(vec3(0.3, 0.15, 0.1), vec3(0.56, 0.4, 0.28), strata);
    vec3 meadow = mix(vec3(0.24, 0.29, 0.12), vec3(0.58, 0.47, 0.3), rise) * (0.75 + 0.5 * strata);
    vec3 albedo = mix(rock, meadow, smoothstep(0.8, 0.95, n.y));
    albedo = mix(albedo, vec3(0.95, 0.95, 1.0), smoothstep(0.55, 0.75, rise + 0.25 * n.y) * smoothstep(0.6, 0.8, n.y));
    vec3 sunColour = SunColour(sun);
    float diffuse = clamp(dot(n, sun), 0.0, 1.0);
    if (diffuse > 0.0)
        diffuse *= Shadow(p + n * 0.01, sun);
    float bounce = clamp(dot(n, normalize(vec3(-sun.x, 0.0, -sun.z))), 0.0, 1.0) * clamp(1.0 - p.y, 0.0, 1.0);
    return albedo * (sunColour * diffuse * 1.3 + Haze(sun) * (0.5 + 0.5 * n.y) * 0.38 + sunColour * bounce * 0.08);
}

vec3 Water(vec3 p, vec3 rd, float t, vec3 sun)
{
    vec3 ripple = Noised(p.xz, Lattice(8.0), 77u) * exp(-t * 0.25);
    vec3 n = normalize(vec3(-ripple.y * 0.02, 1.0, -ripple.z * 0.02));
    float fresnel = 0.03 + 0.97 * pow(1.0 - max(dot(-rd, n), 0.0), 5.0);
    float depth = clamp((gWater - Ground(p.xz, 4.0)) / max(gWater, 0.01), 0.0, 1.0); // the shore is shallow and dark
    return mix(vec3(0.04, 0.1, 0.13), Sky(p, reflect(rd, n), sun) * mix(0.35, 1.0, depth), fresnel);
}

vec3 Tonemap(vec3 x)
{
    x *= 0.75;
    x = (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14);
    return pow(clamp(x, 0.0, 1.0), vec3(1.0 / 2.2));
}

void main()
{
    gTile = int(uTile);
    gPeriod = int(uPeriod);
    gPathLen = gPeriod > 0 ? float(gPeriod) : kTile;
    SetupCamera();
    SetupScene();
    float z = uDistance;
    vec3 sun = SunDirection();

    // The camera rides the path over a smooth maximum of the ground just behind to a little ahead, so it
    // clears hills before it gets there, banking into the path's curves.
    float ride = 0.0;
    for (int i = 0; i < 7; i++)
    {
        float at = z - 0.3 + float(i) * 0.35;
        ride += exp(max(Ground(vec2(Path(at), at), 4.0), gWater) / 0.08);
    }
    ride = 0.08 * log(ride / 7.0);
    float lift = 0.07 + 1.1 * gRide * gRide + 0.1 * gRide;
    vec3 ro = vec3(Path(z), ride + lift, z);
    vec3 target = vec3(Path(z + 2.5), ride + lift * 0.6 - 0.05, z + 2.5);
    float curve = Path(z + 1.0) - 2.0 * Path(z) + Path(z - 1.0);
    float roll = clamp(-curve * 0.45, -0.3, 0.3);
    vec3 forward = normalize(target - ro);
    vec3 right = normalize(cross(vec3(sin(roll), cos(roll), 0.0), forward));
    vec3 up = cross(forward, right);
    vec3 d = vec3((gl_FragCoord.xy - 0.5 * RENDERSIZE) / RENDERSIZE.y, 0.5 / tan(radians(gFov) * 0.5));
    float pitch = radians(gPitch);
    float yaw = radians(gYaw);
    d.yz = vec2(d.y * cos(pitch) + d.z * sin(pitch), d.z * cos(pitch) - d.y * sin(pitch));
    d.xz = vec2(d.x * cos(yaw) + d.z * sin(yaw), d.z * cos(yaw) - d.x * sin(yaw));
    vec3 rd = normalize(d.x * right + d.y * up + d.z * forward);

    // March until the scene, the water or the fog stops the ray.
    float far = FogFar(ro, rd);
    float water = gHasWater && rd.y < 0.0 ? (gWater - ro.y) / rd.y : kFar * 2.0;
    float end = min(far, water);
    float top = gHeight * 1.7;
    float t = 0.02;
    float previousT = t;
    float previousH = 1.0;
    bool hit = false;
    for (int i = 0; i < 180; i++)
    {
        vec3 p = ro + rd * t;
        float h = Scene(p, max(Lod(t) - 2.5, 3.0));
        if (h < 0.0006 * t)
        {
            t = previousT + (t - previousT) * previousH / max(previousH - h, 1e-5); // where the ray crossed
            hit = true;
            break;
        }
        if (t > end || (p.y > top && rd.y >= 0.0))
            break;
        previousT = t;
        previousH = h;
        t += max(h * (0.6 + 0.015 * t), 0.003 * t + 0.002);
    }

    vec3 colour;
    if (hit && t < end)
        colour = Fog(Shade(ro + rd * t, t, sun), ro, rd, t, sun);
    else if (water < far)
        colour = Fog(Water(ro + rd * water, rd, water, sun), ro, rd, water, sun);
    else
        colour = Fog(Sky(ro, rd, sun), ro, rd, far, sun);
    vec2 q = gl_FragCoord.xy / RENDERSIZE;
    colour *= 0.75 + 0.25 * pow(16.0 * q.x * q.y * (1.0 - q.x) * (1.0 - q.y), 0.2);
    fragColor = vec4(Tonemap(colour), 1.0);
}
)";

/// The camera's settings the shader reads, by param name, and the global each sets (Travel speed is the
/// renderer's: it moves uDistance).
constexpr std::pair<const char*, const char*> kCameraGlobals[] = {
    {"sway", "gSway"}, {"height", "gRide"}, {"pitch", "gPitch"}, {"yaw", "gYaw"}, {"fieldOfView", "gFov"}};

/// `value` as a GLSL float literal: "0.5", "40.0".
auto Literal(float value) -> std::string
{
    char text[32];
    std::snprintf(text, sizeof text, "%.6g", static_cast<double>(value));
    std::string literal = text;
    if (literal.find_first_of(".e") == std::string::npos)
        literal += ".0";
    return literal;
}

/// Builds the shader's text from the View's nodes, each given its place k in the scene.
struct Writer
{
    const model::Graph& graph;
    SceneShader shader;
    std::string uniforms;  // the params' declarations
    std::string functions; // a Shape<k> per shape node
    std::string setup;     // SetupScene's body
    std::map<std::string, int> placed;

    /// Declares `node`'s params as uniforms u<k>_<name>, once; returns k.
    auto Place(const Node& node) -> int
    {
        if (const auto it = placed.find(node.id); it != placed.end())
            return it->second;
        const int k = static_cast<int>(placed.size());
        placed[node.id] = k;
        for (const auto& param : model::ParamsFor(node))
        {
            shader.uniforms.push_back({Uniform(k, param.name), node.id, param.name});
            uniforms += "uniform float " + Uniform(k, param.name) + ";\n";
        }
        return k;
    }

    static auto Uniform(int k, const char* param) -> std::string { return "u" + std::to_string(k) + "_" + param; }

    /// The expression for the distance to `node`'s shape at p: a call of its Shape<k>, written once.
    auto Shape(const Node& node) -> std::string
    {
        const bool written = placed.contains(node.id);
        const int k = Place(node);
        const std::string name = "Shape" + std::to_string(k);
        if (!written && node.type == NodeType::Terrain)
        {
            auto u = [&](const char* param) { return Uniform(k, param); };
            functions += "float " + name + "(vec3 p, float lod)\n{\n    return p.y - TerrainGround(p.xz, lod, " + u("height") + ", " + u("roughness") +
                         ", " + u("scale") + ", " + u("seed") + ");\n}\n\n";
            setup += "    gHeight = max(gHeight, TerrainTop(" + u("height") + "));\n    gHasWater = true;\n";
        }
        return name + "(p, lod)";
    }
};

} // namespace

auto GenerateShader(const model::Graph& graph, const model::Node& view) -> SceneShader
{
    Writer writer{graph, {}, {}, {}, {}, {}};
    const Node* shape = graph.Upstream(view.id, static_cast<int>(model::View3dInput::Shape));
    const Node* camera = graph.Upstream(view.id, static_cast<int>(model::View3dInput::Camera));
    const bool hasShape = shape != nullptr && shape->type == NodeType::Terrain;
    const std::string scene = hasShape ? writer.Shape(*shape) : "1e4"; // nothing: no ground, just the sky

    std::string setupCamera;
    const bool hasCamera = camera != nullptr && camera->type == NodeType::Camera;
    const int k = hasCamera ? writer.Place(*camera) : -1;
    const Node defaults{.type = NodeType::Camera, .params = model::CameraParams{}};
    for (const auto& [param, global] : kCameraGlobals)
    {
        const auto& def = model::ParamsFor(defaults)[static_cast<size_t>(model::ParamIndex(defaults, param))];
        setupCamera += std::string("    ") + global + " = " + (hasCamera ? Writer::Uniform(k, param) : Literal(def.get(defaults, def))) + ";\n";
    }

    SceneShader& shader = writer.shader;
    shader.text = "#version 410\n// A 3D View's scene, generated from its graph.\n\nout vec4 fragColor;\n";
    for (const char* frame : kFrameUniforms)
        shader.text += std::string("uniform ") + (std::string(frame) == "RENDERSIZE" ? "vec2 " : "float ") + frame + ";\n";
    shader.text += writer.uniforms + kLibrary + "\n" + writer.functions;
    shader.text += "float Scene(vec3 p, float lod)\n{\n    return " + scene + ";\n}\n\n";
    shader.text += "void SetupScene()\n{\n    gHeight = " + std::string(hasShape ? "0.0" : "1.0") + ";\n    gWater = 0.0;\n    gHasWater = false;\n" + writer.setup + "    gWater = gHasWater ? gHeight * 0.05 : 0.0;\n}\n\n";
    shader.text += "void SetupCamera()\n{\n" + setupCamera + "}\n" + kRender;
    return std::move(writer.shader);
}

auto UniformValues(const model::Graph& graph, const SceneShader& shader, const model::SignalValues& signals) -> std::vector<float>
{
    std::map<std::string, Node> modulated;
    std::vector<float> values;
    for (const auto& uniform : shader.uniforms)
    {
        auto it = modulated.find(uniform.nodeId);
        if (it == modulated.end())
        {
            const Node* node = graph.Find(uniform.nodeId);
            it = node != nullptr ? modulated.emplace(uniform.nodeId, model::ModulatedNode(graph, *node, signals)).first : modulated.end();
        }
        const int param = it != modulated.end() ? model::ParamIndex(it->second, uniform.param) : -1;
        if (param < 0)
        {
            values.push_back(0.0f);
            continue;
        }
        const auto& def = model::ParamsFor(it->second)[static_cast<size_t>(param)];
        values.push_back(def.get(it->second, def));
    }
    return values;
}

} // namespace gv::scene3d
