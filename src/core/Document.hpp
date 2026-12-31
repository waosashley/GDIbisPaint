#pragma once
#include "Types.hpp"
#include <deque>

namespace paint {

enum class Blend : uint8_t {
    Normal, Multiply, Add, Screen, Overlay, Darken, Lighten, Subtract,
    ColorDodge, ColorBurn, HardLight, SoftLight, Difference, Hue, Saturation, Color, Luminosity, Count
};
char const* blendName(Blend b);

struct Layer {
    std::string name;
    bool visible = true;
    bool clip = false;      // recorte a la capa inferior
    bool alphaLock = false; // bloquear transparencia
    bool locked = false;
    bool guide = false;     // solo guía para calcar: no se pasa al nivel
    float opacity = 1;
    Blend blend = Blend::Normal;
    std::shared_ptr<Image> px; // copia al escribir: el historial comparte los píxeles
};

RGBA blendPixel(RGBA dst, RGBA src, float alpha, Blend mode = Blend::Normal);

class Document {
public:
    static constexpr int MaxLayers = 24;
    static constexpr int MaxSize = 1024;

    Document(int w, int h);

    int w, h;
    std::vector<Layer> layers; // 0 = la de abajo
    int active = 0;
    std::shared_ptr<Mask> selection; // null = sin selección
    int nextLayer = 1;

    Layer& cur() { return layers[active]; }
    Layer const& cur() const { return layers[active]; }
    bool canPaint() const { return cur().visible && !cur().locked; }
    // Píxeles de la capa listos para modificar
    Image& edit() { return edit(active); }
    Image& edit(int i);
    float sel(int x, int y) const { return selection ? (*selection)[size_t(y) * w + x] / 255.f : 1.f; }

    // Historial: llamar a checkpoint() ANTES de modificar
    void checkpoint();
    void discardCheckpoint(); // la operación no cambió nada
    bool undo();
    bool redo();
    bool canUndo() const { return !m_undo.empty(); }
    bool canRedo() const { return !m_redo.empty(); }

    // Capas (cada una guarda su propio paso de historial)
    bool addLayer();
    bool duplicateLayer();
    bool removeLayer();
    bool moveLayer(int from, int to);
    bool mergeDown();
    void clearLayer();
    void flipLayer(bool horizontal);
    void flipCanvas(bool horizontal);
    void resizeCanvas(int nw, int nh, bool scale);

    // Mezcla las capas visibles en `out` (solo el rectángulo dado)
    void composite(Image& out, Rect r) const;
    Image flatten() const;
    // Lo que acaba en el nivel: sin las capas guía
    Image flattenForExport() const;

    void selectAll(bool on);
    void invertSelection();
    Rect contentBounds(Image const& img) const;

private:
    struct State {
        int w, h;
        std::vector<Layer> layers;
        int active;
        std::shared_ptr<Mask> selection;
        int nextLayer;
    };
    State snap() const { return {w, h, layers, active, selection, nextLayer}; }
    void restore(State s);
    void trim();
    std::deque<State> m_undo, m_redo, m_lostRedo;
};

} // namespace paint
