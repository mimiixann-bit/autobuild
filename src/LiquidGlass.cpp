#include "LiquidGlass.hpp"

#include <algorithm>

using namespace geode::prelude;

namespace ab::glass {

namespace {

constexpr const char* kShaderKey = "mimiixann.autobuild.liquid_glass";

constexpr const char* kVertShader = R"(
attribute vec4 a_position;
attribute vec2 a_texCoord;
attribute vec4 a_color;

#ifdef GL_ES
varying lowp vec4 v_fragmentColor;
varying mediump vec2 v_texCoord;
#else
varying vec4 v_fragmentColor;
varying vec2 v_texCoord;
#endif

void main() {
    gl_Position = CC_MVPMatrix * a_position;
    v_fragmentColor = a_color;
    v_texCoord = a_texCoord;
}
)";

constexpr const char* kFragShader = R"(
#ifdef GL_ES
precision mediump float;
varying lowp vec4 v_fragmentColor;
varying mediump vec2 v_texCoord;
#else
varying vec4 v_fragmentColor;
varying vec2 v_texCoord;
#endif

uniform vec2 u_size;
uniform vec3 u_tint;
uniform vec3 u_accent;
uniform float u_opacity;
uniform float u_glint;
uniform float u_active;
uniform float u_radius;

float roundedBoxSDF(vec2 centerPos, vec2 halfSize, float radius) {
    vec2 q = abs(centerPos) - halfSize + vec2(radius);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - radius;
}

void main() {
    vec2 uv = v_texCoord;
    vec2 px = (uv - 0.5) * u_size;
    vec2 halfSize = u_size * 0.5;
    float r = min(u_radius, min(halfSize.x, halfSize.y));

    float dist = roundedBoxSDF(px, halfSize - vec2(1.0), r);
    float alphaMask = 1.0 - smoothstep(-1.0, 1.0, dist);
    if (alphaMask <= 0.005) {
        discard;
    }

    // Vertical glass gradient + subtle refraction sheen
    float gradY = mix(0.84, 1.18, uv.y);
    vec3 baseCol = u_tint * gradY;

    // Top specular rim highlight (EdiTool liquid glass signature)
    float topRim = smoothstep(0.76, 1.0, uv.y) * 0.24;
    float borderDist = abs(dist);
    float borderGlow = (1.0 - smoothstep(0.0, 2.0, borderDist)) * mix(0.38, 0.85, u_active);

    // Sweeping diagonal glint powered by CC_Time
    float glintVal = 0.0;
    if (u_glint > 0.5) {
        float phase = fract(CC_Time.y * 0.22) * 2.6 - 0.8;
        float diag = (uv.x * 0.75 + uv.y * 0.25) - phase;
        glintVal = exp(-diag * diag * 42.0) * 0.22;
    }

    vec3 col = baseCol + u_accent * (borderGlow * 0.65) + vec3(1.0) * (topRim + glintVal);
    if (u_active > 0.5) {
        col = mix(col, u_accent, 0.28);
    }

    float finalAlpha = u_opacity * alphaMask * v_fragmentColor.a;
    gl_FragColor = vec4(col, finalAlpha);
}
)";

enum class ShaderProbeState {
    Untested = 0,
    Supported = 1,
    Unsupported = 2
};

ShaderProbeState s_probeState = ShaderProbeState::Untested;

CCGLProgram* getOrCreateProgram() {
    auto* cache = CCShaderCache::sharedShaderCache();
    if (!cache) return nullptr;

    if (auto* existing = cache->programForKey(kShaderKey)) {
        return existing;
    }

    auto* prog = new CCGLProgram();
    if (!prog->initWithVertexShaderByteArray(kVertShader, kFragShader)) {
        prog->release();
        return nullptr;
    }

    prog->addAttribute(kCCAttributeNamePosition, kCCVertexAttrib_Position);
    prog->addAttribute(kCCAttributeNameColor, kCCVertexAttrib_Color);
    prog->addAttribute(kCCAttributeNameTexCoord, kCCVertexAttrib_TexCoords);

    if (!prog->link()) {
        prog->release();
        return nullptr;
    }

    prog->updateUniforms();

    GLint linkStatus = GL_FALSE;
    glGetProgramiv(prog->getProgram(), GL_LINK_STATUS, &linkStatus);
    if (linkStatus != GL_TRUE) {
        prog->release();
        return nullptr;
    }

    cache->addProgram(prog, kShaderKey);
    prog->release();
    return prog;
}

