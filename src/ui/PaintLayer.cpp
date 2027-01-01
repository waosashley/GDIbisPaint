#include "PaintLayer.hpp"
#include "Auto.hpp"
#include "Chat.hpp"
#include "LevelExport.hpp"
#include "Link.hpp"
#include "Update.hpp"
#include "Popups.hpp"
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>

using namespace paint;

namespace ui {
namespace {
PaintLayer* s_open = nullptr;
// El dibujo sigue en memoria al cerrar: se conserva el historial de deshacer
std::shared_ptr<Document> s_doc;
std::string s_name;

struct ToolInfo { char const* name; char const* icon; };
ToolInfo const Tools[] = {
    {"Pincel", "brush"}, {"Borrador", "eraser"}, {"Difuminar", "smudge"}, {"Desenfocar", "blur"}, {"Licuar", "liquify"},
    {"Cubo", "fill"}, {"Cuentagotas", "picker"}, {"Lazo", "lasso"}, {"Rectángulo", "select"}, {"Elipse", "ellsel"},
    {"Varita mágica", "wand"}, {"Transformar", "move"}, {"Figuras", "shape"}, {"Texto", "text"}, {"Filtros", "filter"}, {"Mover vista", "hand"}};
ToolInfo const& info(Tool t) { return Tools[int(t)]; }

bool isStroke(Tool t) { return t <= Tool::Liquify; }
bool isSelect(Tool t) { return t >= Tool::Lasso && t <= Tool::Wand; }

float sizeFrom(float v) { return std::max(1.f, std::round((1 + v * v * 119) * 2) / 2); }
float sizeTo(float s) { return std::sqrt(std::max(0.f, (s - 1) / 119)); }
std::string pct(char const* n, float v) { return fmt::format("{} {}%", n, int(std::lround(v * 100))); }
}

void PaintLayer::open(LevelEditorLayer* lel) {
    if (s_open || !lel) return;
    auto p = new PaintLayer();
    if (!p->init(lel)) { delete p; return; }
    p->autorelease();
    s_open = p;
    auto scene = CCScene::get();
    scene->addChild(p, scene->getHighestChildZ() + 1);
}

PaintLayer::~PaintLayer() {
    CCTouchDispatcher::get()->unregisterForcePrio(this);
    if (s_open == this) s_open = nullptr;
}

bool PaintLayer::init(LevelEditorLayer* lel) {
    if (!CCLayer::init()) return false;
    m_lel = lel;
    setID("paint-layer"_spr);
    for (int i = 0; i < int(Tool::Count); i++) { m_sizes[i] = 12; m_opac[i] = 1; }
    auto mod = Mod::get();
    m_brush = std::clamp(mod->getSavedValue<int>("brush", 0), 0, int(brushPresets().size()) - 1);
    m_sizes[int(Tool::Brush)] = std::clamp(float(mod->getSavedValue<double>("size", brushPresets()[m_brush].defSize)), 1.f, 120.f);
    m_sizes[int(Tool::Shape)] = 3;
    m_opac[int(Tool::Smudge)] = m_opac[int(Tool::Blur)] = .7f;
    m_stab = std::clamp(mod->getSavedValue<int>("stab", 2), 0, 10);
    uint32_t c = uint32_t(mod->getSavedValue<int>("color", 0));
    m_color = {uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c), 255};

    auto win = CCDirector::get()->getWinSize();
    auto safe = utils::getSafeAreaRect();
    float l = std::clamp(safe.origin.x, 0.f, 60.f), r = std::clamp(win.width - safe.getMaxX(), 0.f, 60.f);
    m_lay = paint::Layout(win.width, win.height, l, r);

    m_back = CCLayerColor::create({92, 92, 98, 255}, win.width, win.height);
    addChild(m_back, 0);
    m_canvas = CCNode::create();
    addChild(m_canvas, 1);
    m_cursor = CCDrawNode::create();
    addChild(m_cursor, 2);

    if (!s_doc) {
        auto last = mod->getSavedValue<std::string>("last");
        if (!last.empty()) loadNamed(last);
        if (!s_doc) newDoc(256, 144);
    }
    m_doc = s_doc;
    rebuildCanvas();
    resetView();

    CCTouchDispatcher::get()->registerForcePrio(this, 2, 0);
    setTouchMode(kCCTouchesOneByOne);
    setTouchEnabled(true);
    setKeypadEnabled(true);
    scheduleUpdate();
    rebuildUI();
    return true;
}

void PaintLayer::notify(std::string s, NotificationIcon i) { Notification::create(s, i, 1.2f)->show(); }

// ---------------------------------------------------------------- lienzo

void PaintLayer::rebuildCanvas() {
    if (m_sprite) m_sprite->removeFromParent();
    if (m_overlay) m_overlay->removeFromParent();
    m_comp = Image(m_doc->w, m_doc->h);
    m_display = Image(m_doc->w, m_doc->h);
    m_sprite = CCSprite::createWithTexture(makeTexture(m_display, false));
    m_sprite->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
    m_sprite->setScale(m_doc->w / m_sprite->getContentWidth()); // 1 unidad = 1 píxel
    m_canvas->addChild(m_sprite);
    m_overlay = CCDrawNode::create();
    m_overlay->setPosition({-m_doc->w / 2.f, -m_doc->h / 2.f});
    m_canvas->addChild(m_overlay, 1);
    m_dirty = {0, 0, m_doc->w, m_doc->h};
}

void PaintLayer::resetView() {
    auto b = m_lay.canvas;
    m_canvas->setRotation(0);
    m_canvas->setScale(std::min(b.w / m_doc->w, b.h / m_doc->h) * .95f);
    m_canvas->setPosition({b.cx(), b.cy()});
}

Vec PaintLayer::toCanvas(CCPoint p) const {
    auto q = m_canvas->convertToNodeSpace(p);
    return {q.x + m_doc->w / 2.f, m_doc->h / 2.f - q.y};
}

void PaintLayer::update(float dt) {
    m_touchTime += dt;
    m_idle += dt;
    if (m_uiDirty) { m_uiDirty = false; rebuildUI(); }
    if (m_shapeDirty && m_before) {
        m_shapeDirty = false;
        drawShape(*m_doc, *m_before, m_shape, m_a, m_b, m_sizes[int(Tool::Shape)], m_color, m_opac[int(Tool::Shape)], !brushPresets()[m_brush].pixel);
        m_dirty = {0, 0, m_doc->w, m_doc->h};
    }
    if (m_floatDirty && m_float) {
        m_floatDirty = false;
        m_float->render(*m_doc);
        m_dirty = {0, 0, m_doc->w, m_doc->h};
    }
    if (m_filterDirty && m_filter && m_before) {
        m_filterDirty = false;
        applyFilter(*m_doc, *m_before, *m_filter, m_fa, m_fb, m_color);
        m_dirty = {0, 0, m_doc->w, m_doc->h};
    }
    if (m_stroke) m_dirty.add(m_stroke->takeDirty());

    Rect r = m_dirty.clip(m_doc->w, m_doc->h);
    if (!r.empty()) {
        m_dirty = {};
        m_doc->composite(m_comp, r);
        for (int y = r.y0; y < r.y1; y++) for (int x = r.x0; x < r.x1; x++) {
            auto p = m_comp.at(x, y);
            if (!m_seeLevel) overChecker(p, x, y);
            m_display.at(x, y) = p;
        }
        // Filas completas: GLES2 no permite subir columnas sueltas
        ccGLBindTexture2D(m_sprite->getTexture()->getName());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, r.y0, m_doc->w, r.h(), GL_RGBA, GL_UNSIGNED_BYTE, &m_display.at(0, r.y0));
    }

    m_ants += dt;
    drawOverlay();
    if (m_cursorTime > 0 && (m_cursorTime -= dt) <= 0) m_cursor->clear();

    if (m_changed && m_idle > 4 && m_fingers.empty() && !pending()) save();
}

