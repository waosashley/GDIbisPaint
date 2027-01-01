#pragma once
#include <Geode/Geode.hpp>

// Autoprueba: trae al editor el último nivel del servidor, lo juega solo y envía cómo salió.
// Si el nivel abierto tenía algo del usuario, antes guarda una copia en sus niveles.
namespace autotest {
bool active(LevelEditorLayer* lel);
void start(LevelEditorLayer* lel, bool play);     // play: jugarlo solo; si no, solo tenerlo al día
void stop(LevelEditorLayer* lel);
void bring(LevelEditorLayer* lel, std::string const& name);     // pone una vez el nivel elegido; apaga el modo en vivo
}
