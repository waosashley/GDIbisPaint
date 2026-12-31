#include "Tools.hpp"
#include <array>

namespace paint {

static bool similar(RGBA a, RGBA b, int tol) {
    if (a.a == 0 && b.a == 0) return true;
    // se compara premultiplicado: así lo casi transparente cuenta como vacío
    auto d = [&](int p, int q) { return std::abs(p * a.a / 255 - q * b.a / 255); };
    return std::max({d(a.r, b.r), d(a.g, b.g), d(a.b, b.b), std::abs(a.a - b.a)}) <= tol;
}

// Crece `r` píxeles (cuadrado, por pasadas separables). Si hay `allow`, no sale de ahí.
static void dilate(Mask& m, int w, int h, int r, Mask const* allow = nullptr) {
    while (r-- > 0) {
        Mask s = m;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            size_t i = size_t(y) * w + x;
            if (s[i] || (allow && !(*allow)[i])) continue;
            if ((x > 0 && s[i - 1]) || (x < w - 1 && s[i + 1]) || (y > 0 && s[i - w]) || (y < h - 1 && s[i + w])) m[i] = 255;
        }
    }
}

Mask floodMask(Document const& doc, int sx, int sy, FillOptions const& o) {
    int w = doc.w, h = doc.h;
    Mask out(size_t(w) * h, 0);
    if (sx < 0 || sy < 0 || sx >= w || sy >= h) return out;
    Image comp;
    if (o.allLayers) comp = doc.flatten();
    Image const& ref = o.allLayers ? comp : *doc.cur().px;
    RGBA seed = ref.at(sx, sy);
    Mask open(size_t(w) * h);
    for (size_t i = 0; i < open.size(); i++) open[i] = similar(ref.px[i], seed, o.tolerance) ? 255 : 0;

    auto flood = [&](Mask const& can) {
        Mask r(size_t(w) * h, 0);
        std::vector<std::pair<int, int>> st{{sx, sy}};
        while (!st.empty()) {
            auto [x, y] = st.back();
            st.pop_back();
            size_t row = size_t(y) * w;
            if (r[row + x] || !can[row + x]) continue;
            int l = x, e = x;
            while (l > 0 && can[row + l - 1] && !r[row + l - 1]) l--;
            while (e < w - 1 && can[row + e + 1] && !r[row + e + 1]) e++;
            for (int i = l; i <= e; i++) r[row + i] = 255;
            for (int ny : {y - 1, y + 1}) {
                if (ny < 0 || ny >= h) continue;
                size_t nr = size_t(ny) * w;
                for (int i = l; i <= e; i++)
                    if (can[nr + i] && !r[nr + i] && (i == l || !can[nr + i - 1])) st.push_back({i, ny});
            }
        }
        return r;
    };

    if (!o.contiguous) out = open;
    else if (o.gap > 0) {
        Mask wall(open.size()), can(open.size());
        for (size_t i = 0; i < open.size(); i++) wall[i] = 255 - open[i];
        dilate(wall, w, h, o.gap);
        for (size_t i = 0; i < open.size(); i++) can[i] = 255 - wall[i];
        if (can[size_t(sy) * w + sx]) {
            out = flood(can);
            dilate(out, w, h, o.gap, &open);
        } else out = flood(open); // se tocó pegado a la línea
    } else out = flood(open);
    dilate(out, w, h, o.expand);
    return out;
}

bool bucketFill(Document& doc, int x, int y, FillOptions const& o) {
    if (!doc.canPaint()) return false;
    Mask m = floodMask(doc, x, y, o);
    doc.checkpoint();
    Image& img = doc.edit();
    bool lock = doc.cur().alphaLock, any = false;
    for (size_t i = 0; i < m.size(); i++) {
        if (!m[i]) continue;
        RGBA b = img.px[i];
        if (lock && !b.a) continue;
        RGBA n = blendPixel(b, o.color, o.opacity * doc.sel(int(i % doc.w), int(i / doc.w)));
        if (lock) n.a = b.a;
        any |= !(n == b);
        img.px[i] = n;
    }
    if (!any) doc.discardCheckpoint();
    return any;
}

