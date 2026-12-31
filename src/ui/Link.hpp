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
// Pone en el nivel la canción que acompaña al archivo (<nombre>.mp3), si la hay. Una canción elegida por el
// usuario no se cambia: el resultado es Kept
enum class Song { None, Set, Kept };
void song(GJGameLevel* level, std::string const& file, std::function<void(geode::Result<Song>)> done);
void follow(GJGameLevel* level, std::string const& file);
void upload(std::string name, std::vector<uint8_t> data, std::function<void(bool)> done = {});
// Manda un nivel como referencia: una línea JSON con sus datos y luego el nivel tal como lo guarda el juego
void share(GJGameLevel* level, std::string const& data, std::string kind, std::function<void(bool)> done);
// El juego descarga el nivel con ese ID y lo manda como referencia
void shareByID(int id, std::function<void(geode::Result<>)> done);
// Prepara en tus niveles un reemplazo casi vacío de un nivel publicado tuyo, para actualizarlo cuando no se puede borrar.
// Solo crea el nivel local: pasarlo y subirlo lo hace el usuario
void blank(int id, std::function<void(geode::Result<>)> done);
// IDs pedidos en pedidos.txt del servidor que todavía no se han mandado; vacío si no hay
void pending(std::function<void(std::vector<int>)> done);
void say(GJGameLevel* level, std::string text, std::string id, cocos2d::CCPoint at, std::function<void(bool)> done);
// Manda un archivo del teléfono en trozos (el servidor acepta 25 MB por archivo). done recibe el nombre y cuántos trozos
void sendFile(std::string path, std::function<void(int)> progress, std::function<void(geode::Result<std::string>)> done);
void note(GJGameLevel* level, std::string text, cocos2d::CCPoint at, std::function<void(bool)> done);
// Autoprueba: los choques se apuntan sin terminar la prueba; skipFrame descuenta el tirón de una captura
void automatic(bool on);
void skipFrame();
}
