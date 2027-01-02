// The Push picture node's shader (see PicturePusher.hpp).

#include "engine/PicturePusher.hpp"

#include "common/metrics/GlObjects.hpp"
#include "scene3d/GlProgram.hpp"

namespace gv::engine {

namespace {

// By model::PushEdges.
constexpr const char* kReadPicture = R"GLSL(
const int kWrap = 1;
const int kMirror = 2;
const int kSeeThrough = 3;

uniform sampler2D uPicture;
uniform bool uOpaque;
uniform int uEdges;

// The texel that shows at `at`, which may be past the edge of a picture of `size`.
ivec2 ontoPicture(ivec2 at, ivec2 size)
{
    if (uEdges == kWrap)
        return at - size * ivec2(floor(vec2(at) / vec2(size)));

    if (uEdges == kMirror)
    {
        ivec2 both = size * 2; // the picture, then its mirror image
        ivec2 inBoth = at - both * ivec2(floor(vec2(at) / vec2(both)));
        return min(inBoth, both - 1 - inBoth);
    }

    return clamp(at, ivec2(0), size - 1);
}

// One texel, its colour times its alpha.
vec4 readTexel(ivec2 at, ivec2 size)
{
    bool isOutside = any(lessThan(at, ivec2(0))) || any(greaterThanEqual(at, size));

    if (uEdges == kSeeThrough && isOutside)
        return vec4(0.0);

    vec4 texel = clamp(texelFetch(uPicture, ontoPicture(at, size), 0), 0.0, 1.0);
    return uOpaque ? vec4(texel.rgb, 1.0) : vec4(texel.rgb * texel.a, texel.a);
}

// The four texels round `at`, in texels, mixed. It lands on 256ths of a texel, as a GPU's own
// mixing does, so a push by whole pixels moves the picture without blurring it.
vec4 mixTexels(vec2 at, ivec2 size)
{
    vec2 corner = floor((at - 0.5) * 256.0 + 0.5) / 256.0;
    ivec2 first = ivec2(floor(corner));
    vec2 share = fract(corner);
    vec4 below = mix(readTexel(first, size), readTexel(first + ivec2(1, 0), size), share.x);
    vec4 above =
        mix(readTexel(first + ivec2(0, 1), size), readTexel(first + ivec2(1, 1), size), share.x);
    return mix(below, above, share.y);
}
)GLSL";

constexpr const char* kPushPicture = R"GLSL(
uniform vec2 uFrame;   // in pixels
uniform float uAmount; // how far a push of 1 goes, in heights of the frame
uniform float uBlock;  // the side of the squares that move as one, in pixels; 0: none
in vec2 vUv;
out vec4 fragColour;

// A field can be anything, also infinite or no number at all: that doesn't push.
float usablePush(float push)
{
    return abs(push) < 1e30 ? clamp(push, -100.0, 100.0) : 0.0;
}

// How far the picture is pushed at `pixel`, in heights of the frame. The fields span -1..1 from the
// bottom of the frame to the top, as Draw field shows them.
vec2 pushAt(vec2 pixel)
{
    vec2 at = uBlock > 0.0 ? (floor(pixel / uBlock) + 0.5) * uBlock : pixel;
    vec2 place = (at * 2.0 - uFrame) / uFrame.y;
    vec2 push = gvPushAt(vec3(place, 0.0));
    return uAmount * vec2(usablePush(push.x), usablePush(push.y));
}

void main()
{
    vec2 push = pushAt(gl_FragCoord.xy);

    if (push == vec2(0.0))
    {
        vec4 texel = texture(uPicture, vUv);
        fragColour = uOpaque ? vec4(texel.rgb, 1.0) : texel;
        return;
    }

    ivec2 size = textureSize(uPicture, 0);
    vec2 pixel = gl_FragCoord.xy - push * uFrame.y;
    vec4 mixed = mixTexels(pixel / uFrame * vec2(size), size);
    fragColour = mixed.a > 0.0 ? vec4(mixed.rgb / mixed.a, mixed.a) : vec4(0.0);
}
)GLSL";

} // namespace

