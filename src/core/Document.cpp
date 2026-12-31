#include "Document.hpp"
#include <set>

namespace paint {

char const* blendName(Blend b) {
    static char const* n[] = {"Normal", "Multiplicar", "Añadir", "Trama", "Superponer", "Oscurecer", "Aclarar",
        "Restar", "Sobreexponer", "Subexponer", "Luz fuerte", "Luz suave", "Diferencia", "Tono", "Saturación",
        "Color", "Luminosidad"};
    return b < Blend::Count ? n[int(b)] : "?";
}

namespace {
float lum(float const* c) { return .3f * c[0] + .59f * c[1] + .11f * c[2]; }
float sat(float const* c) { return std::max({c[0], c[1], c[2]}) - std::min({c[0], c[1], c[2]}); }
void setLum(float* c, float l) {
    float d = l - lum(c);
    for (int i = 0; i < 3; i++) c[i] += d;
    float L = lum(c), n = std::min({c[0], c[1], c[2]}), x = std::max({c[0], c[1], c[2]});
    if (n < 0) for (int i = 0; i < 3; i++) c[i] = L + (c[i] - L) * L / (L - n);
    if (x > 1) for (int i = 0; i < 3; i++) c[i] = L + (c[i] - L) * (1 - L) / (x - L);
}
void setSat(float* c, float s) {
    float mn = std::min({c[0], c[1], c[2]}), d = sat(c);
    for (int i = 0; i < 3; i++) c[i] = d > 0 ? (c[i] - mn) * s / d : 0;
}
float sep(float b, float s, Blend m) {
    switch (m) {
        case Blend::Multiply: return b * s;
        case Blend::Add: return std::min(1.f, b + s);
        case Blend::Screen: return b + s - b * s;
        case Blend::Overlay: return b <= .5f ? 2 * b * s : 1 - 2 * (1 - b) * (1 - s);
        case Blend::HardLight: return s <= .5f ? 2 * b * s : 1 - 2 * (1 - b) * (1 - s);
        case Blend::Darken: return std::min(b, s);
        case Blend::Lighten: return std::max(b, s);
        case Blend::Subtract: return std::max(0.f, b - s);
        case Blend::ColorDodge: return b <= 0 ? 0 : s >= 1 ? 1 : std::min(1.f, b / (1 - s));
        case Blend::ColorBurn: return b >= 1 ? 1 : s <= 0 ? 0 : 1 - std::min(1.f, (1 - b) / s);
        case Blend::SoftLight: {
            if (s <= .5f) return b - (1 - 2 * s) * b * (1 - b);
            float d = b <= .25f ? ((16 * b - 12) * b + 4) * b : std::sqrt(b);
            return b + (2 * s - 1) * (d - b);
        }
        case Blend::Difference: return std::fabs(b - s);
        default: return s;
    }
}
} // namespace

RGBA blendPixel(RGBA dst, RGBA src, float alpha, Blend mode) {
    float as = src.a / 255.f * alpha;
    if (as <= 0) return dst;
    if (mode == Blend::Normal) {
        if (as >= 1) return src;
        if (!dst.a) return {src.r, src.g, src.b, u8(as * 255)};
    }
    float ab = dst.a / 255.f, ao = as + ab * (1 - as);
    float b[3] = {dst.r / 255.f, dst.g / 255.f, dst.b / 255.f}, s[3] = {src.r / 255.f, src.g / 255.f, src.b / 255.f}, m[3];
    if (mode < Blend::Hue) {
        for (int i = 0; i < 3; i++) m[i] = sep(b[i], s[i], mode);
    } else {
        float const* base = (mode == Blend::Hue || mode == Blend::Color) ? s : b;
        std::copy(base, base + 3, m);
        if (mode == Blend::Hue) setSat(m, sat(b));
        if (mode == Blend::Saturation) setSat(m, sat(s));
        setLum(m, mode == Blend::Luminosity ? lum(s) : lum(b));
    }
    float o[3];
    for (int i = 0; i < 3; i++) {
        float c = (1 - ab) * s[i] + ab * m[i];
        o[i] = (as * c + (1 - as) * ab * b[i]) / ao * 255;
    }
    return {u8(o[0]), u8(o[1]), u8(o[2]), u8(ao * 255)};
}

Document::Document(int w_, int h_) : w(std::clamp(w_, 1, MaxSize)), h(std::clamp(h_, 1, MaxSize)) {
    layers.push_back({.name = "Capa 1", .px = std::make_shared<Image>(w, h)});
    nextLayer = 2;
}

Image& Document::edit(int i) {
    auto& p = layers[i].px;
    if (p.use_count() > 1) p = std::make_shared<Image>(*p);
    return *p;
}

void Document::checkpoint() {
    m_undo.push_back(snap());
    m_lostRedo = std::move(m_redo);
    m_redo.clear();
    trim();
}

void Document::discardCheckpoint() {
    if (m_undo.empty()) return;
    m_undo.pop_back();
    m_redo = std::move(m_lostRedo);
    m_lostRedo.clear();
}

void Document::trim() {
    // Límite por memoria real: los estados comparten las capas que no cambian
    constexpr size_t MaxBytes = 96u << 20, MaxSteps = 80;
    while (m_undo.size() > MaxSteps) m_undo.pop_front();
    std::set<Image const*> seen;
    size_t bytes = 0;
    for (size_t i = m_undo.size(); i-- > 0;) {
        for (auto& l : m_undo[i].layers)
            if (seen.insert(l.px.get()).second) bytes += l.px->px.size() * sizeof(RGBA);
        if (bytes > MaxBytes && i + 1 < m_undo.size()) {
            m_undo.erase(m_undo.begin(), m_undo.begin() + i + 1);
            return;
        }
    }
}

void Document::restore(State s) {
    w = s.w; h = s.h;
    layers = std::move(s.layers);
    active = s.active;
    selection = std::move(s.selection);
    nextLayer = s.nextLayer;
}

bool Document::undo() {
    if (m_undo.empty()) return false;
    m_redo.push_back(snap());
    auto s = std::move(m_undo.back());
    m_undo.pop_back();
    restore(std::move(s));
    return true;
}

bool Document::redo() {
    if (m_redo.empty()) return false;
    m_undo.push_back(snap());
    auto s = std::move(m_redo.back());
    m_redo.pop_back();
    restore(std::move(s));
    return true;
}

bool Document::addLayer() {
    if (int(layers.size()) >= MaxLayers) return false;
    checkpoint();
    layers.insert(layers.begin() + active + 1,
        Layer{.name = "Capa " + std::to_string(nextLayer++), .px = std::make_shared<Image>(w, h)});
    active++;
    return true;
}

bool Document::duplicateLayer() {
    if (int(layers.size()) >= MaxLayers) return false;
    checkpoint();
    Layer l = cur();
    l.name += " copia";
    layers.insert(layers.begin() + active + 1, l);
    active++;
    return true;
}

bool Document::removeLayer() {
    if (layers.size() <= 1) return false;
    checkpoint();
    layers.erase(layers.begin() + active);
    active = std::max(0, active - 1);
    return true;
}

bool Document::moveLayer(int from, int to) {
    int n = int(layers.size());
    if (from == to || from < 0 || to < 0 || from >= n || to >= n) return false;
    checkpoint();
    Layer l = std::move(layers[from]);
    layers.erase(layers.begin() + from);
    layers.insert(layers.begin() + to, std::move(l));
    active = to;
    return true;
}

bool Document::mergeDown() {
    if (active == 0) return false;
    checkpoint();
    Layer top = cur();
    Image& dst = edit(active - 1);
    Layer const& low = layers[active - 1];
    if (top.visible) for (size_t i = 0; i < dst.px.size(); i++) {
        float a = top.opacity;
        if (top.clip) a *= dst.px[i].a / 255.f;
        // la opacidad de la capa inferior se "hornea" al combinar
        RGBA d = dst.px[i];
        d.a = u8(d.a * low.opacity);
        dst.px[i] = blendPixel(d, top.px->px[i], a, top.blend);
    } else for (auto& p : dst.px) p.a = u8(p.a * low.opacity);
    layers[active - 1].opacity = 1;
    layers.erase(layers.begin() + active);
    active--;
    return true;
}

void Document::clearLayer() {
    checkpoint();
    Image& img = edit();
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        auto& p = img.at(x, y);
        p.a = u8(p.a * (1 - sel(x, y)));
        if (!p.a) p = {};
    }
}

