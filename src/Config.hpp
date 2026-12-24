#pragma once

#include <Geode/Geode.hpp>
#include <cstdint>
#include <string>
#include <vector>

namespace ab {

enum class Tab {
    AutoDeco = 0,
    AutoLayout = 1,
    SongSync = 2,
    Tools = 3,
    LiquidGlass = 4,
    Settings = 5
};

enum class DecoStyle {
    Modern = 0,
    Tech = 1,
    Neon = 2,
    CyberGlow = 3,
    Hell = 4,
    Void = 5,
    Frost = 6,
    Gilded = 7,
    Reactor = 8,
    Skyline = 9,
    Brick = 10,
    Inferno = 11
};

enum class InteriorPattern {
    Auto = 0,
    Clean = 1,
    Focal = 2,
    Corners = 3,
    Stripes = 4,
    Grid = 5
};

enum class BgVariation {
    None = 0,
    Style = 1,
    Grid = 2,
    Layered = 3,
    Minimal = 4,
    Patterned = 5
};

enum class Gamemode {
    Cube = 0,
    Ship = 1,
    Ball = 2,
    Wave = 3,
    UFO = 4,
    Robot = 5,
    Spider = 6,
    Mixed = 7
};

enum class Difficulty {
    Easy = 0,
    Normal = 1,
    Hard = 2,
    Insane = 3,
    Demon = 4
};

enum class SpeedMode {
    Slow = 0,    // 0.5x
    Normal = 1,  // 1x
    Fast = 2,    // 2x
    Faster = 3,  // 3x
    Fastest = 4  // 4x
};

enum class AccentTheme {
    Cyan = 0,
    Violet = 1,
    Emerald = 2,
    Sunset = 3,
    Crimson = 4,
    Gold = 5
};

enum class GlassMode {
    Auto = 0,
    Shader = 1,
    Compatible = 2
};

struct DecoOptions {
    DecoStyle style = DecoStyle::Tech;
    InteriorPattern pattern = InteriorPattern::Auto;
    BgVariation bgStyle = BgVariation::Style;
    bool enable3D = true;
    bool outlines = true;
    bool innerFill = true;
    bool glowTrim = true;
    bool details = true;
    bool shadow = true;
    bool keepOriginal = false;
    bool randomizeVariation = true;
    bool useCustomColor = false;
    int customR = 56;
    int customG = 214;
    int customB = 255;
    int baseColor = 1010;    // Black default channel
    int detailColor = 1011;  // White default channel
    int glowColor = 1;       // Color 1
    int zOrder = 5;
    int editorLayer = 1;
    int outlinePct = 100;
    int glowPct = 100;
    int detailDensity = 2;   // 1=Low, 2=Medium, 3=High
};

struct LayoutOptions {
    Gamemode gamemode = Gamemode::Mixed;
    Difficulty difficulty = Difficulty::Normal;
    SpeedMode speed = SpeedMode::Normal;
    int lengthBlocks = 80;
    bool addPortals = true;
    bool addOrbsPads = true;
    bool syncToBeat = true;
    bool startAtCamera = true;
    bool useSongAudio = true;
    bool beatMarkers = true;
    int beatSubdivision = 1; // 1 = on beat, 2 = half-beat
    int manualBpm = 128;
    int songOffsetMs = 0;
    int editorLayer = 0;
};

struct SongAnalysis {
    bool loaded = false;
    bool fromUpload = false;
    std::string songName;
    std::string songPath;
    float durationSec = 0.0f;
    float bpm = 128.0f;
    float offsetSec = 0.0f;
    std::vector<float> beatTimes;
    std::vector<float> onsetTimes;
    std::vector<float> onsetEnergies;
};

struct BuildState {
    DecoOptions deco;
    LayoutOptions layout;
    SongAnalysis song;
    uint32_t seed = 1337;
    std::vector<geode::Ref<GameObject>> lastBatch;
    std::string lastStatus;