void PaintLayer::drawOverlay() {
    m_overlay->clear();
    float px = 1 / std::max(.01f, m_canvas->getScale()), H = float(m_doc->h);
    auto seg = [&](Vec a, Vec b, ccColor4F c, float w = .7f) { m_overlay->drawSegment({a.x, H - a.y}, {b.x, H - b.y}, w * px, c); };
    ccColor4F const white{1, 1, 1, 1}, black{0, 0, 0, 1}, blue{.2f, .5f, 1, 1};
    if (m_sym != Symmetry::None) {
        Vec c{m_doc->w / 2.f, m_doc->h / 2.f};
        float L = float(m_doc->w + m_doc->h) / 2;
        int n = m_sym == Symmetry::Vertical || m_sym == Symmetry::Horizontal ? 1 : m_sym == Symmetry::Quad ? 2 : m_sym == Symmetry::Radial6 ? 3 : 4;
        for (int i = 0; i < n; i++) {
            float a = 3.14159265f * i / n + (m_sym == Symmetry::Horizontal ? 0 : 1.5707963f);
            Vec d{std::cos(a), std::sin(a)};
            // recortar la guía al lienzo
            float k = L;
            if (std::fabs(d.x) > .001f) k = std::min(k, c.x / std::fabs(d.x));
            if (std::fabs(d.y) > .001f) k = std::min(k, c.y / std::fabs(d.y));
            seg(c - d * k, c + d * k, {.2f, .5f, 1, .55f}, .5f);
        }
    }
    if (m_float) {
        auto q = m_float->corners();
        for (int i = 0; i < 4; i++) { seg(q[i], q[(i + 1) % 4], blue, 1); m_overlay->drawDot({q[i].x, H - q[i].y}, 3.5f * px, blue); }
    }
    if (m_toolActive && m_tool == Tool::Lasso)
        for (size_t i = 0; i + 1 < m_path.size(); i++) seg(m_path[i], m_path[i + 1], i / 2 % 2 ? white : black);
    if (m_toolActive && (m_tool == Tool::RectSel || m_tool == Tool::EllipseSel)) {
        std::vector<Vec> q;
        if (m_tool == Tool::RectSel) q = {m_a, {m_b.x, m_a.y}, m_b, {m_a.x, m_b.y}};
        else for (int i = 0; i < 40; i++) {
            float t = i * 6.2831853f / 40;
            q.push_back({(m_a.x + m_b.x) / 2 + std::cos(t) * (m_b.x - m_a.x) / 2, (m_a.y + m_b.y) / 2 + std::sin(t) * (m_b.y - m_a.y) / 2});
        }
        for (size_t i = 0; i < q.size(); i++) seg(q[i], q[(i + 1) % q.size()], blue);
    }
    if (auto& s = m_doc->selection) {
        // Hormigas: tramos del borde agrupados para no crear miles de segmentos
        int w = m_doc->w, h = m_doc->h, ph = int(m_ants * 8), count = 0;
        auto on = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && (*s)[size_t(y) * w + x] > 127; };
        for (int pass = 0; pass < 2; pass++) {
            int A = pass ? h : w, B = pass ? w : h;
            for (int j = 0; j <= B; j++) for (int i = 0; i < A;) {
                auto edge = [&](int k) { return pass ? on(j - 1, k) != on(j, k) : on(k, j - 1) != on(k, j); };
                if (!edge(i)) { i++; continue; }
                int e = i + 1, dash = (i + j + ph) / 4;
                while (e < A && edge(e) && (e + j + ph) / 4 == dash) e++;
                if (++count > 3000) return;
                Vec a = pass ? Vec{float(j), float(i)} : Vec{float(i), float(j)}, b = pass ? Vec{float(j), float(e)} : Vec{float(e), float(j)};
                seg(a, b, dash % 2 ? white : black);
                i = e;
            }
        }
    }
}

void PaintLayer::showBrushSize() {
    m_cursor->clear();
    float r = m_sizes[int(m_tool)] / 2 * m_canvas->getScale();
    CCPoint c{m_lay.canvas.cx(), m_lay.canvas.cy()}, prev;
    for (int i = 0; i <= 48; i++) {
        float t = i * 6.2831853f / 48;
        CCPoint q{c.x + std::cos(t) * r, c.y + std::sin(t) * r};
        if (i) { m_cursor->drawSegment(prev, q, 1.3f, {0, 0, 0, .8f}); m_cursor->drawSegment(prev, q, .6f, {1, 1, 1, 1}); }
        prev = q;
    }
    m_cursorTime = .9f;
}

// ---------------------------------------------------------------- interfaz

void PaintLayer::act(std::function<void()> f) {
    commitPending();
    f();
    if (m_doc->w != m_comp.w || m_doc->h != m_comp.h) { rebuildCanvas(); resetView(); }
    touchDoc();
    refreshAll();
}

void PaintLayer::rebuildUI() {
    if (m_ui) m_ui->removeFromParent();
    m_ui = CCNode::create();
    addChild(m_ui, 10);
    m_back->setVisible(!m_seeLevel);
    auto& L = m_lay;
    auto win = CCDirector::get()->getWinSize();

    if (m_full) {
        place(m_ui, button(34, 34, icon("full", 20), [this] { m_full = false; m_uiDirty = true; }), {L.canvas.x + 4, win.height - 38, 34, 34});
        return;
    }
    auto bar = [&](Box b) { b.x = 0; b.w = win.width; m_ui->addChild(panel(b, Bar)); };
    bar(L.top); bar(L.sliders); bar(L.bottom);

    struct B { CCNode* n; bool on; std::function<void()> fn; };
    auto row = [&](Box b, std::vector<B> v, float bw) {
        auto cells = paint::Layout::spread(b, int(v.size()), bw);
        for (size_t i = 0; i < v.size(); i++) place(m_ui, button(cells[i].w, cells[i].h, v[i].n, v[i].fn, v[i].on, false), cells[i]);
    };
    auto undo = icon("undo", 19), redo = icon("redo", 19);
    if (!m_doc->canUndo()) undo->setOpacity(80);
    if (!m_doc->canRedo()) redo->setOpacity(80);
    row(L.top, {
        {undo, false, [this] { doUndo(); }},
        {redo, false, [this] { doRedo(); }},
        {icon("select", 18), m_doc->selection != nullptr, [this] { setTool(Tool::Lasso); }},
        {icon("stab", 20), m_stab > 0, [this] { openStabilizer(); }},
        {icon("sym", 19), m_sym != Symmetry::None, [this] { openSymmetry(); }},
        {icon("photo", 19), false, [this] { importImage(); }},
        {icon("eye", 21), m_seeLevel, [this] { m_seeLevel = !m_seeLevel; refreshAll(); }},
        {icon("place", 20), false, [this] { openExport(); }},
        {icon("menu", 18), false, [this] { openMenu(); }},
    }, 52);

    // Botón de color
    auto col = CCNode::create();
    col->setContentSize({26, 26});
    col->addChild(panel({0, 0, 26, 26}, White));
    col->addChild(panel({2, 2, 22, 22}, toCC(m_color)));
    // Muestra del pincel con su tamaño
    auto bs = CCNode::create();
    bs->setContentSize({40, 30});
    auto dot = icon("circle", std::clamp(m_sizes[int(Tool::Brush)] * .5f, 2.f, 17.f));
    dot->setPosition({20, 20});
    bs->addChild(dot);
    auto num = text(fmt::format("{:g}", m_sizes[int(Tool::Brush)]), 9, 38, Dim);
    num->setPosition({20, 5});
    bs->addChild(num);

    row(L.bottom, {
        {icon(m_tool == Tool::Eraser ? "brush" : "eraser", 22), false, [this] { setTool(m_tool == Tool::Eraser ? m_lastPaint : Tool::Eraser); }},
        {icon(info(m_tool).icon, 23), true, [this] { openTools(); }},
        {bs, false, [this] { openBrushes(); }},
        {col, false, [this] { openColor(); }},
        {icon("full", 20), false, [this] { m_full = true; m_layersOpen = false; m_uiDirty = true; }},
        {icon("layers", 23), m_layersOpen, [this] { m_layersOpen = !m_layersOpen; m_uiDirty = true; }},
        {icon("back", 22), false, [this] { closeEditor(); }},
    }, 60);

    // Deslizadores según la herramienta
    std::vector<BarSlider*> sl;
    float half = (L.sliders.w - 18) / 2;
    auto add = [&](float v, BarSlider::Fmt f, BarSlider::Fn fn, float step = .02f) { sl.push_back(BarSlider::create(half, 20, v, std::move(f), std::move(fn), step)); };
    int ti = int(m_tool);
    if (m_filter) {
        auto& fi = filterInfo(*m_filter);
        if (fi.a) add(m_fa, [n = fi.a](float v) { return pct(n, v); }, [this](float v, bool) { m_fa = v; m_filterDirty = true; });
        if (fi.b) add(m_fb, [n = fi.b](float v) { return pct(n, v); }, [this](float v, bool) { m_fb = v; m_filterDirty = true; });
    } else if (m_float) {
        add(sizeTo(std::fabs(m_float->scaleX) * 30), [](float v) { return fmt::format("Tamaño {}%", int(sizeFrom(v) / 30 * 100)); }, [this](float v, bool) {
            if (!m_float) return;
            float k = sizeFrom(v) / 30, was = std::max(.001f, std::fabs(m_float->scaleX));
            m_float->scaleX *= k / was; m_float->scaleY *= k / was;
            m_floatDirty = true;
        });
        float deg = m_float->angle * 57.29578f;
        deg = std::fmod(std::fmod(deg + 180, 360.f) + 360, 360.f) - 180;
        add((deg + 180) / 360, [](float v) { return fmt::format("Giro {}°", int(std::lround(v * 360 - 180))); }, [this](float v, bool) {
            if (!m_float) return;
            m_float->angle = std::round(v * 360 - 180) / 57.29578f;
            m_floatDirty = true;
        }, 1 / 72.f);
    } else if (m_tool == Tool::Fill || m_tool == Tool::Wand) {
        add(m_fill.tolerance / 255.f, [](float v) { return pct("Tolerancia", v); }, [this](float v, bool) { m_fill.tolerance = int(v * 255); });
        add(m_fill.expand / 10.f, [](float v) { return fmt::format("Expandir {} px", int(std::lround(v * 10))); }, [this](float v, bool) { m_fill.expand = int(std::lround(v * 10)); }, .1f);
    } else if (isStroke(m_tool) || m_tool == Tool::Shape) {
        add(sizeTo(m_sizes[ti]), [](float v) { return fmt::format("Grosor {:g} px", sizeFrom(v)); }, [this, ti](float v, bool end) {
            m_sizes[ti] = sizeFrom(v);
            showBrushSize();
            if (end) m_uiDirty = true;
        }, .01f);
        char const* n = m_tool == Tool::Smudge || m_tool == Tool::Blur || m_tool == Tool::Liquify ? "Fuerza" : "Opacidad";
        add(m_opac[ti], [n](float v) { return pct(n, std::max(.01f, v)); }, [this, ti](float v, bool) { m_opac[ti] = std::max(.01f, v); }, .05f);
    }
    for (size_t i = 0; i < sl.size(); i++) place(m_ui, sl[i], {L.sliders.x + 6 + float(i) * (half + 6), L.sliders.y + 2, half, 20});
    if (sl.empty()) {
        auto t = text(m_tool == Tool::Hand ? "Arrastra para mover la vista. Dos dedos: zoom y giro" : m_tool == Tool::Picker ? "Toca un color del dibujo" : "Dibuja la zona que quieres seleccionar", 13, L.sliders.w - 20, Dim);
        t->setPosition({L.sliders.cx(), L.sliders.cy()});
        m_ui->addChild(t);
    }

    // Opciones de la herramienta, encima de los deslizadores
    auto cs = chips();
    if (!cs.empty()) {
        float avail = (m_layersOpen ? L.layers.x - L.chips.x : L.chips.w) - 6, gap = 4;
        std::vector<CCNode*> nodes;
        std::vector<float> ws;
        float total = 0;
        for (auto& c : cs) {
            CCNode* n = c.label.empty() ? static_cast<CCNode*>(icon(c.icon, 14)) : c.icon.empty() ? static_cast<CCNode*>(text(c.label, 13)) : iconText(c.icon, c.label, 13, 200);
            nodes.push_back(n);
            ws.push_back(n->getScaledContentWidth() + 12);
            total += ws.back() + gap;
        }
        float k = std::min(1.f, avail / total);
        auto holder = CCNode::create();
        holder->setScale(k);
        holder->setPosition({L.chips.x + 3 + (avail - total * k) / 2, L.chips.y + 1});
        m_ui->addChild(holder, 1);
        float x = 0;
        for (size_t i = 0; i < cs.size(); i++) {
            place(holder, button(ws[i], 21, nodes[i], cs[i].fn, cs[i].active), {x, 0, ws[i], 21});
            x += ws[i] + gap;
        }
    }
    if (m_layersOpen) buildLayers(m_ui);
}

