#include "LevelExport.hpp"
#include <unordered_set>
using namespace geode::prelude;

namespace level {
namespace {
constexpr int ObjectID = 211; // bloque liso de 30x30 que admite color

std::vector<GJEffectManager*> managers(LevelEditorLayer* lel) {
    std::vector<GJEffectManager*> v;
    if (lel->m_effectManager) v.push_back(lel->m_effectManager);
    if (lel->m_levelSettings && lel->m_levelSettings->m_effectManager && lel->m_levelSettings->m_effectManager != lel->m_effectManager)
        v.push_back(lel->m_levelSettings->m_effectManager);
    return v;
}

bool isOurs(ColorAction* a, float op) {
    return a && a->m_fromColor.r == 255 && a->m_fromColor.g == 0 && a->m_fromColor.b == 0 && a->m_copyID <= 0 &&
        !a->m_blending && std::fabs(a->m_fromOpacity - op) < .02f;
}

// Busca canales seguidos que sean nuestros o que nadie use. Un canal ajeno nunca se toca.
int findChannels(LevelEditorLayer* lel, int levels) {
    std::unordered_set<int> used;
    for (auto o : CCArrayExt<GameObject*>(lel->m_objects)) {
        if (o->m_baseColor) used.insert(o->m_baseColor->m_colorID);
        if (o->m_detailColor) used.insert(o->m_detailColor->m_colorID);
        if (auto e = typeinfo_cast<EffectGameObject*>(o)) used.insert(e->m_targetColor);
    }
    auto ms = managers(lel);
    if (ms.empty()) return 0;
    for (int base = 996; base >= 5; base -= 4) {
        bool ok = true;
        for (int i = 0; i < levels && ok; i++) {
            bool inUse = used.contains(base + i);
            ok = !inUse || isOurs(ms.back()->getColorAction(base + i), float(i + 1) / levels);
        }
        if (ok) return base;
    }
    return 0;
}

void setupChannels(LevelEditorLayer* lel, int base, int levels) {
    for (auto m : managers(lel)) for (int i = 0; i < levels; i++) {
        auto a = m->getColorAction(base + i);
        if (!a) continue;
        float op = float(i + 1) / levels;
        a->m_color = a->m_fromColor = a->m_toColor = {255, 0, 0};
        a->m_currentOpacity = a->m_fromOpacity = a->m_toOpacity = op;
        a->m_blending = false;
        a->m_playerColor = -1;
        a->m_copyID = 0;
        m->colorActionChanged(a);
    }
    lel->updateLevelColors();
}
} // namespace

CCPoint viewCenter(LevelEditorLayer* lel) {
    return lel->m_objectLayer->convertToNodeSpace(CCDirector::get()->getWinSize() / 2);
}

static CCArray* aliveLast(LevelEditorLayer* lel) {
    auto out = CCArray::create();
    // Se guarda en la propia capa del editor: se libera sola al salir del nivel
    auto last = typeinfo_cast<CCArray*>(lel->getUserObject("last-drawing"_spr));
    if (!last) return out;
    std::unordered_set<GameObject*> now;
    for (auto o : CCArrayExt<GameObject*>(lel->m_objects)) now.insert(o);
    for (auto o : CCArrayExt<GameObject*>(last)) if (now.contains(o)) out->addObject(o);
    return out;
}

bool hasLast(LevelEditorLayer* lel) { return aliveLast(lel)->count() > 0; }

Result<size_t> place(LevelEditorLayer* lel, paint::Image const& img, paint::ExportResult const& r, Options const& o) {
    auto ui = lel->m_editorUI;
    if (!ui) return Err("El editor no está listo");
    if (r.blocks.empty()) return Err("El dibujo está vacío");
    int ch = findChannels(lel, r.levels);
    if (!ch) return Err("No quedan canales de color libres en el nivel");
    setupChannels(lel, ch, r.levels);

    float size = 30;
    if (auto probe = GameObject::createWithKey(ObjectID)) if (probe->getContentWidth() > 1) size = probe->getContentWidth();

    paint::ObjectStyle st;
    st.objectID = ObjectID;
    st.objectSize = size;
    st.centerX = o.center.x;
    st.centerY = o.center.y;
    st.pixel = o.ex.pixel;
    st.channel = ch;
    st.editorLayer = std::max<int>(0, lel->m_currentLayer);
    st.zLayer = o.zLayer;
    if (o.group) st.group = lel->getNextFreeGroupID({});

    auto str = paint::objectString(r.blocks, 0, r.blocks.size(), img.w, img.h, st);
    ui->deselectAll();
    auto arr = lel->createObjectsFromString(str, true, true);
    if (!arr || !arr->count()) return Err("El juego no pudo crear los objetos");
    // Un único paso en el "deshacer" del editor
    lel->addToUndoList(UndoObject::createWithArray(arr, UndoCommand::Paste), false);

    if (o.replace) {
        auto old = aliveLast(lel);
        if (old->count()) {
            lel->addToUndoList(UndoObject::createWithArray(old, UndoCommand::DeleteMulti), false);
            for (auto obj : CCArrayExt<GameObject*>(old)) lel->removeObject(obj, true);
        }
    }
    lel->setUserObject("last-drawing"_spr, arr);
    ui->selectObjects(arr, true);
    ui->updateButtons();
    log::info("Dibujo colocado: {} objetos, canal {}, grupo {}", arr->count(), ch, st.group);
    return Ok(size_t(arr->count()));
}

Result<size_t> placeAnim(LevelEditorLayer* lel, paint::AnimInfo const& a) {
    auto ui = lel->m_editorUI;
    if (!ui) return Err("El editor no está listo");
    int ch = findChannels(lel, 1);
    if (!ch) return Err("No quedan canales de color libres en el nivel");
    // Grupos seguidos por encima de todos los que ya usa el nivel (en objetos o como objetivo de triggers)
    int top = 0;
    for (auto o : CCArrayExt<GameObject*>(lel->m_objects)) {
        if (o->m_groups) for (int i = 0; i < std::min<int>(o->m_groupCount, 10); i++) top = std::max<int>(top, (*o->m_groups)[i]);
        if (auto e = typeinfo_cast<EffectGameObject*>(o)) top = std::max({top, e->m_targetGroupID, e->m_centerGroupID});
    }
    if (top + a.groups > 9999) return Err("No quedan grupos libres en el nivel");
    auto str = paint::expandAnim(a, ch, top + 1);
    if (str.empty()) return Err("El archivo de animación está dañado");
    setupChannels(lel, ch, 1);
    ui->deselectAll();
    auto arr = lel->createObjectsFromString(str, true, true);
    if (!arr || !arr->count()) return Err("El juego no pudo crear los objetos");
    lel->addToUndoList(UndoObject::createWithArray(arr, UndoCommand::Paste), false);
    ui->updateButtons();
    log::info("Animación: {} de {} objetos, canal {}, grupos {}-{}", arr->count(), a.objects, ch, top + 1, top + a.groups);
    return Ok(size_t(arr->count()));
}
}