    // Options survive game restarts.
    void save() const {
        auto* m = geode::Mod::get();
        auto put = [m](const char* k, int v) { m->setSavedValue<int64_t>(k, v); };
        put("style", static_cast<int>(deco.style)); put("pattern", static_cast<int>(deco.pattern));
        put("bg", static_cast<int>(deco.bgStyle)); put("base", deco.baseColor);
        put("detail", deco.detailColor); put("glow", deco.glowColor);
        put("r", deco.customR); put("g", deco.customG); put("b", deco.customB);
        put("z", deco.zOrder); put("density", deco.detailDensity);
        put("outline-pct", deco.outlinePct); put("glow-pct", deco.glowPct);
        put("flags", deco.enable3D | deco.outlines << 1 | deco.glowTrim << 2 | deco.details << 3 |
            deco.shadow << 4 | deco.randomizeVariation << 5 | deco.useCustomColor << 6);
        put("mode", static_cast<int>(layout.gamemode)); put("diff", static_cast<int>(layout.difficulty));
        put("speed", static_cast<int>(layout.speed)); put("length", layout.lengthBlocks);
    }

    void load() {
        auto* m = geode::Mod::get();
        auto get = [m](const char* k, int d, int lo, int hi) {
            return std::clamp(static_cast<int>(m->getSavedValue<int64_t>(k, d)), lo, hi);
        };
        deco.style = static_cast<DecoStyle>(get("style", 1, 0, 11));
        deco.pattern = static_cast<InteriorPattern>(get("pattern", 0, 0, 5));
        deco.bgStyle = static_cast<BgVariation>(get("bg", 1, 0, 5));
        deco.baseColor = get("base", 1010, 1, 1011); deco.detailColor = get("detail", 1011, 1, 1011);
        deco.glowColor = get("glow", 1, 1, 1011);
        deco.customR = get("r", 56, 0, 255); deco.customG = get("g", 214, 0, 255); deco.customB = get("b", 255, 0, 255);
        deco.zOrder = get("z", 5, -10, 50); deco.detailDensity = get("density", 2, 1, 3);
        deco.outlinePct = get("outline-pct", 100, 50, 200); deco.glowPct = get("glow-pct", 100, 50, 200);
        int f = get("flags", 63, 0, 127);
        deco.enable3D = f & 1; deco.outlines = f & 2; deco.glowTrim = f & 4; deco.details = f & 8;
        deco.shadow = f & 16; deco.randomizeVariation = f & 32; deco.useCustomColor = f & 64;
        layout.gamemode = static_cast<Gamemode>(get("mode", 7, 0, 7));
        layout.difficulty = static_cast<Difficulty>(get("diff", 1, 0, 4));
        layout.speed = static_cast<SpeedMode>(get("speed", 1, 0, 4));
        layout.lengthBlocks = get("length", 80, 20, 300);
    }

