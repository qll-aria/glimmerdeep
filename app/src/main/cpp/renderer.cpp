#include "renderer.h"
#include "platform_bridge.h"
#include <android/log.h>
#include <cmath>

#define RLOGI(...) __android_log_print(ANDROID_LOG_INFO, "GlimmerGL", __VA_ARGS__)
#define RLOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GlimmerGL", __VA_ARGS__)

namespace gd {

namespace {

const char* kShapeVS = R"(#version 300 es
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aCol;
layout(location = 3) in float aMode;

uniform vec2 uCam;
uniform vec2 uViewSize;

out vec2 vUV;
out vec4 vCol;
out float vMode;

void main() {
    vec2 p = aPos - uCam;
    vec2 ndc = vec2((p.x / uViewSize.x) * 2.0 - 1.0,
                    1.0 - (p.y / uViewSize.y) * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    vUV = aUV;
    vCol = aCol;
    vMode = aMode;
}
)";

const char* kShapeFS = R"(#version 300 es
precision mediump float;
in vec2 vUV;
in vec4 vCol;
in float vMode;

out vec4 fragColor;

void main() {
    float alpha = vCol.a;
    if (vMode > 0.5 && vMode < 1.5) {
        float d = length(vUV * 2.0 - 1.0);
        if (d >= 1.0) discard;
        float falloff = pow(1.0 - d, 2.35);
        alpha *= falloff;
    } else if (vMode >= 1.5 && vMode < 2.5) {
        float d = length(vUV * 2.0 - 1.0);
        if (d >= 1.0) discard;
        alpha *= smoothstep(1.0, 0.80, d);
    } else if (vMode >= 2.5) {
        float innerR = clamp(vMode - 3.0, 0.1, 0.96);
        float d = length(vUV * 2.0 - 1.0);
        if (d >= 1.0 || d <= innerR * 0.85) discard;
        float outerFade = smoothstep(1.0, 0.86, d);
        float innerFade = smoothstep(innerR * 0.85, innerR, d);
        alpha *= outerFade * innerFade;
    }
    fragColor = vec4(vCol.rgb, alpha);
}
)";

const char* kFullscreenVS = R"(#version 300 es
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
out vec2 vUV;
void main() {
    gl_Position = vec4(aPos, 0.0, 1.0);
    vUV = aUV;
}
)";

const char* kBlurFS = R"(#version 300 es
precision mediump float;
in vec2 vUV;
uniform sampler2D uTex;
uniform vec2 uDir;
out vec4 fragColor;

void main() {
    vec4 sum = texture(uTex, vUV) * 0.227027;
    sum += texture(uTex, vUV + uDir * 1.384615) * 0.316216;
    sum += texture(uTex, vUV - uDir * 1.384615) * 0.316216;
    sum += texture(uTex, vUV + uDir * 3.230769) * 0.070270;
    sum += texture(uTex, vUV - uDir * 3.230769) * 0.070270;
    fragColor = sum;
}
)";

const char* kCompositeFS = R"(#version 300 es
precision mediump float;
in vec2 vUV;
uniform sampler2D uScene;
uniform sampler2D uBloom;
uniform float uBloomIntensity;
uniform float uHurtFlash;
uniform float uFadeBlack;
uniform float uButterflyMode;
uniform float uButterflyWarn;
out vec4 fragColor;

void main() {
    vec3 sceneCol = texture(uScene, vUV).rgb;
    vec3 bloomCol = texture(uBloom, vUV).rgb;
    vec3 col = sceneCol + bloomCol * uBloomIntensity;

    col = col / (vec3(1.0) + col * 0.18);

    vec2 vigUV = vUV * 2.0 - 1.0;
    float vig = 1.0 - dot(vigUV * vec2(0.55, 0.72), vigUV * vec2(0.55, 0.72)) * 0.32;
    col *= clamp(vig, 0.62, 1.0);

    if (uButterflyMode > 0.001) {
        // Deep cyan-teal Nine Sols Scout-mode tint + vignette so gold frame & cyan Nymph pop clearly
        vec3 dimCol = col * vec3(0.42, 0.60, 0.70) + vec3(0.015, 0.055, 0.075);
        col = mix(col, dimCol, uButterflyMode * 0.78);
        float scoutVig = clamp(1.0 - dot(vigUV * vec2(0.58, 0.78), vigUV * vec2(0.58, 0.78)) * 0.36, 0.58, 1.0);
        col *= mix(1.0, scoutVig, uButterflyMode);
        float edgeDist = min(min(vUV.x, 1.0 - vUV.x), min(vUV.y, 1.0 - vUV.y));
        float rimGlow = pow(clamp(1.0 - edgeDist / 0.14, 0.0, 1.0), 2.4);
        vec3 auraColor = mix(vec3(0.20, 0.90, 0.88), vec3(1.0, 0.28, 0.24), clamp(uButterflyWarn, 0.0, 1.0));
        col += auraColor * rimGlow * (0.34 + 0.36 * uButterflyWarn) * uButterflyMode;
    }

    if (uHurtFlash > 0.001) {
        float edge = smoothstep(0.35, 1.25, length(vigUV));
        col = mix(col, vec3(0.95, 0.14, 0.28), edge * uHurtFlash * 0.75);
    }

    col *= (1.0 - clamp(uFadeBlack, 0.0, 1.0));
    fragColor = vec4(col, 1.0);
}
)";

const char* kTexVS = R"(#version 300 es
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
uniform vec2 uViewSize;
out vec2 vUV;
void main() {
    vec2 ndc = vec2((aPos.x / uViewSize.x) * 2.0 - 1.0,
                    1.0 - (aPos.y / uViewSize.y) * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    vUV = aUV;
}
)";

const char* kTexFS = R"(#version 300 es
precision mediump float;
in vec2 vUV;
uniform sampler2D uTex;
uniform vec4 uTint;
out vec4 fragColor;
void main() {
    fragColor = texture(uTex, vUV) * uTint;
}
)";

const char* kAtlasVS = R"(#version 300 es
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aCol;
uniform vec2 uViewSize;
out vec2 vUV;
out vec4 vCol;
void main() {
    vec2 ndc = vec2((aPos.x / uViewSize.x) * 2.0 - 1.0,
                    1.0 - (aPos.y / uViewSize.y) * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    vUV = aUV;
    vCol = aCol;
}
)";

const char* kAtlasFS = R"(#version 300 es
precision mediump float;
in vec2 vUV;
in vec4 vCol;
uniform sampler2D uTex;
out vec4 fragColor;
void main() {
    vec4 t = texture(uTex, vUV);
    fragColor = t * vCol;
}
)";

const char* kWorldSpriteVS = R"(#version 300 es
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aCol;
layout(location = 3) in float aFlash;
layout(location = 4) in float aPalette;
uniform vec2 uCam;
uniform vec2 uViewSize;
out vec2 vUV;
out vec4 vCol;
out float vFlash;
out float vPalette;
void main() {
    vec2 p = aPos - uCam;
    vec2 ndc = vec2((p.x / uViewSize.x) * 2.0 - 1.0,
                    1.0 - (p.y / uViewSize.y) * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    vUV = aUV;
    vCol = aCol;
    vFlash = aFlash;
    vPalette = aPalette;
}
)";

const char* kWorldSpriteFS = R"(#version 300 es
precision mediump float;
in vec2 vUV;
in vec4 vCol;
in float vFlash;
in float vPalette;
uniform sampler2D uTex;
out vec4 fragColor;
void main() {
    vec4 t = texture(uTex, vUV);
    if (t.a < 0.01) discard;
    vec3 src = t.rgb;
    if (vPalette > 0.5) {
        float lum = clamp(dot(src, vec3(0.35, 0.50, 0.15)), 0.0, 1.0);
        float t1 = clamp(lum / 0.52, 0.0, 1.0);
        float t2 = clamp((lum - 0.52) / 0.48, 0.0, 1.0);
        vec3 cDark = (vPalette < 1.5) ? vec3(0.48, 0.16, 0.02) : vec3(0.08, 0.18, 0.62);
        vec3 cMid  = (vPalette < 1.5) ? vec3(1.00, 0.72, 0.14) : vec3(0.16, 0.84, 1.00);
        vec3 cHot  = (vPalette < 1.5) ? vec3(1.00, 0.99, 0.84) : vec3(0.92, 1.00, 1.00);
        src = (lum < 0.52) ? mix(cDark, cMid, t1) : mix(cMid, cHot, t2);
    }
    vec3 rgb = mix(src * vCol.rgb, vec3(1.0, 0.99, 0.96), clamp(vFlash, 0.0, 1.0));
    fragColor = vec4(rgb, t.a * vCol.a);
}
)";