std::vector<PaintLayer::Chip> PaintLayer::chips() {
    std::vector<Chip> v;
    auto toggle = [&](std::string n, bool on, std::function<void()> f) { v.push_back({n, "", on, [this, f] { f(); m_uiDirty = true; }}); };
    if (pending()) {
        v.push_back({"Cancelar", "no", false, [this] { cancelPending(); }});
        if (m_float) {
            auto ed = [this](auto f) { return [this, f] { if (m_float) { f(*m_float); m_floatDirty = m_uiDirty = true; } }; };
            v.push_back({"Voltear", "flip", false, ed([](Floating& f) { f.scaleX = -f.scaleX; })});
            v.push_back({"Vertical", "", false, ed([](Floating& f) { f.scaleY = -f.scaleY; })});
            v.push_back({"90°", "", false, ed([](Floating& f) { f.angle += 1.5707963f; })});
            v.push_back({"Llenar", "full", false, ed([this](Floating& f) {
                f.angle = 0; f.center = {m_doc->w / 2.f, m_doc->h / 2.f};
                float s = std::min(m_doc->w / (f.half().x * 2), m_doc->h / (f.half().y * 2));
                f.scaleX = std::copysign(s, f.scaleX); f.scaleY = std::copysign(s, f.scaleY);
            })});
            v.push_back({"Suave", "", m_float->smooth, ed([](Floating& f) { f.smooth = !f.smooth; })});
            if (m_floatImage) v.push_back({"Calcar", "layers", false, [this] {
                // Imagen como guía al 50% y una capa limpia encima para dibujar
                commitPending();
                m_doc->cur().guide = true;
                m_doc->cur().opacity = .5f;
                m_doc->cur().name = "Guía";
                m_doc->addLayer();
                m_tool = m_lastPaint;
                m_layersOpen = true;
                touchDoc();
                refreshAll();
                notify("Dibuja encima: la guía no pasa al nivel", NotificationIcon::Success);
            }});
        }
        v.push_back({"Aceptar", "ok", true, [this] { commitPending(); m_uiDirty = true; }});
        return v;
    }
    if (isSelect(m_tool)) {
        toggle("Nueva", m_selMode == SelMode::Replace, [this] { m_selMode = SelMode::Replace; });
        toggle("Sumar", m_selMode == SelMode::Add, [this] { m_selMode = SelMode::Add; });
        toggle("Restar", m_selMode == SelMode::Subtract, [this] { m_selMode = SelMode::Subtract; });
        for (auto t : {Tool::Lasso, Tool::RectSel, Tool::EllipseSel, Tool::Wand}) v.push_back({"", info(t).icon, m_tool == t, [this, t] { setTool(t); }});
        v.push_back({"Todo", "", false, [this] { act([this] { m_doc->selectAll(true); }); }});
        v.push_back({"Invertir", "", false, [this] { act([this] { m_doc->invertSelection(); }); }});
    }
    if (m_doc->selection) {
        v.push_back({"Mover", "move", false, [this] { setTool(Tool::Move); }});
        v.push_back({"Borrar", "trash", false, [this] { act([this] { if (m_doc->canPaint()) m_doc->clearLayer(); }); }});
        v.push_back({"Quitar selección", "no", false, [this] { act([this] { m_doc->selectAll(false); }); }});
    }
    if (m_tool == Tool::Fill) {
        toggle(m_fill.gap ? fmt::format("Cerrar huecos: {}", m_fill.gap) : "Cerrar huecos: no", m_fill.gap > 0, [this] { m_fill.gap = (m_fill.gap + 1) % 5; });
        toggle("Todas las capas", m_fill.allLayers, [this] { m_fill.allLayers = !m_fill.allLayers; });
        toggle("Solo zona unida", m_fill.contiguous, [this] { m_fill.contiguous = !m_fill.contiguous; });
    }
    if (m_tool == Tool::Shape) {
        static char const* n[] = {"Línea", "Rectángulo", "Elipse", "Rect. lleno", "Elipse llena"};
        for (int i = 0; i < int(Shape::Count); i++) toggle(n[i], int(m_shape) == i, [this, i] { m_shape = Shape(i); });
    }
    return v;
}