    static BuildState& get() {
        static BuildState instance = [] { BuildState s; s.load(); return s; }();
        return instance;
    }
};

inline bool isIndonesian() {
    return geode::Mod::get()->getSettingValue<std::string>("language") != "English";
}

inline AccentTheme getAccentTheme() {
    auto name = geode::Mod::get()->getSettingValue<std::string>("accent-theme");
    if (name == "Violet") return AccentTheme::Violet;
    if (name == "Emerald") return AccentTheme::Emerald;
    if (name == "Sunset") return AccentTheme::Sunset;
    if (name == "Crimson") return AccentTheme::Crimson;
    if (name == "Gold") return AccentTheme::Gold;
    return AccentTheme::Cyan;
}

inline GlassMode getGlassMode() {
    auto mode = geode::Mod::get()->getSettingValue<std::string>("glass-mode");
    if (mode == "Shader") return GlassMode::Shader;
    if (mode == "Compatible") return GlassMode::Compatible;
    return GlassMode::Auto;
}

inline bool isGlassEditorButtonsEnabled() {
    return geode::Mod::get()->getSettingValue<bool>("glass-editor-buttons");
}

inline bool isGlassGlintEnabled() {
    return geode::Mod::get()->getSettingValue<bool>("glass-glint");
}

inline GLubyte getPanelOpacity() {
    int val = static_cast<int>(geode::Mod::get()->getSettingValue<int64_t>("glass-opacity"));
    return static_cast<GLubyte>(std::clamp(val, 110, 255));
}

inline cocos2d::ccColor3B getAccentColor(AccentTheme theme) {
    switch (theme) {
        case AccentTheme::Violet:  return { 167, 119, 255 };
        case AccentTheme::Emerald: return { 52, 224, 161 };
        case AccentTheme::Sunset:  return { 255, 138, 91 };
        case AccentTheme::Crimson: return { 244, 63, 94 };
        case AccentTheme::Gold:    return { 250, 204, 21 };
        case AccentTheme::Cyan:
        default:                   return { 56, 214, 255 };
    }
}

inline cocos2d::ccColor3B getAccentSecondary(AccentTheme theme) {
    switch (theme) {
        case AccentTheme::Violet:  return { 255, 107, 189 };
        case AccentTheme::Emerald: return { 56, 189, 248 };
        case AccentTheme::Sunset:  return { 255, 86, 135 };
        case AccentTheme::Crimson: return { 251, 146, 60 };
        case AccentTheme::Gold:    return { 245, 158, 11 };
        case AccentTheme::Cyan:
        default:                   return { 129, 140, 248 };
    }
}

inline int getDecoGroupID() {
    return static_cast<int>(geode::Mod::get()->getSettingValue<int64_t>("deco-group-id"));
}

inline int getLayoutGroupID() {
    return static_cast<int>(geode::Mod::get()->getSettingValue<int64_t>("layout-group-id"));
}

inline const char* tr(const char* id, const char* en) {
    return isIndonesian() ? id : en;
}

inline const char* styleName(DecoStyle style) {
    switch (style) {
        case DecoStyle::Modern:    return "Modern";
        case DecoStyle::Tech:      return "Tech";
        case DecoStyle::Neon:      return "Neon";
        case DecoStyle::CyberGlow: return "CyberGlow";
        case DecoStyle::Hell:      return "Hell";
        case DecoStyle::Void:      return "Void";
        case DecoStyle::Frost:     return "Frost";
        case DecoStyle::Gilded:    return "Gilded";
        case DecoStyle::Reactor:   return "Reactor";
        case DecoStyle::Skyline:   return "Skyline";
        case DecoStyle::Brick:     return "Brick";
        case DecoStyle::Inferno:   return "Inferno";
    }
    return "Modern";
}

inline const char* patternName(InteriorPattern pat) {
    switch (pat) {
        case InteriorPattern::Auto:    return "Auto";
        case InteriorPattern::Clean:   return "Clean";
        case InteriorPattern::Focal:   return "Focal";
        case InteriorPattern::Corners: return "Corners";
        case InteriorPattern::Stripes: return "Stripes";
        case InteriorPattern::Grid:    return "Grid";
    }
    return "Auto";
}

inline const char* bgStyleName(BgVariation bg) {
    switch (bg) {
        case BgVariation::None:      return "None";
        case BgVariation::Style:     return "Style";
        case BgVariation::Grid:      return "Grid";
        case BgVariation::Layered:   return "Layered";
        case BgVariation::Minimal:   return "Minimal";
        case BgVariation::Patterned: return "Patterned";
    }
    return "Style";
}

inline const char* gamemodeName(Gamemode mode) {
    switch (mode) {
        case Gamemode::Cube:   return "Cube";
        case Gamemode::Ship:   return "Ship";
        case Gamemode::Ball:   return "Ball";
        case Gamemode::Wave:   return "Wave";
        case Gamemode::UFO:    return "UFO";
        case Gamemode::Robot:  return "Robot";
        case Gamemode::Spider: return "Spider";
        case Gamemode::Mixed:  return "Mixed";
    }
    return "Mixed";
}

inline const char* difficultyName(Difficulty diff) {
    switch (diff) {
        case Difficulty::Easy:   return "Easy";
        case Difficulty::Normal: return "Normal";
        case Difficulty::Hard:   return "Hard";
        case Difficulty::Insane: return "Insane";
        case Difficulty::Demon:  return "Demon";
    }
    return "Normal";
}

inline const char* speedName(SpeedMode speed) {
    switch (speed) {
        case SpeedMode::Slow:    return "0.5x";
        case SpeedMode::Normal:  return "1x";
        case SpeedMode::Fast:    return "2x";
        case SpeedMode::Faster:  return "3x";
        case SpeedMode::Fastest: return "4x";
    }
    return "1x";
}

} // namespace ab