static const uint8_t* glyph5x7(char c) {
    static const uint8_t kSpace[7] = {0,0,0,0,0,0,0};
    static const uint8_t kDigits[10][7] = {
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},
        {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
        {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F},
        {0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E},
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},
        {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},
        {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},
        {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
    };
    static const uint8_t kUpper[26][7] = {
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},
        {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},
        {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C},
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F},
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F},
        {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E},
        {0x07,0x02,0x02,0x02,0x12,0x12,0x0C},
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11},
        {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11},
        {0x11,0x19,0x15,0x13,0x11,0x11,0x11},
        {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},
        {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D},
        {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
        {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E},
        {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E},
        {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
        {0x11,0x11,0x11,0x15,0x15,0x1B,0x11},
        {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
        {0x11,0x11,0x0A,0x04,0x04,0x04,0x04},
        {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},
    };
    static const uint8_t kColon[7]  = {0x00,0x04,0x04,0x00,0x04,0x04,0x00};
    static const uint8_t kDot[7]    = {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C};
    static const uint8_t kSlash[7]  = {0x01,0x01,0x02,0x04,0x08,0x10,0x10};
    static const uint8_t kMinus[7]  = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
    static const uint8_t kPlus[7]   = {0x00,0x04,0x04,0x1F,0x04,0x04,0x00};
    static const uint8_t kPct[7]    = {0x18,0x19,0x02,0x04,0x08,0x13,0x03};
    static const uint8_t kBang[7]   = {0x04,0x04,0x04,0x04,0x04,0x00,0x04};
    static const uint8_t kStar[7]   = {0x00,0x15,0x0E,0x1F,0x0E,0x15,0x00};

    if (c >= '0' && c <= '9') return kDigits[c - '0'];
    if (c >= 'A' && c <= 'Z') return kUpper[c - 'A'];
    if (c >= 'a' && c <= 'z') return kUpper[c - 'a'];
    if (c == ':') return kColon;
    if (c == '.') return kDot;
    if (c == '/') return kSlash;
    if (c == '-') return kMinus;
    if (c == '+') return kPlus;
    if (c == '%') return kPct;
    if (c == '!') return kBang;
    if (c == '*') return kStar;
    return kSpace;
}

} // namespace

Renderer::~Renderer() {
    releaseGL();
}

GLuint Renderer::compileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        RLOGE("Shader compile error: %s", log);
    }
    return s;
}

GLuint Renderer::linkProgram(const char* vs, const char* fs) {
    GLuint v = compileShader(GL_VERTEX_SHADER, vs);
    GLuint f = compileShader(GL_FRAGMENT_SHADER, fs);
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        RLOGE("Program link error: %s", log);
    }
    glDeleteShader(v);
    glDeleteShader(f);
    return p;
}

void Renderer::onSurfaceCreated() {
    releaseGL();

    shapeProg_ = linkProgram(kShapeVS, kShapeFS);
    blurProg_  = linkProgram(kFullscreenVS, kBlurFS);
    compProg_  = linkProgram(kFullscreenVS, kCompositeFS);
    texProg_         = linkProgram(kTexVS, kTexFS);
    atlasProg_       = linkProgram(kAtlasVS, kAtlasFS);
    worldSpriteProg_ = linkProgram(kWorldSpriteVS, kWorldSpriteFS);

    // Cache every uniform location once!
    locShapeCam_     = glGetUniformLocation(shapeProg_, "uCam");
    locShapeView_    = glGetUniformLocation(shapeProg_, "uViewSize");
    locBlurDir_      = glGetUniformLocation(blurProg_,  "uDir");
    locBlurTex_      = glGetUniformLocation(blurProg_,  "uTex");
    locCompScene_    = glGetUniformLocation(compProg_,  "uScene");
    locCompBloom_    = glGetUniformLocation(compProg_,  "uBloom");
    locCompBloomInt_ = glGetUniformLocation(compProg_,  "uBloomIntensity");
    locCompHurt_     = glGetUniformLocation(compProg_,  "uHurtFlash");
    locCompFade_     = glGetUniformLocation(compProg_,  "uFadeBlack");
    locCompBfMode_   = glGetUniformLocation(compProg_,  "uButterflyMode");
    locCompBfWarn_   = glGetUniformLocation(compProg_,  "uButterflyWarn");
    locTexView_      = glGetUniformLocation(texProg_,   "uViewSize");
    locTexSampler_   = glGetUniformLocation(texProg_,   "uTex");
    locTexTint_      = glGetUniformLocation(texProg_,   "uTint");
    locAtlasView_    = glGetUniformLocation(atlasProg_, "uViewSize");
    locAtlasSampler_ = glGetUniformLocation(atlasProg_, "uTex");
    locWsCam_        = glGetUniformLocation(worldSpriteProg_, "uCam");
    locWsView_       = glGetUniformLocation(worldSpriteProg_, "uViewSize");
    locWsSampler_    = glGetUniformLocation(worldSpriteProg_, "uTex");

    // Dynamic shape batch VAO/VBO
    glGenVertexArrays(1, &batchVao_);
    glGenBuffers(1, &batchVbo_);
    glBindVertexArray(batchVao_);
    glBindBuffer(GL_ARRAY_BUFFER, batchVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, x));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, u));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, r));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, mode));
    glBindVertexArray(0);

    // Fullscreen quad VAO/VBO
    static const float fsQuad[24] = {
        -1.f, -1.f, 0.f, 0.f,
         1.f, -1.f, 1.f, 0.f,
         1.f,  1.f, 1.f, 1.f,
        -1.f, -1.f, 0.f, 0.f,
         1.f,  1.f, 1.f, 1.f,
        -1.f,  1.f, 0.f, 1.f
    };
    glGenVertexArrays(1, &quadVao_);
    glGenBuffers(1, &quadVbo_);
    glBindVertexArray(quadVao_);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(fsQuad), fsQuad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glBindVertexArray(0);

    // Textured UI quad VAO/VBO (batched per-flush for UTF-8 text)
    glGenVertexArrays(1, &texVao_);
    glGenBuffers(1, &texVbo_);
    glBindVertexArray(texVao_);
    glBindBuffer(GL_ARRAY_BUFFER, texVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glBindVertexArray(0);

    // Batched Icon Atlas VAO/VBO (renders all icons in 1 draw call!)
    glGenVertexArrays(1, &atlasVao_);
    glGenBuffers(1, &atlasVbo_);
    glBindVertexArray(atlasVao_);
    glBindBuffer(GL_ARRAY_BUFFER, atlasVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(AtlasVertex), (void*)offsetof(AtlasVertex, x));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(AtlasVertex), (void*)offsetof(AtlasVertex, u));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(AtlasVertex), (void*)offsetof(AtlasVertex, r));
    glBindVertexArray(0);

    // World-Space P0 Actor Sprite VAO/VBO
    glGenVertexArrays(1, &wsVao_);
    glGenBuffers(1, &wsVbo_);
    glBindVertexArray(wsVao_);
    glBindBuffer(GL_ARRAY_BUFFER, wsVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(WorldSpriteVertex), (void*)offsetof(WorldSpriteVertex, x));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(WorldSpriteVertex), (void*)offsetof(WorldSpriteVertex, u));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(WorldSpriteVertex), (void*)offsetof(WorldSpriteVertex, r));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(WorldSpriteVertex), (void*)offsetof(WorldSpriteVertex, flash));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, sizeof(WorldSpriteVertex), (void*)offsetof(WorldSpriteVertex, palette));
    glBindVertexArray(0);

    sceneVerts_.reserve(24000);
    glowVerts_.reserve(16000);
    worldSpriteVerts_.reserve(256);
    yimuHeroVerts_.reserve(64);
    yimuVfxAlphaVerts_.reserve(256);
    yimuVfxAddVerts_.reserve(512);
    uiVerts_.reserve(8000);
    uiChromeBgVerts_.reserve(512);
    uiChromeFgVerts_.reserve(512);
    uiAtlasVerts_.reserve(512);
    uiVfxVerts_.reserve(64);
    uiTextCmds_.reserve(64);
    textQuadVerts_.reserve(64 * 24);
    textKeyBuf_.reserve(128);

    createFramebuffers();
    loadTextureAsset("textures/icons_atlas.png",     iconAtlasTex_, &atlasW_, &atlasH_);
    loadTextureAsset("textures/actors_atlas.png",    actorAtlasTex_);
    loadTextureAsset("textures/yimu_hero_atlas.png", yimuHeroTex_);
    loadTextureAsset("textures/yimu_vfx_atlas.png",  yimuVfxTex_);
    loadTextureAsset("textures/ui_chrome_atlas.png", uiChromeTex_);
    loadTextureAsset("textures/title_keyart.png",    titleBgTex_);
    loadTextureAsset("textures/title_logo.png",      titleLogoTex_);
    RLOGI("OpenGL ES 3.0 Bloom + Atlas renderer initialized (icons=%u, actors=%u, yimuHero=%u, yimuVfx=%u, uiChrome=%u, title=%u/%u)",
          iconAtlasTex_, actorAtlasTex_, yimuHeroTex_, yimuVfxTex_, uiChromeTex_, titleBgTex_, titleLogoTex_);
}

