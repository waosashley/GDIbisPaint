#pragma once
#include "LevelExport.hpp"
#include "Widgets.hpp"
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/binding/ColorSelectDelegate.hpp>

namespace ui {
struct GridItem {
    std::string label;
    CCNode* pic = nullptr;
    bool active = false;
    std::function<void()> fn;
};
// Ventana con una cuadrícula de opciones; al elegir una se cierra
class GridPopup : public Popup {
public:
    static void open(std::string title, std::vector<GridItem> items, int cols, bool wide = false);
protected:
    bool setup(std::string title, std::vector<GridItem> items, int cols, bool wide);
};

class InputPopup : public Popup {
public:
    static void open(std::string title, std::string initial, std::function<void(std::string)> done);
protected:
    bool setup(std::string title, std::string initial, std::function<void(std::string)> done);
    TextInput* m_input = nullptr;
};

class ColorPopup : public Popup, public cocos2d::extension::ColorPickerDelegate {
public:
    static void open(paint::RGBA cur, std::vector<paint::RGBA> recent, std::function<void(paint::RGBA)> changed);
protected:
    bool setup(paint::RGBA cur, std::vector<paint::RGBA> recent, std::function<void(paint::RGBA)> changed);
    void colorValueChanged(ccColor3B c) override;
    void refresh(bool hex);
    void onClose(CCObject* o) override;
    std::function<void(paint::RGBA)> m_changed;
    paint::RGBA m_col;
    cocos2d::extension::CCControlColourPicker* m_picker = nullptr;
    CCLayerColor* m_now = nullptr;
    TextInput* m_hex = nullptr;
    bool m_quiet = false;
};

class ExportPopup : public Popup {
public:
    // viewCenter/viewPixel: posición y tamaño con que el lienzo se ve ahora sobre el nivel
    static void open(LevelEditorLayer* lel, paint::Image img, CCPoint viewCenter, float viewPixel, std::function<void()> done);
protected:
    bool setup(LevelEditorLayer* lel, paint::Image img, CCPoint viewCenter, float viewPixel, std::function<void()> done);
    void rebuild();
    void compute();
    LevelEditorLayer* m_lel = nullptr;
    paint::Image m_img;
    paint::ExportResult m_res;
    CCPoint m_viewCenter;
    float m_viewPixel = 1;
    std::function<void()> m_done;
    CCNode* m_body = nullptr;
    level::Options m_opt;
    bool m_onView = false;
    int m_px = 5;
};
} // namespace ui
