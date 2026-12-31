#pragma once
#include <Geode/Geode.hpp>
#include <functional>

// Conexión opcional con el servidor de niveles del usuario (dirección y clave en los ajustes del mod)
namespace link {
struct Item { std::string name, date; };
bool ready();                                       // hay dirección https y clave
void list(std::function<void(geode::Result<std::vector<Item>>)> done);          // animaciones guardadas, la más nueva primero
void fetch(std::string name, std::function<void(geode::Result<std::string>)> done);
// Desde ahora las pruebas de este nivel se envían (si está activado en los ajustes)
void follow(GJGameLevel* level, std::string const& file);
void upload(std::string name, std::vector<uint8_t> data);
// Autoprueba: los choques se apuntan sin terminar la prueba; skipFrame descuenta el tirón de una captura
void automatic(bool on);
void skipFrame();
}