static void flip(Image& m, bool hor) {
    if (hor) for (int y = 0; y < m.h; y++) std::reverse(m.px.begin() + size_t(y) * m.w, m.px.begin() + size_t(y + 1) * m.w);
    else for (int y = 0; y < m.h / 2; y++)
        std::swap_ranges(m.px.begin() + size_t(y) * m.w, m.px.begin() + size_t(y + 1) * m.w, m.px.begin() + size_t(m.h - 1 - y) * m.w);
}

void Document::flipLayer(bool hor) { checkpoint(); flip(edit(), hor); }

void Document::flipCanvas(bool hor) {
    checkpoint();
    selection = nullptr;
    for (size_t i = 0; i < layers.size(); i++) flip(edit(int(i)), hor);
}

void Document::resizeCanvas(int nw, int nh, bool scale) {
    nw = std::clamp(nw, 1, MaxSize); nh = std::clamp(nh, 1, MaxSize);
    checkpoint();
    selection = nullptr;
    for (auto& l : layers) {
        if (scale) { l.px = std::make_shared<Image>(resize(*l.px, nw, nh)); continue; }
        auto n = std::make_shared<Image>(nw, nh);
        int ox = (nw - w) / 2, oy = (nh - h) / 2;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
            if (n->in(x + ox, y + oy)) n->at(x + ox, y + oy) = l.px->at(x, y);
        l.px = n;
    }
    w = nw; h = nh;
}

