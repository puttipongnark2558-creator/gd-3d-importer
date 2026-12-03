#include <Geode/Geode.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>
#include "ImporterPopup.hpp"

using namespace geode::prelude;

// Adds a "3D Import" button to the editor's pause menu.
class $modify(ImporterPauseLayer, EditorPauseLayer) {
    bool init(LevelEditorLayer* editor) {
        if (!EditorPauseLayer::init(editor)) return false;

        auto win = CCDirector::get()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});

        auto spr = ButtonSprite::create("3D Import");
        spr->setScale(0.7f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(ImporterPauseLayer::onOpenImporter));
        btn->setPosition({win.width - 62.f, 26.f});
        menu->addChild(btn);

        this->addChild(menu);
        return true;
    }

    void onOpenImporter(CCObject*) {
        if (auto popup = ImporterPopup::create(m_editorLayer)) popup->show();
    }
};
