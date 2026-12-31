#include "ui/PaintLayer.hpp"
#include "ui/Link.hpp"
#include "ui/Widgets.hpp"
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>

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

// En la página de un nivel: mandarlo a tu servidor como referencia de ideas (solo si la conexión está configurada)
class $modify(LinkInfo, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        if (!link::ready()) return true;
        auto spr = CircleButtonSprite::create(ui::icon("up", 26), CircleBaseColor::Pink, CircleBaseSize::Small);
        spr->setScale(.8f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(LinkInfo::onShare));
        btn->setID("share-level"_spr);
        if (auto m = typeinfo_cast<CCMenu*>(this->getChildByID("left-side-menu"))) {
            m->addChild(btn);
            m->updateLayout();
            return true;
        }
        auto menu = CCMenu::create();
        menu->setPosition({24, CCDirector::get()->getWinSize().height / 2 - 60});
        menu->addChild(btn);
        this->addChild(menu, 10);
        return true;
    }
    void onShare(CCObject*) {
        std::string data = m_level->m_levelString;
        if (data.empty()) return Notification::create("Descarga primero el nivel", NotificationIcon::Info)->show();
        Notification::create("Enviando referencia...", NotificationIcon::Loading)->show();
        link::share(m_level, data, "ref", [](bool ok) {
            Notification::create(ok ? "Referencia enviada" : "No se pudo enviar", ok ? NotificationIcon::Success : NotificationIcon::Error)->show();
        });
    }
};
