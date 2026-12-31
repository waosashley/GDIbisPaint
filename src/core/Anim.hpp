#pragma once
#include <string>
#include <string_view>

namespace paint {
struct AnimInfo { int groups = 0; float seconds = 0; int objects = 0; std::string_view body; };
// Cabecera "GDANIM1 grupos segundos" y, en la segunda línea, los objetos. false si no es válido.
bool readAnim(std::string_view file, AnimInfo& out);
// Cambia @C por el canal y @Gn@ por firstGroup + n - 1. Vacío si el archivo está dañado.
std::string expandAnim(AnimInfo const& a, int channel, int firstGroup);
}