class LiquidGlassSprite : public CCSprite {
public:
    float m_w = 100.0f;
    float m_h = 30.0f;
    ccColor3B m_tint = { 20, 28, 44 };
    ccColor3B m_accent = { 56, 214, 255 };
    float m_opacityF = 0.85f;
    float m_glint = 1.0f;
    float m_active = 0.0f;
    float m_radius = 6.0f;

    static LiquidGlassSprite* createGlass(
        float w,
        float h,
        ccColor3B tint,
        ccColor3B accent,
        GLubyte opacity,
        bool active,
        bool glint,
        float radius
    ) {
        auto* spr = new LiquidGlassSprite();
        // Use a standard built-in GD white sprite so texture coordinates are valid 0..1
        if (spr && spr->initWithFile("square02b_001.png")) {
            spr->autorelease();
            spr->m_w = w;
            spr->m_h = h;
            spr->m_tint = tint;
            spr->m_accent = accent;
            spr->m_opacityF = static_cast<float>(opacity) / 255.0f;
            spr->m_glint = glint ? 1.0f : 0.0f;
            spr->m_active = active ? 1.0f : 0.0f;
            spr->m_radius = radius;

            auto texSize = spr->getContentSize();
            if (texSize.width > 0.0f && texSize.height > 0.0f) {
                spr->setScaleX(w / texSize.width);
                spr->setScaleY(h / texSize.height);
            }

            if (auto* prog = getOrCreateProgram()) {
                spr->setShaderProgram(prog);
                return spr;
            }
            return nullptr; // autoreleased; caller uses the fallback
        }
        CC_SAFE_DELETE(spr);
        return nullptr;
    }

    void draw() override {
        auto* prog = this->getShaderProgram();
        if (!prog || !isShaderActive()) {
            CCSprite::draw();
            return;
        }

        CC_NODE_DRAW_SETUP();
        ccGLBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        GLint locSize = glGetUniformLocation(prog->getProgram(), "u_size");
        GLint locTint = glGetUniformLocation(prog->getProgram(), "u_tint");
        GLint locAcc  = glGetUniformLocation(prog->getProgram(), "u_accent");
        GLint locOp   = glGetUniformLocation(prog->getProgram(), "u_opacity");
        GLint locGl   = glGetUniformLocation(prog->getProgram(), "u_glint");
        GLint locAct  = glGetUniformLocation(prog->getProgram(), "u_active");
        GLint locRad  = glGetUniformLocation(prog->getProgram(), "u_radius");

        if (locSize >= 0) glUniform2f(locSize, m_w, m_h);
        if (locTint >= 0) glUniform3f(locTint, m_tint.r / 255.0f, m_tint.g / 255.0f, m_tint.b / 255.0f);
        if (locAcc  >= 0) glUniform3f(locAcc, m_accent.r / 255.0f, m_accent.g / 255.0f, m_accent.b / 255.0f);
        if (locOp   >= 0) glUniform1f(locOp, m_opacityF);
        if (locGl   >= 0) glUniform1f(locGl, m_glint);
        if (locAct  >= 0) glUniform1f(locAct, m_active);
        if (locRad  >= 0) glUniform1f(locRad, m_radius);

        CCSprite::draw();
    }
};

CCNode* createFallbackGlass(
    float width,
    float height,
    ccColor3B tint,
    ccColor3B accent,
    GLubyte opacity,
    bool active,
    bool glint
) {
    auto* root = CCNode::create();
    root->setContentSize({ width, height });
    root->setAnchorPoint({ 0.5f, 0.5f });

    // Outer glass rim
    auto* border = CCScale9Sprite::create("square02b_001.png");
    border->setContentSize({ width + 2.0f, height + 2.0f });
    border->setPosition({ width * 0.5f, height * 0.5f });
    border->setColor(accent);
    border->setOpacity(active ? 180 : 65);
    root->addChild(border, 0);

    // Main frosted body
    auto* body = CCScale9Sprite::create("square02b_001.png");
    body->setContentSize({ width, height });
    body->setPosition({ width * 0.5f, height * 0.5f });
    body->setColor(active ? accent : tint);
    body->setOpacity(active ? std::min<int>(240, opacity + 15) : opacity);
    root->addChild(body, 1);

    // Top specular highlight bar (pure Cocos2d-x, zero shaders)
    if (width > 12.0f && height > 10.0f) {
        auto* rim = CCLayerColor::create({ 255, 255, 255, static_cast<GLubyte>(active ? 90 : 48) });
        rim->setContentSize({ width - 8.0f, 1.5f });
        rim->setPosition({ 4.0f, height - 3.0f });
        root->addChild(rim, 2);
    }

    // Subtle animated shimmer in fallback mode when glint is enabled
    if (glint && width > 24.0f && height > 14.0f) {
        auto* sheen = CCLayerColor::create({ 255, 255, 255, 18 });
        sheen->setContentSize({ width - 6.0f, height * 0.38f });
        sheen->setPosition({ 3.0f, height * 0.54f });
        root->addChild(sheen, 2);
    }

    return root;
}

} // namespace

