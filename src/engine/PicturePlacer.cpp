// The Place picture node's shader (see PicturePlacer.hpp).

#include "engine/PicturePlacer.hpp"

#include "common/metrics/GlObjects.hpp"
#include "engine/FullScreenShader.hpp"
#include "model/PicturePlacement.hpp"

#include <cmath>
#include <string>

namespace gv::engine {

namespace {

constexpr const char* kReadPicture = R"GLSL(#version 330 core
uniform sampler2D uPicture;
uniform bool uOpaque;
uniform bool uAsItIs;  // drawn as it came in
uniform vec4 uPart;    // what shows of the picture, 0..1: left, bottom, right, top
uniform vec2 uMiddle;  // the rectangle it's drawn as, in pixels
uniform vec2 uSize;
uniform vec2 uTurn;    // cosine, sine
in vec2 vUv;
out vec4 fragColor;

// One texel, its colour times its alpha.
vec4 readTexel(ivec2 at)
{
    vec4 texel = clamp(texelFetch(uPicture, at, 0), 0.0, 1.0);
    return uOpaque ? vec4(texel.rgb, 1.0) : vec4(texel.rgb * texel.a, texel.a);
}

// The average of the texels a pixel at `at` covers, of those that show: `first` to `last`. It's
// `texelsPerPixel` wide and high, at least one, which blends the four nearest when scaled up.
vec4 averageAt(vec2 at, vec2 texelsPerPixel, ivec2 first, ivec2 last)
{
    const int kMostEachWay = 64; // a picture a few pixels wide needn't read every texel
    vec2 reach = max(texelsPerPixel, 1.0) * 0.5;
    vec2 middle = clamp(at, vec2(first) + 0.5, vec2(last) + 0.5);
    vec2 low = middle - reach;
    vec2 high = middle + reach;
    ivec2 from = max(ivec2(floor(low)), first);
    ivec2 to = min(ivec2(ceil(high)) - 1, last);
    ivec2 stride = (to - from) / kMostEachWay + 1;
    vec4 sum = vec4(0.0);
    float total = 0.0;

    for (int y = from.y; y <= to.y; y += stride.y)
    {
        for (int x = from.x; x <= to.x; x += stride.x)
        {
            vec2 share = min(high, vec2(x, y) + 1.0) - max(low, vec2(x, y));
            sum += readTexel(ivec2(x, y)) * share.x * share.y;
            total += share.x * share.y;
        }
    }

    return sum / total;
}

)GLSL";

constexpr const char* kPlacePicture = R"GLSL(
// How much of a pixel at `at` a side `size` long covers, both from the side's middle.
vec2 covered(vec2 at, vec2 size)
{
    return clamp(min(at + 0.5, size * 0.5) - max(at - 0.5, size * -0.5), 0.0, 1.0);
}

void main()
{
    if (uAsItIs)
    {
        vec4 texel = texture(uPicture, vUv);
        fragColor = uOpaque ? vec4(texel.rgb, 1.0) : texel;
        return;
    }

    vec2 fromMiddle = gl_FragCoord.xy - uMiddle;
    vec2 onPicture = vec2(dot(fromMiddle, uTurn), dot(fromMiddle, vec2(-uTurn.y, uTurn.x)));
    vec2 cover = covered(onPicture, uSize);

    if (cover.x * cover.y <= 0.0)
    {
        fragColor = vec4(0.0);
        return;
    }

    vec2 texels = vec2(textureSize(uPicture, 0));
    vec2 start = uPart.xy * texels;
    vec2 shown = (uPart.zw - uPart.xy) * texels;
    ivec2 first = ivec2(floor(start + 0.01));
    ivec2 last = max(first, ivec2(ceil(start + shown - 0.01)) - 1);

    vec4 sum = averageAt(start + (onPicture / uSize + 0.5) * shown, shown / uSize, first, last);
    fragColor = sum.a > 0.0 ? vec4(sum.rgb / sum.a, sum.a * cover.x * cover.y) : vec4(0.0);
}
)GLSL";

} // namespace

PicturePlacer::PicturePlacer()
{
    const std::string source = std::string(kReadPicture) + kPlacePicture;
    m_program = LinkFullScreenShader(source.c_str());
    m_opaqueLocation = glGetUniformLocation(m_program, "uOpaque");
    m_asItIsLocation = glGetUniformLocation(m_program, "uAsItIs");
    m_partLocation = glGetUniformLocation(m_program, "uPart");
    m_middleLocation = glGetUniformLocation(m_program, "uMiddle");
    m_sizeLocation = glGetUniformLocation(m_program, "uSize");
    m_turnLocation = glGetUniformLocation(m_program, "uTurn");
    gl::GenVertexArrays(1, &m_vao);

    glUseProgram(m_program);
    glUniform1i(glGetUniformLocation(m_program, "uPicture"), 0); // the texture unit Draw binds
    glUseProgram(0);
}

PicturePlacer::~PicturePlacer()
{
    gl::DeleteVertexArrays(1, &m_vao);
    gl::DeleteProgram(m_program);
}

void PicturePlacer::PlaceOnFrame(const model::PlacePictureParams& settings, int width, int height)
{
    const auto frameWidth = static_cast<float>(width);
    const float frameHeight = static_cast<float>(height) / frameWidth;
    const model::PicturePlacement placed = model::PlacePicture(settings, frameHeight);
    const bool isAsItIs = placed == model::PlacePicture({}, frameHeight);

    glUniform1i(m_asItIsLocation, isAsItIs ? 1 : 0);
    glUniform4f(m_partLocation, placed.left, placed.bottom, placed.right, placed.top);
    glUniform2f(m_middleLocation, (0.5f + placed.middleX) * frameWidth,
                (0.5f * frameHeight + placed.middleY) * frameWidth);
    glUniform2f(m_sizeLocation, placed.width * frameWidth, placed.height * frameWidth);
    glUniform2f(m_turnLocation, std::cos(placed.turn), std::sin(placed.turn));
}

void PicturePlacer::Draw(GLuint picture,
                         PictureAlpha alpha,
                         const model::PlacePictureParams& settings,
                         GLuint fbo,
                         int width,
                         int height)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, width, height);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);

    glUseProgram(m_program);
    glUniform1i(m_opaqueLocation, alpha == PictureAlpha::Opaque ? 1 : 0);
    PlaceOnFrame(settings, width, height);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, picture);
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

} // namespace gv::engine