void PaintLayer::buildLayers(CCNode* root) {
    auto& L = m_lay;
    root->addChild(panel(L.layers, {54, 54, 60}), 3);
    auto node = CCNode::create();
    root->addChild(node, 4);
    auto& d = *m_doc;

    // Botones de la izquierda
    struct A { char const* icon; char const* name; std::function<void()> fn; };
    std::vector<A> as{
        {"plus", "Nueva", [this] { act([this] { if (!m_doc->addLayer()) notify("Límite de capas"); }); }},
        {"photo", "Imagen", [this] { importImage(); }},
        {"copy", "Duplicar", [this] { act([this] { if (!m_doc->duplicateLayer()) notify("Límite de capas"); }); }},
        {"up", "Subir", [this] { act([this] { m_doc->moveLayer(m_doc->active, m_doc->active + 1); }); }},
        {"down", "Bajar", [this] { act([this] { m_doc->moveLayer(m_doc->active, m_doc->active - 1); }); }},
        {"merge", "Combinar", [this] { act([this] { if (!m_doc->mergeDown()) notify("No hay capa debajo"); }); }},
        {"flip", "Voltear", [this] { act([this] { m_doc->flipLayer(true); }); }},
        {"trash", "Eliminar", [this] { act([this] { if (!m_doc->removeLayer()) m_doc->clearLayer(); }); }},
    };
    auto ab = L.layerActions();
    float ah = ab.h / as.size();
    for (size_t i = 0; i < as.size(); i++)
        place(node, button(ab.w, ah - 3, iconText(as[i].icon, as[i].name, std::min(12.f, ah - 8), ab.w - 6), as[i].fn), {ab.x, ab.y + ab.h - ah * (i + 1), ab.w, ah - 3});

    // Lista (la capa de arriba primero). Los toques los atiende ccTouch*
    auto lb = L.layerList();
    int n = int(d.layers.size()), vis = L.visibleRows();
    m_layerScroll = std::clamp(m_layerScroll, 0, std::max(0, n - vis));
    for (int k = 0; k < vis && k + m_layerScroll < n; k++) {
        int i = n - 1 - k - m_layerScroll;
        auto& l = d.layers[i];
        Box b{lb.x, lb.y + lb.h - paint::Layout::RowH * (k + 1), lb.w, paint::Layout::RowH - 2};
        node->addChild(panel(b, i == d.active ? Blue : Btn));
        auto eye = icon(l.visible ? "eye" : "eyeoff", 17);
        eye->setPosition({b.x + 14, b.cy()});
        node->addChild(eye, 1);
        auto th = thumbnail(*l.px, 40, paint::Layout::RowH - 6, true);
        th->setPosition({b.x + 50 + (l.clip ? 6 : 0), b.cy()});
        node->addChild(th, 1);
        auto nm = text(l.name, 12, b.w - 80);
        nm->setAnchorPoint({0, .5f});
        nm->setPosition({b.x + 76, b.cy() + 6});
        node->addChild(nm, 1);
        std::string sub = fmt::format("{}% {}", int(std::lround(l.opacity * 100)), blendName(l.blend));
        if (l.guide) sub += " · guía";
        if (l.clip) sub += " · recorte";
        if (l.locked) sub += " · bloq.";
        auto st = text(sub, 9, b.w - 80, i == d.active ? White : Dim);
        st->setAnchorPoint({0, .5f});
        st->setPosition({b.x + 76, b.cy() - 7});
        node->addChild(st, 1);
    }
    if (n > vis) {
        float h = lb.h * vis / n, y = lb.y + lb.h - h - (lb.h - h) * m_layerScroll / (n - vis);
        node->addChild(panel({lb.x + lb.w + 1, y, 2, h}, Dim), 1);
    }

    // Propiedades de la capa activa
    auto pb = L.layerProps();
    auto& c = d.cur();
    auto op = BarSlider::create(pb.w, 18, c.opacity, [](float v) { return pct("Opacidad", v); }, [this](float v, bool end) {
        m_doc->cur().opacity = v;
        m_dirty = {0, 0, m_doc->w, m_doc->h};
        if (end) { touchDoc(); m_uiDirty = true; }
    }, .05f);
    place(node, op, {pb.x, pb.y + 28, pb.w, 18});
    struct T { char const* s; bool on; std::function<void()> fn; };
    std::vector<T> ts{
        {"Mezcla", c.blend != Blend::Normal, [this] { openBlend(); }},
        {"Recorte", c.clip, [this] { act([this] { m_doc->checkpoint(); auto& x = m_doc->cur(); x.clip = !x.clip; }); }},
        {"Alfa", c.alphaLock, [this] { act([this] { m_doc->checkpoint(); auto& x = m_doc->cur(); x.alphaLock = !x.alphaLock; }); }},
        {"Guía", c.guide, [this] { act([this] { m_doc->checkpoint(); auto& x = m_doc->cur(); x.guide = !x.guide; }); }},
        {"Bloq.", c.locked, [this] { act([this] { m_doc->checkpoint(); auto& x = m_doc->cur(); x.locked = !x.locked; }); }},
    };
    float tw = pb.w / ts.size();
    for (size_t i = 0; i < ts.size(); i++) place(node, button(tw - 2, 22, text(ts[i].s, 11, tw - 5), ts[i].fn, ts[i].on), {pb.x + tw * i, pb.y + 1, tw - 2, 22});
}

// ---------------------------------------------------------------- acciones

void PaintLayer::setTool(Tool t) {
    commitPending();
    abortTool();
    m_uiDirty = true;
    if (t == Tool::Text) return openText();
    if (t == Tool::Filter) return openFilters();
    if (t == Tool::Move) {
        m_float = Floating::lift(*m_doc);
        m_floatImage = false;
        if (!m_float) { notify(m_doc->canPaint() ? "La capa está vacía" : "La capa está oculta o bloqueada"); return; }
        m_floatDirty = true;
        return;
    }
    if (isStroke(t) && t != Tool::Eraser) m_lastPaint = t;
    m_tool = t;
}

void PaintLayer::openTools() {
    std::vector<GridItem> v;
    for (int i = 0; i < int(Tool::Count); i++)
        v.push_back({Tools[i].name, icon(Tools[i].icon, 24), int(m_tool) == i, [this, i] { setTool(Tool(i)); }});
    GridPopup::open("Herramientas", std::move(v), 6);
}

void PaintLayer::openBrushes() {
    std::vector<GridItem> v;
    auto& ps = brushPresets();
    for (int i = 0; i < int(ps.size()); i++) {
        Document d(150, 30);
        StrokeOptions o;
        o.preset = i;
        o.size = std::min(11.f, ps[i].defSize);
        o.color = ps[i].glow ? paint::RGBA{90, 170, 255, 255} : paint::RGBA{255, 255, 255, 255};
        Stroke s(d, o);
        s.begin({10, 15});
        for (int k = 1; k <= 26; k++) s.move({10 + k * 5.f, 15 + 7 * std::sin(k * .24f)});
        s.end();
        v.push_back({ps[i].name, thumbnail(d.flatten(), 110, 22, false), m_brush == i, [this, i] {
            m_brush = i;
            m_sizes[int(Tool::Brush)] = brushPresets()[i].defSize;
            setTool(Tool::Brush);
        }});
    }
    GridPopup::open("Pinceles", std::move(v), 3, true);
}

void PaintLayer::openMenu() {
    commitPending();
    GridPopup::open("Menú", {
        {"Mis dibujos", icon("folder", 22), false, [this] { openGallery(); }},
        {"Nuevo lienzo", icon("plus", 22), false, [this] { openNewCanvas(); }},
        {"Importar imagen", icon("photo", 22), false, [this] { importImage(); }},
        {"Importar animación", icon("filter", 22), false, [this] { importAnimation(); }},
        {"Chat con Claude", icon("text", 22), false, [this] { link::ready() ? chat::open(m_lel) : openLink(); }},
        {"Video o imagen a Claude", icon("photo", 22), false, [this] { link::ready() ? chat::attach(m_lel) : openLink(); }},
        {"Nivel de Claude", icon("place", 22), false, [this] { openLink(); }},
        {"Nivel en vivo", icon("hand", 22), autotest::active(m_lel), [this] { toggleAuto(); }},
        {"Enviar a Claude", icon("up", 22), false, [this] { sendLevel(); }},
        {"Nota a Claude", icon("text", 22), false, [this] { sendNote(); }},
        {"Referencia por ID", icon("photo", 22), false, [this] { sendID(); }},
        {"Vaciar nivel mío", icon("trash", 22), false, [this] { blankLevel(); }},
        {"Actualizar mod", icon("down", 22), false, [this] { if (!link::ready()) return openLink(); notify("Buscando...", NotificationIcon::Loading); update::check(true); }},
        {"Guardar PNG", icon("save", 22), false, [this] { exportPNG(); }},
        {"Pasar al nivel", icon("place", 22), false, [this] { openExport(); }},
        {"Centrar vista", icon("full", 22), false, [this] { resetView(); }},
        {"Voltear lienzo", icon("flip", 22), false, [this] { act([this] { m_doc->flipCanvas(true); }); }},
        {"Vaciar capa", icon("trash", 22), false, [this] { act([this] { if (m_doc->canPaint()) m_doc->clearLayer(); }); }},
        {"Cambiar nombre", icon("text", 22), false, [this] {
            InputPopup::open("Nombre del dibujo", s_name, [this](std::string n) {
                std::string ok;
                for (char c : n) if (!strchr("/\\:*?\"<>|.\n", c)) ok += c;
                if (ok.empty() || ok == s_name) return;
                std::error_code ec;
                if (std::filesystem::exists((folder() / (ok + ".gdip")).string(), ec)) { notify("Ya existe un dibujo con ese nombre", NotificationIcon::Error); return; }
                auto old = folder() / (s_name + ".gdip");
                s_name = ok;
                save();
                if (!m_changed) std::filesystem::remove(old.string(), ec); // solo si se guardó con el nombre nuevo
                notify("Guardado como " + ok);
            });
        }},
        {"Ayuda", icon("hand", 22), false, [] {
            createQuickPopup("Ayuda",
                "<cy>1 dedo</c>: dibujar\n<cy>2 dedos</c>: zoom, mover y girar\n<cy>Toque con 2 dedos</c>: deshacer\n<cy>Toque con 3 dedos</c>: rehacer\n"
                "<cg>Imagen + Calcar</c>: dibuja sobre una foto\n<cg>Ojo</c>: ver el nivel detras", "OK", nullptr, nullptr);
        }},
    }, 5);
}