void Renderer::loadTextureAsset(const char* path, GLuint& outTex, int* outW, int* outH) {
    if (outTex) { glDeleteTextures(1, &outTex); outTex = 0; }
    if (outW) *outW = 0;
    if (outH) *outH = 0;
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (!platformLoadAssetRgba(path, w, h, rgba) || w <= 0 || h <= 0) {
        RLOGI("Asset %s not found; using fallback", path);
        return;
    }
    glGenTextures(1, &outTex);
    glBindTexture(GL_TEXTURE_2D, outTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (outW) *outW = w;
    if (outH) *outH = h;
}

void Renderer::onSurfaceChanged(int width, int height) {
    int nw = std::max(64, width);
    int nh = std::max(64, height);
    if (nw == screenW_ && nh == screenH_ && sceneFbo_ != 0) return;
    screenW_ = nw;
    screenH_ = nh;
    glowW_ = std::max(64, screenW_ / 4);
    glowH_ = std::max(64, screenH_ / 4);
    createFramebuffers();
}

void Renderer::createFramebuffers() {
    destroyFramebuffers();

    auto makeTarget = [](GLuint& fbo, GLuint& tex, int w, int h) {
        glGenFramebuffers(1, &fbo);
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    };

    makeTarget(sceneFbo_, sceneTex_, screenW_, screenH_);
    makeTarget(glowFbo_[0], glowTex_[0], glowW_, glowH_);
    makeTarget(glowFbo_[1], glowTex_[1], glowW_, glowH_);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::destroyFramebuffers() {
    if (sceneFbo_) { glDeleteFramebuffers(1, &sceneFbo_); sceneFbo_ = 0; }
    if (sceneTex_) { glDeleteTextures(1, &sceneTex_); sceneTex_ = 0; }
    for (int i = 0; i < 2; ++i) {
        if (glowFbo_[i]) { glDeleteFramebuffers(1, &glowFbo_[i]); glowFbo_[i] = 0; }
        if (glowTex_[i]) { glDeleteTextures(1, &glowTex_[i]); glowTex_[i] = 0; }
    }
}

void Renderer::releaseGL() {
    destroyFramebuffers();
    if (iconAtlasTex_) { glDeleteTextures(1, &iconAtlasTex_); iconAtlasTex_ = 0; }
    atlasW_ = atlasH_ = 0;
    if (actorAtlasTex_) { glDeleteTextures(1, &actorAtlasTex_); actorAtlasTex_ = 0; }
    if (yimuHeroTex_) { glDeleteTextures(1, &yimuHeroTex_); yimuHeroTex_ = 0; }
    if (yimuVfxTex_)   { glDeleteTextures(1, &yimuVfxTex_);   yimuVfxTex_ = 0; }
    if (uiChromeTex_)  { glDeleteTextures(1, &uiChromeTex_);  uiChromeTex_ = 0; }
    if (titleBgTex_)   { glDeleteTextures(1, &titleBgTex_);   titleBgTex_ = 0; }
    if (titleLogoTex_) { glDeleteTextures(1, &titleLogoTex_); titleLogoTex_ = 0; }
    for (auto& kv : textCache_) {
        if (kv.second.tex) glDeleteTextures(1, &kv.second.tex);
    }
    textCache_.clear();

    if (batchVao_) { glDeleteVertexArrays(1, &batchVao_); batchVao_ = 0; }
    if (batchVbo_) { glDeleteBuffers(1, &batchVbo_); batchVbo_ = 0; }
    if (quadVao_)  { glDeleteVertexArrays(1, &quadVao_); quadVao_ = 0; }
    if (quadVbo_)  { glDeleteBuffers(1, &quadVbo_); quadVbo_ = 0; }
    if (texVao_)   { glDeleteVertexArrays(1, &texVao_); texVao_ = 0; }
    if (texVbo_)   { glDeleteBuffers(1, &texVbo_); texVbo_ = 0; }
    if (atlasVao_) { glDeleteVertexArrays(1, &atlasVao_); atlasVao_ = 0; }
    if (atlasVbo_) { glDeleteBuffers(1, &atlasVbo_); atlasVbo_ = 0; }
    if (wsVao_)    { glDeleteVertexArrays(1, &wsVao_); wsVao_ = 0; }
    if (wsVbo_)    { glDeleteBuffers(1, &wsVbo_); wsVbo_ = 0; }

    if (shapeProg_)       { glDeleteProgram(shapeProg_); shapeProg_ = 0; }
    if (blurProg_)        { glDeleteProgram(blurProg_); blurProg_ = 0; }
    if (compProg_)        { glDeleteProgram(compProg_); compProg_ = 0; }
    if (texProg_)         { glDeleteProgram(texProg_); texProg_ = 0; }
    if (atlasProg_)       { glDeleteProgram(atlasProg_); atlasProg_ = 0; }
    if (worldSpriteProg_) { glDeleteProgram(worldSpriteProg_); worldSpriteProg_ = 0; }
}

void Renderer::beginWorld(const Vec2& camPos, const Vec2& shakeOffset,
                          const Color& skyTop, const Color& skyBot) {
    frameCounter_++;
    inUI_ = false;
    curCam_ = camPos + shakeOffset;
    sceneVerts_.clear();
    glowVerts_.clear();
    worldSpriteVerts_.clear();
    yimuHeroVerts_.clear();
    yimuVfxAlphaVerts_.clear();
    yimuVfxAddVerts_.clear();

    drawRectGradV(curCam_.x - 16.0f, curCam_.y - 16.0f,
                  kVirtualW + 32.0f, kVirtualH + 32.0f, skyTop, skyBot, false);
}

void Renderer::flushBatch(const std::vector<Vertex>& verts, float camX, float camY, bool additive, bool upload) {
    if (verts.empty()) return;
    glUseProgram(shapeProg_);
    glUniform2f(locShapeCam_, camX, camY);
    glUniform2f(locShapeView_, kVirtualW, kVirtualH);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);

    glBindVertexArray(batchVao_);
    if (upload) {
        glBindBuffer(GL_ARRAY_BUFFER, batchVbo_);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(verts.size() * sizeof(Vertex)),
                     verts.data(), GL_STREAM_DRAW);
    }
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(verts.size()));
    glBindVertexArray(0);
}

void Renderer::flushAtlasBatch() {
    if (uiAtlasVerts_.empty() || iconAtlasTex_ == 0) {
        uiAtlasVerts_.clear();
        return;
    }
    glUseProgram(atlasProg_);
    glUniform2f(locAtlasView_, kVirtualW, kVirtualH);
    glUniform1i(locAtlasSampler_, 0);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, iconAtlasTex_);

    glBindVertexArray(atlasVao_);
    glBindBuffer(GL_ARRAY_BUFFER, atlasVbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(uiAtlasVerts_.size() * sizeof(AtlasVertex)),
                 uiAtlasVerts_.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(uiAtlasVerts_.size()));
    glBindVertexArray(0);
    uiAtlasVerts_.clear();
}

void Renderer::flushWorldSpriteList(GLuint tex, const std::vector<WorldSpriteVertex>& verts,
                                    float camX, float camY, bool additive, bool upload) {
    if (verts.empty() || tex == 0) return;
    glUseProgram(worldSpriteProg_);
    glUniform2f(locWsCam_, camX, camY);
    glUniform2f(locWsView_, kVirtualW, kVirtualH);
    glUniform1i(locWsSampler_, 0);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);

    glBindVertexArray(wsVao_);
    if (upload) {
        glBindBuffer(GL_ARRAY_BUFFER, wsVbo_);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(verts.size() * sizeof(WorldSpriteVertex)),
                     verts.data(), GL_STREAM_DRAW);
    }
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(verts.size()));
    glBindVertexArray(0);
}

void Renderer::drawWorldSprite(ActorSpriteId id, float anchorWorldX, float footOrCenterY,
                               float targetHeight, bool flipX, bool alignFeet,
                               float scaleX, float scaleY, float rotRad,
                               const Color& tint, float whiteFlash) {
    if (actorAtlasTex_ == 0) return;
    const auto& sr = getActorSpriteRect(id);
    float h = targetHeight * scaleY;
    float w = targetHeight * sr.aspect * scaleX;
    float ax = flipX ? (1.0f - sr.anchorX) : sr.anchorX;
    float ay = alignFeet ? sr.footY : 0.5f;

    float lx0 = -ax * w, lx1 = (1.0f - ax) * w;
    float ly0 = -ay * h, ly1 = (1.0f - ay) * h;
    float u0 = flipX ? sr.u1 : sr.u0, u1 = flipX ? sr.u0 : sr.u1;
    float v0 = sr.v0, v1 = sr.v1;

    float ca = (std::fabs(rotRad) > 1e-4f) ? std::cos(rotRad) : 1.0f;
    float sa = (std::fabs(rotRad) > 1e-4f) ? std::sin(rotRad) : 0.0f;
    auto xf = [&](float lx, float ly) -> Vec2 { return {anchorWorldX + lx * ca - ly * sa, footOrCenterY + lx * sa + ly * ca}; };
    Vec2 p0 = xf(lx0, ly0), p1 = xf(lx1, ly0), p2 = xf(lx1, ly1), p3 = xf(lx0, ly1);

    worldSpriteVerts_.push_back({p0.x, p0.y, u0, v0, tint.r, tint.g, tint.b, tint.a, whiteFlash, 0.0f});
    worldSpriteVerts_.push_back({p1.x, p1.y, u1, v0, tint.r, tint.g, tint.b, tint.a, whiteFlash, 0.0f});
    worldSpriteVerts_.push_back({p2.x, p2.y, u1, v1, tint.r, tint.g, tint.b, tint.a, whiteFlash, 0.0f});
    worldSpriteVerts_.push_back({p0.x, p0.y, u0, v0, tint.r, tint.g, tint.b, tint.a, whiteFlash, 0.0f});
    worldSpriteVerts_.push_back({p2.x, p2.y, u1, v1, tint.r, tint.g, tint.b, tint.a, whiteFlash, 0.0f});
    worldSpriteVerts_.push_back({p3.x, p3.y, u0, v1, tint.r, tint.g, tint.b, tint.a, whiteFlash, 0.0f});
}

