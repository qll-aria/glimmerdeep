#pragma once

#include "math_types.h"
#include "actor_sprites.h"
#include "yimu_anim_data.h"
#include "ui_chrome_data.h"
#include <GLES3/gl3.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace gd {

enum class TextAlign : int {
    Left = 0,
    Center,
    Right
};

class Renderer {
public:
    static constexpr int kAtlasCols = 8;
    static constexpr int kAtlasRows = 5;

    Renderer() = default;
    ~Renderer();

    void onSurfaceCreated();
    void onSurfaceChanged(int width, int height);
    void releaseGL();

    void beginWorld(const Vec2& camPos, const Vec2& shakeOffset,
                    const Color& skyTop, const Color& skyBot);
    void endWorldAndBloom(float bloomIntensity, float hurtFlash, float fadeBlack,
                          float butterflyMode = 0.0f, float butterflyWarn = 0.0f);

    void beginUI();
    void flushUiLayer();
    void endUI();

    // Shape primitives (layerGlow=true puts it into additive glow + Bloom FBO!)
    void drawRect(float x, float y, float w, float h, const Color& c, bool layerGlow = false);
    void drawRectGradV(float x, float y, float w, float h, const Color& topC, const Color& botC, bool layerGlow = false);
    void drawRectGradH(float x, float y, float w, float h, const Color& leftC, const Color& rightC, bool layerGlow = false);
    void drawRotatedRect(float cx, float cy, float w, float h, float angleRad, const Color& c, bool layerGlow = false);
    void drawCircle(float cx, float cy, float radius, const Color& c, bool layerGlow = false);
    void drawSoftGlow(float cx, float cy, float radius, const Color& c);
    void drawRing(float cx, float cy, float radius, float thicknessRatio, const Color& c, bool layerGlow = true);
    void drawLine(Vec2 a, Vec2 b, float thickness, const Color& c, bool layerGlow = false);
    void drawTriangle(Vec2 a, Vec2 b, Vec2 c, const Color& col, bool layerGlow = false);
    void drawQuadGradV(Vec2 tl, Vec2 tr, Vec2 br, Vec2 bl, const Color& topC, const Color& botC, bool layerGlow = false);
    void drawPoly(float cx, float cy, float rx, float ry, int sides, float rotRad,
                  const Color& c, bool layerGlow = false);
    void drawPolyOutline(float cx, float cy, float rx, float ry, int sides, float rotRad,
                         float thickness, const Color& c, bool layerGlow = false);
    void drawArcLine(Vec2 center, float radius, float startAng, float endAng,
                     int segs, float thickness, const Color& c, bool layerGlow = false);
    void drawSlashArc(Vec2 center, float radius, float baseAngle, float sweepRad,
                      float thickness, const Color& coreCol, const Color& glowCol);

    // Batched high-DPI Icon Texture Atlas (textures/icons_atlas.png: 8x5 cells!)
    bool hasIconAtlas() const { return iconAtlasTex_ != 0; }
    void drawAtlasIcon(int cellIndex, float cx, float cy, float w, float h,
                       const Color& tint = {1.f, 1.f, 1.f, 1.f});

    // Batched Hand-Crafted UI Chrome & Ornament Atlas (textures/ui_chrome_atlas.png)
    bool hasUiChrome() const { return uiChromeTex_ != 0; }
    void drawUiChrome(UiChromeId id, float cx, float cy, float w, float h,
                      const Color& tint = {1.f, 1.f, 1.f, 1.f}, bool foreground = true,
                      bool flipX = false, bool flipY = false, float rotRad = 0.0f);
    void drawUi9Slice(UiChromeId id, float x, float y, float w, float h, float borderPx,
                      const Color& tint = {1.f, 1.f, 1.f, 1.f}, bool foreground = false);

    // Full-bleed painted Title Key Art & sculpted calligraphic Logo (textures/title_keyart.png, title_logo.png)
    bool hasTitleKeyArt() const { return titleBgTex_ != 0; }
    bool hasTitleLogo() const { return titleLogoTex_ != 0; }
    void drawTitleKeyArt(float x, float y, float w, float h, float alpha = 1.0f);
    void drawTitleLogo(float x, float y, float w, float h, float alpha = 1.0f);