void selectMask(Document& doc, Mask m, SelMode mode) {
    doc.checkpoint();
    if (mode != SelMode::Replace && doc.selection) {
        auto& s = *doc.selection;
        for (size_t i = 0; i < m.size(); i++)
            m[i] = mode == SelMode::Add ? std::max(m[i], s[i]) : std::min<uint8_t>(s[i], 255 - m[i]);
    } else if (mode == SelMode::Subtract) for (auto& v : m) v = 255 - v;
    bool any = std::any_of(m.begin(), m.end(), [](uint8_t v) { return v > 0; });
    doc.selection = any ? std::make_shared<Mask>(std::move(m)) : nullptr;
}

Mask polygonMask(int w, int h, std::vector<Vec> const& p) {
    Mask m(size_t(w) * h, 0);
    if (p.size() < 3) return m;
    std::vector<float> xs;
    for (int y = 0; y < h; y++) {
        float cy = y + .5f;
        xs.clear();
        for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
            if ((p[i].y > cy) != (p[j].y > cy)) xs.push_back(p[i].x + (cy - p[i].y) / (p[j].y - p[i].y) * (p[j].x - p[i].x));
        std::sort(xs.begin(), xs.end());
        for (size_t i = 0; i + 1 < xs.size(); i += 2)
            for (int x = std::max(0, int(std::ceil(xs[i] - .5f))); x < w && x + .5f < xs[i + 1]; x++) m[size_t(y) * w + x] = 255;
    }
    return m;
}

Mask rectMask(int w, int h, Vec a, Vec b) {
    return polygonMask(w, h, {a, {b.x, a.y}, b, {a.x, b.y}});
}

Mask ellipseMask(int w, int h, Vec a, Vec b) {
    std::vector<Vec> p;
    for (int i = 0; i < 96; i++) {
        float t = i * 6.2831853f / 96;
        p.push_back({(a.x + b.x) / 2 + std::cos(t) * (b.x - a.x) / 2, (a.y + b.y) / 2 + std::sin(t) * (b.y - a.y) / 2});
    }
    return polygonMask(w, h, p);
}

void drawShape(Document& doc, Image const& before, Shape s, Vec a, Vec b, float size, RGBA color, float op, bool aa) {
    Image& img = doc.edit();
    bool lock = doc.cur().alphaLock;
    float r = std::max(.5f, size * .5f);
    Vec c = (a + b) * .5f, hf{std::fabs(b.x - a.x) * .5f, std::fabs(b.y - a.y) * .5f};
    // Contorno de la elipse como polilínea: distancia exacta incluso si es muy achatada
    std::vector<Vec> ring;
    if (s == Shape::Ellipse || s == Shape::EllipseFill) for (int i = 0; i <= 72; i++) {
        float t = i * 6.2831853f / 72;
        ring.push_back({c.x + std::cos(t) * hf.x, c.y + std::sin(t) * hf.y});
    }
    auto seg = [](Vec p, Vec q0, Vec q1) {
        Vec d = q1 - q0;
        float l = d.x * d.x + d.y * d.y;
        float t = l > 0 ? std::clamp(((p.x - q0.x) * d.x + (p.y - q0.y) * d.y) / l, 0.f, 1.f) : 0;
        return (p - (q0 + d * t)).len();
    };
    float pad = r + 1;
    float X0 = std::min(a.x, b.x) - pad, X1 = std::max(a.x, b.x) + pad, Y0 = std::min(a.y, b.y) - pad, Y1 = std::max(a.y, b.y) + pad;
    for (int y = 0; y < doc.h; y++) for (int x = 0; x < doc.w; x++) {
        Vec p{x + .5f, y + .5f};
        RGBA o = before.at(x, y);
        if (p.x >= X0 && p.x <= X1 && p.y >= Y0 && p.y <= Y1) {
            float d = 1e9f; // distancia con signo al borde pintado
            Vec q{std::fabs(p.x - c.x) - hf.x, std::fabs(p.y - c.y) - hf.y};
            float box = Vec{std::max(q.x, 0.f), std::max(q.y, 0.f)}.len() + std::min(std::max(q.x, q.y), 0.f);
            switch (s) {
                case Shape::Line: d = seg(p, a, b) - r; break;
                case Shape::Rect: d = std::fabs(box) - r; break;
                case Shape::RectFill: d = box; break;
                default: {
                    for (size_t i = 0; i + 1 < ring.size(); i++) d = std::min(d, seg(p, ring[i], ring[i + 1]));
                    if (s == Shape::Ellipse) d -= r;
                    else {
                        float ex = (p.x - c.x) / std::max(hf.x, .01f), ey = (p.y - c.y) / std::max(hf.y, .01f);
                        if (ex * ex + ey * ey < 1) d = -d;
                    }
                }
            }
            float m = aa ? std::clamp(.5f - d, 0.f, 1.f) : (d <= 0 ? 1.f : 0.f);
            m *= op * doc.sel(x, y);
            if (m > 0 && !(lock && !o.a)) { uint8_t al = o.a; o = blendPixel(o, color, m); if (lock) o.a = al; }
        }
        img.at(x, y) = o;
    }
}

