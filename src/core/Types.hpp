#pragma once
// Motor de dibujo: C++ puro, sin depender de Geode ni de cocos2d (se prueba en PC).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace paint {

struct RGBA {
    uint8_t r = 0, g = 0, b = 0, a = 0; // alfa directo (no premultiplicado)
    bool operator==(RGBA const&) const = default;
};

struct Vec {
    float x = 0, y = 0;
    Vec operator+(Vec o) const { return {x + o.x, y + o.y}; }
    Vec operator-(Vec o) const { return {x - o.x, y - o.y}; }
    Vec operator*(float s) const { return {x * s, y * s}; }
    float len() const { return std::hypot(x, y); }
};

// Rectángulo semiabierto [x0,x1) x [y0,y1)
struct Rect {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    int w() const { return x1 - x0; }
    int h() const { return y1 - y0; }
    void add(Rect const& o) {
        if (o.empty()) return;
        if (empty()) { *this = o; return; }
        x0 = std::min(x0, o.x0); y0 = std::min(y0, o.y0);
        x1 = std::max(x1, o.x1); y1 = std::max(y1, o.y1);
    }
    Rect clip(int w, int h) const {
        return {std::clamp(x0, 0, w), std::clamp(y0, 0, h), std::clamp(x1, 0, w), std::clamp(y1, 0, h)};
    }
};

// Imagen con la fila 0 arriba
struct Image {
    int w = 0, h = 0;
    std::vector<RGBA> px;
    Image() = default;
    Image(int w, int h, RGBA c = {}) : w(w), h(h), px(size_t(w) * h, c) {}
    RGBA& at(int x, int y) { return px[size_t(y) * w + x]; }
    RGBA const& at(int x, int y) const { return px[size_t(y) * w + x]; }
    bool in(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
    Rect rect() const { return {0, 0, w, h}; }
};

using Mask = std::vector<uint8_t>; // w*h, 0..255

inline uint8_t u8(float v) { return uint8_t(std::clamp(v, 0.f, 255.f) + .5f); }

struct HSV { float h = 0, s = 0, v = 0; }; // h 0..360, s y v 0..1
HSV toHSV(RGBA c);
RGBA fromHSV(HSV c, uint8_t a = 255);

// Muestreo con interpolación correcta de la transparencia. (0,0) = centro del primer píxel.
RGBA sampleBilinear(Image const& img, float x, float y);
Image resize(Image const& src, int w, int h);

} // namespace paint
