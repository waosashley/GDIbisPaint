#pragma once
#include "../core/Brush.hpp"
#include "../core/IO.hpp"
#include "../core/Tools.hpp"
#include "Widgets.hpp"
#include <map>

namespace ui {

enum class Tool { Brush, Eraser, Smudge, Blur, Liquify, Fill, Picker, Lasso, RectSel, EllipseSel, Wand, Move, Shape, Text, Filter, Hand, Count };

class PaintLayer : public CCLayer {
public:
    static void open(LevelEditorLayer* lel);
    static bool isOpen();
    static void dismiss();      // cierra el pincel si está abierto (el dibujo sigue en memoria)
    ~PaintLayer() override;

    bool init(LevelEditorLayer* lel);
    void update(float dt) override;
    void registerWithTouchDispatcher() override;
    bool ccTouchBegan(CCTouch* t, CCEvent*) override;
    void ccTouchMoved(CCTouch* t, CCEvent*) override;
    void ccTouchEnded(CCTouch* t, CCEvent*) override;
    void ccTouchCancelled(CCTouch* t, CCEvent*) override;
    void keyBackClicked() override;

private:
    struct Chip { std::string label; std::string icon; bool active; std::function<void()> fn; };
    struct Finger { int id; CCPoint start, prev, now; };

    // construcción
    void rebuildUI();
    void buildLayers(CCNode* root);
    std::vector<Chip> chips();
    void rebuildCanvas();
    void resetView();
    void refreshAll() { m_dirty = {0, 0, m_doc->w, m_doc->h}; m_uiDirty = true; }
    void touchDoc() { m_changed = true; m_idle = 0; }
    void act(std::function<void()> f); // confirma lo pendiente, ejecuta y refresca

    // acciones
    void setTool(Tool t);
    void openTools();
    void openBrushes();
    void openMenu();
    void openFilters();
    void openBlend();
    void openGallery(int page = 0);
    void openNewCanvas();
    void openStabilizer();
    void openSymmetry();
    void openColor();
    void openText();
    void openExport();
    void importImage();
    void importAnimation();
    void placeText(std::string data, std::string source);
    void openLink();
    void toggleAuto();
    void sendLevel();
    void sendNote();
    void sendID();
    void blankLevel();
    void importBytes(std::vector<uint8_t> data);
    void exportPNG();
    void doUndo();
    void doRedo();
    bool commitPending();
    void cancelPending();
    bool pending() const { return m_float || m_filter; }
    void setColor(paint::RGBA c);
    void pickAt(paint::Vec p);
    void closeEditor();
    void notify(std::string s, NotificationIcon i = NotificationIcon::None);

    // archivos
    static asp::fs::Path folder();
    void save();
    void loadNamed(std::string name);
    void newDoc(int w, int h);

    // toques
    paint::Vec toCanvas(CCPoint p) const;
    void startTool(paint::Vec p);
    void moveTool(paint::Vec p);
    void endTool(paint::Vec p);
    void abortTool();
    void pinch();
    paint::StrokeOptions strokeOptions() const;
    bool overUI(CCPoint p) const;
    void drawOverlay();
    void showBrushSize();

    LevelEditorLayer* m_lel = nullptr;
    std::shared_ptr<paint::Document> m_doc;
    paint::Layout m_lay;

    CCLayerColor* m_back = nullptr;
    CCNode* m_canvas = nullptr; // coordenadas: píxeles del lienzo, centro en 0, Y hacia arriba
    CCSprite* m_sprite = nullptr;
    CCDrawNode* m_overlay = nullptr;
    CCDrawNode* m_cursor = nullptr;
    CCNode* m_ui = nullptr;
    paint::Image m_comp, m_display;
    paint::Rect m_dirty;
    bool m_uiDirty = false, m_layersOpen = false, m_full = false, m_seeLevel = false;
    int m_layerScroll = 0;

    Tool m_tool = Tool::Brush, m_lastPaint = Tool::Brush;
    int m_brush = 0;
    float m_sizes[int(Tool::Count)], m_opac[int(Tool::Count)];
    paint::RGBA m_color{0, 0, 0, 255};
    std::vector<paint::RGBA> m_recent;
    int m_stab = 2;
    paint::Symmetry::Mode m_sym = paint::Symmetry::None;
    paint::FillOptions m_fill{.tolerance = 40, .expand = 1, .gap = 0};
    paint::SelMode m_selMode = paint::SelMode::Replace;
    paint::Shape m_shape = paint::Shape::Line;

    std::vector<Finger> m_fingers;
    int m_maxFingers = 0;
    float m_touchTime = 0, m_travel = 0;
    bool m_toolActive = false, m_dragList = false, m_listMoved = false;
    float m_listStart = 0;
    int m_listScroll0 = 0;

    std::unique_ptr<paint::Stroke> m_stroke;
    std::vector<paint::Vec> m_path;
    std::shared_ptr<paint::Image> m_before;
    paint::Vec m_a, m_b;
    bool m_shapeDirty = false, m_floatDirty = false;

    std::unique_ptr<paint::Floating> m_float;
    bool m_floatImage = false;
    std::unique_ptr<paint::Filter> m_filter;
    float m_fa = 0, m_fb = 0;
    bool m_filterDirty = false;

    bool m_changed = false;
    float m_idle = 0, m_ants = 0, m_cursorTime = 0;
};
} // namespace ui
