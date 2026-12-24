#include "AutoBuildPopup.hpp"
#include "AudioAnalyzer.hpp"
#include "AutoEngine.hpp"
#include "LiquidGlass.hpp"

#include <algorithm>
#include <filesystem>
#include <random>

using namespace geode::prelude;

namespace {

constexpr float kPopupW = 524.0f;
constexpr float kPopupH = 336.0f;
constexpr float kSidebarW = 108.0f;
constexpr float kHeaderH = 42.0f;
constexpr float kStatusH = 26.0f;

class CallbackTarget : public CCObject {
public:
    std::function<void()> fn;
    static CallbackTarget* create(std::function<void()> cb) {
        auto* ret = new CallbackTarget();
        ret->fn = std::move(cb);
        ret->autorelease();
        return ret;
    }
    void invoke(CCObject*) {
        Ref<CCObject> keep = this;
        if (fn) fn();
    }
};

CCMenuItemSpriteExtra* createFnButton(
    CCNode* sprite,
    std::function<void()> cb
) {
    auto* target = CallbackTarget::create(std::move(cb));
    auto* btn = CCMenuItemSpriteExtra::create(sprite, target, menu_selector(CallbackTarget::invoke));
    btn->setUserObject(target);
    return btn;
}

} // namespace

AutoBuildPopup* AutoBuildPopup::create(EditorUI* editorUI) {
    auto* ret = new AutoBuildPopup();
    if (ret && ret->init(editorUI)) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool AutoBuildPopup::init(EditorUI* editorUI) {
    if (!Popup::init(kPopupW, kPopupH, "square02b_001.png")) {
        return false;
    }

    m_editorUI = editorUI;
    auto win = CCDirector::get()->getWinSize();
    m_mainLayer->setScale(std::min({ 1.0f, (win.width - 12.0f) / kPopupW, (win.height - 8.0f) / kPopupH }));
    if (!ab::BuildState::get().song.fromUpload) ab::BuildState::get().song = {};
    this->setTitle("");

    if (m_bgSprite) {
        m_bgSprite->setColor({ 10, 14, 24 });
        m_bgSprite->setOpacity(ab::getPanelOpacity());
    }

    auto accent = ab::getAccentColor(ab::getAccentTheme());
    auto border = CCScale9Sprite::create("square02b_001.png");
    border->setContentSize({ kPopupW + 3.0f, kPopupH + 3.0f });
    border->setPosition({ kPopupW * 0.5f, kPopupH * 0.5f });
    border->setColor(accent);
    border->setOpacity(48);
    m_mainLayer->addChild(border, -2);

    m_contentRoot = CCNode::create();
    m_contentRoot->setContentSize({ kPopupW, kPopupH });
    m_mainLayer->addChild(m_contentRoot, 2);

    if (ab::BuildState::get().lastStatus.empty()) {
        ab::BuildState::get().lastStatus = ab::tr(
            "Siap! Pilih blok untuk Auto Deco atau sinkronkan lagu untuk Auto Layout.",
            "Ready! Select blocks for Auto Deco or sync a song for Auto Layout."
        );
    }

    auto& bs = ab::BuildState::get();
    auto saved = Mod::get()->getSavedValue<std::string>("sync-song");
    if (!bs.song.loaded && !saved.empty()) {
        ab::SongAnalysis again;
        std::string err;
        if (ab::audio::analyzeAudioFile(saved, true, 0.0f, again, err)) {
            again.songName = Mod::get()->getSavedValue<std::string>("sync-name");
            bs.song = again;
        }
    }
    doRebuild(0.0f);
    return true;
}

// Deferred: rebuilding inside a button callback would destroy that button mid-call.
void AutoBuildPopup::rebuildUI() {
    this->unschedule(schedule_selector(AutoBuildPopup::doRebuild));
    this->scheduleOnce(schedule_selector(AutoBuildPopup::doRebuild), 0.0f);
}

void AutoBuildPopup::doRebuild(float) {
    ab::BuildState::get().save();
    m_contentRoot->removeAllChildren();
    auto accent = ab::getAccentColor(ab::getAccentTheme());
    if (m_bgSprite) m_bgSprite->setOpacity(ab::getPanelOpacity());

    buildHeader();
    buildDock();
    buildActivePage();
    buildSideCard();
}

void AutoBuildPopup::buildHeader() {
    auto accent = ab::getAccentColor(ab::getAccentTheme());
    auto& st = ab::BuildState::get();
    auto bg = makeGlassCard(kPopupW - 16.0f, 36.0f, { 16, 22, 36 }, ab::getPanelOpacity());
    bg->setPosition({ kPopupW * 0.5f, kPopupH - 24.0f });
    m_contentRoot->addChild(bg, 1);

    auto title = CCLabelBMFont::create("BEAT STUDIO", "goldFont.fnt");
    title->setScale(0.55f);
    title->setAnchorPoint({ 0.0f, 0.5f });
    title->setPosition({ 40.0f, kPopupH - 17.0f });
    m_contentRoot->addChild(title, 3);

    m_statusLabel = CCLabelBMFont::create(st.lastStatus.c_str(), "chatFont.fnt");
    m_statusLabel->setAnchorPoint({ 0.0f, 0.5f });
    m_statusLabel->setPosition({ 40.0f, kPopupH - 32.0f });
    m_statusLabel->limitLabelWidth(300.0f, 0.52f, 0.3f);
    m_contentRoot->addChild(m_statusLabel, 3);

    // Equalizer that pulses at the song's tempo.
    float bpm = st.song.loaded ? st.song.bpm : static_cast<float>(st.layout.manualBpm);
    float half = 30.0f / std::max(40.0f, bpm);
    for (int i = 0; i < 16; ++i) {
        float level = st.song.onsetEnergies.size() > 16
            ? st.song.onsetEnergies[i * st.song.onsetEnergies.size() / 16]
            : 0.35f + 0.65f * std::abs(std::sin(i * 0.9f));
        auto bar = CCLayerColor::create({ accent.r, accent.g, accent.b, 220 });
        bar->setContentSize({ 4.0f, 6.0f + 20.0f * level });
        bar->setPosition({ kPopupW - 120.0f + i * 6.5f, kPopupH - 37.0f });
        bar->setScaleY(0.45f);
        bar->runAction(CCRepeatForever::create(CCSequence::create(
            CCDelayTime::create((i % 4) * half * 0.25f),
            CCScaleTo::create(half, 1.0f, 1.0f),
            CCScaleTo::create(half, 1.0f, 0.45f),
            nullptr)));
        m_contentRoot->addChild(bar, 3);
    }
}

void AutoBuildPopup::buildDock() {
    const char* idNames[] = { "Deco", "Layout", "Lagu", "Alat", "Kaca", "Setelan" };
    const char* enNames[] = { "Deco", "Layout", "Song", "Tools", "Glass", "Settings" };
    const ccColor3B colors[] = { {56,214,255}, {129,140,248}, {52,224,161}, {250,204,21}, {236,132,255}, {251,146,60} };
    auto dock = makeGlassCard(kPopupW - 16.0f, 34.0f, { 12, 17, 30 }, ab::getPanelOpacity());
    dock->setPosition({ kPopupW * 0.5f, 23.0f });
    m_contentRoot->addChild(dock, 1);
    auto menu = CCMenu::create();
    menu->setPosition({ 0.0f, 0.0f });
    m_contentRoot->addChild(menu, 4);
    const float bw = (kPopupW - 56.0f) / 6.0f;
    for (int i = 0; i < 6; ++i) {
        auto tab = static_cast<ab::Tab>(i);
        bool active = m_activeTab == tab;
        auto btn = makePillButton(ab::tr(idNames[i], enNames[i]), bw, active ? 30.0f : 24.0f, active, colors[i],
            [this, tab]() { switchTab(tab); });
        btn->setPosition({ 18.0f + bw * 0.5f + i * (bw + 4.0f), active ? 26.0f : 23.0f });
        menu->addChild(btn);
    }
}

// Right-hand card: live deco preview, or the song's tempo.
void AutoBuildPopup::buildSideCard() {
    auto& st = ab::BuildState::get();
    auto accent = ab::getAccentColor(ab::getAccentTheme());
    const float cx = kPopupW - 62.0f, cy = 166.0f;
    auto card = makeGlassCard(108.0f, 248.0f, { 14, 20, 34 }, ab::getPanelOpacity(), false);
    card->setPosition({ cx, cy });
    m_contentRoot->addChild(card, 1);

    auto text = [&](std::string const& t, const char* font, float y, float scale) {
        auto l = CCLabelBMFont::create(t.c_str(), font);
        l->setPosition({ cx, y });
        l->limitLabelWidth(96.0f, scale, 0.2f);
        m_contentRoot->addChild(l, 3);
    };
    auto rect = [&](float x, float y, float w, float h, ccColor3B c, GLubyte a = 255) {
        auto r = CCLayerColor::create({ c.r, c.g, c.b, a });
        r->setContentSize({ w, h });
        r->setPosition({ x, y });
        m_contentRoot->addChild(r, 3);
    };

    if (m_activeTab == ab::Tab::AutoDeco) {
        const ccColor3B palette[] = { {230,238,250}, {56,214,255}, {255,70,220}, {90,255,230}, {255,70,50}, {150,100,255},
            {180,235,255}, {250,204,21}, {120,255,90}, {140,170,255}, {210,120,80}, {255,140,30} };
        auto& d = st.deco;
        ccColor3B glow = d.useCustomColor
            ? ccColor3B{ static_cast<GLubyte>(d.customR), static_cast<GLubyte>(d.customG), static_cast<GLubyte>(d.customB) }
            : palette[static_cast<int>(d.style)];
        text("PREVIEW", "goldFont.fnt", 276.0f, 0.45f);
        const float line = 2.5f * d.outlinePct / 100.0f;
        for (int i = 0; i < 6; ++i) {
            float x = cx - 34.0f + (i % 2) * 34.0f, y = 144.0f + (i / 2) * 34.0f;
            if (d.glowTrim) rect(x - 3, y - 3, 40, 40, glow, static_cast<GLubyte>(std::min(160, d.glowPct * 6 / 10)));
            rect(x, y, 34, 34, { 16, 20, 30 });
            if (d.outlines) { rect(x, y + 34 - line, 34, line, glow); rect(x, y, line, 34, glow, 150); }
            if (d.details) rect(x + 13, y + 13, 8, 8, glow);
            if (d.shadow) rect(x, y, 34, 5, { 0, 0, 0 }, 180);
        }
        text(ab::styleName(d.style), "bigFont.fnt", 112.0f, 0.45f);
        return;
    }

    float bpm = st.song.loaded ? st.song.bpm : static_cast<float>(st.layout.manualBpm);
    text("TEMPO", "goldFont.fnt", 276.0f, 0.45f);
    auto big = CCLabelBMFont::create(fmt::format("{:.0f}", bpm).c_str(), "bigFont.fnt");
    big->setPosition({ cx, 236.0f });
    big->setScale(0.8f);
    big->setColor(accent);
    float half = 30.0f / std::max(40.0f, bpm);
    big->runAction(CCRepeatForever::create(CCSequence::create(
        CCScaleTo::create(half * 0.3f, 0.95f), CCScaleTo::create(half * 1.7f, 0.8f), nullptr)));
    m_contentRoot->addChild(big, 3);
    text("BPM", "chatFont.fnt", 214.0f, 0.6f);
    text(st.song.loaded ? st.song.songName : ab::tr("BPM manual", "Manual BPM"), "chatFont.fnt", 190.0f, 0.55f);
    if (st.song.loaded) {
        text(st.song.fromUpload ? ab::tr("Sumber: upload", "Source: upload") : ab::tr("Sumber: level", "Source: level"),
            "chatFont.fnt", 172.0f, 0.55f);
    }
}

void AutoBuildPopup::buildActivePage() {
    float pageW = kPopupW - 128.0f;
    float pageH = 248.0f;
    float pageY = 42.0f;
    auto pageBg = makeGlassCard(pageW, pageH, { 16, 23, 37 }, ab::getPanelOpacity());
    pageBg->setPosition({ 8.0f + pageW * 0.5f, pageY + pageH * 0.5f });
    m_contentRoot->addChild(pageBg, 1);

    auto page = CCNode::create();
    page->setContentSize({ pageW, pageH });
    page->setPosition({ 8.0f, pageY });
    m_contentRoot->addChild(page, 2);
    if (m_animatePage) {
        page->setPosition({ 8.0f, pageY - 12.0f });
        page->runAction(CCEaseBackOut::create(CCMoveTo::create(0.25f, { 8.0f, pageY })));
        m_animatePage = false;
    }

    switch (m_activeTab) {
        case ab::Tab::AutoDeco:    buildDecoPage(page); break;
        case ab::Tab::AutoLayout:  buildLayoutPage(page); break;
        case ab::Tab::SongSync:    buildSongSyncPage(page); break;
        case ab::Tab::Tools:       buildToolsPage(page); break;
        case ab::Tab::LiquidGlass: buildLiquidGlassPage(page); break;
        case ab::Tab::Settings:    buildSettingsPage(page); break;
    }
}

void AutoBuildPopup::buildDecoPage(CCNode* page) {
    auto& opt = ab::BuildState::get().deco;
    auto accent = ab::getAccentColor(ab::getAccentTheme());
    auto secondary = ab::getAccentSecondary(ab::getAccentTheme());
    const float w = page->getContentSize().width;
    const float h = page->getContentSize().height;

    auto menu = CCMenu::create();
    menu->setPosition({ 0.0f, 0.0f });
    page->addChild(menu, 4);

    // Sub-tab switcher: [1. Gaya & Pola] vs [2. Custom Warna & 3D]
    float subW = (w - 28.0f) * 0.5f;
    auto sub0 = makePillButton(
        ab::tr("1. Gaya & Pola (12)", "1. Styles & Patterns (12)"),
        subW, 22.0f, m_decoSubPage == 0, accent,
        [this]() { m_decoSubPage = 0; rebuildUI(); }
    );
    sub0->setPosition({ 12.0f + subW * 0.5f, h - 18.0f });
    menu->addChild(sub0);

    auto sub1 = makePillButton(
        ab::tr("2. Custom Warna & Opsi", "2. Custom Colors & Opts"),
        subW, 22.0f, m_decoSubPage == 1, secondary,
        [this]() { m_decoSubPage = 1; rebuildUI(); }
    );
    sub1->setPosition({ 16.0f + subW * 1.5f, h - 18.0f });
    menu->addChild(sub1);

    if (m_decoSubPage == 0) {
        // 12 Deco Styles (4x3 grid)
        float sw = (w - 36.0f) / 4.0f;
        for (int i = 0; i < 12; ++i) {
            int col = i % 4;
            int row = i / 4;
            auto s = static_cast<ab::DecoStyle>(i);
            bool active = (opt.style == s);
            auto btn = makePillButton(ab::styleName(s), sw, 20.0f, active, accent, [this, s]() {
                ab::BuildState::get().deco.style = s;
                rebuildUI();
            });
            btn->setPosition({ 12.0f + sw * 0.5f + col * (sw + 4.0f), h - 44.0f - row * 23.0f });
            menu->addChild(btn);
        }

        // Interior Pattern (6 pills)
        auto patLbl = CCLabelBMFont::create(ab::tr("Pola Isi:", "Pattern:"), "chatFont.fnt");
        patLbl->setScale(0.52f);
        patLbl->setAnchorPoint({ 0.0f, 0.5f });
        patLbl->setPosition({ 12.0f, h - 116.0f });
        patLbl->setColor({ 180, 198, 224 });
        page->addChild(patLbl, 2);

        float pw = (w - 84.0f) / 6.0f;
        for (int i = 0; i < 6; ++i) {
            auto p = static_cast<ab::InteriorPattern>(i);
            bool active = (opt.pattern == p);
            auto btn = makePillButton(ab::patternName(p), pw, 19.0f, active, secondary, [this, p]() {
                ab::BuildState::get().deco.pattern = p;
                rebuildUI();
            });
            btn->setPosition({ 64.0f + pw * 0.5f + i * (pw + 3.0f), h - 116.0f });
            menu->addChild(btn);
        }

        // BG Variation (6 pills)
        auto bgLbl = CCLabelBMFont::create("BG Var:", "chatFont.fnt");
        bgLbl->setScale(0.52f);
        bgLbl->setAnchorPoint({ 0.0f, 0.5f });
        bgLbl->setPosition({ 12.0f, h - 140.0f });
        bgLbl->setColor({ 180, 198, 224 });
        page->addChild(bgLbl, 2);

        for (int i = 0; i < 6; ++i) {
            auto b = static_cast<ab::BgVariation>(i);
            bool active = (opt.bgStyle == b);
            auto btn = makePillButton(ab::bgStyleName(b), pw, 19.0f, active, accent, [this, b]() {
                ab::BuildState::get().deco.bgStyle = b;
                rebuildUI();
            });
            btn->setPosition({ 64.0f + pw * 0.5f + i * (pw + 3.0f), h - 140.0f });
            menu->addChild(btn);
        }
    } else {
        // Subpage 2: Toggles + Custom RGB + Channel Steppers
        struct ToggleDef {
            const char* idLbl;
            const char* enLbl;
            bool* ptr;
        };
        ToggleDef toggles[] = {
            { "3D Depth",      "3D Depth",       &opt.enable3D },
            { "Outline",       "Outlines",       &opt.outlines },
            { "Glow Trim",     "Glow Trim",      &opt.glowTrim },
            { "Detail Isi",    "Details",        &opt.details },
            { "Bayangan",      "Shadow",         &opt.shadow },
            { "Acak Variasi",  "Randomize",      &opt.randomizeVariation },
            { "Custom RGB",    "Custom RGB",     &opt.useCustomColor }
        };

        float tw = (w - 36.0f) / 4.0f;
        for (int i = 0; i < 7; ++i) {
            int col = i % 4;
            int row = i / 4;
            bool val = *toggles[i].ptr;
            auto* ptr = toggles[i].ptr;
            auto btn = makePillButton(
                ab::tr(toggles[i].idLbl, toggles[i].enLbl),
                tw, 20.0f, val, secondary,
                [this, ptr]() { *ptr = !(*ptr); rebuildUI(); }
            );
            btn->setPosition({ 12.0f + tw * 0.5f + col * (tw + 4.0f), h - 46.0f - row * 24.0f });
            menu->addChild(btn);
        }

        // Channel steppers
        float stepW = (w - 32.0f) / 3.0f;
        auto sBase = makeStepperRow("Base", opt.baseColor, 1, 1011, 1, stepW, [this](int v) {
            ab::BuildState::get().deco.baseColor = v;
            rebuildUI();
        });
        sBase->setPosition({ 12.0f + stepW * 0.5f, h - 98.0f });
        page->addChild(sBase, 4);

        auto sDet = makeStepperRow("Det", opt.detailColor, 1, 1011, 1, stepW, [this](int v) {
            ab::BuildState::get().deco.detailColor = v;
            rebuildUI();
        });
        sDet->setPosition({ 12.0f + stepW * 1.5f + 4.0f, h - 98.0f });
        page->addChild(sDet, 4);

        auto sGlow = makeStepperRow("Glow", opt.glowColor, 1, 1011, 1, stepW, [this](int v) {
            ab::BuildState::get().deco.glowColor = v;
            rebuildUI();
        });
        sGlow->setPosition({ 12.0f + stepW * 2.5f + 8.0f, h - 98.0f });
        page->addChild(sGlow, 4);

        // Custom RGB steppers
        auto sR = makeStepperRow("R", opt.customR, 0, 255, 15, stepW, [this](int v) {
            ab::BuildState::get().deco.customR = v;
            rebuildUI();
        });
        sR->setPosition({ 12.0f + stepW * 0.5f, h - 126.0f });
        page->addChild(sR, 4);

        auto sG = makeStepperRow("G", opt.customG, 0, 255, 15, stepW, [this](int v) {
            ab::BuildState::get().deco.customG = v;
            rebuildUI();
        });
        sG->setPosition({ 12.0f + stepW * 1.5f + 4.0f, h - 126.0f });
        page->addChild(sG, 4);

        auto sB = makeStepperRow("B", opt.customB, 0, 255, 15, stepW, [this](int v) {
            ab::BuildState::get().deco.customB = v;
            rebuildUI();
        });
        sB->setPosition({ 12.0f + stepW * 2.5f + 8.0f, h - 126.0f });
        page->addChild(sB, 4);

        float qw = (w - 36.0f) / 4.0f;
        auto s0 = makeStepperRow("Dens", opt.detailDensity, 1, 3, 1, qw, [this](int v) {
            ab::BuildState::get().deco.detailDensity = v;
            rebuildUI();
        });
        s0->setPosition({ 12.0f + qw * 0.5f + 0 * (qw + 4.0f), h - 154.0f });
        page->addChild(s0, 4);
        auto s1 = makeStepperRow("Z", opt.zOrder, -10, 50, 1, qw, [this](int v) {
            ab::BuildState::get().deco.zOrder = v;
            rebuildUI();
        });
        s1->setPosition({ 12.0f + qw * 0.5f + 1 * (qw + 4.0f), h - 154.0f });
        page->addChild(s1, 4);
        auto s2 = makeStepperRow("Line%", opt.outlinePct, 50, 200, 25, qw, [this](int v) {
            ab::BuildState::get().deco.outlinePct = v;
            rebuildUI();
        });
        s2->setPosition({ 12.0f + qw * 0.5f + 2 * (qw + 4.0f), h - 154.0f });
        page->addChild(s2, 4);
        auto s3 = makeStepperRow("Glow%", opt.glowPct, 50, 200, 25, qw, [this](int v) {
            ab::BuildState::get().deco.glowPct = v;
            rebuildUI();
        });
        s3->setPosition({ 12.0f + qw * 0.5f + 3 * (qw + 4.0f), h - 154.0f });
        page->addChild(s3, 4);
    }

    // Bottom Action Buttons (always visible on Auto Deco tab)
    float actW = (w - 28.0f) / 2.0f;
    auto btnDeco = makeActionButton(
        ab::tr("Deco Blok Terpilih", "Decorate Selection"),
        actW, 27.0f, accent,
        [this]() {
            auto& st = ab::BuildState::get();
            auto res = ab::engine::decorateSelection(m_editorUI, st.deco, st.seed);
            setStatus(res.message, !res.ok);
            rebuildUI();
        }
    );
    btnDeco->setPosition({ 12.0f + actW * 0.5f, 47.0f });
    menu->addChild(btnDeco);

    auto btnFill = makeActionButton(
        "Smart Fill Area",
        actW, 27.0f, secondary,
        [this]() {
            auto& st = ab::BuildState::get();
            auto res = ab::engine::smartFillSelection(m_editorUI, st.deco, st.seed);
            setStatus(res.message, !res.ok);
            rebuildUI();
        }
    );
    btnFill->setPosition({ 16.0f + actW * 1.5f, 47.0f });
    menu->addChild(btnFill);

    auto btnCombo = makeActionButton(
        ab::tr("Generate Layout (Sync) + Auto Deco", "Generate Synced Layout + Auto Deco"),
        w - 24.0f, 25.0f, { 52, 211, 153 },
        [this]() { buildFromSong(true); }
    );
    btnCombo->setPosition({ w * 0.5f, 18.0f });
    menu->addChild(btnCombo);
}

void AutoBuildPopup::buildLayoutPage(CCNode* page) {
    auto& opt = ab::BuildState::get().layout;
    auto accent = ab::getAccentColor(ab::getAccentTheme());
    auto secondary = ab::getAccentSecondary(ab::getAccentTheme());
    const float w = page->getContentSize().width;
    const float h = page->getContentSize().height;

    auto menu = CCMenu::create();
    menu->setPosition({ 0.0f, 0.0f });
    page->addChild(menu, 4);

    auto hdr = CCLabelBMFont::create(ab::tr("AUTO LAYOUT (SINKRON LAGU)", "AUTO LAYOUT (SONG SYNCED)"), "bigFont.fnt");
    hdr->setScale(0.30f);
    hdr->setAnchorPoint({ 0.0f, 0.5f });
    hdr->setPosition({ 12.0f, h - 15.0f });
    hdr->setColor(accent);
    page->addChild(hdr, 2);

    // Gamemode Grid (4x2)
    const ab::Gamemode modes[] = {
        ab::Gamemode::Cube, ab::Gamemode::Ship, ab::Gamemode::Ball, ab::Gamemode::Wave,
        ab::Gamemode::UFO,  ab::Gamemode::Robot, ab::Gamemode::Spider, ab::Gamemode::Mixed
    };
    float mw = (w - 36.0f) / 4.0f;
    for (int i = 0; i < 8; ++i) {
        int col = i % 4;
        int row = i / 4;
        auto m = modes[i];
        bool active = (opt.gamemode == m);
        auto btn = makePillButton(ab::gamemodeName(m), mw, 21.0f, active, accent, [this, m]() {
            ab::BuildState::get().layout.gamemode = m;
            rebuildUI();
        });
        btn->setPosition({ 12.0f + mw * 0.5f + col * (mw + 4.0f), h - 38.0f - row * 24.0f });
        menu->addChild(btn);
    }

    // Difficulty Pills (5)
    const ab::Difficulty diffs[] = {
        ab::Difficulty::Easy, ab::Difficulty::Normal, ab::Difficulty::Hard,
        ab::Difficulty::Insane, ab::Difficulty::Demon
    };
    float dw = (w - 40.0f) / 5.0f;
    for (int i = 0; i < 5; ++i) {
        auto d = diffs[i];
        bool active = (opt.difficulty == d);
        auto btn = makePillButton(ab::difficultyName(d), dw, 21.0f, active, secondary, [this, d]() {
            ab::BuildState::get().layout.difficulty = d;
            rebuildUI();
        });
        btn->setPosition({ 12.0f + dw * 0.5f + i * (dw + 4.0f), h - 92.0f });
        menu->addChild(btn);
    }

    // Speed Pills + Length stepper
    const ab::SpeedMode speeds[] = {
        ab::SpeedMode::Slow, ab::SpeedMode::Normal, ab::SpeedMode::Fast,
        ab::SpeedMode::Faster, ab::SpeedMode::Fastest
    };
    float sw = (w - 134.0f) / 5.0f;
    for (int i = 0; i < 5; ++i) {
        auto sp = speeds[i];
        bool active = (opt.speed == sp);
        auto btn = makePillButton(ab::speedName(sp), sw, 21.0f, active, accent, [this, sp]() {
            ab::BuildState::get().layout.speed = sp;
            rebuildUI();
        });
        btn->setPosition({ 12.0f + sw * 0.5f + i * (sw + 3.0f), h - 120.0f });
        menu->addChild(btn);
    }

    auto lenStep = makeStepperRow(ab::tr("Panjang", "Length"), opt.lengthBlocks, 20, 300, 10, 102.0f, [this](int v) {
        ab::BuildState::get().layout.lengthBlocks = v;
        rebuildUI();
    });
    lenStep->setPosition({ w - 63.0f, h - 120.0f });
    page->addChild(lenStep, 4);

    // Toggles (2x2)
    struct ToggleDef {
        const char* idLbl;
        const char* enLbl;
        bool* ptr;
    };
    ToggleDef toggles[] = {
        { "Tambah Portal",  "Add Portals",   &opt.addPortals },
        { "Orb & Pad",      "Orbs & Pads",   &opt.addOrbsPads },
        { "Sinkron Beat",   "Sync to Beat",  &opt.syncToBeat },
        { "Mulai di Kamera","Start at Cam",  &opt.startAtCamera },
        { "Penanda Beat",   "Beat Markers",  &opt.beatMarkers }
    };
    float tw = (w - 32.0f) / 3.0f;
    for (int i = 0; i < 5; ++i) {
        int col = i % 3;
        int row = i / 3;
        bool val = *toggles[i].ptr;
        auto* p = toggles[i].ptr;
        auto btn = makePillButton(
            ab::tr(toggles[i].idLbl, toggles[i].enLbl),
            tw, 21.0f, val, secondary,
            [this, p]() { *p = !(*p); rebuildUI(); }
        );
        btn->setPosition({ 12.0f + tw * 0.5f + col * (tw + 4.0f), h - 148.0f - row * 24.0f });
        menu->addChild(btn);
    }

    // Generate button
    auto btnGen = makeActionButton(
        ab::tr("Generate Auto Layout (Bekerja & Sync)", "Generate Synced Auto Layout"),
        w - 24.0f, 30.0f, accent,
        [this]() { buildFromSong(false); }
    );
    btnGen->setPosition({ w * 0.5f, 22.0f });
    menu->addChild(btnGen);
}

void AutoBuildPopup::buildSongSyncPage(CCNode* page) {
    auto& st = ab::BuildState::get();
    auto accent = ab::getAccentColor(ab::getAccentTheme());
    auto secondary = ab::getAccentSecondary(ab::getAccentTheme());
    const float w = page->getContentSize().width;
    const float h = page->getContentSize().height;

    auto menu = CCMenu::create();
    menu->setPosition({ 0.0f, 0.0f });
    page->addChild(menu, 4);

    auto hdr = CCLabelBMFont::create(ab::tr("SINKRON LAGU & UPLOAD AUDIO", "SONG SYNC & AUDIO UPLOAD"), "bigFont.fnt");
    hdr->setScale(0.30f);
    hdr->setAnchorPoint({ 0.0f, 0.5f });
    hdr->setPosition({ 12.0f, h - 15.0f });
    hdr->setColor(accent);
    page->addChild(hdr, 2);

    // Info Card showing currently analyzed song
    auto infoCard = makeGlassCard(w - 24.0f, 58.0f, { 20, 28, 44 }, 215, st.song.loaded);
    infoCard->setPosition({ w * 0.5f, h - 54.0f });
    page->addChild(infoCard, 2);

    std::string line1 = st.song.loaded
        ? fmt::format("{}: {} ({:.1f}s)", ab::tr("Lagu", "Song"), st.song.songName, st.song.durationSec)
        : ab::tr("Belum ada lagu dianalisis (pakai BPM manual atau klik tombol di bawah).",
                 "No song analyzed yet (using manual BPM or click below).");
    std::string line2 = st.song.loaded
        ? fmt::format("BPM: {:.0f}  •  Beats: {}  •  Onsets: {}",
                      st.song.bpm, st.song.beatTimes.size(), st.song.onsetTimes.size())
        : fmt::format("Manual BPM: {}  •  Offset: {} ms", st.layout.manualBpm, st.layout.songOffsetMs);

    auto lbl1 = CCLabelBMFont::create(line1.c_str(), "chatFont.fnt");
    lbl1->setScale(0.56f);
    lbl1->setPosition({ w * 0.5f, h - 44.0f });
    lbl1->setColor({ 235, 244, 255 });
    lbl1->limitLabelWidth(w - 40.0f, 0.56f, 0.34f);
    page->addChild(lbl1, 3);

    auto lbl2 = CCLabelBMFont::create(line2.c_str(), "chatFont.fnt");
    lbl2->setScale(0.54f);
    lbl2->setPosition({ w * 0.5f, h - 64.0f });
    lbl2->setColor(accent);
    lbl2->limitLabelWidth(w - 40.0f, 0.54f, 0.34f);
    page->addChild(lbl2, 3);

    // Sync Level Song + Upload Song buttons
    float bw = (w - 28.0f) * 0.5f;
    auto btnLevelSong = makeActionButton(
        ab::tr("Analisis Lagu Level", "Analyze Level Song"),
        bw, 26.0f, secondary,
        [this]() {
            analyzeCurrentLevelSong();
            rebuildUI();
        }
    );
    btnLevelSong->setPosition({ 12.0f + bw * 0.5f, h - 104.0f });
    menu->addChild(btnLevelSong);

    auto btnUpload = makeActionButton(
        ab::tr("Upload Lagu (MP3/WAV/OGG)", "Upload Song (MP3/WAV/OGG)"),
        bw, 26.0f, accent,
        [this]() {
            pickAndAnalyzeSongFile();
        }
    );
    btnUpload->setPosition({ 16.0f + bw * 1.5f, h - 104.0f });
    menu->addChild(btnUpload);

    // Subdivision & Audio source toggles
    auto btnSub1 = makePillButton(
        ab::tr("1/1 Beat", "1/1 Beat"),
        bw, 21.0f, st.layout.beatSubdivision == 1, accent,
        [this]() { ab::BuildState::get().layout.beatSubdivision = 1; rebuildUI(); }
    );
    btnSub1->setPosition({ 12.0f + bw * 0.5f, h - 136.0f });
    menu->addChild(btnSub1);

    auto btnSub2 = makePillButton(
        ab::tr("1/2 Beat (Cepat)", "1/2 Beat (Dense)"),
        bw, 21.0f, st.layout.beatSubdivision == 2, secondary,
        [this]() { ab::BuildState::get().layout.beatSubdivision = 2; rebuildUI(); }
    );
    btnSub2->setPosition({ 16.0f + bw * 1.5f, h - 136.0f });
    menu->addChild(btnSub2);

    // Manual BPM & Offset steppers
    auto sBpm = makeStepperRow("BPM", st.layout.manualBpm, 60, 220, 4, bw, [this](int v) {
        ab::BuildState::get().layout.manualBpm = v;
        rebuildUI();
    });
    sBpm->setPosition({ 12.0f + bw * 0.5f, h - 166.0f });
    page->addChild(sBpm, 4);

    auto sOff = makeStepperRow("Offset ms", st.layout.songOffsetMs, -2000, 2000, 50, bw, [this](int v) {
        ab::BuildState::get().layout.songOffsetMs = v;
        rebuildUI();
    });
    sOff->setPosition({ 16.0f + bw * 1.5f, h - 166.0f });
    page->addChild(sOff, 4);

    // Direct Generate from Song button
    auto btnMake = makeActionButton(
        ab::tr("Buat Layout Langsung Dari Lagu Ini!", "Build Synced Layout From This Song!"),
        w - 24.0f, 28.0f, { 52, 211, 153 },
        [this]() { buildFromSong(false); }
    );
    btnMake->setPosition({ w * 0.5f, 22.0f });
    menu->addChild(btnMake);
}

void AutoBuildPopup::buildToolsPage(CCNode* page) {
    auto accent = ab::getAccentColor(ab::getAccentTheme());
    auto secondary = ab::getAccentSecondary(ab::getAccentTheme());
    const float w = page->getContentSize().width;
    const float h = page->getContentSize().height;

    auto menu = CCMenu::create();
    menu->setPosition({ 0.0f, 0.0f });
    page->addChild(menu, 4);

    auto hdr = CCLabelBMFont::create(ab::tr("ALAT CEPAT", "QUICK TOOLS"), "bigFont.fnt");
    hdr->setScale(0.30f);
    hdr->setAnchorPoint({ 0.0f, 0.5f });
    hdr->setPosition({ 12.0f, h - 15.0f });
    hdr->setColor(accent);
    page->addChild(hdr, 2);

    auto seedCard = makeGlassCard(w - 24.0f, 40.0f, { 20, 28, 44 }, 215);
    seedCard->setPosition({ w * 0.5f, h - 46.0f });
    page->addChild(seedCard, 2);

    auto seedLbl = CCLabelBMFont::create(
        fmt::format("{} : {}", ab::tr("Seed Generator", "Generator Seed"), ab::BuildState::get().seed).c_str(),
        "bigFont.fnt"
    );
    seedLbl->setScale(0.32f);
    seedLbl->setAnchorPoint({ 0.0f, 0.5f });
    seedLbl->setPosition({ 24.0f, h - 46.0f });
    seedLbl->setColor({ 235, 244, 255 });
    page->addChild(seedLbl, 3);

    auto btnReroll = makeActionButton(
        ab::tr("Acak Seed", "Reroll"),
        88.0f, 24.0f, secondary,
        [this]() {
            std::random_device rd;
            ab::BuildState::get().seed = (rd() % 900000) + 1000;
            setStatus(ab::tr("Seed baru dipilih!", "New seed generated!"));
            rebuildUI();
        }
    );
    btnReroll->setPosition({ w - 66.0f, h - 46.0f });
    menu->addChild(btnReroll);

    auto btnGrad = makeActionButton(
        "One-Click Gradient (Glow Strip)",
        w - 24.0f, 26.0f, accent,
        [this]() {
            auto res = ab::engine::createOneClickGradient(m_editorUI, ab::BuildState::get().deco);
            setStatus(res.message, !res.ok);
        }
    );
    btnGrad->setPosition({ w * 0.5f, h - 88.0f });
    menu->addChild(btnGrad);

    float hw = (w - 28.0f) * 0.5f;
    auto btnStripDeco = makeActionButton(
        ab::tr("Hapus Deco Saja", "Remove Deco Only"),
        hw, 26.0f, { 245, 158, 11 },
        [this]() {
            auto res = ab::engine::removeAutoDeco(m_editorUI);
            setStatus(res.message, !res.ok);
        }
    );
    btnStripDeco->setPosition({ 12.0f + hw * 0.5f, h - 122.0f });
    menu->addChild(btnStripDeco);

    auto btnStripLayout = makeActionButton(
        ab::tr("Hapus Layout Saja", "Remove Layout Only"),
        hw, 26.0f, { 251, 146, 60 },
        [this]() {
            auto res = ab::engine::removeAutoLayout(m_editorUI);
            setStatus(res.message, !res.ok);
        }
    );
    btnStripLayout->setPosition({ 16.0f + hw * 1.5f, h - 122.0f });
    menu->addChild(btnStripLayout);

    auto btnUndo = makeActionButton(
        ab::tr("Undo Build Terakhir", "Undo Last Build Batch"),
        w - 24.0f, 26.0f, { 244, 63, 94 },
        [this]() {
            auto res = ab::engine::undoLastBatch(m_editorUI);
            setStatus(res.message, !res.ok);
        }
    );
    btnUndo->setPosition({ w * 0.5f, h - 156.0f });
    menu->addChild(btnUndo);
}

void AutoBuildPopup::buildLiquidGlassPage(CCNode* page) {
    auto accent = ab::getAccentColor(ab::getAccentTheme());
    auto secondary = ab::getAccentSecondary(ab::getAccentTheme());
    const float w = page->getContentSize().width;
    const float h = page->getContentSize().height;

    auto menu = CCMenu::create();
    menu->setPosition({ 0.0f, 0.0f });
    page->addChild(menu, 4);

    auto hdr = CCLabelBMFont::create("LIQUID GLASS UI ENGINE", "bigFont.fnt");
    hdr->setScale(0.30f);
    hdr->setAnchorPoint({ 0.0f, 0.5f });
    hdr->setPosition({ 12.0f, h - 15.0f });
    hdr->setColor(accent);
    page->addChild(hdr, 2);

    // Hardware status card
    auto statCard = makeGlassCard(w - 24.0f, 40.0f, { 20, 28, 44 }, 215, true);
    statCard->setPosition({ w * 0.5f, h - 46.0f });
    page->addChild(statCard, 2);

    std::string hwText = fmt::format(
        "{}: {}  |  GPU: {}",
        ab::tr("Mode Aktif", "Active Mode"),
        ab::glass::activeModeLabel(),
        ab::glass::isShaderSupported() ? "Shader OK" : "Fallback Mode"
    );
    auto hwLbl = CCLabelBMFont::create(hwText.c_str(), "chatFont.fnt");
    hwLbl->setScale(0.55f);
    hwLbl->setPosition(statCard->getPosition());
    hwLbl->setColor({ 226, 236, 250 });
    hwLbl->limitLabelWidth(w - 40.0f, 0.55f, 0.34f);
    page->addChild(hwLbl, 3);

    // Mode selector: Auto / Shader / Compatible
    const char* modes[] = { "Auto", "Shader", "Compatible" };
    auto curMode = Mod::get()->getSettingValue<std::string>("glass-mode");
    float mw = (w - 32.0f) / 3.0f;
    for (int i = 0; i < 3; ++i) {
        std::string m = modes[i];
        bool active = (curMode == m);
        auto btn = makePillButton(m, mw, 23.0f, active, accent, [this, m]() {
            Mod::get()->setSettingValue<std::string>("glass-mode", m);
            ab::glass::applyToEditorUI(m_editorUI);
            rebuildUI();
        });
        btn->setPosition({ 12.0f + mw * 0.5f + i * (mw + 4.0f), h - 86.0f });
        menu->addChild(btn);
    }

    // Toggles: Editor Buttons + Animated Glint
    bool edBtns = ab::isGlassEditorButtonsEnabled();
    bool glint = ab::isGlassGlintEnabled();
    float hw = (w - 28.0f) * 0.5f;

    auto btnEd = makePillButton(
        ab::tr("Tombol Editor Glass", "Glass Editor Buttons"),
        hw, 23.0f, edBtns, secondary,
        [this, edBtns]() {
            Mod::get()->setSettingValue<bool>("glass-editor-buttons", !edBtns);
            ab::glass::applyToEditorUI(m_editorUI);
            rebuildUI();
        }
    );
    btnEd->setPosition({ 12.0f + hw * 0.5f, h - 118.0f });
    menu->addChild(btnEd);

    auto btnGlint = makePillButton(
        ab::tr("Kilau / Glint Aktif", "Animated Glint"),
        hw, 23.0f, glint, accent,
        [this, glint]() {
            Mod::get()->setSettingValue<bool>("glass-glint", !glint);
            rebuildUI();
        }
    );
    btnGlint->setPosition({ 16.0f + hw * 1.5f, h - 118.0f });
    menu->addChild(btnGlint);

    // Opacity stepper
    int curOp = static_cast<int>(ab::getPanelOpacity());
    auto sOp = makeStepperRow(ab::tr("Opasitas Kaca", "Glass Opacity"), curOp, 110, 255, 15, w - 24.0f, [this](int v) {
        Mod::get()->setSettingValue<int64_t>("glass-opacity", v);
        rebuildUI();
    });
    sOp->setPosition({ w * 0.5f, h - 150.0f });
    page->addChild(sOp, 4);

    auto btnApply = makeActionButton(
        ab::tr("Terapkan Liquid Glass ke Tombol Editor", "Apply Liquid Glass to Editor Buttons"),
        w - 24.0f, 26.0f, accent,
        [this]() {
            ab::glass::applyToEditorUI(m_editorUI);
            setStatus(ab::tr("Liquid Glass diterapkan ke tombol editor!", "Liquid Glass applied to editor buttons!"));
            rebuildUI();
        }
    );
    btnApply->setPosition({ w * 0.5f, 22.0f });
    menu->addChild(btnApply);
}

void AutoBuildPopup::buildSettingsPage(CCNode* page) {
    auto accent = ab::getAccentColor(ab::getAccentTheme());
    const float w = page->getContentSize().width;
    const float h = page->getContentSize().height;

    auto menu = CCMenu::create();
    menu->setPosition({ 0.0f, 0.0f });
    page->addChild(menu, 4);

    auto hdr = CCLabelBMFont::create(ab::tr("PENGATURAN & TEMA", "SETTINGS & THEME"), "bigFont.fnt");
    hdr->setScale(0.30f);
    hdr->setAnchorPoint({ 0.0f, 0.5f });
    hdr->setPosition({ 12.0f, h - 15.0f });
    hdr->setColor(accent);
    page->addChild(hdr, 2);

    const char* themes[] = { "Cyan", "Violet", "Emerald", "Sunset", "Crimson", "Gold" };
    auto curTheme = Mod::get()->getSettingValue<std::string>("accent-theme");
    float tw = (w - 32.0f) / 3.0f;
    for (int i = 0; i < 6; ++i) {
        int col = i % 3;
        int row = i / 3;
        std::string tName = themes[i];
        bool active = (curTheme == tName);
        auto colRgb = ab::getAccentColor(static_cast<ab::AccentTheme>(i));
        auto btn = makePillButton(tName, tw, 22.0f, active, colRgb, [this, tName]() {
            Mod::get()->setSettingValue<std::string>("accent-theme", tName);
            rebuildUI();
        });
        btn->setPosition({ 12.0f + tw * 0.5f + col * (tw + 4.0f), h - 44.0f - row * 26.0f });
        menu->addChild(btn);
    }

    bool isId = ab::isIndonesian();
    float lw = (w - 28.0f) / 2.0f;
    auto btnId = makePillButton("Bahasa Indonesia", lw, 24.0f, isId, accent, [this]() {
        Mod::get()->setSettingValue<std::string>("language", "Bahasa Indonesia");
        rebuildUI();
    });
    btnId->setPosition({ 12.0f + lw * 0.5f, h - 104.0f });
    menu->addChild(btnId);

    auto btnEn = makePillButton("English", lw, 24.0f, !isId, accent, [this]() {
        Mod::get()->setSettingValue<std::string>("language", "English");
        rebuildUI();
    });
    btnEn->setPosition({ 16.0f + lw * 1.5f, h - 104.0f });
    menu->addChild(btnEn);

    auto infoCard = makeGlassCard(w - 24.0f, 66.0f, { 20, 28, 44 }, 200);
    infoCard->setPosition({ w * 0.5f, 42.0f });
    page->addChild(infoCard, 2);

    auto info = CCLabelBMFont::create(
        ab::tr(
            "1. Auto Deco: Pilih blok di editor -> pilih dari 12 gaya + 3D + Custom RGB.\n"
            "2. Song Sync: Analisis lagu level atau upload MP3/WAV/OGG sendiri.\n"
            "3. Liquid Glass: Otomatis pakai Shader atau Fallback aman di semua device.",
            "1. Auto Deco: Select blocks -> pick from 12 styles + 3D + Custom RGB.\n"
            "2. Song Sync: Analyze level song or upload your own MP3/WAV/OGG.\n"
            "3. Liquid Glass: Auto-selects GLSL Shader or safe fallback on any device."
        ),
        "chatFont.fnt"
    );
    info->setScale(0.52f);
    info->setColor({ 203, 213, 225 });
    info->setPosition({ w * 0.5f, 42.0f });
    page->addChild(info, 3);
}

void AutoBuildPopup::buildFromSong(bool withDeco) {
    auto& st = ab::BuildState::get();
    if (st.layout.useSongAudio && !st.song.loaded) analyzeCurrentLevelSong();
    auto res = withDeco
        ? ab::engine::generateDecoratedSection(m_editorUI, st.layout, st.deco, st.song, st.seed)
        : ab::engine::generateLayout(m_editorUI, st.layout, st.song, st.seed);
    if (res.ok && !st.song.loaded) {
        res.message += ab::tr(" (lagu tidak terbaca, pakai BPM manual)", " (song unreadable, used manual BPM)");
    }
    setStatus(res.message, !res.ok);
    rebuildUI();
}

void AutoBuildPopup::analyzeCurrentLevelSong() {
    if (!m_editorUI || !m_editorUI->m_editorLayer) {
        setStatus(ab::tr("Editor tidak tersedia.", "Editor unavailable."), true);
        return;
    }

    std::string songName;
    float offsetSec = 0.0f;
    std::string path = ab::audio::resolveLevelSongPath(m_editorUI->m_editorLayer, songName, offsetSec);
    if (path.empty()) {
        setStatus(ab::tr("File lagu level belum terunduh. Gunakan Upload Lagu atau BPM manual.",
                         "Level song file not downloaded. Use Upload Song or manual BPM."), true);
        return;
    }

    ab::SongAnalysis analysis;
    std::string err;
    if (ab::audio::analyzeAudioFile(path, false, offsetSec, analysis, err)) {
        analysis.songName = songName;
        Mod::get()->setSavedValue<std::string>("sync-song", "");
        ab::BuildState::get().song = analysis;
        ab::BuildState::get().layout.manualBpm = static_cast<int>(std::lround(analysis.bpm));
        setStatus(fmt::format(
            "{}: {} ({:.0f} BPM, {} beats)",
            ab::tr("Lagu tersinkron", "Song synced"),
            analysis.songName,
            analysis.bpm,
            analysis.beatTimes.size()
        ));
    } else {
        setStatus(err, true);
    }
}

void AutoBuildPopup::pickAndAnalyzeSongFile() {
    file::FilePickOptions opts;
    opts.filters.push_back({
        "Audio Files",
        { "*.mp3", "*.wav", "*.ogg", "*.flac" }
    });

    Ref<AutoBuildPopup> selfRef = this;
    async::spawn(
        file::pick(file::PickMode::OpenFile, opts),
        [selfRef](file::PickResult res) {
            if (!selfRef || !selfRef->getParent()) return;
            if (!res) {
                selfRef->setStatus(ab::tr("Gagal membuka pemilih file.", "Failed to open file picker."), true);
                return;
            }
            auto optPath = res.unwrap();
            if (!optPath) {
                selfRef->setStatus(ab::tr("Upload lagu dibatalkan.", "Song upload cancelled."));
                return;
            }

            std::string path = optPath->string();
            ab::SongAnalysis analysis;
            std::string err;
            float offsetSec = static_cast<float>(ab::BuildState::get().layout.songOffsetMs) / 1000.0f;
            // Keep a private copy: Android picker paths can be temporary.
            auto part = optPath->filename(); std::string name = part ? part->string() : "song";
            auto copy = Mod::get()->getSaveDir() / "sync-song";
            if (auto ext = optPath->extension()) { copy += '.'; copy += asp::fs::PathView(*ext); }
            std::error_code ec;
            std::string from = optPath->string(), to = copy.string(); std::filesystem::copy_file(std::u8string(from.begin(), from.end()), std::u8string(to.begin(), to.end()), std::filesystem::copy_options::overwrite_existing, ec);
            if (!ec) path = copy.string();
            // Level song offset also applies to the Jukebox replacement.
            if (selfRef->m_editorUI->m_editorLayer->m_levelSettings) {
                offsetSec = selfRef->m_editorUI->m_editorLayer->m_levelSettings->m_songOffset;
            }
            if (ab::audio::analyzeAudioFile(path, true, offsetSec, analysis, err)) {
                analysis.songName = name;
                Mod::get()->setSavedValue<std::string>("sync-song", path);
                Mod::get()->setSavedValue<std::string>("sync-name", name);
                ab::BuildState::get().song = analysis;
                ab::BuildState::get().layout.useSongAudio = true;
                ab::BuildState::get().layout.manualBpm = static_cast<int>(std::lround(analysis.bpm));
                selfRef->setStatus(fmt::format(
                    "{}: {} ({:.0f} BPM, {} onsets)",
                    ab::tr("Lagu diupload", "Song uploaded"),
                    analysis.songName,
                    analysis.bpm,
                    analysis.onsetTimes.size()
                ));
                selfRef->rebuildUI();
            } else {
                selfRef->setStatus(err, true);
            }
        }
    );
}

void AutoBuildPopup::setStatus(const std::string& msg, bool isError) {
    ab::BuildState::get().lastStatus = msg;
    if (m_statusLabel) {
        m_statusLabel->setString(msg.c_str());
        m_statusLabel->setColor(isError ? ccColor3B{ 251, 146, 60 } : ccColor3B{ 220, 232, 248 });
        m_statusLabel->limitLabelWidth(300.0f, 0.52f, 0.3f);
    }
}

void AutoBuildPopup::switchTab(ab::Tab tab) {
    m_activeTab = tab;
    m_animatePage = true;
    rebuildUI();
}

CCNode* AutoBuildPopup::makeGlassCard(float w, float h, ccColor3B tint, GLubyte opacity, bool active) {
    return ab::glass::createGlassSurface(
        w,
        h,
        tint,
        ab::getAccentColor(ab::getAccentTheme()),
        opacity,
        active,
        ab::isGlassGlintEnabled(),
        6.0f
    );
}

CCMenuItemSpriteExtra* AutoBuildPopup::makePillButton(
    const std::string& text,
    float w,
    float h,
    bool active,
    ccColor3B accent,
    std::function<void()> callback
) {
    auto* container = CCNode::create();
    container->setContentSize({ w, h });

    auto* bg = ab::glass::createGlassSurface(
        w,
        h,
        active ? accent : ccColor3B{ 24, 34, 52 },
        accent,
        active ? static_cast<GLubyte>(230) : static_cast<GLubyte>(200),
        active,
        ab::isGlassGlintEnabled(),
        6.0f
    );
    bg->setPosition({ w * 0.5f, h * 0.5f });
    container->addChild(bg, 0);

    auto* lbl = CCLabelBMFont::create(text.c_str(), "chatFont.fnt");
    lbl->setScale(0.58f);
    lbl->setColor(active ? ccColor3B{ 10, 14, 24 } : ccColor3B{ 225, 235, 250 });
    lbl->setPosition({ w * 0.5f, h * 0.5f });
    lbl->limitLabelWidth(w - 10.0f, 0.58f, 0.34f);
    container->addChild(lbl, 2);

    return createFnButton(container, std::move(callback));
}

CCMenuItemSpriteExtra* AutoBuildPopup::makeActionButton(
    const std::string& text,
    float w,
    float h,
    ccColor3B bgColor,
    std::function<void()> callback
) {
    auto* container = CCNode::create();
    container->setContentSize({ w, h });

    auto* bg = ab::glass::createGlassSurface(
        w,
        h,
        bgColor,
        ab::getAccentColor(ab::getAccentTheme()),
        235,
        true,
        ab::isGlassGlintEnabled(),
        7.0f
    );
    bg->setPosition({ w * 0.5f, h * 0.5f });
    container->addChild(bg, 0);

    auto* lbl = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
    lbl->setScale(0.29f);
    lbl->setColor({ 12, 16, 26 });
    lbl->setPosition({ w * 0.5f, h * 0.5f });
    lbl->limitLabelWidth(w - 14.0f, 0.29f, 0.17f);
    container->addChild(lbl, 2);

    return createFnButton(container, std::move(callback));
}

CCNode* AutoBuildPopup::makeStepperRow(
    const std::string& label,
    int value,
    int minVal,
    int maxVal,
    int step,
    float w,
    std::function<void(int)> onChange
) {
    auto* node = CCNode::create();
    node->setContentSize({ w, 24.0f });

    auto* bg = makeGlassCard(w, 22.0f, { 20, 29, 46 }, 210);
    bg->setPosition({ w * 0.5f, 12.0f });
    node->addChild(bg, 0);

    auto* lbl = CCLabelBMFont::create(fmt::format("{}: {}", label, value).c_str(), "chatFont.fnt");
    lbl->setScale(0.52f);
    lbl->setColor({ 226, 236, 250 });
    lbl->setPosition({ w * 0.5f, 12.0f });
    lbl->limitLabelWidth(w - 38.0f, 0.52f, 0.30f);
    node->addChild(lbl, 2);

    auto* menu = CCMenu::create();
    menu->setPosition({ 0.0f, 0.0f });
    node->addChild(menu, 3);

    auto makeStepBtn = [&](const char* sym, float x, int delta) {
        auto* c = CCNode::create();
        c->setContentSize({ 18.0f, 20.0f });
        auto* sb = makeGlassCard(16.0f, 18.0f, { 36, 50, 74 }, 220);
        sb->setPosition({ 9.0f, 10.0f });
        c->addChild(sb, 0);
        auto* sl = CCLabelBMFont::create(sym, "bigFont.fnt");
        sl->setScale(0.28f);
        sl->setPosition({ 9.0f, 10.0f });
        c->addChild(sl, 2);

        auto* btn = createFnButton(c, [value, delta, minVal, maxVal, onChange]() {
            int next = std::clamp(value + delta, minVal, maxVal);
            if (next != value) onChange(next);
        });
        btn->setPosition({ x, 12.0f });
        menu->addChild(btn);
    };

    makeStepBtn("-", 10.0f, -step);
    makeStepBtn("+", w - 10.0f, step);

    return node;
}
