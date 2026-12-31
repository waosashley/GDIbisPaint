#pragma once
#include "Document.hpp"

namespace paint {

struct BrushPreset {
    char const* name;
    float hardness;  // 0 difuso .. 1 duro
    float spacing;   // separación entre sellos, fracción del tamaño
    float flow;      // cuánto deposita cada sello
    bool buildup;    // se acumula al repasar (aerógrafo)
    float texture;   // 0..1 grano
    float aspect;    // 1 redondo, <1 plano
    float angle;     // grados
    float scatter;   // dispersión, fracción del tamaño
    bool pixel;      // sin suavizado
    bool glow;       // centro blanco
    bool halftone;
    bool taper;      // afina las puntas del trazo
    float defSize;
};
std::vector<BrushPreset> const& brushPresets();

enum class StrokeKind { Paint, Erase, Smudge, Blur, Liquify };

struct Symmetry {
    enum Mode { None, Vertical, Horizontal, Quad, Radial6, Radial8, Count } mode = None;
    Vec center;
    // Copias simétricas de un punto (la primera es el propio punto)
    std::vector<Vec> apply(Vec p) const;
};

struct StrokeOptions {
    StrokeKind kind = StrokeKind::Paint;
    int preset = 0;
    float size = 6;       // diámetro en píxeles del lienzo
    float opacity = 1;
    RGBA color{0, 0, 0, 255};
    int stabilizer = 0;   // 0..10
    Symmetry symmetry;
};

// Un trazo del dedo. begin() guarda el paso de historial; cancel() lo deja todo como estaba.
class Stroke {
public:
    Stroke(Document& doc, StrokeOptions opt);
    void begin(Vec p);
    void move(Vec p);
    void end();
    void cancel();
    Rect takeDirty() { Rect r = m_dirty; m_dirty = {}; return r; }

private:
    struct Stamp { Vec p; float dist; };
    void segment(Vec a, Vec b);
    void curve(Vec a, Vec c, Vec b);
    void place(Stamp s, float size);
    void maskStamp(Vec p, float size, uint32_t seed);
    void directStamp(Vec p, Vec delta, size_t copy);
    void apply(Rect r);
    float tip(float dx, float dy, float size, int x, int y) const;

    Document& m_doc;
    StrokeOptions m_opt;
    BrushPreset m_br;
    std::shared_ptr<Image> m_before;
    std::vector<float> m_mask;
    std::vector<Stamp> m_stamps;
    struct Carry { std::vector<float> px; int d = 0; bool ready = false; };
    std::vector<Carry> m_carry;
    Vec m_smooth, m_last, m_mid, m_raw;
    float m_dist = 0, m_left = 0;
    bool m_moved = false;
    Rect m_dirty, m_all;
};

} // namespace paint
