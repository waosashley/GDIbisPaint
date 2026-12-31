#pragma once
#include <Geode/Geode.hpp>

// Autoprueba: en un nivel vacío del editor, trae el último nivel del servidor, lo juega solo y envía cómo salió.
namespace autotest {
bool active(LevelEditorLayer* lel);
geode::Result<> start(LevelEditorLayer* lel, bool play);     // play: jugarlo solo; si no, solo tenerlo al día
void stop(LevelEditorLayer* lel);
}