    // World-space Boss Sprite Atlas (textures/actors_atlas.png)
    bool hasActorAtlas() const { return actorAtlasTex_ != 0; }
    void drawWorldSprite(ActorSpriteId id, float anchorWorldX, float footOrCenterY,
                         float targetHeight, bool flipX, bool alignFeet = true,
                         float scaleX = 1.0f, float scaleY = 1.0f, float rotRad = 0.0f,
                         const Color& tint = {1.f, 1.f, 1.f, 1.f}, float whiteFlash = 0.0f);

    // Definitive Handcrafted 亦木 Hero (81 frames across 28 clips) & Hand-Painted VFX/Compass Atlas!
    bool hasYimuAtlas() const { return yimuHeroTex_ != 0; }
    bool hasYimuVfx() const { return yimuVfxTex_ != 0; }
    void drawYimuFrame(int frameIndex, float anchorWorldX, float footOrCenterY,
                       float idleHeight, bool flipX, bool alignFeet = true,
                       float scaleX = 1.0f, float scaleY = 1.0f, float rotRad = 0.0f,
                       const Color& tint = {1.f, 1.f, 1.f, 1.f}, float whiteFlash = 0.0f,
                       float hemSway = 0.0f);
    void drawYimuVfx(YimuVfxId id, float cx, float cy, float w, float h,
                     bool flipX, bool flipY, float rotRad,
                     const Color& tint = {1.f, 1.f, 1.f, 1.f}, bool additive = true,
                     int paletteMode = 0);
    // Span a horizontal VFX ribbon from world point a -> b with exact sub-UV [uStartFrac..uEndFrac] (prevents star/detail stretching)
    void drawYimuVfxSpan(YimuVfxId id, Vec2 a, Vec2 b, float thickness,
                         float uStartFrac = 0.0f, float uEndFrac = 1.0f,
                         const Color& tint = {1.f, 1.f, 1.f, 1.f}, bool additive = true,
                         int paletteMode = 0);
    void drawUiVfxIcon(YimuVfxId id, float cx, float cy, float w, float h,
                       const Color& tint = {1.f, 1.f, 1.f, 1.f});
    // UI-space 亦木 hero & VFX helpers (used by live Shrine skill preview stage; zero impact on world pipeline!)
    void drawUiYimuFrame(int frameIndex, float anchorX, float footOrCenterY,
                         float idleHeight, bool flipX, bool alignFeet = true,
                         const Color& tint = {1.f, 1.f, 1.f, 1.f});
    void drawUiYimuVfx(YimuVfxId id, float cx, float cy, float w, float h,
                       bool flipX, bool flipY, float rotRad,
                       const Color& tint = {1.f, 1.f, 1.f, 1.f});
    void drawUiYimuVfxSpan(YimuVfxId id, Vec2 a, Vec2 b, float thickness,
                           float uStartFrac = 0.0f, float uEndFrac = 1.0f,
                           const Color& tint = {1.f, 1.f, 1.f, 1.f});

    // Crisp UTF-8 Chinese/English text (LRU cached via Android Paint -> GL_TEXTURE_2D)
    // Native 12px pixel_zh.ttf ink rows span 4..14 (visual ink center = 9.0px from bitmap top).
    static constexpr float kUtf8InkCenterPx = 9.0f;
    void drawTextUtf8(const std::string& text, float x, float y, float virtualHeight,
                      const Color& color, TextAlign align = TextAlign::Left, bool bold = false);
    void drawTextUtf8CenteredY(const std::string& text, float x, float centerY, float virtualHeight,
                               const Color& color, TextAlign align = TextAlign::Left, bool bold = false);

    // Fast allocation-free ASCII text (5x7 bitmap font) for numbers / key badges / live telemetry
    void drawAscii(const std::string& text, float x, float y, float scale,
                   const Color& color, TextAlign align = TextAlign::Left);
    void drawAsciiCenteredY(const std::string& text, float x, float centerY, float scale,
                            const Color& color, TextAlign align = TextAlign::Left);

private:
    struct Vertex {
        float x, y;
        float u, v;
        float r, g, b, a;
        float mode; // 0=solid, 1=softGlow, 2=disc, 3+=ring(innerR encoded in mode-3)
    };

    struct AtlasVertex {
        float x, y;
        float u, v;
        float r, g, b, a;
    };

    struct WorldSpriteVertex {
        float x, y;
        float u, v;
        float r, g, b, a;
        float flash;
        float palette; // 0=original, 1=Aegis solar gold, 2=Astral starlight cyan
    };

