#include "Export.hpp"
#include <array>
#include <cstdio>
#include <map>
#include <unordered_map>

namespace paint {

// El objeto usa un canal rojo puro y cada pieza lleva su HSV: así todos los colores caben en un canal.
static void hsvParts(RGBA c, int& h, float& s, float& v) {
    HSV q = toHSV(c);
    h = int(std::lround(q.h)) % 360;
    if (h > 180) h -= 360;
    s = std::round(q.s * 100) / 100;
    v = std::round(q.v * 100) / 100;
}

RGBA gameColor(RGBA c) {
    int h; float s, v;
    hsvParts(c, h, s, v);
    return fromHSV({float(h), s, v}, c.a);
}

static uint32_t key(RGBA c) { return uint32_t(c.r) << 24 | uint32_t(c.g) << 16 | uint32_t(c.b) << 8 | c.a; }

static std::vector<RGBA> palette(std::map<uint32_t, int> const& hist, int maxColors) {
    struct C { float v[3]; int n; };
    std::vector<C> all;
    for (auto [k, n] : hist) all.push_back({{float(k >> 24), float(k >> 16 & 255), float(k >> 8 & 255)}, n});
    std::vector<RGBA> out;
    if (int(all.size()) <= maxColors) {
        for (auto& c : all) out.push_back({u8(c.v[0]), u8(c.v[1]), u8(c.v[2]), 255});
        return out;
    }
    // Corte por la mediana: se divide siempre la caja con más error
    struct Box { size_t a, b; int axis; double err; };
    auto measure = [&](size_t a, size_t b) {
        Box x{a, b, 0, 0};
        double best = -1;
        for (int c = 0; c < 3; c++) {
            double n = 0, s = 0, s2 = 0;
            for (size_t i = a; i < b; i++) { double v = all[i].v[c], w = all[i].n; n += w; s += v * w; s2 += v * v * w; }
            double var = s2 - s * s / n;
            x.err += var;
            if (var > best) { best = var; x.axis = c; }
        }
        return x;
    };
    std::vector<Box> bx{measure(0, all.size())};
    while (int(bx.size()) < maxColors) {
        auto it = std::max_element(bx.begin(), bx.end(), [](auto& p, auto& q) { return p.err < q.err; });
        if (it->err <= 1e-6 || it->b - it->a < 2) break;
        Box x = *it;
        std::sort(all.begin() + x.a, all.begin() + x.b, [&](C const& p, C const& q) { return p.v[x.axis] < q.v[x.axis]; });
        double n = 0, s = 0;
        for (size_t i = x.a; i < x.b; i++) { n += all[i].n; s += double(all[i].v[x.axis]) * all[i].n; }
        size_t m = x.a + 1;
        while (m < x.b - 1 && all[m].v[x.axis] < s / n) m++;
        *it = measure(x.a, m);
        bx.push_back(measure(m, x.b));
    }
    std::vector<C> pal;
    for (auto& x : bx) {
        double n = 0, s[3] = {};
        for (size_t i = x.a; i < x.b; i++) { n += all[i].n; for (int c = 0; c < 3; c++) s[c] += double(all[i].v[c]) * all[i].n; }
        pal.push_back({{float(s[0] / n), float(s[1] / n), float(s[2] / n)}, 0});
    }
    // Unas vueltas de k-medias para afinar
    for (int it = 0; it < 4; it++) {
        std::vector<std::array<double, 4>> acc(pal.size());
        for (auto& c : all) {
            size_t bi = 0; float bd = 1e18f;
            for (size_t i = 0; i < pal.size(); i++) {
                float d = 0;
                for (int k = 0; k < 3; k++) d += (c.v[k] - pal[i].v[k]) * (c.v[k] - pal[i].v[k]);
                if (d < bd) { bd = d; bi = i; }
            }
            for (int k = 0; k < 3; k++) acc[bi][k] += double(c.v[k]) * c.n;
            acc[bi][3] += c.n;
        }
        for (size_t i = 0; i < pal.size(); i++) if (acc[i][3] > 0) for (int k = 0; k < 3; k++) pal[i].v[k] = float(acc[i][k] / acc[i][3]);
    }
    for (auto& c : pal) out.push_back({u8(c.v[0]), u8(c.v[1]), u8(c.v[2]), 255});
    return out;
}

static std::vector<Block> mesh(std::vector<uint32_t> cell, int w, int h, bool tall) {
    std::vector<Block> out;
    auto at = [&](int i, int j) -> uint32_t& { return tall ? cell[size_t(i) * w + j] : cell[size_t(j) * w + i]; };
    int A = tall ? h : w, B = tall ? w : h;
    for (int j = 0; j < B; j++) for (int i = 0; i < A; i++) {
        uint32_t c = at(i, j);
        if (!c) continue;
        // se prueba cada ancho posible y se queda con el rectángulo de mayor área
        int bestA = 0, bi = 1, bj = 1, len = 0, lim = A - i;
        while (len < lim && at(i + len, j) == c) len++;
        int cur = len;
        for (int d = 1; cur > 0; d++) {
            if (cur * d > bestA) { bestA = cur * d; bi = cur; bj = d; }
            if (j + d >= B) break;
            int k = 0;
            while (k < cur && at(i + k, j + d) == c) k++;
            cur = k;
        }
        for (int q = 0; q < bj; q++) for (int p = 0; p < bi; p++) at(i + p, j + q) = 0;
        RGBA col{uint8_t(c >> 24), uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)};
        out.push_back(tall ? Block{j, i, bj, bi, col} : Block{i, j, bi, bj, col});
    }
    return out;
}

