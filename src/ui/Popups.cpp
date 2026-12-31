#include "Popups.hpp"
#include <Geode/utils/ColorProvider.hpp>

using namespace cocos2d::extension;

namespace ui {

template <class T, class... A>
static void show(A&&... a) {
    auto p = new T();
    if (p->start(std::forward<A>(a)...)) { p->autorelease(); p->show(); }
    else delete p;
}
// Acceso a setup() privado desde show<>
#define PAINT_POPUP(Class) struct Class##Open : Class { template <class... A> bool start(A&&... a) { return this->setup(std::forward<A>(a)...); } };

static void later(std::function<void()> f) {
    if (f) Loader::get()->queueInMainThread([f = std::move(f)] { f(); });
}

bool GridPopup::setup(std::string title, std::vector<GridItem> items, int cols, bool wide) {
    auto win = CCDirector::get()->getWinSize();
    int rows = std::max(1, int(items.size() + cols - 1) / cols);
    float cw = wide ? 128 : 82, ch = wide ? 34 : 50;
    cw = std::min(cw, (win.width - 60) / cols - 5);
    ch = std::min(ch, (win.height - 62) / rows - 5);
    if (!Popup::init(std::max(200.f, cols * (cw + 5) + 25), rows * (ch + 5) + 48, "square02b_001.png")) return false;
    m_bgSprite->setColor(Bar);
    setTitle(std::move(title), "geode.loader/mdFontB.fnt", .5f, 17);
    float x0 = (m_size.width - cols * (cw + 5) + 5) / 2, y0 = m_size.height - 34;
    for (size_t i = 0; i < items.size(); i++) {
        auto& it = items[i];
        auto n = CCNode::create();
        n->setContentSize({cw, ch});
        if (it.pic && wide) {
            it.pic->setPosition({cw / 2, ch * .62f});
            n->addChild(it.pic);
            auto t = text(it.label, 10, cw - 6);
            t->setPosition({cw / 2, 6.5f});
            n->addChild(t, 1);
        } else if (it.pic) {
            it.pic->setPosition({cw / 2, ch * .62f});
            n->addChild(it.pic);
            auto t = text(it.label, 11, cw - 6);
            t->setPosition({cw / 2, 8});
            n->addChild(t);
        } else {
            auto t = text(it.label, 14, cw - 8);
            t->setPosition({cw / 2, ch / 2});
            n->addChild(t);
        }
        auto b = button(cw, ch, n, [this, fn = it.fn] { onClose(nullptr); later(fn); }, it.active);
        place(m_mainLayer, b, {x0 + float(i % cols) * (cw + 5), y0 - float(i / cols + 1) * (ch + 5) + 5, cw, ch});
    }
    return true;
}
PAINT_POPUP(GridPopup)
void GridPopup::open(std::string t, std::vector<GridItem> i, int c, bool w) { ui::show<GridPopupOpen>(std::move(t), std::move(i), c, w); }

bool InputPopup::setup(std::string title, std::string initial, std::function<void(std::string)> done) {
    if (!Popup::init(300, 120, "square02b_001.png")) return false;
    m_bgSprite->setColor(Bar);
    setTitle(std::move(title), "geode.loader/mdFontB.fnt", .5f, 17);
    m_input = TextInput::create(260, "Escribe aquí", "geode.loader/mdFont.fnt");
    m_input->setFilter(""); // admite tildes y ñ
    m_input->setMaxCharCount(100);
    m_input->setString(initial);
    place(m_mainLayer, m_input, {20, 52, 260, 30});
    place(m_mainLayer, button(100, 26, text("Aceptar", 15), [this, done] {
        std::string s = m_input->getString();
        m_input->unfocus();
        onClose(nullptr);
        if (!s.empty()) later([done, s] { done(s); });
    }, true), {100, 14, 100, 26});
    return true;
}
PAINT_POPUP(InputPopup)
void InputPopup::open(std::string t, std::string i, std::function<void(std::string)> d) { ui::show<InputPopupOpen>(std::move(t), std::move(i), std::move(d)); }

bool ColorPopup::setup(paint::RGBA cur, std::vector<paint::RGBA> recent, std::function<void(paint::RGBA)> changed) {
    if (!Popup::init(400, 250, "square02b_001.png")) return false;
    m_bgSprite->setColor(Bar);
    m_changed = std::move(changed);
    m_col = cur;
    setTitle("Color", "geode.loader/mdFontB.fnt", .5f, 17);
    m_picker = CCControlColourPicker::colourPicker();
    m_picker->setPosition({108, 128});
    m_picker->setDelegate(this);
    m_mainLayer->addChild(m_picker);

    static paint::RGBA const base[] = {
        {0, 0, 0, 255}, {64, 64, 64, 255}, {128, 128, 128, 255}, {192, 192, 192, 255}, {255, 255, 255, 255}, {110, 64, 34, 255}, {166, 104, 60, 255},
        {244, 194, 160, 255}, {255, 224, 196, 255}, {237, 28, 36, 255}, {255, 110, 40, 255}, {255, 200, 0, 255}, {255, 242, 90, 255}, {140, 210, 40, 255},
        {20, 150, 60, 255}, {0, 200, 180, 255}, {90, 200, 250, 255}, {0, 110, 230, 255}, {50, 50, 170, 255}, {140, 60, 200, 255}, {255, 120, 190, 255}};
    auto swatch = [&](paint::RGBA c, float x, float y) {
        auto n = panel({0, 0, 20, 20}, toCC(c));
        n->ignoreAnchorPointForPosition(false);
        place(m_mainLayer, button(23, 23, n, [this, c] { m_col = c; refresh(true); }), {x, y, 23, 23});
    };
    auto cap = [&](char const* s, float y) {
        auto t = text(s, 11, 0, Dim);
        t->setAnchorPoint({0, .5f});
        t->setPosition({208, y});
        m_mainLayer->addChild(t);
    };
    cap("Paleta", 212);
    for (int i = 0; i < 21; i++) swatch(base[i], 208 + (i % 7) * 25.f, 180 - (i / 7) * 25.f);
    cap("Recientes", 121);
    for (size_t i = 0; i < recent.size() && i < 14; i++) swatch(recent[i], 208 + (i % 7) * 25.f, 89 - float(i / 7) * 25);

    m_now = panel({208, 16, 40, 34}, toCC(cur));
    m_mainLayer->addChild(m_now, 1);
    m_hex = TextInput::create(80, "RRGGBB", "geode.loader/mdFont.fnt");
    m_hex->setFilter("0123456789abcdefABCDEF");
    m_hex->setMaxCharCount(6);
    m_hex->setCallback([this](std::string const& s) {
        if (s.size() != 6) return;
        if (auto r = numFromString<uint32_t>(s, 16)) {
            uint32_t v = r.unwrap();
            m_col = {uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v), 255};
            refresh(false);
        }
    });
    place(m_mainLayer, m_hex, {254, 18, 80, 30});
    place(m_mainLayer, button(44, 30, icon("ok", 16), [this] { onClose(nullptr); }, true), {339, 18, 44, 30});
    refresh(true);
    return true;
}
void ColorPopup::refresh(bool hex) {
    m_quiet = true;
    m_picker->setColorValue(toCC(m_col));
    m_quiet = false;
    m_now->setColor(toCC(m_col));
    if (hex) m_hex->setString(fmt::format("{:02X}{:02X}{:02X}", m_col.r, m_col.g, m_col.b));
}
void ColorPopup::colorValueChanged(ccColor3B c) {
    if (m_quiet || !m_hex) return;
    m_col = {c.r, c.g, c.b, 255};
    m_now->setColor(c);
    m_hex->setString(fmt::format("{:02X}{:02X}{:02X}", c.r, c.g, c.b));
}
void ColorPopup::onClose(CCObject* o) {
    m_picker->setDelegate(nullptr);
    if (m_changed) m_changed(m_col);
    Popup::onClose(o);
}
PAINT_POPUP(ColorPopup)
void ColorPopup::open(paint::RGBA c, std::vector<paint::RGBA> r, std::function<void(paint::RGBA)> f) { ui::show<ColorPopupOpen>(c, std::move(r), std::move(f)); }