auto PushGlsl(const std::optional<PushField>& sideways, const std::optional<PushField>& up)
    -> std::string
{
    std::string functions = "uniform vec2 uNumbers; // sideways and up, where no field is wired\n";

    if (sideways)
        functions += field::FunctionGlsl(sideways->program, "gvSideways");

    if (up)
        functions += field::FunctionGlsl(up->program, "gvUp");

    const std::string right = sideways ? "gvSideways(p).x" : "uNumbers.x";
    const std::string upward = up ? "gvUp(p).x" : "uNumbers.y";

    return functions + "vec2 gvPushAt(vec3 p)\n{\n    return vec2(" + right + ", " + upward +
           ");\n}\n";
}

PicturePushShader::PicturePushShader(const std::string& function)
{
    const std::string fragment = std::string("#version 330 core\nprecision highp float;\n") +
                                 field::Prelude() + function + kReadPicture + kPushPicture;
    m_program = scene3d::LinkProgram(scene3d::FullScreenVertexGlsl(), fragment, m_error);

    if (m_program == 0)
        return;

    m_opaque = glGetUniformLocation(m_program, "uOpaque");
    m_frame = glGetUniformLocation(m_program, "uFrame");
    m_numbers = glGetUniformLocation(m_program, "uNumbers");
    m_amount = glGetUniformLocation(m_program, "uAmount");
    m_edges = glGetUniformLocation(m_program, "uEdges");
    m_block = glGetUniformLocation(m_program, "uBlock");
    m_sideways = glGetUniformLocation(m_program, "gvSideways_u");
    m_up = glGetUniformLocation(m_program, "gvUp_u");
    gl::GenVertexArrays(1, &m_vao);

    glUseProgram(m_program);
    glUniform1i(glGetUniformLocation(m_program, "uPicture"), 0); // the texture unit Draw binds
    glUseProgram(0);
}

PicturePushShader::~PicturePushShader()
{
    // GL ignores the names that are still 0.
    gl::DeleteVertexArrays(1, &m_vao);
    gl::DeleteProgram(m_program);
}

void PicturePushShader::SetFieldNumbers(GLint location, const std::optional<PushField>& field)
{
    const bool hasNumbers = location >= 0 && field && !field->numbers.empty();

    if (hasNumbers)
        glUniform1fv(location, static_cast<GLsizei>(field->numbers.size()), field->numbers.data());
}

void PicturePushShader::SetUniforms(const PushStep& push,
                                    PictureAlpha alpha,
                                    int width,
                                    int height) const
{
    const model::PushPictureParams& settings = push.settings;

    glUniform1i(m_opaque, alpha == PictureAlpha::Opaque ? 1 : 0);
    glUniform2f(m_frame, static_cast<float>(width), static_cast<float>(height));
    glUniform2f(m_numbers, settings.sideways, settings.up);
    glUniform1f(m_amount, settings.amount);
    glUniform1i(m_edges, static_cast<GLint>(settings.edges));
    glUniform1f(m_block, static_cast<float>(settings.block));
    SetFieldNumbers(m_sideways, push.sideways);
    SetFieldNumbers(m_up, push.up);
}

void PicturePushShader::Draw(GLuint picture,
                             PictureAlpha alpha,
                             const PushStep& push,
                             GLuint fbo,
                             int width,
                             int height) const
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, width, height);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);

    glUseProgram(m_program);
    SetUniforms(push, alpha, width, height);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, picture);
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

auto PicturePushShaderFor(PicturePushShaders& shaders, const PushStep& push)
    -> std::shared_ptr<PicturePushShader>
{
    auto& shader = shaders[push.function];

    if (shader == nullptr)
        shader = std::make_shared<PicturePushShader>(push.function);

    return shader;
}

} // namespace gv::engine