FilterInfo const& filterInfo(Filter f) {
    static FilterInfo const v[] = {
        {"Desenfoque", "Radio", nullptr, .2f, 0},
        {"Brillo y contraste", "Brillo", "Contraste", .5f, .5f},
        {"Tono y saturación", "Tono", "Saturación", .5f, .5f},
        {"Invertir color", nullptr, nullptr, 0, 0},
        {"Escala de grises", nullptr, nullptr, 0, 0},
        {"Posterizar", "Niveles", nullptr, .3f, 0},
        {"Pixelar", "Tamaño", nullptr, .2f, 0},
        {"Contorno", "Grosor", nullptr, .2f, 0},
        {"Enfocar", "Fuerza", nullptr, .5f, 0},
        {"Ruido", "Fuerza", nullptr, .3f, 0},
        {"Extraer líneas", "Oscuro", "Contraste", .5f, .5f},
    };
    return v[std::clamp(int(f), 0, int(Filter::Count) - 1)];
}

static Image boxBlur(Image const& s, int r) {
    // Tres pasadas de caja ≈ gaussiana; en premultiplicado para no ensuciar los bordes
    int w = s.w, h = s.h;
    std::vector<std::array<float, 4>> a(s.px.size()), b(s.px.size());
    for (size_t i = 0; i < a.size(); i++) { auto p = s.px[i]; float k = p.a; a[i] = {p.r * k, p.g * k, p.b * k, k}; }
    auto pass = [&](int n, int m, auto idx) {
        for (int j = 0; j < m; j++) {
            std::array<double, 4> sum{};
            for (int i = -r; i <= r; i++) if (i >= 0 && i < n) for (int c = 0; c < 4; c++) sum[c] += a[idx(i, j)][c];
            for (int i = 0; i < n; i++) {
                for (int c = 0; c < 4; c++) b[idx(i, j)][c] = float(sum[c] / (2 * r + 1));
                if (i + r + 1 < n) for (int c = 0; c < 4; c++) sum[c] += a[idx(i + r + 1, j)][c];
                if (i - r >= 0) for (int c = 0; c < 4; c++) sum[c] -= a[idx(i - r, j)][c];
            }
        }
        a.swap(b);
    };
    for (int k = 0; k < 3; k++) {
        pass(w, h, [w](int i, int j) { return size_t(j) * w + i; });
        pass(h, w, [w](int i, int j) { return size_t(i) * w + j; });
    }
    Image o(w, h);
    for (size_t i = 0; i < a.size(); i++) if (a[i][3] >= .5f)
        o.px[i] = {u8(a[i][0] / a[i][3]), u8(a[i][1] / a[i][3]), u8(a[i][2] / a[i][3]), u8(a[i][3])};
    return o;
}

