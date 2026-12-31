#pragma once
#include "Document.hpp"

namespace paint {

struct FillOptions {
    RGBA color{0, 0, 0, 255};
    float opacity = 1;
    int tolerance = 32;      // 0..255
    int expand = 0;          // píxeles que crece por debajo de la línea
    int gap = 0;             // cierra huecos de la línea de hasta ~2*gap píxeles
    bool allLayers = true;   // tomar como referencia todas las capas visibles
    bool contiguous = true;
};
// Zona conectada con (x,y)
Mask floodMask(Document const& doc, int x, int y, FillOptions const& o);
bool bucketFill(Document& doc, int x, int y, FillOptions const& o); // false si no cambió nada

enum class SelMode { Replace, Add, Subtract };
void selectMask(Document& doc, Mask m, SelMode mode);
Mask polygonMask(int w, int h, std::vector<Vec> const& pts);
Mask rectMask(int w, int h, Vec a, Vec b);
Mask ellipseMask(int w, int h, Vec a, Vec b);

enum class Shape { Line, Rect, Ellipse, RectFill, EllipseFill, Count };
// `before` son los píxeles originales de la capa, para previsualizar mientras se arrastra
void drawShape(Document& doc, Image const& before, Shape s, Vec a, Vec b, float size, RGBA color, float opacity, bool aa);

enum class Filter { Blur, BrightContrast, HueSat, Invert, Gray, Posterize, Pixelate, Outline, Sharpen, Noise, LineArt, Count };
struct FilterInfo { char const* name; char const* a; char const* b; float defA, defB; }; // parámetros 0..1
FilterInfo const& filterInfo(Filter f);
void applyFilter(Document& doc, Image const& before, Filter f, float a, float b, RGBA color);

// Contenido "levantado" de la capa que se mueve/escala/gira
class Floating {
public:
    // Levanta lo seleccionado (o toda la capa). Vacío si no hay nada.
    static std::unique_ptr<Floating> lift(Document& doc);
    // Coloca una imagen externa en la capa actual (el que llama ya hizo checkpoint)
    static std::unique_ptr<Floating> place(Document& doc, Image img, float scale);

    Vec center;          // posición del centro en el lienzo
    float scaleX = 1, scaleY = 1, angle = 0; // radianes
    bool smooth = true;

    void render(Document& doc) const; // vuelve a dibujar la capa
    void cancel(Document& doc);
    Vec half() const { return {m_img.w * .5f, m_img.h * .5f}; }
    std::vector<Vec> corners() const;
    bool nothing() const { return m_img.px.empty(); }

private:
    Image m_img;
    std::shared_ptr<Image> m_rest, m_orig;
};

} // namespace paint
