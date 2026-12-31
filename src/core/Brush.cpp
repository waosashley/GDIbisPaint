#include "Brush.hpp"

namespace paint {

std::vector<BrushPreset> const& brushPresets() {
    static std::vector<BrushPreset> const v = {
        //  nombre          dureza sep  flujo acum  text asp  áng disp  pixel  glow   trama  punta tam
        {"Pluma (dura)",      .95f, .10f, 1.f,  false, 0,   1,   0, 0,   false, false, false, false, 4},
        {"Pluma fina",        .95f, .08f, 1.f,  false, 0,   1,   0, 0,   false, false, false, true,  5},
        {"Píxel",             1.f,  .25f, 1.f,  false, 0,   1,   0, 0,   true,  false, false, false, 1},
        {"Rotulador",         .80f, .10f, .85f, false, 0,   1,   0, 0,   false, false, false, false, 12},
        {"Lápiz",             .70f, .12f, .80f, false, .55f,1,   0, 0,   false, false, false, true,  4},
        {"Carboncillo",       .50f, .12f, .70f, false, .90f,1,   0, .05f,false, false, false, false, 14},
        {"Aerógrafo",         .0f,  .08f, .12f, true,  0,   1,   0, 0,   false, false, false, false, 30},
        {"Pincel suave",      .30f, .08f, .45f, true,  0,   1,   0, 0,   false, false, false, true,  14},
        {"Acuarela",          .35f, .10f, .55f, false, .25f,1,   0, 0,   false, false, false, false, 18},
        {"Caligrafía",        .95f, .06f, 1.f,  false, 0,   .22f,45,0,   false, false, false, false, 10},
        {"Pincel plano",      .90f, .06f, 1.f,  false, .15f,.35f,0, 0,   false, false, false, false, 16},
        {"Spray",             1.f,  .12f, 1.f,  false, 0,   1,   0, 1.f, false, false, false, false, 24},
        {"Punteado",          .95f, 1.8f, 1.f,  false, 0,   1,   0, 0,   false, false, false, false, 5},
        {"Neón",              .10f, .08f, .90f, false, 0,   1,   0, 0,   false, true,  false, false, 12},
        {"Semitono",          1.f,  .10f, 1.f,  false, 0,   1,   0, 0,   false, false, true,  false, 28},
    };
    return v;
}

namespace {
uint32_t hash(uint32_t a, uint32_t b, uint32_t c = 0) {
    uint32_t h = a * 374761393u + b * 668265263u + c * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float rnd(uint32_t a, uint32_t b, uint32_t c = 0) { return (hash(a, b, c) & 0xffff) / 65535.f; }
constexpr float Pi = 3.14159265f;
Vec rot(Vec v, float a) { float c = std::cos(a), s = std::sin(a); return {v.x * c - v.y * s, v.x * s + v.y * c}; }
}

std::vector<Vec> Symmetry::apply(Vec p) const {
    Vec d = p - center;
    switch (mode) {
        case Vertical: return {p, center + Vec{-d.x, d.y}};
        case Horizontal: return {p, center + Vec{d.x, -d.y}};
        case Quad: return {p, center + Vec{-d.x, d.y}, center + Vec{d.x, -d.y}, center + Vec{-d.x, -d.y}};
        case Radial6: case Radial8: {
            int n = mode == Radial6 ? 6 : 8;
            std::vector<Vec> o;
            for (int i = 0; i < n; i++) o.push_back(center + rot(d, 2 * Pi * i / n));
            return o;
        }
        default: return {p};
    }
}

Stroke::Stroke(Document& doc, StrokeOptions opt) : m_doc(doc), m_opt(opt) {
    auto& ps = brushPresets();
    m_br = ps[std::clamp(opt.preset, 0, int(ps.size()) - 1)];
    m_opt.size = std::max(1.f, m_opt.size);
}

void Stroke::begin(Vec p) {
    m_doc.checkpoint();
    m_before = m_doc.cur().px;
    m_mask.assign(size_t(m_doc.w) * m_doc.h, 0.f);
    m_smooth = m_last = m_mid = m_raw = p;
    place({p, 0}, m_br.taper && m_opt.kind == StrokeKind::Paint ? m_opt.size * .35f : m_opt.size);
}

void Stroke::move(Vec p) {
    m_raw = p;
    // Estabilizador: el trazo persigue al dedo con retraso
    m_smooth = m_smooth + (p - m_smooth) * (1.f / (1 + m_opt.stabilizer * .8f));
    if ((m_smooth - m_last).len() < .3f) return;
    // Curva cuadrática por los puntos medios: evita esquinas entre eventos táctiles
    Vec mid = (m_last + m_smooth) * .5f;
    curve(m_mid, m_last, mid);
    m_mid = mid;
    m_last = m_smooth;
    m_moved = true;
}

void Stroke::end() {
    if (m_opt.stabilizer > 0 && (m_raw - m_last).len() > .3f) {
        segment(m_mid, m_last);
        segment(m_last, m_raw);
        m_moved = true;
    } else if (m_moved) segment(m_mid, m_last);

    if (m_opt.kind == StrokeKind::Paint && m_br.taper) {
        // Ya se conoce la longitud: se repite el trazo afinando ambas puntas
        std::fill(m_mask.begin(), m_mask.end(), 0.f);
        auto stamps = std::move(m_stamps);
        m_stamps.clear();
        float total = stamps.empty() ? 0 : stamps.back().dist, ramp = std::min(total * .35f, m_opt.size * 5);
        Rect old = m_all;
        for (auto& s : stamps) {
            float k = ramp > 0 ? std::min({1.f, s.dist / ramp, (total - s.dist) / ramp}) : 1;
            place(s, m_opt.size * (.2f + .8f * std::sqrt(std::max(0.f, k))));
        }
        apply(old);
    }
}

void Stroke::cancel() {
    m_doc.cur().px = m_before;
    m_doc.discardCheckpoint();
    m_dirty.add(m_all);
}

void Stroke::curve(Vec a, Vec c, Vec b) {
    float len = (c - a).len() + (b - c).len();
    int n = std::clamp(int(len / 2) + 1, 1, 48);
    Vec prev = a;
    for (int i = 1; i <= n; i++) {
        float t = float(i) / n, u = 1 - t;
        Vec q = a * (u * u) + c * (2 * u * t) + b * (t * t);
        segment(prev, q);
        prev = q;
    }
}

void Stroke::segment(Vec a, Vec b) {
    float len = (b - a).len();
    if (len <= 0) return;
    bool direct = m_opt.kind == StrokeKind::Smudge || m_opt.kind == StrokeKind::Blur || m_opt.kind == StrokeKind::Liquify;
    float step = std::max(m_br.pixel && !direct ? .5f : .35f, m_opt.size * (direct ? .1f : m_br.spacing));
    float t = step - m_left;
    while (t <= len) {
        float d = m_dist + t;
        float size = m_opt.size;
        if (m_br.taper && m_opt.kind == StrokeKind::Paint)
            size *= .35f + .65f * std::min(1.f, d / (m_opt.size * 4));
        place({a + (b - a) * (t / len), d}, size);
        t += step;
    }
    m_left = len - (t - step);
    m_dist += len;
}

void Stroke::place(Stamp s, float size) {
    bool direct = m_opt.kind == StrokeKind::Smudge || m_opt.kind == StrokeKind::Blur || m_opt.kind == StrokeKind::Liquify;
    auto pts = m_opt.symmetry.apply(s.p);
    if (direct) {
        auto prev = m_opt.symmetry.apply(m_stamps.empty() ? s.p : m_stamps.back().p);
        for (size_t i = 0; i < pts.size(); i++) directStamp(pts[i], pts[i] - prev[i], i);
    } else {
        uint32_t seed = uint32_t(m_stamps.size());
        for (auto p : pts) maskStamp(p, size, seed);
    }
    m_stamps.push_back(s);
}

float Stroke::tip(float dx, float dy, float size, int x, int y) const {
    float r = size * .5f;
    if (m_br.aspect < 1) {
        Vec v = rot({dx, dy}, m_br.angle * Pi / 180);
        dx = v.x;
        dy = v.y / m_br.aspect;
    }
    float d = std::hypot(dx, dy), m;
    if (m_br.hardness >= .9f) m = std::clamp(r - d + .5f, 0.f, 1.f);
    else {
        float in = r * m_br.hardness, out = r + .5f;
        float t = std::clamp((out - d) / (out - in), 0.f, 1.f);
        m = t * t * (3 - 2 * t);
    }
    if (m_br.texture > 0) m *= 1 - m_br.texture * rnd(uint32_t(x), uint32_t(y), 7);
    if (m_br.halftone && m > 0) {
        float cx = std::fmod(x + (y / 4 % 2) * 2.f, 4.f) - 1.5f, cy = (y % 4) - 1.5f;
        m *= std::hypot(cx, cy) < 1.3f ? 1.f : 0.f;
    }
    return m;
}

void Stroke::maskStamp(Vec p, float size, uint32_t seed) {
    int W = m_doc.w, H = m_doc.h;
    Rect area;
    auto put = [&](int x, int y, float m) {
        if (m <= 0) return;
        float& c = m_mask[size_t(y) * W + x];
        m *= m_br.flow;
        c = m_br.buildup ? c + m * (1 - c) : std::max(c, m);
    };
    if (m_br.pixel) {
        int n = std::max(1, int(size + .5f));
        int x0 = int(std::floor(p.x - (n - 1) * .5f)), y0 = int(std::floor(p.y - (n - 1) * .5f));
        area = Rect{x0, y0, x0 + n, y0 + n}.clip(W, H);
        for (int y = area.y0; y < area.y1; y++) for (int x = area.x0; x < area.x1; x++) put(x, y, 1);
    } else if (m_br.scatter >= 1) {
        // Spray: gotitas al azar dentro del círculo
        int n = std::max(1, int(size * .15f));
        for (int i = 0; i < n; i++) {
            float a = rnd(seed, i, 1) * 2 * Pi, d = std::sqrt(rnd(seed, i, 2)) * size * .5f;
            int x = int(std::floor(p.x + std::cos(a) * d)), y = int(std::floor(p.y + std::sin(a) * d));
            if (x < 0 || y < 0 || x >= W || y >= H) continue;
            put(x, y, .5f + .5f * rnd(seed, i, 3));
            area.add({x, y, x + 1, y + 1});
        }
    } else {
        if (m_br.scatter > 0)
            p = p + Vec{rnd(seed, 11) - .5f, rnd(seed, 12) - .5f} * (m_br.scatter * size * 2);
        float r = size * .5f + 1;
        area = Rect{int(std::floor(p.x - r)), int(std::floor(p.y - r)), int(std::ceil(p.x + r)) + 1, int(std::ceil(p.y + r)) + 1}.clip(W, H);
        for (int y = area.y0; y < area.y1; y++) for (int x = area.x0; x < area.x1; x++)
            put(x, y, tip(x + .5f - p.x, y + .5f - p.y, size, x, y));
    }
    apply(area);
}

void Stroke::apply(Rect r) {
    r = r.clip(m_doc.w, m_doc.h);
    if (r.empty()) return;
    Image& img = m_doc.edit();
    bool lock = m_doc.cur().alphaLock;
    for (int y = r.y0; y < r.y1; y++) for (int x = r.x0; x < r.x1; x++) {
        RGBA b = m_before->at(x, y);
        float m = m_mask[size_t(y) * m_doc.w + x], a = m * m_opt.opacity * m_doc.sel(x, y);
        RGBA o = b;
        if (a > 0) {
            if (m_opt.kind == StrokeKind::Erase) {
                if (!lock) { o.a = u8(b.a * (1 - a)); if (!o.a) o = {}; }
            } else {
                RGBA c = m_opt.color;
                if (m_br.glow) {
                    float k = std::clamp((m - .55f) / .3f, 0.f, 1.f);
                    c.r = u8(c.r + (255 - c.r) * k); c.g = u8(c.g + (255 - c.g) * k); c.b = u8(c.b + (255 - c.b) * k);
                }
                if (!lock || b.a) { o = blendPixel(b, c, a); if (lock) o.a = b.a; }
            }
        }
        img.at(x, y) = o;
    }
    m_dirty.add(r);
    m_all.add(r);
}

void Stroke::directStamp(Vec p, Vec delta, size_t copy) {
    int W = m_doc.w, H = m_doc.h;
    float r = std::max(1.5f, m_opt.size * .5f), k = m_opt.opacity;
    int R = int(std::ceil(r)) + 1, D = 2 * R + 1, cx = int(std::floor(p.x)), cy = int(std::floor(p.y));
    Rect a = Rect{cx - R, cy - R, cx + R + 1, cy + R + 1}.clip(W, H);
    if (a.empty()) return;
    Image& img = m_doc.edit();
    bool lock = m_doc.cur().alphaLock;
    auto fall = [&](int x, int y) {
        float t = std::clamp(1 - std::hypot(x + .5f - p.x, y + .5f - p.y) / r, 0.f, 1.f);
        return t * t * (3 - 2 * t) * m_doc.sel(x, y);
    };
    auto put = [&](int x, int y, float const* q) { // q: premultiplicado
        RGBA& o = img.at(x, y);
        uint8_t was = o.a;
        if (q[3] < .5f) { if (!lock) o = {}; return; }
        o = {u8(q[0] / q[3]), u8(q[1] / q[3]), u8(q[2] / q[3]), lock ? was : u8(q[3])};
    };
    auto pre = [](RGBA c, float* q) { q[0] = float(c.r) * c.a; q[1] = float(c.g) * c.a; q[2] = float(c.b) * c.a; q[3] = c.a; };

    if (m_opt.kind == StrokeKind::Smudge) {
        if (m_carry.size() <= copy) m_carry.resize(copy + 1);
        auto& c = m_carry[copy];
        if (!c.ready) {
            c.d = D; c.px.assign(size_t(D) * D * 4, 0.f);
            for (int j = 0; j < D; j++) for (int i = 0; i < D; i++) {
                int x = cx - R + i, y = cy - R + j;
                if (img.in(x, y)) pre(img.at(x, y), &c.px[size_t(j * D + i) * 4]);
            }
            c.ready = true;
            return;
        }
        float hold = .55f + .43f * k; // color que el dedo arrastra
        for (int y = a.y0; y < a.y1; y++) for (int x = a.x0; x < a.x1; x++) {
            float* q = &c.px[size_t((y - cy + R) * D + (x - cx + R)) * 4], d[4], o[4];
            pre(img.at(x, y), d);
            float f = fall(x, y) * hold;
            for (int i = 0; i < 4; i++) { o[i] = d[i] + (q[i] - d[i]) * f; q[i] = q[i] * hold + d[i] * (1 - hold); }
            if (f > 0) put(x, y, o);
        }
    } else {
        Rect src = Rect{a.x0 - 2, a.y0 - 2, a.x1 + 2, a.y1 + 2}.clip(W, H);
        if (m_opt.kind == StrokeKind::Liquify) {
            int e = int(delta.len()) + 2;
            src = Rect{a.x0 - e, a.y0 - e, a.x1 + e, a.y1 + e}.clip(W, H);
        }
        Image tmp(src.w(), src.h());
        for (int y = src.y0; y < src.y1; y++) std::copy(&img.at(0, y) + src.x0, &img.at(0, y) + src.x1, &tmp.at(0, y - src.y0));
        for (int y = a.y0; y < a.y1; y++) for (int x = a.x0; x < a.x1; x++) {
            float f = fall(x, y);
            if (f <= 0) continue;
            float d[4], o[4] = {};
            if (m_opt.kind == StrokeKind::Liquify) {
                RGBA c = sampleBilinear(tmp, x - src.x0 - delta.x * f * k, y - src.y0 - delta.y * f * k);
                pre(c, o);
            } else {
                pre(img.at(x, y), d);
                float n = 0;
                for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
                    int sx = x - src.x0 + i, sy = y - src.y0 + j;
                    if (!tmp.in(sx, sy)) continue;
                    float t[4];
                    pre(tmp.at(sx, sy), t);
                    for (int c = 0; c < 4; c++) o[c] += t[c];
                    n++;
                }
                for (int c = 0; c < 4; c++) o[c] = d[c] + (o[c] / n - d[c]) * f * k;
            }
            put(x, y, o);
        }
    }
    m_dirty.add(a);
    m_all.add(a);
}

} // namespace paint