void applyFilter(Document& doc, Image const& before, Filter f, float a, float b, RGBA color) {
    Image out = before;
    int w = doc.w, h = doc.h;
    auto each = [&](auto fn) { for (auto& p : out.px) if (p.a) fn(p); };
    switch (f) {
        case Filter::Blur: out = boxBlur(before, 1 + int(a * 15)); break;
        case Filter::BrightContrast: {
            float br = (a - .5f) * 2 * 255, ct = b < .5f ? b * 2 : 1 + (b - .5f) * 6;
            each([&](RGBA& p) { for (auto c : {&p.r, &p.g, &p.b}) *c = u8((*c - 127.5f) * ct + 127.5f + br); });
            break;
        }
        case Filter::HueSat:
            each([&](RGBA& p) { HSV c = toHSV(p); c.h += (a - .5f) * 360; c.s *= b * 2; p = fromHSV(c, p.a); });
            break;
        case Filter::Invert: each([](RGBA& p) { p = {uint8_t(255 - p.r), uint8_t(255 - p.g), uint8_t(255 - p.b), p.a}; }); break;
        case Filter::Gray: each([](RGBA& p) { uint8_t l = u8(.299f * p.r + .587f * p.g + .114f * p.b); p = {l, l, l, p.a}; }); break;
        case Filter::Posterize: {
            float n = 1 + std::round(a * 14);
            each([&](RGBA& p) { for (auto c : {&p.r, &p.g, &p.b}) *c = u8(std::round(*c / 255.f * n) / n * 255); });
            break;
        }
        case Filter::Pixelate: {
            int n = 2 + int(a * 22);
            for (int y = 0; y < h; y += n) for (int x = 0; x < w; x += n) {
                float r = 0, g = 0, bl = 0, al = 0; int c = 0;
                for (int j = y; j < std::min(h, y + n); j++) for (int i = x; i < std::min(w, x + n); i++) {
                    RGBA p = before.at(i, j);
                    r += float(p.r) * p.a; g += float(p.g) * p.a; bl += float(p.b) * p.a; al += p.a; c++;
                }
                RGBA p = al > 0 ? RGBA{u8(r / al), u8(g / al), u8(bl / al), u8(al / c)} : RGBA{};
                for (int j = y; j < std::min(h, y + n); j++) for (int i = x; i < std::min(w, x + n); i++) out.at(i, j) = p;
            }
            break;
        }
        case Filter::Outline: {
            int r = 1 + int(a * 9);
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
                float m = 0;
                for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++)
                    if (before.in(x + i, y + j)) m = std::max(m, before.at(x + i, y + j).a / 255.f * std::clamp(r + .5f - std::hypot(float(i), float(j)), 0.f, 1.f));
                RGBA u = color; u.a = u8(m * 255);
                out.at(x, y) = blendPixel(u, before.at(x, y), 1);
            }
            break;
        }
        case Filter::Sharpen: {
            Image bl = boxBlur(before, 1);
            float k = a * 3;
            for (size_t i = 0; i < out.px.size(); i++) {
                RGBA &p = out.px[i], q = bl.px[i];
                if (p.a) { p.r = u8(p.r + (p.r - q.r) * k); p.g = u8(p.g + (p.g - q.g) * k); p.b = u8(p.b + (p.b - q.b) * k); }
            }
            break;
        }
        case Filter::Noise: {
            uint32_t s = 12345;
            each([&](RGBA& p) {
                s = s * 1664525u + 1013904223u;
                float n = ((s >> 16) / 65535.f - .5f) * a * 200;
                p.r = u8(p.r + n); p.g = u8(p.g + n); p.b = u8(p.b + n);
            });
            break;
        }
        case Filter::LineArt: // el blanco del papel pasa a transparente
            each([&](RGBA& p) {
                float d = 1 - (.299f * p.r + .587f * p.g + .114f * p.b) / 255;
                d = std::clamp((d - (1 - a) * .6f) * (1 + b * 6) + .1f * b, 0.f, 1.f) * p.a / 255;
                p = {color.r, color.g, color.b, u8(d * 255)};
                if (!p.a) p = {};
            });
            break;
        default: break;
    }
    Image& dst = doc.edit();
    bool lock = doc.cur().alphaLock;
    for (size_t i = 0; i < dst.px.size(); i++) {
        float s = doc.sel(int(i % w), int(i / w));
        RGBA o = before.px[i], n = out.px[i];
        if (s <= 0) n = o;
        else if (s < 1) {
            float ao = o.a * (1 - s), an = n.a * s, t = ao + an;
            if (t > 0) n = {u8((o.r * ao + n.r * an) / t), u8((o.g * ao + n.g * an) / t), u8((o.b * ao + n.b * an) / t), u8(t)};
        }
        if (lock) { if (!o.a) n = {}; else n.a = o.a; }
        dst.px[i] = n;
    }
}