void Renderer::drawYimuFrame(int frameIndex, float anchorWorldX, float footOrCenterY,
                             float idleHeight, bool flipX, bool alignFeet,
                             float scaleX, float scaleY, float rotRad,
                             const Color& tint, float whiteFlash, float hemSway) {
    if (yimuHeroTex_ == 0) return;
    const auto& sr = getYimuFrameRect(frameIndex);
    float baseH = idleHeight * sr.heightRatio;
    float h = baseH * scaleY;
    float w = baseH * sr.aspect * scaleX;
    float ax = flipX ? (1.0f - sr.anchorX) : sr.anchorX;
    float ay = alignFeet ? sr.footY : 0.5f;

    float lx0 = -ax * w, lx1 = (1.0f - ax) * w;
    float ly0 = -ay * h, ly1 = (1.0f - ay) * h;
    float u0 = flipX ? sr.u1 : sr.u0, u1 = flipX ? sr.u0 : sr.u1;
    float v0 = sr.v0, v1 = sr.v1;

    float ca = (std::fabs(rotRad) > 1e-4f) ? std::cos(rotRad) : 1.0f;
    float sa = (std::fabs(rotRad) > 1e-4f) ? std::sin(rotRad) : 0.0f;
    auto xf = [&](float lx, float ly) -> Vec2 { return {anchorWorldX + lx * ca - ly * sa, footOrCenterY + lx * sa + ly * ca}; };
    auto emit = [&](Vec2 a, Vec2 b, Vec2 c, Vec2 d, float ua, float ub, float va, float vb) {
        yimuHeroVerts_.push_back({a.x, a.y, ua, va, tint.r, tint.g, tint.b, tint.a, whiteFlash, 0.0f});
        yimuHeroVerts_.push_back({b.x, b.y, ub, va, tint.r, tint.g, tint.b, tint.a, whiteFlash, 0.0f});
        yimuHeroVerts_.push_back({c.x, c.y, ub, vb, tint.r, tint.g, tint.b, tint.a, whiteFlash, 0.0f});
        yimuHeroVerts_.push_back({a.x, a.y, ua, va, tint.r, tint.g, tint.b, tint.a, whiteFlash, 0.0f});
        yimuHeroVerts_.push_back({c.x, c.y, ub, vb, tint.r, tint.g, tint.b, tint.a, whiteFlash, 0.0f});
        yimuHeroVerts_.push_back({d.x, d.y, ua, vb, tint.r, tint.g, tint.b, tint.a, whiteFlash, 0.0f});
    };
    Vec2 p0 = xf(lx0, ly0), p1 = xf(lx1, ly0), p2 = xf(lx1, ly1), p3 = xf(lx0, ly1);
    if (std::fabs(hemSway) < 1e-3f) {
        emit(p0, p1, p2, p3, u0, u1, v0, v1);
    } else {
        // Idle breeze: upper 66% (head, horns, torso, needle) stays rigid; lower hem sways gently via 2 stacked quads
        float ts = 0.66f;
        float ym = ly0 + (ly1 - ly0) * ts, vm = v0 + (v1 - v0) * ts;
        Vec2 m0 = xf(lx0, ym), m1 = xf(lx1, ym);
        emit(p0, p1, m1, m0, u0, u1, v0, vm);
        emit(m0, m1, xf(lx1 + hemSway, ly1), xf(lx0 + hemSway, ly1), u0, u1, vm, v1);
    }
}

void Renderer::drawYimuVfx(YimuVfxId id, float cx, float cy, float w, float h,
                           bool flipX, bool flipY, float rotRad,
                           const Color& tint, bool additive, int paletteMode) {
    if (yimuVfxTex_ == 0) return;
    const auto& vr = getYimuVfxRect(id);
    float hw = w * 0.5f, hh = h * 0.5f;
    float u0 = flipX ? vr.u1 : vr.u0, u1 = flipX ? vr.u0 : vr.u1;
    float v0 = flipY ? vr.v1 : vr.v0, v1 = flipY ? vr.v0 : vr.v1;

    float ca = (std::fabs(rotRad) > 1e-4f) ? std::cos(rotRad) : 1.0f;
    float sa = (std::fabs(rotRad) > 1e-4f) ? std::sin(rotRad) : 0.0f;
    auto xf = [&](float lx, float ly) -> Vec2 { return {cx + lx * ca - ly * sa, cy + lx * sa + ly * ca}; };
    Vec2 p0 = xf(-hw, -hh), p1 = xf(hw, -hh), p2 = xf(hw, hh), p3 = xf(-hw, hh);

    float pal = static_cast<float>(paletteMode);
    auto& dst = additive ? yimuVfxAddVerts_ : yimuVfxAlphaVerts_;
    dst.push_back({p0.x, p0.y, u0, v0, tint.r, tint.g, tint.b, tint.a, 0.0f, pal});
    dst.push_back({p1.x, p1.y, u1, v0, tint.r, tint.g, tint.b, tint.a, 0.0f, pal});
    dst.push_back({p2.x, p2.y, u1, v1, tint.r, tint.g, tint.b, tint.a, 0.0f, pal});
    dst.push_back({p0.x, p0.y, u0, v0, tint.r, tint.g, tint.b, tint.a, 0.0f, pal});
    dst.push_back({p2.x, p2.y, u1, v1, tint.r, tint.g, tint.b, tint.a, 0.0f, pal});
    dst.push_back({p3.x, p3.y, u0, v1, tint.r, tint.g, tint.b, tint.a, 0.0f, pal});
}

void Renderer::drawYimuVfxSpan(YimuVfxId id, Vec2 a, Vec2 b, float thickness,
                               float uStartFrac, float uEndFrac,
                               const Color& tint, bool additive, int paletteMode) {
    if (yimuVfxTex_ == 0) return;
    Vec2 diff = b - a;
    float len = diff.len();
    if (len < 1.0f) return;
    Vec2 dir = diff / len;
    Vec2 n{-dir.y * (thickness * 0.5f), dir.x * (thickness * 0.5f)};

    const auto& vr = getYimuVfxRect(id);
    float ua = lerpf(vr.u0, vr.u1, clampf(uStartFrac, 0.0f, 1.0f));
    float ub = lerpf(vr.u0, vr.u1, clampf(uEndFrac, 0.0f, 1.0f));
    Vec2 p0 = a - n, p1 = b - n, p2 = b + n, p3 = a + n;

    float pal = static_cast<float>(paletteMode);
    auto& dst = additive ? yimuVfxAddVerts_ : yimuVfxAlphaVerts_;
    dst.push_back({p0.x, p0.y, ua, vr.v0, tint.r, tint.g, tint.b, tint.a, 0.0f, pal});
    dst.push_back({p1.x, p1.y, ub, vr.v0, tint.r, tint.g, tint.b, tint.a, 0.0f, pal});
    dst.push_back({p2.x, p2.y, ub, vr.v1, tint.r, tint.g, tint.b, tint.a, 0.0f, pal});
    dst.push_back({p0.x, p0.y, ua, vr.v0, tint.r, tint.g, tint.b, tint.a, 0.0f, pal});
    dst.push_back({p2.x, p2.y, ub, vr.v1, tint.r, tint.g, tint.b, tint.a, 0.0f, pal});
    dst.push_back({p3.x, p3.y, ua, vr.v1, tint.r, tint.g, tint.b, tint.a, 0.0f, pal});
}

void Renderer::drawUiVfxIcon(YimuVfxId id, float cx, float cy, float w, float h, const Color& tint) {
    drawUiYimuVfx(id, cx, cy, w, h, false, false, 0.0f, tint);
}

void Renderer::drawUiYimuFrame(int frameIndex, float anchorX, float footOrCenterY,
                               float idleHeight, bool flipX, bool alignFeet, const Color& tint) {
    if (yimuHeroTex_ == 0) return;
    const auto& sr = getYimuFrameRect(frameIndex);
    float h = idleHeight * sr.heightRatio;
    float w = h * sr.aspect;
    float ax = flipX ? (1.0f - sr.anchorX) : sr.anchorX;
    float ay = alignFeet ? sr.footY : 0.5f;

    float x0 = anchorX - ax * w, x1 = anchorX + (1.0f - ax) * w;
    float y0 = footOrCenterY - ay * h, y1 = footOrCenterY + (1.0f - ay) * h;
    float u0 = flipX ? sr.u1 : sr.u0, u1 = flipX ? sr.u0 : sr.u1;
    uiHeroVerts_.push_back({x0, y0, u0, sr.v0, tint.r, tint.g, tint.b, tint.a});
    uiHeroVerts_.push_back({x1, y0, u1, sr.v0, tint.r, tint.g, tint.b, tint.a});
    uiHeroVerts_.push_back({x1, y1, u1, sr.v1, tint.r, tint.g, tint.b, tint.a});
    uiHeroVerts_.push_back({x0, y0, u0, sr.v0, tint.r, tint.g, tint.b, tint.a});
    uiHeroVerts_.push_back({x1, y1, u1, sr.v1, tint.r, tint.g, tint.b, tint.a});
    uiHeroVerts_.push_back({x0, y1, u0, sr.v1, tint.r, tint.g, tint.b, tint.a});
}