void PaintLayer::openStabilizer() {
    std::vector<GridItem> v;
    for (int i = 0; i <= 10; i++) v.push_back({i ? std::to_string(i) : "No", nullptr, m_stab == i, [this, i] { m_stab = i; Mod::get()->setSavedValue("stab", i); m_uiDirty = true; }});
    GridPopup::open("Estabilizador del trazo", std::move(v), 6);
}

void PaintLayer::openSymmetry() {
    static char const* n[] = {"No", "Espejo vertical", "Espejo horizontal", "Cuatro partes", "Mandala 6", "Mandala 8"};
    std::vector<GridItem> v;
    for (int i = 0; i < int(Symmetry::Count); i++) v.push_back({n[i], nullptr, m_sym == i, [this, i] { m_sym = Symmetry::Mode(i); m_uiDirty = true; }});
    GridPopup::open("Regla de simetría", std::move(v), 3, true);
}

void PaintLayer::openBlend() {
    std::vector<GridItem> v;
    for (int i = 0; i < int(Blend::Count); i++)
        v.push_back({blendName(Blend(i)), nullptr, int(m_doc->cur().blend) == i, [this, i] { act([this, i] { m_doc->checkpoint(); m_doc->cur().blend = Blend(i); }); }});
    GridPopup::open("Modo de mezcla", std::move(v), 4, true);
}

void PaintLayer::openFilters() {
    if (!m_doc->canPaint()) return notify("La capa está oculta o bloqueada");
    std::vector<GridItem> v;
    for (int i = 0; i < int(Filter::Count); i++) v.push_back({filterInfo(Filter(i)).name, nullptr, false, [this, i] {
        commitPending();
        m_doc->checkpoint();
        m_before = m_doc->cur().px;
        m_filter = std::make_unique<Filter>(Filter(i));
        m_fa = filterInfo(Filter(i)).defA;
        m_fb = filterInfo(Filter(i)).defB;
        m_filterDirty = m_uiDirty = true;
    }});
    GridPopup::open("Filtros", std::move(v), 3, true);
}

void PaintLayer::openColor() {
    ColorPopup::open(m_color, m_recent, [this](paint::RGBA c) { setColor(c); });
}

void PaintLayer::setColor(paint::RGBA c) {
    c.a = 255;
    m_color = c;
    std::erase(m_recent, c);
    m_recent.insert(m_recent.begin(), c);
    if (m_recent.size() > 14) m_recent.pop_back();
    Mod::get()->setSavedValue("color", int(c.r) << 16 | int(c.g) << 8 | int(c.b));
    m_filterDirty = m_uiDirty = true;
}

void PaintLayer::pickAt(Vec p) {
    int x = int(std::floor(p.x)), y = int(std::floor(p.y));
    if (!m_comp.in(x, y) || !m_comp.at(x, y).a) return;
    auto c = m_comp.at(x, y);
    c.a = 255;
    if (!(c == m_color)) { m_color = c; m_uiDirty = true; }
}

void PaintLayer::openText() {
    InputPopup::open("Texto", "", [this](std::string s) {
        // El juego dibuja el texto en una textura y se leen sus píxeles
        auto l = Label::create(s, "geode.loader/mdFontB.fnt");
        auto size = l->getContentSize();
        if (size.width < 1 || size.height < 1) return;
        float k = std::min(1.f, 500 / size.width);
        l->setScale(k);
        l->setAnchorPoint({0, 0});
        l->setPosition({2, 2});
        auto rt = CCRenderTexture::create(int(size.width * k) + 4, int(size.height * k) + 4);
        if (!rt) return notify("No se pudo crear el texto", NotificationIcon::Error);
        rt->beginWithClear(0, 0, 0, 0);
        l->visit();
        rt->end();
        auto ci = rt->newCCImage(true);
        if (!ci) return notify("No se pudo crear el texto", NotificationIcon::Error);
        Image img(ci->getWidth(), ci->getHeight());
        auto d = ci->getData();
        for (size_t i = 0; i < img.px.size(); i++) img.px[i] = {m_color.r, m_color.g, m_color.b, d[i * 4 + 3]};
        ci->release();
        commitPending();
        if (!m_doc->addLayer()) return notify("Límite de capas");
        m_doc->cur().name = "Texto";
        float sc = std::min(m_doc->w * .7f / img.w, m_doc->h * .5f / img.h);
        m_float = Floating::place(*m_doc, std::move(img), sc);
        m_floatImage = false;
        m_floatDirty = m_uiDirty = true;
    });
}

void PaintLayer::importImage() {
    commitPending();
    file::FilePickOptions opt;
    opt.filters.push_back({"Imágenes", {"*.png", "*.jpg", "*.jpeg", "*.webp"}});
    async::spawn(file::pick(file::PickMode::OpenFile, std::move(opt)), [self = Ref(this)](file::PickResult res) {
        if (!self->getParent()) return;
        if (res.isErr()) return self->notify("No se pudo abrir el selector de archivos", NotificationIcon::Error);
        auto path = res.unwrap();
        if (!path) return; // cancelado
        auto data = file::readBinary(*path);
        if (data.isErr()) return self->notify("No se pudo leer la imagen", NotificationIcon::Error);
        auto v = std::move(data).unwrap();
        self->importBytes({v.begin(), v.end()});
    });
}

void PaintLayer::importAnimation() {
    commitPending();
    async::spawn(file::pick(file::PickMode::OpenFile, {}), [self = Ref(this)](file::PickResult res) {
        if (!self->getParent()) return;
        if (res.isErr()) return self->notify("No se pudo abrir el selector de archivos", NotificationIcon::Error);
        auto path = res.unwrap();
        if (!path) return;
        auto data = file::readBinary(*path);
        if (data.isErr()) return self->notify("No se pudo leer el archivo", NotificationIcon::Error);
        auto bytes = std::move(data).unwrap();
        self->placeText({bytes.begin(), bytes.end()}, "archivo");
    });
}

void PaintLayer::placeText(std::string data, std::string source) {
    auto txt = std::make_shared<std::string>(std::move(data));
    AnimInfo a;
    if (!readAnim(*txt, a)) return notify("No es una animación .gdanim", NotificationIcon::Error);
    createQuickPopup("Animacion",
        fmt::format("Se pondran <cy>{}</c> objetos ({:.1f} s) al comienzo del nivel.\nUsa un <cg>nivel vacio</c>, velocidad normal y modo clasico.\nPuede tardar un poco.", a.objects, a.seconds),
        "Cancelar", "Colocar", [self = Ref(this), txt, a, source](auto, bool yes) {
            if (!yes || !self->getParent()) return;
            auto r = level::placeAnim(self->m_lel, a);
            if (r.isErr()) return self->notify(r.unwrapErr(), NotificationIcon::Error);
            link::follow(self->m_lel->m_level, source);
            self->notify(fmt::format("{} objetos colocados. Prueba el nivel desde el inicio", r.unwrap()), NotificationIcon::Success);
            if (link::ready()) link::song(self->m_lel->m_level, source, [](Result<link::Song> r) {
                if (r.isErr()) return Notification::create(r.unwrapErr(), NotificationIcon::Error)->show();
                if (r.unwrap() == link::Song::Set) Notification::create("Audio puesto en el nivel", NotificationIcon::Success)->show();
                if (r.unwrap() == link::Song::Kept) Notification::create("Se dejo la cancion que ya tenia el nivel", NotificationIcon::Info)->show();
            });
            self->closeEditor();
        });
}

void PaintLayer::sendLevel() {
    if (!link::ready()) return openLink();
    if (!m_lel->m_objects->count()) return notify("El nivel está vacío", NotificationIcon::Info);
    notify("Enviando el nivel...", NotificationIcon::Loading);
    link::share(m_lel->m_level, m_lel->getLevelString(), "editor", [self = Ref(this)](bool ok) {
        if (self->getParent()) self->notify(ok ? "Nivel enviado" : "No se pudo enviar", ok ? NotificationIcon::Success : NotificationIcon::Error);
    });
}

