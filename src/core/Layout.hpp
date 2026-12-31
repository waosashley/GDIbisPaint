#pragma once
// Reparto de la pantalla (puntos de cocos, origen abajo a la izquierda). Sin dependencias para poder probarlo.
#include <algorithm>
#include <vector>

namespace paint {
struct Box {
    float x = 0, y = 0, w = 0, h = 0;
    bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    float cx() const { return x + w / 2; }
    float cy() const { return y + h / 2; }
};
struct Layout {
    Box top, sliders, bottom, chips, canvas, layers;
    static constexpr float RowH = 32;
    // safeL / safeR: márgenes por la cámara del móvil
    Layout() = default;
    Layout(float W, float H, float safeL, float safeR) {
        float x = safeL, w = W - safeL - safeR;
        bottom = {x, 0, w, 36};
        sliders = {x, 36, w, 24};
        top = {x, H - 30, w, 30};
        chips = {x, 60, w, 24};
        canvas = {x, 60, w, H - 90};
        layers = {x + w - 236, 60, 236, H - 90};
    }
    static std::vector<Box> spread(Box bar, int n, float bw) {
        std::vector<Box> o;
        float cell = bar.w / n;
        bw = std::min(bw, cell - 2);
        for (int i = 0; i < n; i++) o.push_back({bar.x + cell * (i + .5f) - bw / 2, bar.y + 2, bw, bar.h - 4});
        return o;
    }
    // Panel de capas: botones a la izquierda, lista a la derecha
    Box layerActions() const { return {layers.x + 4, layers.y + 4, 58, layers.h - 8}; }
    Box layerList() const { return {layers.x + 66, layers.y + 54, layers.w - 70, layers.h - 58}; }
    Box layerProps() const { return {layers.x + 66, layers.y + 4, layers.w - 70, 48}; }
    int visibleRows() const { return std::max(1, int(layerList().h / RowH)); }
};
} // namespace paint