void Renderer::drawUiYimuVfx(YimuVfxId id, float cx, float cy, float w, float h,
                             bool flipX, bool flipY, float rotRad, const Color& tint) {
    if (yimuVfxTex_ == 0) return;
    const auto& vr = getYimuVfxRect(id);
    float hw = w * 0.5f, hh = h * 0.5f;
    float u0 = flipX ? vr.u1 : vr.u0, u1 = flipX ? vr.u0 : vr.u1;
    float v0 = flipY ? vr.v1 : vr.v0, v1 = flipY ? vr.v0 : vr.v1;

    float ca = (std::fabs(rotRad) > 1e-4f) ? std::cos(rotRad) : 1.0f;
    float sa = (std::fabs(rotRad) > 1e-4f) ? std::sin(rotRad) : 0.0f;
    auto xf = [&](float lx, float ly) -> Vec2 { return {cx + lx * ca - ly * sa, cy + lx * sa + ly * ca}; };
    Vec2 p0 = xf(-hw, -hh), p1 = xf(hw, -hh), p2 = xf(hw, hh), p3 = xf(-hw, hh);

    uiVfxVerts_.push_back({p0.x, p0.y, u0, v0, tint.r, tint.g, tint.b, tint.a});
    uiVfxVerts_.push_back({p1.x, p1.y, u1, v0, tint.r, tint.g, tint.b, tint.a});
    uiVfxVerts_.push_back({p2.x, p2.y, u1, v1, tint.r, tint.g, tint.b, tint.a});
    uiVfxVerts_.push_back({p0.x, p0.y, u0, v0, tint.r, tint.g, tint.b, tint.a});
    uiVfxVerts_.push_back({p2.x, p2.y, u1, v1, tint.r, tint.g, tint.b, tint.a});
    uiVfxVerts_.push_back({p3.x, p3.y, u0, v1, tint.r, tint.g, tint.b, tint.a});
}

void Renderer::drawUiYimuVfxSpan(YimuVfxId id, Vec2 a, Vec2 b, float thickness,
                                 float uStartFrac, float uEndFrac, const Color& tint) {
    if (yimuVfxTex_ == 0) return;
    Vec2 diff = b - a;
    float len = diff.len();
    if (len < 1.0f) return;
    Vec2 dir = diff / len;
    Vec2 n{-dir.y * (thickness * 0.5f), dir.x * (thickness * 0.5f)};

    const auto& vr = getYimuVfxRect(id);
    float ua = lerpf(vr.u0, vr.u1, clampf(uStartFrac, 0.0f, 1.0f));
    float ub = lerpf(vr.u0, vr.u1, clampf(uEndFrac, 0.0f, 1.0f));
    Vec2 p0 = a - n, p1 = b - n, p2 = b + n, p3 = a + n;

    uiVfxVerts_.push_back({p0.x, p0.y, ua, vr.v0, tint.r, tint.g, tint.b, tint.a});
    uiVfxVerts_.push_back({p1.x, p1.y, ub, vr.v0, tint.r, tint.g, tint.b, tint.a});
    uiVfxVerts_.push_back({p2.x, p2.y, ub, vr.v1, tint.r, tint.g, tint.b, tint.a});
    uiVfxVerts_.push_back({p0.x, p0.y, ua, vr.v0, tint.r, tint.g, tint.b, tint.a});
    uiVfxVerts_.push_back({p2.x, p2.y, ub, vr.v1, tint.r, tint.g, tint.b, tint.a});
    uiVfxVerts_.push_back({p3.x, p3.y, ua, vr.v1, tint.r, tint.g, tint.b, tint.a});
}

void Renderer::flushUiChromeList(std::vector<AtlasVertex>& verts) {
    if (verts.empty() || uiChromeTex_ == 0) {
        verts.clear();
        return;
    }
    glUseProgram(atlasProg_);
    glUniform2f(locAtlasView_, kVirtualW, kVirtualH);
    glUniform1i(locAtlasSampler_, 0);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, uiChromeTex_);

    glBindVertexArray(atlasVao_);
    glBindBuffer(GL_ARRAY_BUFFER, atlasVbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(verts.size() * sizeof(AtlasVertex)),
                 verts.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(verts.size()));
    glBindVertexArray(0);
    verts.clear();
}

void Renderer::drawUiChrome(UiChromeId id, float cx, float cy, float w, float h,
                            const Color& tint, bool foreground, bool flipX, bool flipY, float rotRad) {
    if (uiChromeTex_ == 0) return;
    const auto& cr = getUiChromeRect(id);
    float hw = w * 0.5f, hh = h * 0.5f;
    float u0 = flipX ? cr.u1 : cr.u0, u1 = flipX ? cr.u0 : cr.u1;
    float v0 = flipY ? cr.v1 : cr.v0, v1 = flipY ? cr.v0 : cr.v1;

    float ca = (std::fabs(rotRad) > 1e-4f) ? std::cos(rotRad) : 1.0f;
    float sa = (std::fabs(rotRad) > 1e-4f) ? std::sin(rotRad) : 0.0f;
    auto xf = [&](float lx, float ly) -> Vec2 { return {cx + lx * ca - ly * sa, cy + lx * sa + ly * ca}; };
    Vec2 p0 = xf(-hw, -hh), p1 = xf(hw, -hh), p2 = xf(hw, hh), p3 = xf(-hw, hh);

    auto& dst = foreground ? uiChromeFgVerts_ : uiChromeBgVerts_;
    dst.push_back({p0.x, p0.y, u0, v0, tint.r, tint.g, tint.b, tint.a});
    dst.push_back({p1.x, p1.y, u1, v0, tint.r, tint.g, tint.b, tint.a});
    dst.push_back({p2.x, p2.y, u1, v1, tint.r, tint.g, tint.b, tint.a});
    dst.push_back({p0.x, p0.y, u0, v0, tint.r, tint.g, tint.b, tint.a});
    dst.push_back({p2.x, p2.y, u1, v1, tint.r, tint.g, tint.b, tint.a});
    dst.push_back({p3.x, p3.y, u0, v1, tint.r, tint.g, tint.b, tint.a});
}

void Renderer::drawUi9Slice(UiChromeId id, float x, float y, float w, float h, float borderPx,
                            const Color& tint, bool foreground) {
    if (uiChromeTex_ == 0) return;
    const auto& cr = getUiChromeRect(id);
    // Exact 64px border inside 384x384 PanelFrame9Slice => 1/6 UV ratio on every edge
    constexpr float kSliceRatio = 64.0f / 384.0f;
    float b = std::min(borderPx, std::min(w, h) * 0.45f);
    float xs[4] = {x, x + b, x + w - b, x + w};
    float ys[4] = {y, y + b, y + h - b, y + h};
    float du = (cr.u1 - cr.u0) * kSliceRatio;
    float dv = (cr.v1 - cr.v0) * kSliceRatio;
    float us[4] = {cr.u0, cr.u0 + du, cr.u1 - du, cr.u1};
    float vs[4] = {cr.v0, cr.v0 + dv, cr.v1 - dv, cr.v1};

    auto& dst = foreground ? uiChromeFgVerts_ : uiChromeBgVerts_;
    for (int ry = 0; ry < 3; ++ry) {
        if (ys[ry + 1] <= ys[ry] + 0.01f) continue;
        for (int cx = 0; cx < 3; ++cx) {
            if (xs[cx + 1] <= xs[cx] + 0.01f) continue;
            float x0 = xs[cx], x1 = xs[cx + 1], y0 = ys[ry], y1 = ys[ry + 1];
            float u0 = us[cx], u1 = us[cx + 1], v0 = vs[ry], v1 = vs[ry + 1];
            dst.push_back({x0, y0, u0, v0, tint.r, tint.g, tint.b, tint.a});
            dst.push_back({x1, y0, u1, v0, tint.r, tint.g, tint.b, tint.a});
            dst.push_back({x1, y1, u1, v1, tint.r, tint.g, tint.b, tint.a});
            dst.push_back({x0, y0, u0, v0, tint.r, tint.g, tint.b, tint.a});
            dst.push_back({x1, y1, u1, v1, tint.r, tint.g, tint.b, tint.a});
            dst.push_back({x0, y1, u0, v1, tint.r, tint.g, tint.b, tint.a});
        }
    }
}

void Renderer::drawImmediateTextureQuad(GLuint tex, float x, float y, float w, float h, float alpha) {
    if (tex == 0 || alpha <= 0.001f) return;
    AtlasVertex quad[6] = {
        {x,     y,     0.f, 0.f, 1.f, 1.f, 1.f, alpha},
        {x + w, y,     1.f, 0.f, 1.f, 1.f, 1.f, alpha},
        {x + w, y + h, 1.f, 1.f, 1.f, 1.f, 1.f, alpha},
        {x,     y,     0.f, 0.f, 1.f, 1.f, 1.f, alpha},
        {x + w, y + h, 1.f, 1.f, 1.f, 1.f, 1.f, alpha},
        {x,     y + h, 0.f, 1.f, 1.f, 1.f, 1.f, alpha},
    };
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, screenW_, screenH_);
    glUseProgram(atlasProg_);
    glUniform2f(locAtlasView_, kVirtualW, kVirtualH);
    glUniform1i(locAtlasSampler_, 0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glBindVertexArray(atlasVao_);
    glBindBuffer(GL_ARRAY_BUFFER, atlasVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}

void Renderer::drawTitleKeyArt(float x, float y, float w, float h, float alpha) {
    drawImmediateTextureQuad(titleBgTex_, x, y, w, h, alpha);
}

void Renderer::drawTitleLogo(float x, float y, float w, float h, float alpha) {
    drawImmediateTextureQuad(titleLogoTex_, x, y, w, h, alpha);
}

void Renderer::flushUiHeroBatch() {
    if (uiHeroVerts_.empty() || yimuHeroTex_ == 0) {
        uiHeroVerts_.clear();
        return;
    }
    glUseProgram(atlasProg_);
    glUniform2f(locAtlasView_, kVirtualW, kVirtualH);
    glUniform1i(locAtlasSampler_, 0);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, yimuHeroTex_);

    glBindVertexArray(atlasVao_);
    glBindBuffer(GL_ARRAY_BUFFER, atlasVbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(uiHeroVerts_.size() * sizeof(AtlasVertex)),
                 uiHeroVerts_.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(uiHeroVerts_.size()));
    glBindVertexArray(0);
    uiHeroVerts_.clear();
}

