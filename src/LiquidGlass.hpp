#pragma once

#include "Config.hpp"
#include <Geode/Geode.hpp>

namespace ab::glass {

// Tests and caches whether the device/driver supports custom GLSL Liquid Glass shaders.
bool isShaderSupported();

// Returns true if GLSL shader mode is active (Auto+Supported or forced Shader+Supported).
bool isShaderActive();

// Returns human-readable active mode string ("GLSL Shader" or "Compatible Fallback").
std::string activeModeLabel();

// Creates a Liquid Glass panel/button background node (shader or compatible multi-layer fallback).
cocos2d::CCNode* createGlassSurface(
    float width,
    float height,
    cocos2d::ccColor3B tint,
    cocos2d::ccColor3B accent,
    GLubyte opacity,
    bool active = false,
    bool glint = true,
    float borderRadiusPx = 6.0f
);

// Applies Liquid Glass styling to Geometry Dash's EditorUI buttons safely (with fallback).
void applyToEditorUI(EditorUI* ui);

} // namespace ab::glass