std::unique_ptr<Floating> Floating::lift(Document& doc) {
    if (!doc.canPaint()) return nullptr;
    Image const& src = *doc.cur().px;
    Rect r;
    for (int y = 0; y < doc.h; y++) for (int x = 0; x < doc.w; x++)
        if (src.at(x, y).a && doc.sel(x, y) > 0) r.add({x, y, x + 1, y + 1});
    if (r.empty()) return nullptr;
    doc.checkpoint();
    auto f = std::make_unique<Floating>();
    f->m_orig = doc.cur().px;
    f->m_rest = std::make_shared<Image>(src);
    f->m_img = Image(r.w(), r.h());
    for (int y = r.y0; y < r.y1; y++) for (int x = r.x0; x < r.x1; x++) {
        float s = doc.sel(x, y);
        RGBA p = src.at(x, y), q = p;
        q.a = u8(p.a * s);
        if (q.a) f->m_img.at(x - r.x0, y - r.y0) = q;
        auto& rest = f->m_rest->at(x, y);
        rest.a = u8(p.a * (1 - s));
        if (!rest.a) rest = {};
    }
    f->center = {(r.x0 + r.x1) * .5f, (r.y0 + r.y1) * .5f};
    doc.selection = nullptr;
    return f;
}

std::unique_ptr<Floating> Floating::place(Document& doc, Image img, float scale) {
    auto f = std::make_unique<Floating>();
    f->m_orig = f->m_rest = doc.cur().px;
    f->m_img = std::move(img);
    f->center = {doc.w * .5f, doc.h * .5f};
    f->scaleX = f->scaleY = scale;
    return f;
}

std::vector<Vec> Floating::corners() const {
    std::vector<Vec> o;
    float c = std::cos(angle), s = std::sin(angle);
    Vec hf = half();
    for (auto [i, j] : {std::pair{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}) {
        float x = i * hf.x * scaleX, y = j * hf.y * scaleY;
        o.push_back(center + Vec{x * c - y * s, x * s + y * c});
    }
    return o;
}

void Floating::render(Document& doc) const {
    auto out = std::make_shared<Image>(*m_rest);
    float c = std::cos(angle), s = std::sin(angle), sx = scaleX, sy = scaleY;
    if (std::fabs(sx) < .001f || std::fabs(sy) < .001f) { doc.cur().px = out; return; }
    Rect r;
    for (auto p : corners()) r.add({int(std::floor(p.x)) - 1, int(std::floor(p.y)) - 1, int(std::ceil(p.x)) + 1, int(std::ceil(p.y)) + 1});
    r = r.clip(doc.w, doc.h);
    Vec hf = half();
    // Al reducir mucho se toman varias muestras por píxel
    int n = std::clamp(int(std::ceil(1 / std::max(.05f, std::min(std::fabs(sx), std::fabs(sy))))), 1, 6);
    if (!smooth) n = 1;
    for (int y = r.y0; y < r.y1; y++) for (int x = r.x0; x < r.x1; x++) {
        float R = 0, G = 0, B = 0, A = 0;
        RGBA one;
        for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) {
            float dx = x + (i + .5f) / n - center.x, dy = y + (j + .5f) / n - center.y;
            float u = (dx * c + dy * s) / sx + hf.x, v = (-dx * s + dy * c) / sy + hf.y;
            if (smooth) one = sampleBilinear(m_img, u - .5f, v - .5f);
            else {
                int iu = int(std::floor(u)), iv = int(std::floor(v));
                one = m_img.in(iu, iv) ? m_img.at(iu, iv) : RGBA{};
            }
            R += float(one.r) * one.a; G += float(one.g) * one.a; B += float(one.b) * one.a; A += one.a;
        }
        if (n > 1) one = A > 0 ? RGBA{u8(R / A), u8(G / A), u8(B / A), u8(A / (n * n))} : RGBA{};
        out->at(x, y) = blendPixel(out->at(x, y), one, 1);
    }
    doc.cur().px = out;
}

void Floating::cancel(Document& doc) { doc.cur().px = m_orig; doc.undo(); }

} // namespace paint
