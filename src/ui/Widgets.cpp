#include "Widgets.hpp"

namespace ui {

CCSprite* icon(std::string const& name, float height) {
    auto s = CCSprite::create((Mod::get()->getID() + "/ip_" + name + ".png").c_str());
    if (!s) s = CCSprite::create();
    if (s->getContentHeight() > 0) s->setScale(height / s->getContentHeight());
    return s;
}

Label* text(std::string str, float height, float maxWidth, ccColor3B color) {
    // Fuente de Geode: tiene acentos y ñ, que las del juego no
    auto l = Label::create(std::move(str), "geode.loader/mdFont.fnt");
    float h = l->getContentHeight(), s = h > 0 ? height / h : 1;
    if (maxWidth > 0 && l->getContentWidth() * s > maxWidth) s = maxWidth / l->getContentWidth();
    l->setScale(s);
    l->setColor(color);
    return l;
}

CCLayerColor* panel(paint::Box b, ccColor3B c, GLubyte a) {
    auto p = CCLayerColor::create({c.r, c.g, c.b, a}, b.w, b.h);
    p->setPosition({b.x, b.y});
    return p;
}

Button* button(float w, float h, CCNode* content, std::function<void()> fn, bool active, bool bg) {
    auto n = CCNode::create();
    n->setContentSize({w, h});
    n->setAnchorPoint({.5f, .5f});
    if (bg || active) n->addChild(panel({0, 0, w, h}, active ? Blue : Btn));
    content->setAnchorPoint({.5f, .5f});
    content->setPosition({w / 2, h / 2});
    n->addChild(content, 1);
    auto b = Button::createWithNode(n, [fn = std::move(fn)](Button*) {
        auto f = fn; // el botón puede destruirse dentro de la acción
        if (f) f();
    });
    b->setScaleMultiplier(1.08f);
    return b;
}

CCNode* iconText(std::string const& ic, std::string const& label, float h, float maxW) {
    auto n = CCNode::create();
    auto i = icon(ic, h);
    float iw = h + 3;
    auto t = text(label, h, maxW - iw);
    float w = iw + t->getScaledContentWidth();
    n->setContentSize({w, h});
    i->setPosition({h / 2, h / 2});
    t->setAnchorPoint({0, .5f});
    t->setPosition({iw, h / 2});
    n->addChild(i);
    n->addChild(t);
    return n;
}

void place(CCNode* parent, CCNode* child, paint::Box b) {
    child->setPosition({b.cx(), b.cy()});
    parent->addChild(child, 2);
}

ccColor3B toCC(paint::RGBA c) { return {c.r, c.g, c.b}; }

CCTexture2D* makeTexture(paint::Image const& img, bool smooth) {
    auto t = new CCTexture2D();
    t->initWithData(img.px.data(), kCCTexture2DPixelFormat_RGBA8888, img.w, img.h, CCSize(float(img.w), float(img.h)));
    if (smooth) t->setAntiAliasTexParameters();
    else t->setAliasTexParameters();
    t->autorelease();
    return t;
}

void overChecker(paint::RGBA& p, int x, int y) {
    if (p.a == 255) return;
    int bg = ((x / 4 + y / 4) & 1) ? 226 : 255, a = p.a;
    auto mix = [&](int c) { return uint8_t((c * a + bg * (255 - a)) / 255); };
    p = {mix(p.r), mix(p.g), mix(p.b), 255};
}

namespace {
class ImageSprite : public CCSprite {
public:
    paint::Image img; // la textura apunta aquí
};
}

CCNode* thumbnail(paint::Image img, float maxW, float maxH, bool checker) {
    auto s = new ImageSprite();
    float k = std::min(maxW / img.w, maxH / img.h);
    // píxeles de sobra para que se vea nítida sin gastar memoria
    int tw = std::clamp(int(img.w * k * 3), 1, std::max(1, img.w)), th = std::clamp(int(img.h * k * 3), 1, std::max(1, img.h));
    s->img = (tw == img.w && th == img.h) ? std::move(img) : paint::resize(img, tw, th);
    if (checker) for (int y = 0; y < s->img.h; y++) for (int x = 0; x < s->img.w; x++) overChecker(s->img.at(x, y), x, y);
    s->initWithTexture(makeTexture(s->img, true));
    s->autorelease();
    s->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
    s->setScale(std::min(maxW / s->getContentWidth(), maxH / s->getContentHeight()));
    return s;
}

BarSlider* BarSlider::create(float w, float h, float v, Fmt fmt, Fn fn, float step) {
    auto s = new BarSlider();
    if (s->setup(w, h, v, std::move(fmt), std::move(fn), step)) { s->autorelease(); return s; }
    delete s;
    return nullptr;
}

bool BarSlider::setup(float w, float h, float v, Fmt fmt, Fn fn, float step) {
    if (!CCNode::init()) return false;
    setContentSize({w, h});
    setAnchorPoint({.5f, .5f});
    m_fmt = std::move(fmt); m_fn = std::move(fn); m_step = step;
    m_x0 = h + 6;
    m_track = w - 2 * m_x0;
    for (int d : {-1, 1}) {
        auto b = button(h, h, icon(d < 0 ? "minus" : "plus", h * .6f), [this, d] {
            setValue(m_v + d * m_step);
            m_fn(m_v, true);
        }, false, false);
        place(this, b, {d < 0 ? 0 : w - h, 0, h, h});
    }
    addChild(panel({m_x0, h * .18f, m_track, h * .64f}, {24, 24, 27}));
    m_fill = panel({m_x0, h * .18f, 1, h * .64f}, {74, 96, 140});
    addChild(m_fill);
    m_knob = panel({m_x0, h * .06f, 4, h * .88f}, White);
    addChild(m_knob, 2);
    m_label = text("0", h * .62f);
    m_label->setPosition({w / 2, h / 2});
    addChild(m_label, 1);
    setValue(v);
    return true;
}

void BarSlider::setValue(float v) { m_v = std::clamp(v, 0.f, 1.f); refresh(); }

void BarSlider::refresh() {
    m_fill->setContentSize({std::max(1.f, m_track * m_v), m_fill->getContentHeight()});
    m_knob->setPositionX(m_x0 + m_track * m_v - 2);
    m_label->setText(m_fmt(m_v));
}

void BarSlider::onEnter() {
    CCNode::onEnter();
    CCTouchDispatcher::get()->addTargetedDelegate(this, -501, true);
}
void BarSlider::onExit() {
    CCTouchDispatcher::get()->removeDelegate(this);
    CCNode::onExit();
}
bool BarSlider::ccTouchBegan(CCTouch* t, CCEvent*) {
    if (!nodeIsVisible(this)) return false;
    auto p = convertToNodeSpace(t->getLocation());
    if (p.x < m_x0 - 3 || p.x > m_x0 + m_track + 3 || p.y < -2 || p.y > getContentHeight() + 2) return false;
    follow(t);
    return true;
}
void BarSlider::follow(CCTouch* t) {
    setValue((convertToNodeSpace(t->getLocation()).x - m_x0) / m_track);
    m_fn(m_v, false);
}
void BarSlider::ccTouchMoved(CCTouch* t, CCEvent*) { follow(t); }
void BarSlider::ccTouchEnded(CCTouch*, CCEvent*) { m_fn(m_v, true); }

} // namespace ui