void Document::composite(Image& out, Rect r) const {
    if (out.w != w || out.h != h) { out = Image(w, h); r = out.rect(); }
    r = r.clip(w, h);
    for (int y = r.y0; y < r.y1; y++) std::fill(&out.at(0, y) + r.x0, &out.at(0, y) + r.x1, RGBA{});
    Layer const* base = nullptr;
    for (auto& l : layers) {
        bool clipped = l.clip && base;
        if (!clipped) base = &l;
        if (!l.visible || (clipped && !base->visible)) continue;
        for (int y = r.y0; y < r.y1; y++) {
            RGBA* o = &out.at(0, y);
            RGBA const* s = &l.px->at(0, y);
            RGBA const* b = clipped ? &base->px->at(0, y) : nullptr;
            for (int x = r.x0; x < r.x1; x++) {
                if (!s[x].a) continue;
                float a = l.opacity;
                if (b) a *= b[x].a / 255.f * base->opacity;
                o[x] = blendPixel(o[x], s[x], a, l.blend);
            }
        }
    }
}

Image Document::flatten() const {
    Image o(w, h);
    composite(o, o.rect());
    return o;
}

Image Document::flattenForExport() const {
    Document d = *this;
    for (auto& l : d.layers) if (l.guide) l.visible = false;
    return d.flatten();
}

void Document::selectAll(bool on) {
    checkpoint();
    selection = on ? std::make_shared<Mask>(size_t(w) * h, 255) : nullptr;
}

void Document::invertSelection() {
    checkpoint();
    auto n = selection ? std::make_shared<Mask>(*selection) : std::make_shared<Mask>(size_t(w) * h, 0);
    for (auto& v : *n) v = 255 - v;
    selection = n;
}

Rect Document::contentBounds(Image const& img) const {
    Rect r;
    for (int y = 0; y < img.h; y++) for (int x = 0; x < img.w; x++)
        if (img.at(x, y).a) r.add({x, y, x + 1, y + 1});
    return r;
}

} // namespace paint
