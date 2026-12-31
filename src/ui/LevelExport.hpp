#pragma once
#include <Geode/Geode.hpp>
#include "../core/Anim.hpp"
#include "../core/Export.hpp"

namespace level {
struct Options {
    paint::ExportOptions ex;
    cocos2d::CCPoint center; // en coordenadas del nivel
    int zLayer = 3;
    bool replace = false;    // quitar antes el último dibujo colocado
    bool group = true;       // darle un grupo libre
};
cocos2d::CCPoint viewCenter(LevelEditorLayer* lel);
bool hasLast(LevelEditorLayer* lel);
geode::Result<size_t> place(LevelEditorLayer* lel, paint::Image const& img, paint::ExportResult const& r, Options const& o);
// Coloca una animación hecha con tools/video2gd.py al comienzo del nivel
geode::Result<size_t> placeAnim(LevelEditorLayer* lel, paint::AnimInfo const& a);
}
