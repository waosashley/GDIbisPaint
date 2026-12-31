#pragma once
#include "Types.hpp"

namespace paint {

struct ExportOptions {
    int colors = 32;        // paleta máxima
    int alphaLevels = 1;    // 1 = solido; 4 = cuatro transparencias
    int alphaCut = 128;     // con alphaLevels=1, por debajo no se dibuja
    float pixel = 1.5f;     // unidades del editor por píxel (30 = un bloque)
};

struct Block {              // rectángulo de un solo color
    int x, y, w, h;
    RGBA color;             // a = nivel 1..alphaLevels
};

struct ExportResult {
    std::vector<Block> blocks;
    int colors = 0;
    int levels = 1;
};

ExportResult buildBlocks(Image const& img, ExportOptions const& o);

struct ObjectStyle {
    int objectID = 211;
    float objectSize = 30;    // tamaño del objeto a escala 1
    float centerX = 0, centerY = 0;
    float pixel = 1.5f;
    int channel = 990;        // canal rojo puro; nivel n usa channel + n - 1
    int editorLayer = 0;
    int group = 0;            // 0 = sin grupo
    int zLayer = 3;
    int zOrder = 0;
};
// Texto de objetos en el formato de guardado de Geometry Dash
std::string objectString(std::vector<Block> const& b, size_t from, size_t to, int imgW, int imgH, ObjectStyle const& s);
// Color final tal y como lo verá el juego (HSV con dos decimales)
RGBA gameColor(RGBA c);

} // namespace paint
