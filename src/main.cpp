#include "AutoBuildPopup.hpp"
#include "Config.hpp"
#include "LiquidGlass.hpp"

#include <Geode/modify/EditorUI.hpp>

using namespace geode::prelude;

class $modify(ABEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;

        auto accent = ab::getAccentColor(ab::getAccentTheme());

        // EdiTool-inspired Liquid Glass floating/docked button
        auto* btnNode = CCNode::create();
        btnNode->setContentSize({ 34.0f, 34.0f });

        auto* glass = ab::glass::createGlassSurface(
            34.0f,
            34.0f,
            { 13, 19, 32 },
            accent,
            ab::getPanelOpacity(),
            true,
            ab::isGlassGlintEnabled(),
            7.0f
        );
        glass->setPosition({ 17.0f, 17.0f });
        btnNode->addChild(glass, 0);

        auto* lbl = CCLabelBMFont::create("AB", "bigFont.fnt");
        lbl->setScale(0.38f);
        lbl->setColor({ 240, 248, 255 });
        lbl->setPosition({ 17.0f, 17.0f });
        btnNode->addChild(lbl, 2);

        auto* btn = CCMenuItemSpriteExtra::create(
            btnNode,
            this,
            menu_selector(ABEditorUI::onOpenAutoBuild)
        );
        btn->setID("autobuild-button"_spr);

        if (auto* menu = this->getChildByID("editor-buttons-menu")) {
            menu->addChild(btn);
            menu->updateLayout();
        } else {
            auto* fallback = CCMenu::create();
            fallback->setID("autobuild-menu"_spr);
            fallback->setPosition({ 0.0f, 0.0f });
            auto winSize = CCDirector::get()->getWinSize();
            btn->setPosition({ winSize.width - 78.0f, winSize.height - 28.0f });
            fallback->addChild(btn);
            this->addChild(fallback, 100);
        }

        // Apply Liquid Glass styling to editor buttons (with automatic fallback on unsupported devices)
        ab::glass::applyToEditorUI(this);

        return true;
    }

    void keyDown(enumKeyCodes key, double timestamp) {
        EditorUI::keyDown(key, timestamp);
        if (key == enumKeyCodes::KEY_F6) {
            onOpenAutoBuild(nullptr);
        }
    }

    void onOpenAutoBuild(CCObject*) {
        if (auto* popup = AutoBuildPopup::create(this)) {
            popup->show();
        }
    }
};
