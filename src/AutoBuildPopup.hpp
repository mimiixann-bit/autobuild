#pragma once

#include "Config.hpp"
#include <Geode/Geode.hpp>
#include <array>
#include <functional>

class AutoBuildPopup : public geode::Popup {
protected:
    EditorUI* m_editorUI = nullptr;
    ab::Tab m_activeTab = ab::Tab::AutoDeco;
    int m_decoSubPage = 0; // 0 = Styles & Patterns, 1 = Colors & Custom

    cocos2d::CCNode* m_contentRoot = nullptr;
    cocos2d::CCLabelBMFont* m_statusLabel = nullptr;
    cocos2d::extension::CCScale9Sprite* m_accentBar = nullptr;

    bool init(EditorUI* editorUI);
    void rebuildUI();
    void doRebuild(float);
    void buildFromSong(bool withDeco);
    void buildDock();
    void buildHeader();
    void buildSideCard();
    bool m_animatePage = true;
    void buildActivePage();

    void buildDecoPage(cocos2d::CCNode* page);
    void buildLayoutPage(cocos2d::CCNode* page);
    void buildSongSyncPage(cocos2d::CCNode* page);
    void buildToolsPage(cocos2d::CCNode* page);
    void buildLiquidGlassPage(cocos2d::CCNode* page);
    void buildSettingsPage(cocos2d::CCNode* page);

    void analyzeCurrentLevelSong();
    void pickAndAnalyzeSongFile();

    void setStatus(const std::string& msg, bool isError = false);
    void switchTab(ab::Tab tab);

    // EdiTool-inspired Liquid Glass UI helpers (shader + automatic fallback)
    cocos2d::CCNode* makeGlassCard(
        float w,
        float h,
        cocos2d::ccColor3B tint,
        GLubyte opacity,
        bool active = false
    );
    CCMenuItemSpriteExtra* makePillButton(
        const std::string& text,
        float w,
        float h,
        bool active,
        cocos2d::ccColor3B accent,
        std::function<void()> callback
    );
    CCMenuItemSpriteExtra* makeActionButton(
        const std::string& text,
        float w,
        float h,
        cocos2d::ccColor3B bgColor,
        std::function<void()> callback
    );
    cocos2d::CCNode* makeStepperRow(
        const std::string& label,
        int value,
        int minVal,
        int maxVal,
        int step,
        float w,
        std::function<void(int)> onChange
    );

public:
    static AutoBuildPopup* create(EditorUI* editorUI);
};
