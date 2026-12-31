#pragma once
#include "Document.hpp"
#include <optional>

namespace paint {
// Proyecto con todas sus capas (formato propio .gdip)
std::vector<uint8_t> saveProject(Document const& d);
std::unique_ptr<Document> loadProject(uint8_t const* p, size_t n); // null si está dañado
std::vector<uint8_t> encodePNG(Image const& img);
std::vector<uint8_t> encodePNG8(Image const& img);     // 252 colores con tramado: cuatro veces más chico, para capturas
}
