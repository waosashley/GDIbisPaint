#pragma once
#include <Geode/Geode.hpp>

// Actualizar el mod desde el servidor del usuario, sin pasar por la carpeta de descargas. Nada se instala sin aceptarlo.
// El servidor guarda mod.json {version, archivo, sha256, notas} y el .geode
namespace update {
void check(bool asked);     // asked: lo pidió el usuario, así que también avisa si no hay nada nuevo
}
