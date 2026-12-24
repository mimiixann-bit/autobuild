#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <random>
#include <set>
#include <cmath>

using namespace geode::prelude;

class $modify(BuilderUI, EditorUI) {
    struct Fields {
        bool running = false;
        int nextCol = 0;
        int lastSegment = -1;
        int lastDeco = 0;
        std::mt19937 rng{std::random_device{}()};
        CCLabelBMFont* label = nullptr;
    };

    int roll(int a, int b) {
        return std::uniform_int_distribution<int>(a, b)(m_fields->rng);
    }

    // kolom & baris dalam satuan grid 30
    GameObject* place(int id, int col, int row, float dx = 0.f) {
        return m_editorLayer->createObject(id, ccp(col * 30.f + 15.f + dx, row * 30.f + 15.f), false);
    }

    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;
        auto win = CCDirector::get()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        menu->setID("builder-menu"_spr);

        auto layoutSpr = ButtonSprite::create("Layout: OFF");
        layoutSpr->setScale(.5f);
        auto layoutBtn = CCMenuItemSpriteExtra::create(layoutSpr, this, menu_selector(BuilderUI::onLayout));
        layoutBtn->setPosition({win.width / 2 - 55.f, win.height - 50.f});

        auto decoSpr = ButtonSprite::create("Auto Deco");
        decoSpr->setScale(.5f);
        auto decoBtn = CCMenuItemSpriteExtra::create(decoSpr, this, menu_selector(BuilderUI::onDeco));
        decoBtn->setPosition({win.width / 2 + 55.f, win.height - 50.f});

        menu->addChild(layoutBtn);
        menu->addChild(decoBtn);
        this->addChild(menu, 100);

        auto label = CCLabelBMFont::create("", "bigFont.fnt");
        label->setScale(.35f);
        label->setPosition({win.width / 2, win.height - 70.f});
        this->addChild(label, 100);
        m_fields->label = label;
        return true;
    }

    void stopLayout() {
        m_fields->running = false;
        this->unschedule(schedule_selector(BuilderUI::layoutStep));
        m_fields->label->setString("");
    }

    void onLayout(CCObject* sender) {
        auto spr = static_cast<ButtonSprite*>(static_cast<CCMenuItemSpriteExtra*>(sender)->getNormalImage());
        if (m_fields->running) {
            stopLayout();
            spr->setString("Layout: OFF");
            return;
        }
        float maxX = 0.f;
        for (auto obj : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            maxX = std::max(maxX, obj->getPositionX());
        }
        m_fields->nextCol = static_cast<int>(maxX / 30.f) + 8;
        m_fields->running = true;
        spr->setString("Layout: ON");
        this->schedule(schedule_selector(BuilderUI::layoutStep), 0.4f);
    }

    void layoutStep(float) {
        // jeda saat playtest
        if (m_editorLayer->m_playbackMode != PlaybackMode::Not) return;
        auto limit = Mod::get()->getSettingValue<int64_t>("max-objects");
        if (limit > 0 && m_editorLayer->m_objects->count() >= limit) {
            m_fields->label->setString("Batas objek tercapai");
            return;
        }

        int seg = roll(0, 2);
        if (seg == m_fields->lastSegment) seg = (seg + 1) % 3;
        m_fields->lastSegment = seg;

        int col = m_fields->nextCol;
        bool deco = Mod::get()->getSettingValue<bool>("deco-layout");
        auto block = [&](int c, int r) {
            place(1, c, r);
        };

        if (seg == 0) { // 1-3 spike
            int n = roll(1, 3);
            for (int i = 0; i < n; i++) place(8, col + i, 0);
            col += n;
        } else if (seg == 1) { // platform
            int len = roll(3, 6);
            for (int i = 0; i < len; i++) {
                block(col + i, 0);
                if (deco) decorate(col + i, 1);
            }
            col += len;
        } else { // tangga dua tingkat
            for (int i = 0; i < 3; i++) block(col + i, 0);
            for (int i = 3; i < 6; i++) {
                block(col + i, 0);
                block(col + i, 1);
                if (deco) decorate(col + i, 2);
            }
            col += 6;
        }
        m_fields->nextCol = col + roll(5, 8); // ruang napas
        m_fields->label->setString("Auto Layout berjalan...");
    }

    // hiasan di atas blok: ada ruang kosong, tidak berulang, posisi sedikit acak
    void decorate(int col, int row) {
        if (roll(1, 100) > Mod::get()->getSettingValue<int64_t>("density")) return;
        auto style = Mod::get()->getSettingValue<std::string>("style");
        std::vector<int> ids = {15, 16, 17};                       // batang
        if (style == "hell") ids = {18, 19, 20, 21};               // duri hias
        if (style == "modern") ids = {50, 51, 52};                 // lingkaran pulse

        int i = roll(0, static_cast<int>(ids.size()) - 1);
        if (ids[i] == m_fields->lastDeco) i = (i + 1) % ids.size();
        m_fields->lastDeco = ids[i];
        place(ids[i], col, row, static_cast<float>(roll(-4, 4)));
    }

    void onDeco(CCObject*) {
        auto selected = this->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            Notification::create("Pilih blok dulu", NotificationIcon::Warning)->show();
            return;
        }
        auto cell = [](GameObject* o) {
            return std::pair<int, int>(
                static_cast<int>(std::floor(o->getPositionX() / 30.f)),
                static_cast<int>(std::floor(o->getPositionY() / 30.f)));
        };
        std::set<std::pair<int, int>> used;
        for (auto o : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) used.insert(cell(o));

        std::vector<std::pair<int, int>> tops;
        for (auto o : CCArrayExt<GameObject*>(selected)) {
            if (o->m_objectID < 1 || o->m_objectID > 7) continue;
            auto [c, r] = cell(o);
            if (!used.count({c, r + 1})) tops.push_back({c, r + 1});
        }
        for (auto [c, r] : tops) decorate(c, r);
        Notification::create("Deco selesai", NotificationIcon::Success)->show();
    }
};