void Renderer::flushUiVfxBatch() {
    if (uiVfxVerts_.empty() || yimuVfxTex_ == 0) {
        uiVfxVerts_.clear();
        return;
    }
    glUseProgram(atlasProg_);
    glUniform2f(locAtlasView_, kVirtualW, kVirtualH);
    glUniform1i(locAtlasSampler_, 0);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, yimuVfxTex_);

    glBindVertexArray(atlasVao_);
    glBindBuffer(GL_ARRAY_BUFFER, atlasVbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(uiVfxVerts_.size() * sizeof(AtlasVertex)),
                 uiVfxVerts_.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(uiVfxVerts_.size()));
    glBindVertexArray(0);
    uiVfxVerts_.clear();
}

void Renderer::endWorldAndBloom(float bloomIntensity, float hurtFlash, float fadeBlack,
                                float butterflyMode, float butterflyWarn) {
    glDisable(GL_DEPTH_TEST);

    // 1. Render sceneFBO (world -> Bosses -> 亦木 -> alpha VFX -> additive glowing flame VFX & glow shapes!)
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo_);
    glViewport(0, 0, screenW_, screenH_);
    glClearColor(0.02f, 0.04f, 0.08f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    flushBatch(sceneVerts_, curCam_.x, curCam_.y, false);
    flushWorldSpriteList(actorAtlasTex_, worldSpriteVerts_, curCam_.x, curCam_.y, false);
    flushWorldSpriteList(yimuHeroTex_,   yimuHeroVerts_,    curCam_.x, curCam_.y, false);
    flushWorldSpriteList(yimuVfxTex_,    yimuVfxAlphaVerts_, curCam_.x, curCam_.y, false);
    flushBatch(glowVerts_, curCam_.x, curCam_.y, true);
    flushWorldSpriteList(yimuVfxTex_,    yimuVfxAddVerts_,  curCam_.x, curCam_.y, true);

    // 2. Render quarter-res glow pass (reuses glowVerts_ in batchVbo_ & yimuVfxAddVerts_ in wsVbo_ with zero re-upload!)
    glBindFramebuffer(GL_FRAMEBUFFER, glowFbo_[0]);
    glViewport(0, 0, glowW_, glowH_);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    flushBatch(glowVerts_, curCam_.x, curCam_.y, true, false);
    flushWorldSpriteList(yimuVfxTex_, yimuVfxAddVerts_, curCam_.x, curCam_.y, true, false);

    // 3. Separable 9-tap Gaussian blur (2 passes)
    glDisable(GL_BLEND);
    glUseProgram(blurProg_);
    glBindVertexArray(quadVao_);
    glUniform1i(locBlurTex_, 0);
    glActiveTexture(GL_TEXTURE0);

    for (int iter = 0; iter < 2; ++iter) {
        float spread = (iter == 0) ? 1.0f : 1.7f;
        glBindFramebuffer(GL_FRAMEBUFFER, glowFbo_[1]);
        glBindTexture(GL_TEXTURE_2D, glowTex_[0]);
        glUniform2f(locBlurDir_, spread / static_cast<float>(glowW_), 0.0f);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        glBindFramebuffer(GL_FRAMEBUFFER, glowFbo_[0]);
        glBindTexture(GL_TEXTURE_2D, glowTex_[1]);
        glUniform2f(locBlurDir_, 0.0f, spread / static_cast<float>(glowH_));
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    // 4. Composite Scene + Bloom to default framebuffer
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, screenW_, screenH_);
    glUseProgram(compProg_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneTex_);
    glUniform1i(locCompScene_, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, glowTex_[0]);
    glUniform1i(locCompBloom_, 1);
    glUniform1f(locCompBloomInt_, bloomIntensity);
    glUniform1f(locCompHurt_, hurtFlash);
    glUniform1f(locCompFade_, fadeBlack);
    glUniform1f(locCompBfMode_, butterflyMode);
    glUniform1f(locCompBfWarn_, butterflyWarn);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}

void Renderer::beginUI() {
    inUI_ = true;
    uiVerts_.clear();
    uiChromeBgVerts_.clear();
    uiChromeFgVerts_.clear();
    uiAtlasVerts_.clear();
    uiHeroVerts_.clear();
    uiVfxVerts_.clear();
    uiTextCmds_.clear();
}

void Renderer::flushUiLayer() {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, screenW_, screenH_);
    flushUiChromeList(uiChromeBgVerts_);
    flushBatch(uiVerts_, 0.0f, 0.0f, false);
    uiVerts_.clear();
    flushUiChromeList(uiChromeFgVerts_);
    flushAtlasBatch();
    flushUiHeroBatch();
    flushUiVfxBatch();
    flushUiTexts();
    uiTextCmds_.clear();
}

void Renderer::endUI() {
    flushUiLayer();
    inUI_ = false;
}

void Renderer::drawAtlasIcon(int cellIndex, float cx, float cy, float w, float h, const Color& tint) {
    if (iconAtlasTex_ == 0 || cellIndex < 0 || cellIndex >= kAtlasCols * kAtlasRows) return;
    int col = cellIndex % kAtlasCols;
    int row = cellIndex / kAtlasCols;
    float padU = (atlasW_ > 0) ? (1.5f / static_cast<float>(atlasW_)) : 0.0005f;
    float padV = (atlasH_ > 0) ? (1.5f / static_cast<float>(atlasH_)) : 0.0005f;
    float u0 = static_cast<float>(col) / static_cast<float>(kAtlasCols) + padU;
    float u1 = static_cast<float>(col + 1) / static_cast<float>(kAtlasCols) - padU;
    float v0 = static_cast<float>(row) / static_cast<float>(kAtlasRows) + padV;
    float v1 = static_cast<float>(row + 1) / static_cast<float>(kAtlasRows) - padV;

    float x0 = cx - w * 0.5f, y0 = cy - h * 0.5f;
    float x1 = cx + w * 0.5f, y1 = cy + h * 0.5f;
    uiAtlasVerts_.push_back({x0, y0, u0, v0, tint.r, tint.g, tint.b, tint.a});
    uiAtlasVerts_.push_back({x1, y0, u1, v0, tint.r, tint.g, tint.b, tint.a});
    uiAtlasVerts_.push_back({x1, y1, u1, v1, tint.r, tint.g, tint.b, tint.a});
    uiAtlasVerts_.push_back({x0, y0, u0, v0, tint.r, tint.g, tint.b, tint.a});
    uiAtlasVerts_.push_back({x1, y1, u1, v1, tint.r, tint.g, tint.b, tint.a});
    uiAtlasVerts_.push_back({x0, y1, u0, v1, tint.r, tint.g, tint.b, tint.a});
}

void Renderer::drawRect(float x, float y, float w, float h, const Color& c, bool layerGlow) {
    auto& dst = inUI_ ? uiVerts_ : (layerGlow ? glowVerts_ : sceneVerts_);
    Vertex v0{x,     y,     0, 0, c.r, c.g, c.b, c.a, 0.0f};
    Vertex v1{x + w, y,     1, 0, c.r, c.g, c.b, c.a, 0.0f};
    Vertex v2{x + w, y + h, 1, 1, c.r, c.g, c.b, c.a, 0.0f};
    Vertex v3{x,     y + h, 0, 1, c.r, c.g, c.b, c.a, 0.0f};
    dst.push_back(v0); dst.push_back(v1); dst.push_back(v2);
    dst.push_back(v0); dst.push_back(v2); dst.push_back(v3);
}

void Renderer::drawRectGradV(float x, float y, float w, float h,
                             const Color& topC, const Color& botC, bool layerGlow) {
    auto& dst = inUI_ ? uiVerts_ : (layerGlow ? glowVerts_ : sceneVerts_);
    Vertex v0{x,     y,     0, 0, topC.r, topC.g, topC.b, topC.a, 0.0f};
    Vertex v1{x + w, y,     1, 0, topC.r, topC.g, topC.b, topC.a, 0.0f};
    Vertex v2{x + w, y + h, 1, 1, botC.r, botC.g, botC.b, botC.a, 0.0f};
    Vertex v3{x,     y + h, 0, 1, botC.r, botC.g, botC.b, botC.a, 0.0f};
    dst.push_back(v0); dst.push_back(v1); dst.push_back(v2);
    dst.push_back(v0); dst.push_back(v2); dst.push_back(v3);
}

