// Little drawings of what each node makes. See Screens.hpp.

#include "Screens.hpp"

namespace gv::prototype {

namespace {

const char* const kVertex = R"(
uniform mat4 uView, uBody;
uniform vec4 uFace; // left, bottom, right, top
uniform float uUp;
out vec2 vAt;
void main()
{
    vAt = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    gl_Position = uView * uBody * vec4(mix(uFace.xy, uFace.zw, vAt), uUp, 1.0);
}
)";

// `vAt` is 0..1 each way; `p` is the same in the node's units, so round things stay round.
const char* const kFragment = R"(
in vec2 vAt;
out vec4 fragColor;
uniform vec4 uFace;
uniform int uShows;
uniform float uSeconds, uBeat, uLfo, uScale, uOctaves, uHeight, uSunTurn, uSunTilt, uShape, uStrength;
uniform vec3 uInk, uPaper;
uniform sampler2D uPicture;

float hash(vec2 p)
{
    p = fract(p * vec2(0.1031, 0.1030));
    p += dot(p, p.yx + 33.33);
    return fract((p.x + p.y) * p.x);
}
float noise(vec2 p)
{
    vec2 cell = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(cell), hash(cell + vec2(1, 0)), f.x),
               mix(hash(cell + vec2(0, 1)), hash(cell + vec2(1, 1)), f.x), f.y);
}
float layered(vec2 p, float layers)
{
    float sum = 0.0;
    float size = 0.5;
    for (int i = 0; i < 7; ++i)
    {
        sum += size * clamp(layers - float(i), 0.0, 1.0) * noise(p);
        p = mat2(1.6, 1.2, -1.2, 1.6) * p;
        size *= 0.5;
    }
    return sum;
}
float cover(float distance_)
{
    return clamp(0.5 - distance_ / fwidth(distance_), 0.0, 1.0);
}
float steps(float v)
{
    float s = v * 5.0;
    return (floor(s) + smoothstep(0.5 - fwidth(s), 0.5 + fwidth(s), fract(s) )) / 5.0;
}
float curve(float y, float at, float width)
{
    float slope = length(vec2(1.0, dFdx(at) / max(dFdx(vAt.x) * (uFace.z - uFace.x), 1e-6)));
    return cover(abs(y - at) / slope - width);
}

void main()
{
    vec2 size = uFace.zw - uFace.xy;
    vec2 p = vAt * size;
    float ink = 0.0;

    if (uShows == 1)
    {
        float wave = 0.0;
        for (int i = 1; i < 6; ++i)
            wave += sin(vAt.x * 9.0 * float(i) + uSeconds * (3.0 + float(i) * 2.0)) / float(i);
        ink = curve(p.y, size.y * (0.5 + 0.17 * wave * (0.55 + 0.7 * uBeat)), 1.6);
    }
    else if (uShows == 2)
    {
        float bar = floor(vAt.x * 12.0);
        float tall = (0.15 + 0.75 * hash(vec2(bar, floor(uSeconds * 8.0))) * (0.35 + 0.65 * uBeat));
        tall *= mix(1.0, 0.35, bar / 12.0);
        float across = abs(fract(vAt.x * 12.0) - 0.5) - 0.3;
        ink = cover(max(across * size.x / 12.0, p.y - tall * size.y));
    }
    else if (uShows == 3)
        ink = 1.0 - steps(noise(p * 0.045 * uScale + uSeconds * 0.15));
    else if (uShows == 4)
        ink = 1.0 - steps(layered(p * 0.03 * uScale + uSeconds * 0.1, uOctaves) * 1.05);
    else if (uShows == 5)
    {
        ink = curve(p.y, size.y * (0.5 + 0.34 * sin(vAt.x * 12.566)), 1.6);
        vec2 dot_ = vec2(0.5, 0.5 + 0.34 * (uLfo * 2.0 - 1.0)) * size;
        ink = max(ink, cover(length(p - dot_) - 7.0));
    }
    else if (uShows == 6)
    {
        vec2 middle = vec2(0.5 + uSunTurn / 420.0, 0.12 + uSunTilt / 85.0 * 0.62) * size;
        vec2 away = p - middle;
        ink = cover(length(away) - size.y * 0.15);
        float ray = abs(fract(atan(away.y, away.x) / 6.28318 * 12.0) - 0.5) * 6.28318 / 12.0;
        float rays = max(ray * length(away) - 1.2, abs(length(away) - size.y * 0.27) - size.y * 0.055);
        ink = max(ink, cover(rays));
        ink = max(ink, cover(abs(p.y - size.y * 0.14) - 0.8));
    }
    else if (uShows == 7)
    {
        float level = layered(p * 0.018 * uScale + uSeconds * 0.05, uOctaves) * (2.0 + 7.0 * uHeight);
        ink = 1.0 - clamp(abs(fract(level) - 0.5) / fwidth(level) - 0.5, 0.0, 1.0);
    }
    else
    {
        // The picture, cropped to fill the screen.
        float shape = size.x / size.y;
        vec2 share = shape > uShape ? vec2(1.0, uShape / shape) : vec2(shape / uShape, 1.0);
        vec3 picture = texture(uPicture, (vAt - 0.5) * share + 0.5).rgb;
        ink = 1.0 - clamp((picture.g - uInk.g) / (uPaper.g - uInk.g), 0.0, 1.0);
    }

    // Round corners and a hairline round the edge.
    vec2 q = abs(p - size * 0.5) - size * 0.5 + 10.0;
    float edge = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - 10.0;
    vec3 colour = mix(uPaper, uInk, ink);
    colour = mix(colour, uInk, clamp(edge / fwidth(edge) + 2.0, 0.0, 1.0));
    fragColor = vec4(colour, uStrength * cover(edge));
}
)";

} // namespace

Screens::Screens()
    : m_program(kVertex, kFragment)
{
    glGenVertexArrays(1, &m_empty);
}

void Screens::Begin(const Graph& graph,
                    double seconds,
                    const Mat4& view,
                    GLuint picture,
                    float shape)
{
    const auto now = [&](SettingPlace place) { return graph.settings[place].now; };
    m_program.Use();
    m_program.Set("uView", view);
    m_program.Set("uSeconds", static_cast<float>(seconds));
    m_program.Set("uBeat", BeatAt(seconds));
    m_program.Set("uLfo", LfoAt(graph, seconds));
    m_program.Set("uScale", now(kNoiseScale));
    m_program.Set("uOctaves", now(kOctaves));
    m_program.Set("uHeight", now(kHeight));
    m_program.Set("uSunTurn", now(kSunTurn));
    m_program.Set("uSunTilt", now(kSunTilt));
    m_program.Set("uShape", shape);
    m_program.Set("uInk", kInk);
    m_program.Set("uPaper", kPaper);
    m_program.Set("uPicture", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, picture);
    glBindVertexArray(m_empty);
}

void Screens::Draw(const ScreenLook& look)
{
    if (look.strength <= 0.01f)
        return;

    m_program.Set("uBody", look.body);
    m_program.SetFace("uFace", look.face.left, look.face.bottom, look.face.right, look.face.top);
    m_program.Set("uUp", look.height);
    m_program.Set("uShows", static_cast<int>(look.shows));
    m_program.Set("uStrength", look.strength);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

} // namespace gv::prototype
