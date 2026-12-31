#pragma once
#include <Geode/Geode.hpp>
#include <Geode/ui/Button.hpp>
#include <Geode/ui/Label.hpp>
#include "../core/Layout.hpp"
#include "../core/Types.hpp"

namespace ui {
using namespace geode::prelude;

inline constexpr ccColor3B Bar{44, 44, 48}, Btn{66, 66, 72}, Blue{52, 128, 246}, Dim{170, 170, 178}, White{255, 255, 255};

CCSprite* icon(std::string const& name, float height);
Label* text(std::string str, float height, float maxWidth = 0, ccColor3B color = White);
CCLayerColor* panel(paint::Box b, ccColor3B c, GLubyte alpha = 255);
// Botón rectangular; `content` va centrado
Button* button(float w, float h, CCNode* content, std::function<void()> fn, bool active = false, bool bg = true);
CCNode* iconText(std::string const& iconName, std::string const& label, float h, float maxW);
void place(CCNode* parent, CCNode* child, paint::Box b);

ccColor3B toCC(paint::RGBA c);
// Textura desde una imagen del motor. Los datos deben seguir vivos mientras exista la textura.
CCTexture2D* makeTexture(paint::Image const& img, bool smooth);
// Miniatura independiente (copia y guarda sus propios píxeles)
CCNode* thumbnail(paint::Image img, float maxW, float maxH, bool checker);
void overChecker(paint::RGBA& p, int x, int y);

// Deslizador al estilo ibis:  -  [====|------]  +
class BarSlider : public CCNode, public CCTouchDelegate {
public:
    using Fn = std::function<void(float value, bool released)>;
    using Fmt = std::function<std::string(float)>;
    static BarSlider* create(float w, float h, float value, Fmt fmt, Fn fn, float step = .02f);
    void setValue(float v);

    void onEnter() override;
    void onExit() override;
    bool ccTouchBegan(CCTouch* t, CCEvent*) override;
    void ccTouchMoved(CCTouch* t, CCEvent*) override;
    void ccTouchEnded(CCTouch* t, CCEvent*) override;
    void ccTouchCancelled(CCTouch* t, CCEvent* e) override { ccTouchEnded(t, e); }

private:
    bool setup(float w, float h, float value, Fmt fmt, Fn fn, float step);
    void refresh();
    void follow(CCTouch* t);
    float m_v = 0, m_track = 0, m_x0 = 0, m_step = .02f;
    Fmt m_fmt;
    Fn m_fn;
    CCLayerColor* m_fill = nullptr;
    CCLayerColor* m_knob = nullptr;
    Label* m_label = nullptr;
};
} // namespace ui