void Renderer::drawRectGradH(float x, float y, float w, float h,
                             const Color& leftC, const Color& rightC, bool layerGlow) {
    auto& dst = inUI_ ? uiVerts_ : (layerGlow ? glowVerts_ : sceneVerts_);
    Vertex v0{x,     y,     0, 0, leftC.r,  leftC.g,  leftC.b,  leftC.a,  0.0f};
    Vertex v1{x + w, y,     1, 0, rightC.r, rightC.g, rightC.b, rightC.a, 0.0f};
    Vertex v2{x + w, y + h, 1, 1, rightC.r, rightC.g, rightC.b, rightC.a, 0.0f};
    Vertex v3{x,     y + h, 0, 1, leftC.r,  leftC.g,  leftC.b,  leftC.a,  0.0f};
    dst.push_back(v0); dst.push_back(v1); dst.push_back(v2);
    dst.push_back(v0); dst.push_back(v2); dst.push_back(v3);
}

void Renderer::drawRotatedRect(float cx, float cy, float w, float h,
                               float angleRad, const Color& c, bool layerGlow) {
    auto& dst = inUI_ ? uiVerts_ : (layerGlow ? glowVerts_ : sceneVerts_);
    float ca = std::cos(angleRad);
    float sa = std::sin(angleRad);
    float hw = w * 0.5f, hh = h * 0.5f;
    auto rot = [&](float lx, float ly) -> Vec2 {
        return {cx + lx * ca - ly * sa, cy + lx * sa + ly * ca};
    };
    Vec2 p0 = rot(-hw, -hh), p1 = rot(hw, -hh), p2 = rot(hw, hh), p3 = rot(-hw, hh);
    dst.push_back({p0.x, p0.y, 0, 0, c.r, c.g, c.b, c.a, 0.0f});
    dst.push_back({p1.x, p1.y, 1, 0, c.r, c.g, c.b, c.a, 0.0f});
    dst.push_back({p2.x, p2.y, 1, 1, c.r, c.g, c.b, c.a, 0.0f});
    dst.push_back({p0.x, p0.y, 0, 0, c.r, c.g, c.b, c.a, 0.0f});
    dst.push_back({p2.x, p2.y, 1, 1, c.r, c.g, c.b, c.a, 0.0f});
    dst.push_back({p3.x, p3.y, 0, 1, c.r, c.g, c.b, c.a, 0.0f});
}

void Renderer::drawCircle(float cx, float cy, float radius, const Color& c, bool layerGlow) {
    auto& dst = inUI_ ? uiVerts_ : (layerGlow ? glowVerts_ : sceneVerts_);
    float x0 = cx - radius, y0 = cy - radius, x1 = cx + radius, y1 = cy + radius;
    dst.push_back({x0, y0, 0, 0, c.r, c.g, c.b, c.a, 2.0f});
    dst.push_back({x1, y0, 1, 0, c.r, c.g, c.b, c.a, 2.0f});
    dst.push_back({x1, y1, 1, 1, c.r, c.g, c.b, c.a, 2.0f});
    dst.push_back({x0, y0, 0, 0, c.r, c.g, c.b, c.a, 2.0f});
    dst.push_back({x1, y1, 1, 1, c.r, c.g, c.b, c.a, 2.0f});
    dst.push_back({x0, y1, 0, 1, c.r, c.g, c.b, c.a, 2.0f});
}

void Renderer::drawSoftGlow(float cx, float cy, float radius, const Color& c) {
    auto& dst = inUI_ ? uiVerts_ : glowVerts_;
    float x0 = cx - radius, y0 = cy - radius, x1 = cx + radius, y1 = cy + radius;
    dst.push_back({x0, y0, 0, 0, c.r, c.g, c.b, c.a, 1.0f});
    dst.push_back({x1, y0, 1, 0, c.r, c.g, c.b, c.a, 1.0f});
    dst.push_back({x1, y1, 1, 1, c.r, c.g, c.b, c.a, 1.0f});
    dst.push_back({x0, y0, 0, 0, c.r, c.g, c.b, c.a, 1.0f});
    dst.push_back({x1, y1, 1, 1, c.r, c.g, c.b, c.a, 1.0f});
    dst.push_back({x0, y1, 0, 1, c.r, c.g, c.b, c.a, 1.0f});
}

void Renderer::drawRing(float cx, float cy, float radius, float thicknessRatio,
                        const Color& c, bool layerGlow) {
    auto& dst = inUI_ ? uiVerts_ : (layerGlow ? glowVerts_ : sceneVerts_);
    float innerR = clampf(1.0f - thicknessRatio, 0.12f, 0.94f);
    float mode = 3.0f + innerR;
    float x0 = cx - radius, y0 = cy - radius, x1 = cx + radius, y1 = cy + radius;
    dst.push_back({x0, y0, 0, 0, c.r, c.g, c.b, c.a, mode});
    dst.push_back({x1, y0, 1, 0, c.r, c.g, c.b, c.a, mode});
    dst.push_back({x1, y1, 1, 1, c.r, c.g, c.b, c.a, mode});
    dst.push_back({x0, y0, 0, 0, c.r, c.g, c.b, c.a, mode});
    dst.push_back({x1, y1, 1, 1, c.r, c.g, c.b, c.a, mode});
    dst.push_back({x0, y1, 0, 1, c.r, c.g, c.b, c.a, mode});
}

void Renderer::drawLine(Vec2 a, Vec2 b, float thickness, const Color& c, bool layerGlow) {
    Vec2 d = b - a;
    float len = d.len();
    if (len < 1e-4f) return;
    Vec2 n{-d.y / len * thickness * 0.5f, d.x / len * thickness * 0.5f};
    auto& dst = inUI_ ? uiVerts_ : (layerGlow ? glowVerts_ : sceneVerts_);
    Vec2 p0 = a + n, p1 = b + n, p2 = b - n, p3 = a - n;
    dst.push_back({p0.x, p0.y, 0, 0, c.r, c.g, c.b, c.a, 0.0f});
    dst.push_back({p1.x, p1.y, 1, 0, c.r, c.g, c.b, c.a, 0.0f});
    dst.push_back({p2.x, p2.y, 1, 1, c.r, c.g, c.b, c.a, 0.0f});
    dst.push_back({p0.x, p0.y, 0, 0, c.r, c.g, c.b, c.a, 0.0f});
    dst.push_back({p2.x, p2.y, 1, 1, c.r, c.g, c.b, c.a, 0.0f});
    dst.push_back({p3.x, p3.y, 0, 1, c.r, c.g, c.b, c.a, 0.0f});
}

void Renderer::drawTriangle(Vec2 a, Vec2 b, Vec2 c, const Color& col, bool layerGlow) {
    auto& dst = inUI_ ? uiVerts_ : (layerGlow ? glowVerts_ : sceneVerts_);
    dst.push_back({a.x, a.y, 0, 0, col.r, col.g, col.b, col.a, 0.0f});
    dst.push_back({b.x, b.y, 1, 0, col.r, col.g, col.b, col.a, 0.0f});
    dst.push_back({c.x, c.y, 0, 1, col.r, col.g, col.b, col.a, 0.0f});
}

void Renderer::drawQuadGradV(Vec2 tl, Vec2 tr, Vec2 br, Vec2 bl,
                             const Color& topC, const Color& botC, bool layerGlow) {
    auto& dst = inUI_ ? uiVerts_ : (layerGlow ? glowVerts_ : sceneVerts_);
    Vertex v0{tl.x, tl.y, 0, 0, topC.r, topC.g, topC.b, topC.a, 0.0f};
    Vertex v1{tr.x, tr.y, 1, 0, topC.r, topC.g, topC.b, topC.a, 0.0f};
    Vertex v2{br.x, br.y, 1, 1, botC.r, botC.g, botC.b, botC.a, 0.0f};
    Vertex v3{bl.x, bl.y, 0, 1, botC.r, botC.g, botC.b, botC.a, 0.0f};
    dst.push_back(v0); dst.push_back(v1); dst.push_back(v2);
    dst.push_back(v0); dst.push_back(v2); dst.push_back(v3);
}

void Renderer::drawPoly(float cx, float cy, float rx, float ry, int sides, float rotRad,
                        const Color& c, bool layerGlow) {
    if (sides < 3) return;
    Vec2 center{cx, cy};
    for (int i = 0; i < sides; ++i) {
        float a0 = rotRad + kTwoPi * (static_cast<float>(i) / sides);
        float a1 = rotRad + kTwoPi * (static_cast<float>(i + 1) / sides);
        Vec2 p0{cx + std::cos(a0) * rx, cy + std::sin(a0) * ry};
        Vec2 p1{cx + std::cos(a1) * rx, cy + std::sin(a1) * ry};
        drawTriangle(center, p0, p1, c, layerGlow);
    }
}

void Renderer::drawPolyOutline(float cx, float cy, float rx, float ry, int sides, float rotRad,
                               float thickness, const Color& c, bool layerGlow) {
    if (sides < 3) return;
    for (int i = 0; i < sides; ++i) {
        float a0 = rotRad + kTwoPi * (static_cast<float>(i) / sides);
        float a1 = rotRad + kTwoPi * (static_cast<float>(i + 1) / sides);
        Vec2 p0{cx + std::cos(a0) * rx, cy + std::sin(a0) * ry};
        Vec2 p1{cx + std::cos(a1) * rx, cy + std::sin(a1) * ry};
        drawLine(p0, p1, thickness, c, layerGlow);
    }
}