bool ExportPopup::setup(LevelEditorLayer* lel, paint::Image img, CCPoint vc, float vp, std::function<void()> done) {
    if (!Popup::init(430, 260, "square02b_001.png")) return false;
    m_bgSprite->setColor(Bar);
    setTitle("Pasar al nivel", "geode.loader/mdFontB.fnt", .5f, 17);
    m_lel = lel; m_img = std::move(img); m_viewCenter = vc; m_viewPixel = vp; m_done = std::move(done);
    auto mod = Mod::get();
    m_opt.ex.colors = mod->getSavedValue<int>("ex-colors", 32);
    m_opt.ex.alphaLevels = mod->getSavedValue<int>("ex-alpha", 1);
    m_opt.zLayer = mod->getSavedValue<int>("ex-z", 3);
    m_px = std::clamp(mod->getSavedValue<int>("ex-px", 5), 1, 100);
    m_opt.replace = level::hasLast(lel);
    compute();
    rebuild();
    return true;
}

void ExportPopup::compute() { m_res = paint::buildBlocks(m_img, m_opt.ex); }

void ExportPopup::rebuild() {
    if (m_body) m_body->removeFromParent();
    m_body = CCNode::create();
    m_mainLayer->addChild(m_body, 1);
    auto again = [this](bool calc) {
        // fuera del callback del botón, que se va a destruir
        Loader::get()->queueInMainThread([self = Ref(this), calc] {
            if (!self->getParent()) return;
            if (calc) self->compute();
            self->rebuild();
        });
    };
    // Vista previa con los colores que tendrá en el juego
    paint::Image prev(m_img.w, m_img.h);
    for (auto& b : m_res.blocks) for (int y = b.y; y < b.y + b.h; y++) for (int x = b.x; x < b.x + b.w; x++) {
        auto c = b.color;
        c.a = uint8_t(255 * c.a / m_res.levels);
        prev.at(x, y) = c;
    }
    auto th = thumbnail(std::move(prev), 150, 130, true);
    th->setPosition({92, 152});
    m_body->addChild(th);
    size_t n = m_res.blocks.size();
    auto cnt = text(fmt::format("{} objetos", n), 17, 150, n > 8000 ? ccColor3B{255, 90, 80} : n > 3000 ? ccColor3B{255, 200, 70} : ccColor3B{120, 230, 130});
    cnt->setPosition({92, 72});
    m_body->addChild(cnt);
    auto tip = text(n > 3000 ? "Muchos: baja los colores" : fmt::format("{} colores, {} canal(es)", m_res.colors, m_res.levels), 11, 150, Dim);
    tip->setPosition({92, 54});
    m_body->addChild(tip);

    int row = 0;
    auto cycle = [&](std::string label, std::string value, std::function<void(int)> fn, bool calc) {
        float y = 200 - 30.f * row++;
        auto t = text(label, 13, 92);
        t->setAnchorPoint({0, .5f});
        t->setPosition({186, y + 12});
        m_body->addChild(t);
        for (int d : {-1, 1})
            place(m_body, button(24, 24, icon(d < 0 ? "minus" : "plus", 12), [fn, d, again, calc] { fn(d); again(calc); }), {d < 0 ? 282.f : 392.f, y, 24, 24});
        auto v = text(value, 13, 80);
        v->setPosition({349, y + 12});
        m_body->addChild(v);
    };
    auto pick = [](std::vector<int> opts, int cur, int d) {
        int i = 0;
        for (size_t k = 0; k < opts.size(); k++) if (opts[k] <= cur) i = int(k);
        return opts[size_t(std::clamp(i + d, 0, int(opts.size()) - 1))];
    };
    cycle("Colores", std::to_string(m_opt.ex.colors), [this, pick](int d) {
        m_opt.ex.colors = pick({2, 4, 8, 12, 16, 24, 32, 48, 64, 96, 128, 200}, m_opt.ex.colors, d); }, true);
    cycle("Transparencia", m_opt.ex.alphaLevels == 1 ? "No" : fmt::format("{} niveles", m_opt.ex.alphaLevels), [this](int d) {
        m_opt.ex.alphaLevels = std::clamp(m_opt.ex.alphaLevels + d, 1, 4); }, true);
    cycle("Tamaño", m_onView ? "Como se ve" : fmt::format("{:.1f} bloques", m_img.w * m_px * .3f / 30), [this](int d) {
        m_onView = false; m_px = std::clamp(m_px + d, 1, 100); }, false);
    static std::vector<std::pair<int, char const*>> const zs{{-5, "B5"}, {-3, "B4"}, {-1, "B3"}, {1, "B2"}, {3, "B1"}, {5, "T1"}, {7, "T2"}, {9, "T3"}, {11, "T4"}};
    char const* zn = "?";
    std::vector<int> zv;
    for (auto [v, nm] : zs) { zv.push_back(v); if (v == m_opt.zLayer) zn = nm; }
    cycle("Capa Z", fmt::format("{} ({})", zn, m_opt.zLayer < 5 ? "detrás" : "delante"), [this, pick, zv](int d) { m_opt.zLayer = pick(zv, m_opt.zLayer, d); }, false);

    auto toggle = [&](std::string s, bool on, float x, float w, std::function<void()> fn) {
        place(m_body, button(w, 24, text(s, 12, w - 8), [fn, again] { fn(); again(false); }, on), {x, 80, w, 24});
    };
    toggle("Donde se ve el lienzo", m_onView, 186, 124, [this] { m_onView = !m_onView; });
    if (level::hasLast(m_lel)) toggle("Cambiar anterior", m_opt.replace, 314, 102, [this] { m_opt.replace = !m_opt.replace; });

    place(m_body, button(230, 34, iconText("place", "Colocar en el nivel", 17, 210), [this] {
        auto mod = Mod::get();
        mod->setSavedValue("ex-colors", m_opt.ex.colors);
        mod->setSavedValue("ex-alpha", m_opt.ex.alphaLevels);
        mod->setSavedValue("ex-z", m_opt.zLayer);
        mod->setSavedValue("ex-px", m_px);
        auto o = m_opt;
        if (m_onView) {
            o.center = m_viewCenter;
            o.ex.pixel = m_viewPixel;
        } else {
            auto c = level::viewCenter(m_lel);
            o.center = CCPoint(std::round(c.x / 30) * 30, std::round(c.y / 30) * 30);
            o.ex.pixel = m_px * .3f; // escalas exactas de 0.01: sin rendijas entre piezas
        }
        auto r = level::place(m_lel, m_img, m_res, o);
        if (r.isErr()) {
            Notification::create(r.unwrapErr(), NotificationIcon::Error)->show();
            return;
        }
        Notification::create(fmt::format("{} objetos colocados y seleccionados", r.unwrap()), NotificationIcon::Success)->show();
        auto d = m_done;
        onClose(nullptr);
        later(d);
    }, true), {186, 24, 230, 34});
}
PAINT_POPUP(ExportPopup)
void ExportPopup::open(LevelEditorLayer* l, paint::Image i, CCPoint c, float p, std::function<void()> d) { ui::show<ExportPopupOpen>(l, std::move(i), c, p, std::move(d)); }

} // namespace ui