void PaintLayer::sendNote() {
    if (!link::ready()) return openLink();
    // La nota va con el punto del nivel que se está viendo
    InputPopup::open("Nota sobre esta parte del nivel", "", [self = Ref(this), at = level::viewCenter(m_lel)](std::string t) {
        if (!self->getParent()) return;
        link::note(self->m_lel->m_level, t, at, [self](bool ok) {
            if (self->getParent()) self->notify(ok ? "Nota enviada" : "No se pudo enviar", ok ? NotificationIcon::Success : NotificationIcon::Error);
        });
    });
}

void PaintLayer::sendID() {
    if (!link::ready()) return openLink();
    InputPopup::open("ID del nivel de referencia", "", [self = Ref(this)](std::string t) {
        if (!self->getParent()) return;
        auto id = numFromString<int>(t).unwrapOr(0);
        if (id <= 0) return self->notify("Escribe solo el número del nivel", NotificationIcon::Error);
        self->notify("Descargando el nivel...", NotificationIcon::Loading);
        link::shareByID(id, [self](Result<> r) {
            if (self->getParent()) self->notify(r.isOk() ? "Referencia enviada" : r.unwrapErr(), r.isOk() ? NotificationIcon::Success : NotificationIcon::Error);
        });
    });
}

void PaintLayer::blankLevel() {
    InputPopup::open("ID de tu nivel publicado", "", [self = Ref(this)](std::string t) {
        if (!self->getParent()) return;
        auto id = numFromString<int>(t).unwrapOr(0);
        if (id <= 0) return self->notify("Escribe solo el número del nivel", NotificationIcon::Error);
        self->notify("Buscando el nivel...", NotificationIcon::Loading);
        link::blank(id, [self](Result<> r) {
            if (r.isErr()) { if (self->getParent()) self->notify(r.unwrapErr(), NotificationIcon::Error); return; }
            FLAlertLayer::create("Listo", "En <cy>tus niveles</c> hay uno casi vacio con el mismo nombre.\nPasatelo una vez y subelo: <cg>reemplaza al publicado</c>. Hasta entonces no cambia nada.", "OK")->show();
        });
    });
}

void PaintLayer::dismiss() { if (s_open) s_open->closeEditor(); }
bool PaintLayer::isOpen() { return s_open; }

void PaintLayer::toggleAuto() {
    if (!link::ready()) return openLink();
    auto begin = [this](bool play) {
        createQuickPopup(play ? "Autoprueba" : "En vivo",
            std::string("Este nivel traera el <cy>ultimo nivel del servidor</c>") + (play ? ", lo jugara solo y enviara capturas y resultados." : " y se actualizara cuando Claude lo cambie.") +
                "\nCada version <cr>reemplaza todo el nivel</c>. Si hay algo tuyo, antes guarda <cg>una copia</c> en tus niveles.",
            "Cancelar", "Activar", [self = Ref(this), play](auto, bool yes) {
                if (!yes || !self->getParent()) return;
                autotest::start(self->m_lel, play);
                self->closeEditor();
            });
    };
    std::vector<GridItem> v{{"En vivo: tú lo juegas", nullptr, false, [begin] { begin(false); }}, {"Autoprueba: juega solo", nullptr, false, [begin] { begin(true); }}};
    if (autotest::active(m_lel)) v.push_back({"Apagar", nullptr, false, [this] { autotest::stop(m_lel); notify("Apagado", NotificationIcon::Info); }});
    GridPopup::open("Nivel en vivo", std::move(v), 1, true);
}

void PaintLayer::openLink() {
    commitPending();
    if (!link::ready()) {
        createQuickPopup("Conexion", "Pon la <cy>direccion</c> (https) y la <cy>clave</c> de tu servidor en los ajustes del mod.", "Cancelar", "Ajustes",
            [](auto, bool yes) { if (yes) openSettingsPopup(Mod::get()); });
        return;
    }
    notify("Buscando niveles...", NotificationIcon::Loading);
    link::list([self = Ref(this)](Result<std::vector<link::Item>> res) {
        if (!self->getParent()) return;
        if (res.isErr()) return self->notify(res.unwrapErr(), NotificationIcon::Error);
        auto items = res.unwrap();
        if (items.empty()) return self->notify("Todavía no hay niveles en el servidor", NotificationIcon::Info);
        std::vector<GridItem> v;
        for (auto& it : items) {
            if (v.size() == 8) break;
            v.push_back({it.name.substr(0, it.name.size() - 7), nullptr, v.empty(), [self, name = it.name] {
                if (!self->getParent()) return;
                // Se confirma antes de descargar y se cierra el menú: la descarga va con el editor y no se pierde
                createQuickPopup("Nivel de Claude",
                    "Se pondra <cy>" + name.substr(0, name.size() - 7) + "</c> y <cr>reemplazara todo este nivel</c>.\nSi hay algo tuyo, antes guarda <cg>una copia</c> en tus niveles.",
                    "Cancelar", "Poner", [self, name](auto, bool yes) {
                        if (!yes || !self->getParent()) return;
                        autotest::bring(self->m_lel, name);
                        self->closeEditor();
                    });
            }});
        }
        GridPopup::open("Niveles de Claude", std::move(v), 2, true);
    });
}

void PaintLayer::importBytes(std::vector<uint8_t> data) {
    auto ci = new CCImage();
    bool ok = ci->initWithImageData(data.data(), int(data.size()));
    int w = ok ? ci->getWidth() : 0, h = ok ? ci->getHeight() : 0;
    if (!ok || w < 1 || h < 1 || !ci->getData()) {
        ci->release();
        return notify("Formato no compatible: usa PNG o JPG", NotificationIcon::Error);
    }
    // Las fotos se reducen al leerlas: máximo el doble del lienzo
    float k = std::min({1.f, m_doc->w * 2.f / w, m_doc->h * 2.f / h});
    int n = ci->hasAlpha() ? 4 : 3;
    Image img(w, h);
    auto d = ci->getData();
    for (size_t i = 0; i < img.px.size(); i++) {
        auto s = d + i * n;
        paint::RGBA p{s[0], s[1], s[2], n == 4 ? s[3] : uint8_t(255)};
        if (n == 4 && ci->isPremultipliedAlpha() && p.a && p.a < 255) {
            p.r = u8(p.r * 255.f / p.a); p.g = u8(p.g * 255.f / p.a); p.b = u8(p.b * 255.f / p.a);
        }
        img.px[i] = p;
    }
    ci->release();
    if (k < 1) img = resize(img, std::max(1, int(w * k)), std::max(1, int(h * k)));
    commitPending();
    if (!m_doc->addLayer()) return notify("Límite de capas");
    m_doc->cur().name = "Imagen";
    float sc = std::min(float(m_doc->w) / img.w, float(m_doc->h) / img.h);
    m_float = Floating::place(*m_doc, std::move(img), sc);
    m_floatImage = true;
    m_floatDirty = m_uiDirty = true;
    m_layersOpen = false;
}

void PaintLayer::exportPNG() {
    save();
    auto name = s_name + ".png";
    file::FilePickOptions opt;
    opt.defaultPath = asp::fs::Path(name);
    opt.filters.push_back({"PNG", {"*.png"}});
    auto png = encodePNG(m_doc->flatten());
    async::spawn(file::pick(file::PickMode::SaveFile, std::move(opt)), [self = Ref(this), png = std::move(png)](file::PickResult res) {
        if (res.isOk() && !res.unwrap()) return;
        if (res.isErr() || file::writeBinary(*res.unwrap(), png).isErr()) return self->notify("No se pudo guardar el PNG", NotificationIcon::Error);
        self->notify("PNG guardado", NotificationIcon::Success);
    });
}

void PaintLayer::openExport() {
    commitPending();
    auto img = m_doc->flattenForExport();
    if (std::none_of(img.px.begin(), img.px.end(), [](paint::RGBA p) { return p.a > 0; })) return notify("Primero dibuja algo");
    // Correspondencia entre lo que se ve en pantalla y el nivel de detrás
    auto ol = m_lel->m_objectLayer;
    auto c = ol->convertToNodeSpace(m_canvas->getPosition());
    auto e = ol->convertToNodeSpace(m_canvas->getPosition() + CCPoint{m_canvas->getScale(), 0});
    ExportPopup::open(m_lel, std::move(img), c, ccpDistance(c, e), [this] { closeEditor(); });
}

void PaintLayer::doUndo() {
    if (pending()) return cancelPending();
    abortTool();
    if (!m_doc->undo()) return;
    if (m_doc->w != m_comp.w || m_doc->h != m_comp.h) { rebuildCanvas(); resetView(); }
    touchDoc();
    refreshAll();
}

void PaintLayer::doRedo() {
    if (pending()) return;
    abortTool();
    if (!m_doc->redo()) return;
    if (m_doc->w != m_comp.w || m_doc->h != m_comp.h) { rebuildCanvas(); resetView(); }
    touchDoc();
    refreshAll();
}