void Renderer::drawArcLine(Vec2 center, float radius, float startAng, float endAng,
                           int segs, float thickness, const Color& c, bool layerGlow) {
    if (segs < 1) return;
    for (int i = 0; i < segs; ++i) {
        float t0 = static_cast<float>(i) / segs;
        float t1 = static_cast<float>(i + 1) / segs;
        float a0 = lerpf(startAng, endAng, t0);
        float a1 = lerpf(startAng, endAng, t1);
        drawLine({center.x + std::cos(a0) * radius, center.y + std::sin(a0) * radius},
                 {center.x + std::cos(a1) * radius, center.y + std::sin(a1) * radius},
                 thickness, c, layerGlow);
    }
}

void Renderer::drawSlashArc(Vec2 center, float radius, float baseAngle, float sweepRad,
                            float thickness, const Color& coreCol, const Color& glowCol) {
    constexpr int kSegs = 14;
    float startA = baseAngle - sweepRad * 0.5f;
    auto pushArc = [&](float thickMult, const Color& col, bool glow) {
        auto& dst = inUI_ ? uiVerts_ : (glow ? glowVerts_ : sceneVerts_);
        for (int i = 0; i < kSegs; ++i) {
            float t0 = static_cast<float>(i) / kSegs;
            float t1 = static_cast<float>(i + 1) / kSegs;
            float a0 = startA + sweepRad * t0;
            float a1 = startA + sweepRad * t1;
            float w0 = std::sin(t0 * kPi) * thickness * thickMult;
            float w1 = std::sin(t1 * kPi) * thickness * thickMult;

            Vec2 dir0{std::cos(a0), std::sin(a0)};
            Vec2 dir1{std::cos(a1), std::sin(a1)};
            Vec2 out0 = center + dir0 * (radius + w0 * 0.35f);
            Vec2 in0  = center + dir0 * (radius - w0 * 0.85f);
            Vec2 out1 = center + dir1 * (radius + w1 * 0.35f);
            Vec2 in1  = center + dir1 * (radius - w1 * 0.85f);

            Color cOut0 = col.withAlpha(col.a * std::sin(t0 * kPi));
            Color cOut1 = col.withAlpha(col.a * std::sin(t1 * kPi));
            Color cIn0  = col.withAlpha(col.a * std::sin(t0 * kPi) * 0.25f);
            Color cIn1  = col.withAlpha(col.a * std::sin(t1 * kPi) * 0.25f);

            dst.push_back({out0.x, out0.y, 0, 0, cOut0.r, cOut0.g, cOut0.b, cOut0.a, 0.0f});
            dst.push_back({out1.x, out1.y, 1, 0, cOut1.r, cOut1.g, cOut1.b, cOut1.a, 0.0f});
            dst.push_back({in1.x,  in1.y,  1, 1, cIn1.r,  cIn1.g,  cIn1.b,  cIn1.a,  0.0f});
            dst.push_back({out0.x, out0.y, 0, 0, cOut0.r, cOut0.g, cOut0.b, cOut0.a, 0.0f});
            dst.push_back({in1.x,  in1.y,  1, 1, cIn1.r,  cIn1.g,  cIn1.b,  cIn1.a,  0.0f});
            dst.push_back({in0.x,  in0.y,  0, 1, cIn0.r,  cIn0.g,  cIn0.b,  cIn0.a,  0.0f});
        }
    };
    pushArc(1.65f, glowCol, true);
    pushArc(0.85f, coreCol, true);
}

const Renderer::CachedText* Renderer::getOrCreateText(const std::string& text, bool bold) {
    // Unified native 12px pixel-font textures are size-independent and shared across all scales!
    // Reuse textKeyBuf_ for zero-allocation hot-path cache lookups.
    textKeyBuf_.assign(bold ? "PB:" : "PN:");
    textKeyBuf_.append(text);
    auto it = textCache_.find(textKeyBuf_);
    if (it != textCache_.end()) {
        it->second.lastUsedFrame = frameCounter_;
        return &it->second;
    }

    // True LRU eviction: evict only the single oldest entry instead of flushing all textures!
    if (textCache_.size() >= 224) {
        auto oldest = textCache_.begin();
        for (auto cur = textCache_.begin(); cur != textCache_.end(); ++cur) {
            if (cur->second.lastUsedFrame < oldest->second.lastUsedFrame) oldest = cur;
        }
        if (oldest != textCache_.end()) {
            if (oldest->second.tex) glDeleteTextures(1, &oldest->second.tex);
            textCache_.erase(oldest);
        }
    }

    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (!platformRasterizeText(text, 12.0f, bold, w, h, rgba) || w <= 0 || h <= 0) {
        return nullptr;
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    // GL_NEAREST preserves razor-sharp square pixel-art edges matching GLIMMERDEEP V0.0!
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    auto inserted = textCache_.emplace(textKeyBuf_, CachedText{tex, w, h, frameCounter_});
    return &inserted.first->second;
}

void Renderer::drawTextUtf8(const std::string& text, float x, float y, float virtualHeight,
                            const Color& color, TextAlign align, bool bold) {
    if (text.empty()) return;
    const CachedText* ct = getOrCreateText(text, bold);
    if (!ct || ct->tex == 0) return;

    // Scale from native 12px pixel grid to requested virtualHeight (snapped to crisp 0.5-virtual-px = 1 physical OLED px!)
    float scale = std::max(0.75f, virtualHeight / 12.0f);
    float vw = std::round(static_cast<float>(ct->w) * scale * 2.0f) * 0.5f;
    float vh = std::round(static_cast<float>(ct->h) * scale * 2.0f) * 0.5f;
    float dx = x;
    if (align == TextAlign::Center) dx -= vw * 0.5f;
    else if (align == TextAlign::Right) dx -= vw;
    dx = std::round(dx * 2.0f) * 0.5f;
    float dy = std::round(y * 2.0f) * 0.5f;

    uiTextCmds_.push_back({ct->tex, dx, dy, vw, vh, color});
}

void Renderer::drawTextUtf8CenteredY(const std::string& text, float x, float centerY, float virtualHeight,
                                     const Color& color, TextAlign align, bool bold) {
    float scale = std::max(0.75f, virtualHeight / 12.0f);
    drawTextUtf8(text, x, centerY - kUtf8InkCenterPx * scale, virtualHeight, color, align, bold);
}

void Renderer::flushUiTexts() {
    if (uiTextCmds_.empty()) return;
    textQuadVerts_.clear();
    textQuadVerts_.reserve(uiTextCmds_.size() * 24);
    for (const auto& cmd : uiTextCmds_) {
        float x0 = cmd.x, y0 = cmd.y, x1 = cmd.x + cmd.w, y1 = cmd.y + cmd.h;
        const float quad[24] = {
            x0, y0, 0.f, 0.f,
            x1, y0, 1.f, 0.f,
            x1, y1, 1.f, 1.f,
            x0, y0, 0.f, 0.f,
            x1, y1, 1.f, 1.f,
            x0, y1, 0.f, 1.f
        };
        textQuadVerts_.insert(textQuadVerts_.end(), quad, quad + 24);
    }

    glUseProgram(texProg_);
    glUniform2f(locTexView_, kVirtualW, kVirtualH);
    glUniform1i(locTexSampler_, 0);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(texVao_);
    glBindBuffer(GL_ARRAY_BUFFER, texVbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(textQuadVerts_.size() * sizeof(float)),
                 textQuadVerts_.data(), GL_STREAM_DRAW);

    GLuint lastTex = 0;
    for (size_t i = 0; i < uiTextCmds_.size(); ++i) {
        const auto& cmd = uiTextCmds_[i];
        if (cmd.tex != lastTex) {
            glBindTexture(GL_TEXTURE_2D, cmd.tex);
            lastTex = cmd.tex;
        }
        glUniform4f(locTexTint_, cmd.color.r, cmd.color.g, cmd.color.b, cmd.color.a);
        glDrawArrays(GL_TRIANGLES, static_cast<GLint>(i * 6), 6);
    }
    glBindVertexArray(0);
}

void Renderer::drawAscii(const std::string& text, float x, float y, float scale,
                         const Color& color, TextAlign align) {
    if (text.empty()) return;
    float charW = 6.0f * scale;
    float totalW = static_cast<float>(text.size()) * charW - scale;
    float startX = x;
    if (align == TextAlign::Center) startX -= totalW * 0.5f;
    else if (align == TextAlign::Right) startX -= totalW;

    for (size_t idx = 0; idx < text.size(); ++idx) {
        const uint8_t* rows = glyph5x7(text[idx]);
        float cx = startX + static_cast<float>(idx) * charW;
        for (int r = 0; r < 7; ++r) {
            uint8_t bits = rows[r];
            for (int col = 0; col < 5; ++col) {
                if (bits & (1 << (4 - col))) {
                    drawRect(cx + col * scale, y + r * scale, scale, scale, color, false);
                }
            }
        }
    }
}

void Renderer::drawAsciiCenteredY(const std::string& text, float x, float centerY, float scale,
                                  const Color& color, TextAlign align) {
    drawAscii(text, x, centerY - 3.5f * scale, scale, color, align);
}

} // namespace gd