ExportResult buildBlocks(Image const& img, ExportOptions const& o) {
    ExportResult res;
    int L = std::clamp(o.alphaLevels, 1, 4);
    res.levels = L;
    std::vector<uint8_t> lv(img.px.size());
    std::map<uint32_t, int> hist;
    for (size_t i = 0; i < img.px.size(); i++) {
        RGBA p = img.px[i];
        lv[i] = L == 1 ? (p.a >= std::max(1, o.alphaCut)) : uint8_t(std::lround(p.a / 255.f * L));
        if (!lv[i]) continue;
        p.a = 255;
        hist[key(p)]++;
    }
    if (hist.empty()) return res;
    auto pal = palette(hist, std::max(1, o.colors));
    std::unordered_map<uint32_t, RGBA> remap;
    std::map<uint32_t, int> used;
    for (auto [k, n] : hist) {
        RGBA c{uint8_t(k >> 24), uint8_t(k >> 16), uint8_t(k >> 8), 255};
        RGBA best = pal[0]; int bd = 1 << 30;
        for (auto p : pal) {
            int dr = p.r - c.r, dg = p.g - c.g, db = p.b - c.b, d = dr * dr * 3 + dg * dg * 6 + db * db;
            if (d < bd) { bd = d; best = p; }
        }
        best = gameColor(best);
        remap[k] = best;
        used[key(best)]++;
    }
    res.colors = int(used.size());
    std::vector<uint32_t> cell(img.px.size(), 0);
    for (size_t i = 0; i < cell.size(); i++) if (lv[i]) {
        RGBA p = img.px[i]; p.a = 255;
        RGBA c = remap[key(p)]; c.a = lv[i]; // nunca 0: marca "ocupado"
        cell[i] = key(c);
    }
    auto a = mesh(cell, img.w, img.h, false), b = mesh(std::move(cell), img.w, img.h, true);
    res.blocks = a.size() <= b.size() ? std::move(a) : std::move(b);
    return res;
}

static std::string num(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.4f", v);
    std::string s = b;
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    return s == "-0" ? "0" : s;
}

std::string objectString(std::vector<Block> const& bs, size_t from, size_t to, int W, int H, ObjectStyle const& s) {
    std::string out;
    for (size_t i = from; i < std::min(to, bs.size()); i++) {
        auto& b = bs[i];
        double x = s.centerX + (b.x + b.w * .5 - W * .5) * s.pixel;
        double y = s.centerY - (b.y + b.h * .5 - H * .5) * s.pixel;
        int h; float sa, v;
        hsvParts(b.color, h, sa, v);
        out += "1," + std::to_string(s.objectID);
        out += ",2," + num(x) + ",3," + num(y - 90); // el juego guarda la Y sin los 90 del suelo
        out += ",128," + num(b.w * s.pixel / s.objectSize) + ",129," + num(b.h * s.pixel / s.objectSize);
        out += ",21," + std::to_string(s.channel + std::max<int>(b.color.a, 1) - 1);
        out += ",41,1,43," + std::to_string(h) + "a" + num(sa) + "a" + num(v) + "a0a0";
        out += ",24," + std::to_string(s.zLayer) + ",25," + std::to_string(s.zOrder);
        if (s.editorLayer > 0) out += ",20," + std::to_string(s.editorLayer);
        if (s.group > 0) out += ",57," + std::to_string(s.group);
        // sin atenuación ni efecto de entrada, sin brillo, sin colisión
        out += ",64,1,67,1,96,1,121,1;";
    }
    return out;
}

} // namespace paint
