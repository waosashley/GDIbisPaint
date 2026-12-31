#pragma once
#include <Geode/Geode.hpp>

// Charla con Claude a través del servidor del usuario: los mensajes van a /partidas y la conversación se lee de chat.json
namespace chat {
void open(LevelEditorLayer* lel);
void attach(LevelEditorLayer* lel);     // elegir un video o imagen y mandarlo como referencia
}