bool isShaderSupported() {
    if (s_probeState == ShaderProbeState::Untested) {
        // Clear prior GL errors before probing
        while (glGetError() != GL_NO_ERROR) {}
        auto* prog = getOrCreateProgram();
        GLenum err = glGetError();
        if (prog && err == GL_NO_ERROR) {
            s_probeState = ShaderProbeState::Supported;
        } else {
            s_probeState = ShaderProbeState::Unsupported;
            log::warn("LiquidGlass: GLSL shader unsupported on this device (err={}), using Compatible Fallback.", err);
        }
    }
    return s_probeState == ShaderProbeState::Supported;
}

bool isShaderActive() {
    auto mode = getGlassMode();
    if (mode == GlassMode::Compatible) return false;
    return isShaderSupported();
}

std::string activeModeLabel() {
    if (isShaderActive()) {
        return tr("GLSL Shader (Aktif)", "GLSL Shader (Active)");
    }
    return tr("Kompatibel (Fallback Aman)", "Compatible (Safe Fallback)");
}

CCNode* createGlassSurface(
    float width,
    float height,
    ccColor3B tint,
    ccColor3B accent,
    GLubyte opacity,
    bool active,
    bool glint,
    float borderRadiusPx
) {
    if (isShaderActive()) {
        if (auto* shaderNode = LiquidGlassSprite::createGlass(
            width, height, tint, accent, opacity, active, glint, borderRadiusPx
        )) {
            auto* wrapper = CCNode::create();
            wrapper->setContentSize({ width, height });
            wrapper->setAnchorPoint({ 0.5f, 0.5f });
            shaderNode->setPosition({ width * 0.5f, height * 0.5f });
            wrapper->addChild(shaderNode);
            return wrapper;
        }
    }

    return createFallbackGlass(width, height, tint, accent, opacity, active, glint);
}

namespace {
void glassify(CCNode* node, bool enabled, ccColor3B accent, GLubyte opacity, bool glint) {
    if (!node) return;
    if (auto* item = typeinfo_cast<CCMenuItemSpriteExtra*>(node)) {
        auto* button = typeinfo_cast<ButtonSprite*>(item->getNormalImage());
        if (auto* old = item->getChildByID("ab-liquid-glass-bg"_spr)) old->removeFromParent();
        if (button && button->m_BGSprite) button->m_BGSprite->setVisible(!enabled);
        if (!enabled) return;
        auto size = item->getContentSize();
        if (size.width < 8.0f || size.height < 8.0f) return;
        // Text/object buttons: glass replaces their background. Icon buttons: glass rim around the icon.
        float grow = button ? 0.0f : 6.0f;
        if (auto* glass = createGlassSurface(size.width + grow, size.height + grow, { 40, 56, 90 },
                accent, opacity, false, glint, 8.0f)) {
            glass->setID("ab-liquid-glass-bg"_spr);
            glass->setPosition({ size.width * 0.5f, size.height * 0.5f });
            item->addChild(glass, -5);
        }
        return;
    }
    for (auto* child : CCArrayExt<CCNode*>(node->getChildren())) {
        glassify(child, enabled, accent, opacity, glint);
    }
}
} // namespace

void applyToEditorUI(EditorUI* ui) {
    if (!ui) return;
    glassify(ui, isGlassEditorButtonsEnabled(), getAccentColor(getAccentTheme()),
        static_cast<GLubyte>(std::min<int>(210, getPanelOpacity())), isGlassGlintEnabled());
}

} // namespace ab::glass
