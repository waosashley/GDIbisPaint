#include "Types.hpp"

namespace paint {

HSV toHSV(RGBA c) {
    float r = c.r / 255.f, g = c.g / 255.f, b = c.b / 255.f;
    float mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
    HSV o{0, mx > 0 ? d / mx : 0, mx};
    if (d > 0) {
        if (mx == r) o.h = 60 * std::fmod((g - b) / d, 6.f);
        else if (mx == g) o.h = 60 * ((b - r) / d + 2);
        else o.h = 60 * ((r - g) / d + 4);
        if (o.h < 0) o.h += 360;
    }
    return o;
}

RGBA fromHSV(HSV c, uint8_t a) {
    float h = std::fmod(c.h, 360.f);
    if (h < 0) h += 360;
    float s = std::clamp(c.s, 0.f, 1.f), v = std::clamp(c.v, 0.f, 1.f);
    auto f = [&](float n) {
        float k = std::fmod(n + h / 60, 6.f);
        return u8(255 * (v - v * s * std::max(0.f, std::min({k, 4 - k, 1.f}))));
    };
    return {f(5), f(3), f(1), a};
}

RGBA sampleBilinear(Image const& img, float x, float y) {
    int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    float fx = x - x0, fy = y - y0, r = 0, g = 0, b = 0, a = 0;
    for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) {
        float w = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
        if (w <= 0 || !img.in(x0 + i, y0 + j)) continue;
        RGBA p = img.at(x0 + i, y0 + j);
        float wa = w * p.a;
        a += wa; r += p.r * wa; g += p.g * wa; b += p.b * wa;
    }
    if (a < .5f) return {};
    return {u8(r / a), u8(g / a), u8(b / a), u8(a)};
}

Image resize(Image const& s, int w, int h) {
    Image o(w, h);
    if (s.w < 1 || s.h < 1) return o;
    float sx = float(s.w) / w, sy = float(s.h) / h;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        if (sx <= 1 && sy <= 1) {
            float px = std::clamp((x + .5f) * sx - .5f, 0.f, s.w - 1.f);
            float py = std::clamp((y + .5f) * sy - .5f, 0.f, s.h - 1.f);
            o.at(x, y) = sampleBilinear(s, px, py);
            continue;
        }
        // al reducir se promedia el área para no perder detalles
        int x0 = std::min(int(x * sx), s.w - 1), x1 = std::clamp(int(std::ceil((x + 1) * sx)), x0 + 1, s.w);
        int y0 = std::min(int(y * sy), s.h - 1), y1 = std::clamp(int(std::ceil((y + 1) * sy)), y0 + 1, s.h);
        float r = 0, g = 0, b = 0, a = 0;
        for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) {
            RGBA p = s.at(i, j);
            r += float(p.r) * p.a; g += float(p.g) * p.a; b += float(p.b) * p.a; a += p.a;
        }
        if (a > 0) o.at(x, y) = {u8(r / a), u8(g / a), u8(b / a), u8(a / float((x1 - x0) * (y1 - y0)))};
    }
    return o;
}

} // namespace paint