    struct CachedText {
        GLuint tex = 0;
        int w = 0;
        int h = 0;
        uint64_t lastUsedFrame = 0;
    };

    struct TextDrawCmd {
        GLuint tex = 0;
        float x, y, w, h;
        Color color;
    };

    GLuint compileShader(GLenum type, const char* src);
    GLuint linkProgram(const char* vs, const char* fs);
    void createFramebuffers();
    void destroyFramebuffers();
    void loadTextureAsset(const char* path, GLuint& outTex, int* outW = nullptr, int* outH = nullptr);
    void flushBatch(const std::vector<Vertex>& verts, float camX, float camY, bool additive, bool upload = true);
    void flushWorldSpriteList(GLuint tex, const std::vector<WorldSpriteVertex>& verts,
                              float camX, float camY, bool additive, bool upload = true);
    void flushAtlasBatch();
    void flushUiChromeList(std::vector<AtlasVertex>& verts);
    void drawImmediateTextureQuad(GLuint tex, float x, float y, float w, float h, float alpha);
    void flushUiHeroBatch();
    void flushUiVfxBatch();
    void flushUiTexts();
    const CachedText* getOrCreateText(const std::string& text, bool bold);

    int screenW_ = 1920;
    int screenH_ = 1080;
    int glowW_ = 480;
    int glowH_ = 270;
    uint64_t frameCounter_ = 0;

    GLuint shapeProg_ = 0;
    GLuint blurProg_ = 0;
    GLuint compProg_ = 0;
    GLuint texProg_ = 0;
    GLuint atlasProg_ = 0;
    GLuint worldSpriteProg_ = 0;

    // Cached GL uniform locations (eliminates per-frame glGetUniformLocation overhead!)
    GLint locShapeCam_ = -1, locShapeView_ = -1;
    GLint locBlurDir_ = -1, locBlurTex_ = -1;
    GLint locCompScene_ = -1, locCompBloom_ = -1, locCompBloomInt_ = -1;
    GLint locCompHurt_ = -1, locCompFade_ = -1, locCompBfMode_ = -1, locCompBfWarn_ = -1;
    GLint locTexView_ = -1, locTexSampler_ = -1, locTexTint_ = -1;
    GLint locAtlasView_ = -1, locAtlasSampler_ = -1;
    GLint locWsCam_ = -1, locWsView_ = -1, locWsSampler_ = -1;

    GLuint batchVao_ = 0, batchVbo_ = 0;
    GLuint quadVao_ = 0, quadVbo_ = 0;
    GLuint texVao_ = 0, texVbo_ = 0;
    GLuint atlasVao_ = 0, atlasVbo_ = 0;
    GLuint wsVao_ = 0, wsVbo_ = 0;

    GLuint sceneFbo_ = 0, sceneTex_ = 0;
    GLuint glowFbo_[2] = {0, 0};
    GLuint glowTex_[2] = {0, 0};

    GLuint iconAtlasTex_ = 0;
    int atlasW_ = 0;
    int atlasH_ = 0;

    GLuint actorAtlasTex_ = 0;

    GLuint yimuHeroTex_ = 0;
    GLuint yimuVfxTex_ = 0;
    GLuint uiChromeTex_ = 0;
    GLuint titleBgTex_ = 0;
    GLuint titleLogoTex_ = 0;

    Vec2 curCam_{0.0f, 0.0f};
    bool inUI_ = false;

    std::vector<Vertex> sceneVerts_;
    std::vector<Vertex> glowVerts_;
    std::vector<WorldSpriteVertex> worldSpriteVerts_;
    std::vector<WorldSpriteVertex> yimuHeroVerts_;
    std::vector<WorldSpriteVertex> yimuVfxAlphaVerts_;
    std::vector<WorldSpriteVertex> yimuVfxAddVerts_;
    std::vector<Vertex> uiVerts_;
    std::vector<AtlasVertex> uiChromeBgVerts_;
    std::vector<AtlasVertex> uiChromeFgVerts_;
    std::vector<AtlasVertex> uiAtlasVerts_;
    std::vector<AtlasVertex> uiHeroVerts_;
    std::vector<AtlasVertex> uiVfxVerts_;
    std::vector<TextDrawCmd> uiTextCmds_;
    std::vector<float> textQuadVerts_;
    std::string textKeyBuf_;

    std::unordered_map<std::string, CachedText> textCache_;
};

} // namespace gd
