#include "ui/PaintLayer.hpp"
#include <Geode/modify/EditorUI.hpp>

using namespace geode::prelude;

class $modify(PaintEditorUI, EditorUI) {
    struct Fields { CCMenu* menu = nullptr; };

    bool init(LevelEditorLayer* lel) {
        if (!EditorUI::init(lel)) return false;
        auto spr = CircleButtonSprite::create(ui::icon("brush", 26), CircleBaseColor::Pink, CircleBaseSize::Small);
        spr->setScale(.8f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(PaintEditorUI::onPaint));
        btn->setID("open-paint"_spr);

        // Con Node IDs se integra en la fila de deshacer; sin él, menú propio al lado
        if (auto m = typeinfo_cast<CCMenu*>(this->getChildByID("undo-menu"))) {
            m->addChild(btn);
            m->updateLayout();
            return true;
        }
        auto win = CCDirector::get()->getWinSize();
        auto menu = CCMenu::create();
        menu->setID("paint-menu"_spr);
        menu->setPosition({win.width * .5f - 140, win.height - 20});
        menu->addChild(btn);
        this->addChild(menu, 100);
        m_fields->menu = menu;
        return true;
    }

    void showUI(bool show) {
        EditorUI::showUI(show);
        if (m_fields->menu) m_fields->menu->setVisible(show);
    }

    void onPaint(CCObject*) {
        if (m_editorLayer->m_playbackMode != PlaybackMode::Not) {
            Notification::create("Detén la prueba del nivel primero", NotificationIcon::Info)->show();
            return;
        }
        ui::PaintLayer::open(m_editorLayer);
    }
};