bool PaintLayer::commitPending() {
    if (!pending()) return false;
    if (m_float) m_float->render(*m_doc);
    if (m_filter) applyFilter(*m_doc, *m_before, *m_filter, m_fa, m_fb, m_color);
    m_float.reset(); m_filter.reset(); m_before.reset();
    m_floatDirty = m_filterDirty = false;
    touchDoc();
    refreshAll();
    return true;
}

void PaintLayer::cancelPending() {
    if (m_float) m_float->cancel(*m_doc);
    if (m_filter) { m_doc->cur().px = m_before; m_doc->discardCheckpoint(); }
    m_float.reset(); m_filter.reset(); m_before.reset();
    m_floatDirty = m_filterDirty = false;
    refreshAll();
}

void PaintLayer::closeEditor() {
    commitPending();
    abortTool();
    save();
    auto mod = Mod::get();
    mod->setSavedValue("brush", m_brush);
    mod->setSavedValue("size", double(m_sizes[int(Tool::Brush)]));
    setKeypadEnabled(false);
    setTouchEnabled(false);
    unscheduleUpdate();
    s_open = nullptr;
    removeFromParent();
}

void PaintLayer::keyBackClicked() {
    if (m_full) m_full = false;
    else if (pending()) return cancelPending();
    else if (m_layersOpen) m_layersOpen = false;
    else return closeEditor();
    m_uiDirty = true;
}

// ---------------------------------------------------------------- archivos

asp::fs::Path PaintLayer::folder() {
    auto p = Mod::get()->getSaveDir() / "dibujos";
    (void)file::createDirectoryAll(p);
    return p;
}

void PaintLayer::save() {
    if (s_name.empty() || !m_doc) return;
    m_idle = 0;
    auto r = file::writeBinarySafe(folder() / (s_name + ".gdip"), saveProject(*m_doc));
    m_changed = r.isErr();
    if (r.isErr()) { log::error("No se pudo guardar el dibujo"); notify("No se pudo guardar el dibujo", NotificationIcon::Error); }
    else Mod::get()->setSavedValue("last", s_name);
}

void PaintLayer::loadNamed(std::string name) {
    auto data = file::readBinary(folder() / (name + ".gdip"));
    std::unique_ptr<Document> d;
    if (data.isOk()) { auto& v = data.unwrap(); d = loadProject(v.data(), v.size()); }
    if (!d) { if (m_doc) notify("No se pudo abrir el dibujo", NotificationIcon::Error); return; }
    s_doc = std::move(d);
    s_name = name;
    Mod::get()->setSavedValue("last", s_name);
}

static std::vector<std::string> listDocs(std::string const& dir) {
    std::vector<std::pair<std::filesystem::file_time_type, std::string>> v;
    std::error_code ec;
    for (auto it = std::filesystem::directory_iterator(dir, ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec))
        if (it->path().extension() == ".gdip") v.push_back({it->last_write_time(ec), it->path().stem().string()});
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first > b.first; });
    std::vector<std::string> o;
    for (auto& p : v) o.push_back(p.second);
    return o;
}

void PaintLayer::newDoc(int w, int h) {
    auto all = listDocs(folder().string());
    int n = 1;
    while (std::find(all.begin(), all.end(), fmt::format("Dibujo {}", n)) != all.end()) n++;
    s_doc = std::make_shared<Document>(w, h);
    s_name = fmt::format("Dibujo {}", n);
}

void PaintLayer::openNewCanvas() {
    struct S { char const* n; int w, h; };
    std::vector<GridItem> v;
    for (auto s : {S{"Icono 32×32", 32, 32}, {"Pixel art 64×64", 64, 64}, {"Pixel art 128×72", 128, 72}, {"Cuadrado 128", 128, 128}, {"Normal 256×144", 256, 144},
                   {"Cuadrado 256", 256, 256}, {"Vertical 144×256", 144, 256}, {"Detallado 384×216", 384, 216}, {"Grande 512×288", 512, 288}})
        v.push_back({s.n, nullptr, false, [this, s] {
            save();
            newDoc(s.w, s.h);
            m_doc = s_doc;
            rebuildCanvas();
            resetView();
            touchDoc();
            refreshAll();
        }});
    GridPopup::open("Nuevo lienzo (el actual se guarda)", std::move(v), 3, true);
}

void PaintLayer::openGallery(int page) {
    save();
    auto all = listDocs(folder().string());
    int const per = 8;
    int pages = std::max(1, (int(all.size()) + per - 1) / per);
    page = std::clamp(page, 0, pages - 1);
    std::vector<GridItem> v;
    for (int i = page * per; i < std::min(int(all.size()), (page + 1) * per); i++) {
        auto name = all[size_t(i)];
        CCNode* pic = nullptr;
        if (auto data = file::readBinary(folder() / (name + ".gdip")); data.isOk())
            if (auto d = loadProject(data.unwrap().data(), data.unwrap().size())) pic = thumbnail(d->flatten(), 66, 30, true);
        v.push_back({name, pic ? pic : icon("no", 20), name == s_name, [this, name] {
            if (name == s_name) return;
            loadNamed(name);
            m_doc = s_doc;
            rebuildCanvas();
            resetView();
            refreshAll();
        }});
    }
    if (page > 0) v.push_back({"Anteriores", icon("up", 20), false, [this, page] { openGallery(page - 1); }});
    if (page < pages - 1) v.push_back({"Más dibujos", icon("down", 20), false, [this, page] { openGallery(page + 1); }});
    v.push_back({"Eliminar actual", icon("trash", 20), false, [this] {
        createQuickPopup("Eliminar", fmt::format("Se borrara <cr>{}</c> para siempre.", s_name), "No", "Eliminar", [this](auto, bool yes) {
            if (!yes) return;
            std::error_code ec;
            std::filesystem::remove((folder() / (s_name + ".gdip")).string(), ec);
            s_doc.reset();
            for (auto& n : listDocs(folder().string())) { loadNamed(n); if (s_doc) break; }
            if (!s_doc) newDoc(256, 144);
            m_doc = s_doc;
            m_changed = false;
            rebuildCanvas();
            resetView();
            refreshAll();
        });
    }});
    GridPopup::open("Mis dibujos", std::move(v), 5);
}

// ---------------------------------------------------------------- toques

void PaintLayer::registerWithTouchDispatcher() { CCTouchDispatcher::get()->addTargetedDelegate(this, -500, true); }

bool PaintLayer::overUI(CCPoint p) const {
    if (m_full) return false;
    auto& L = m_lay;
    return p.y < L.sliders.y + L.sliders.h || p.y >= L.top.y || (m_layersOpen && L.layers.has(p.x, p.y));
}

StrokeOptions PaintLayer::strokeOptions() const {
    StrokeOptions o;
    int t = int(m_tool);
    o.kind = m_tool == Tool::Eraser ? StrokeKind::Erase : m_tool == Tool::Smudge ? StrokeKind::Smudge : m_tool == Tool::Blur ? StrokeKind::Blur
        : m_tool == Tool::Liquify ? StrokeKind::Liquify : StrokeKind::Paint;
    // el borrador es duro, o de píxel si se dibuja en píxel
    o.preset = m_tool == Tool::Brush || (m_tool == Tool::Eraser && brushPresets()[m_brush].pixel) ? m_brush : 0;
    o.size = m_sizes[t];
    o.opacity = m_opac[t];
    o.color = m_color;
    o.stabilizer = m_stab;
    o.symmetry = {m_sym, {m_doc->w / 2.f, m_doc->h / 2.f}};
    return o;
}

bool PaintLayer::ccTouchBegan(CCTouch* t, CCEvent*) {
    auto p = t->getLocation();
    if (m_layersOpen && !m_full && m_fingers.empty() && m_lay.layerList().has(p.x, p.y)) {
        m_dragList = true;
        m_listMoved = false;
        m_listStart = p.y;
        m_listScroll0 = m_layerScroll;
    } else if (overUI(p)) return true; // la interfaz tapa el lienzo
    m_fingers.push_back({t->getID(), p, p, p});
    if (m_dragList) return true;
    int n = int(m_fingers.size());
    if (n == 1) {
        m_maxFingers = 1;
        m_touchTime = m_travel = 0;
        startTool(toCanvas(p));
    } else {
        m_maxFingers = std::max(m_maxFingers, n);
        abortTool(); // llegó otro dedo: era un gesto, no un trazo
        for (auto& f : m_fingers) f.prev = f.now;
    }
    return true;
}

void PaintLayer::ccTouchMoved(CCTouch* t, CCEvent*) {
    auto it = std::find_if(m_fingers.begin(), m_fingers.end(), [&](auto& f) { return f.id == t->getID(); });
    if (it == m_fingers.end()) return;
    it->now = t->getLocation();
    if (m_dragList) {
        float dy = it->now.y - m_listStart;
        if (std::fabs(dy) > 8) m_listMoved = true;
        int s = std::clamp(m_listScroll0 + int(std::lround(dy / paint::Layout::RowH)), 0, std::max(0, int(m_doc->layers.size()) - m_lay.visibleRows()));
        if (m_listMoved && s != m_layerScroll) { m_layerScroll = s; m_uiDirty = true; }
        return;
    }
    m_travel = std::max(m_travel, ccpDistance(it->now, it->start));
    if (m_fingers.size() >= 2) return pinch();
    if (m_maxFingers == 1) moveTool(toCanvas(it->now));
    it->prev = it->now;
}

void PaintLayer::ccTouchEnded(CCTouch* t, CCEvent*) {
    auto it = std::find_if(m_fingers.begin(), m_fingers.end(), [&](auto& f) { return f.id == t->getID(); });
    if (it == m_fingers.end()) return;
    auto p = t->getLocation();
    m_fingers.erase(it);
    if (m_dragList) {
        if (!m_fingers.empty()) return;
        m_dragList = false;
        if (m_listMoved) return;
        auto lb = m_lay.layerList();
        int k = int((lb.y + lb.h - p.y) / paint::Layout::RowH), i = int(m_doc->layers.size()) - 1 - k - m_layerScroll;
        if (!lb.has(p.x, p.y) || k >= m_lay.visibleRows() || i < 0 || i >= int(m_doc->layers.size())) return;
        commitPending();
        if (p.x < lb.x + 28) { m_doc->checkpoint(); m_doc->layers[i].visible = !m_doc->layers[i].visible; }
        else m_doc->active = i;
        touchDoc();
        refreshAll();
        return;
    }
    if (m_maxFingers == 1) { endTool(toCanvas(p)); return; }
    for (auto& f : m_fingers) f.prev = f.now;
    if (m_fingers.empty()) {
        // Toque corto sin mover: 2 dedos deshace, 3 rehace
        if (m_touchTime < .35f && m_travel < 12) { if (m_maxFingers == 2) doUndo(); else if (m_maxFingers == 3) doRedo(); }
        float r = m_canvas->getRotation();
        if (std::fabs(r) < 6) m_canvas->setRotation(0);
        if (m_float) m_uiDirty = true;
        m_maxFingers = 0;
    }
}

void PaintLayer::ccTouchCancelled(CCTouch* t, CCEvent*) {
    std::erase_if(m_fingers, [&](auto& f) { return f.id == t->getID(); });
    abortTool();
    if (m_fingers.empty()) { m_dragList = false; m_maxFingers = 0; }
}

void PaintLayer::pinch() {
    auto &f = m_fingers[0], &g = m_fingers[1];
    if (m_travel < 5) return; // no confundir con el toque de deshacer
    if (m_float) {
        Vec a0 = toCanvas(f.prev), b0 = toCanvas(g.prev), a1 = toCanvas(f.now), b1 = toCanvas(g.now);
        Vec d0 = b0 - a0, d1 = b1 - a1, c0 = (a0 + b0) * .5f, c1 = (a1 + b1) * .5f;
        float s = d0.len() > 1 ? std::clamp(d1.len() / d0.len(), .5f, 2.f) : 1, r = std::atan2(d1.y, d1.x) - std::atan2(d0.y, d0.x);
        Vec o = m_float->center - c0;
        m_float->center = c1 + Vec{o.x * std::cos(r) - o.y * std::sin(r), o.x * std::sin(r) + o.y * std::cos(r)} * s;
        m_float->scaleX *= s; m_float->scaleY *= s; m_float->angle += r;
        m_floatDirty = true;
    } else {
        CCPoint d0 = g.prev - f.prev, d1 = g.now - f.now, c0 = (f.prev + g.prev) / 2, c1 = (f.now + g.now) / 2;
        float l0 = ccpLength(d0), cur = m_canvas->getScale();
        float z = std::clamp(cur * (l0 > 1 ? ccpLength(d1) / l0 : 1), .1f, 60.f), s = z / cur;
        float r = std::atan2(d1.y, d1.x) - std::atan2(d0.y, d0.x);
        CCPoint o = m_canvas->getPosition() - c0;
        m_canvas->setPosition(c1 + CCPoint{o.x * std::cos(r) - o.y * std::sin(r), o.x * std::sin(r) + o.y * std::cos(r)} * s);
        m_canvas->setScale(z);
        float deg = std::remainder(m_canvas->getRotation() - r * 57.29578f, 360.f);
        m_canvas->setRotation(deg);
    }
    f.prev = f.now;
    g.prev = g.now;
}

void PaintLayer::startTool(Vec p) {
    m_a = m_b = p;
    m_toolActive = true;
    if (m_filter) { m_toolActive = false; return; }
    if (m_float) return;
    if (m_tool == Tool::Picker) return pickAt(p);
    if (m_tool == Tool::Lasso) { m_path = {p}; return; }
    if (!isStroke(m_tool) && m_tool != Tool::Shape) return;
    if (!m_doc->canPaint()) {
        m_toolActive = false;
        notify(m_doc->cur().visible ? "La capa está bloqueada" : "La capa está oculta");
        return;
    }
    if (m_tool == Tool::Shape) {
        m_doc->checkpoint();
        m_before = m_doc->cur().px;
        m_shapeDirty = true;
        return;
    }
    m_stroke = std::make_unique<Stroke>(*m_doc, strokeOptions());
    m_stroke->begin(p);
}

void PaintLayer::moveTool(Vec p) {
    if (!m_toolActive) return;
    if (m_float) { m_float->center = m_float->center + (p - m_b); m_b = p; m_floatDirty = true; return; }
    if (m_stroke) return m_stroke->move(p);
    if (m_tool == Tool::Hand) {
        auto& f = m_fingers[0];
        m_canvas->setPosition(m_canvas->getPosition() + f.now - f.prev);
        return;
    }
    m_b = p;
    if (m_tool == Tool::Picker) pickAt(p);
    else if (m_tool == Tool::Shape) m_shapeDirty = true;
    else if (m_tool == Tool::Lasso && (p - m_path.back()).len() > .7f) m_path.push_back(p);
}

void PaintLayer::endTool(Vec p) {
    m_maxFingers = 0;
    if (!m_toolActive) return;
    m_toolActive = false;
    if (m_float) return;
    m_uiDirty = true;
    if (m_stroke) {
        m_stroke->move(p);
        m_stroke->end();
        m_dirty.add(m_stroke->takeDirty());
        m_stroke.reset();
        if (m_tool == Tool::Brush && (m_recent.empty() || !(m_recent[0] == m_color))) setColor(m_color);
        return touchDoc();
    }
    int x = int(std::floor(p.x)), y = int(std::floor(p.y)), w = m_doc->w, h = m_doc->h;
    bool drag = (m_b - m_a).len() > 1.5f;
    switch (m_tool) {
        case Tool::Shape:
            m_b = p;
            drawShape(*m_doc, *m_before, m_shape, m_a, m_b, m_sizes[int(Tool::Shape)], m_color, m_opac[int(Tool::Shape)], !brushPresets()[m_brush].pixel);
            m_before.reset();
            m_shapeDirty = false;
            break;
        case Tool::Fill: {
            if (!m_doc->canPaint()) return notify("La capa está oculta o bloqueada");
            if (x < 0 || y < 0 || x >= w || y >= h) return;
            auto o = m_fill;
            o.color = m_color;
            bucketFill(*m_doc, x, y, o);
            break;
        }
        case Tool::Picker: setColor(m_color); return;
        case Tool::Wand:
            if (x < 0 || y < 0 || x >= w || y >= h) return;
            selectMask(*m_doc, floodMask(*m_doc, x, y, m_fill), m_selMode);
            break;
        case Tool::Lasso:
            if (m_path.size() > 2) selectMask(*m_doc, polygonMask(w, h, m_path), m_selMode);
            m_path.clear();
            break;
        case Tool::RectSel: if (drag) selectMask(*m_doc, rectMask(w, h, m_a, m_b), m_selMode); break;
        case Tool::EllipseSel: if (drag) selectMask(*m_doc, ellipseMask(w, h, m_a, m_b), m_selMode); break;
        default: return;
    }
    touchDoc();
    refreshAll();
}

void PaintLayer::abortTool() {
    if (m_stroke) { m_stroke->cancel(); m_dirty.add(m_stroke->takeDirty()); m_stroke.reset(); }
    if (m_toolActive && m_tool == Tool::Shape && m_before && !m_filter) {
        m_doc->cur().px = m_before;
        m_doc->discardCheckpoint();
        m_before.reset();
        m_shapeDirty = false;
        m_dirty = {0, 0, m_doc->w, m_doc->h};
    }
    m_path.clear();
    m_toolActive = false;
}

} // namespace ui
