#include "Update.hpp"
#include "Link.hpp"
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/utils/crypto.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/general.hpp>

using namespace geode::prelude;

namespace update {
namespace {
bool s_busy = false, s_ready = false;   // s_ready: ya instalada, falta reiniciar

void tell(std::string const& t, NotificationIcon i) { Notification::create(t, i, 3)->show(); }
void fail(std::string const& t) {
    s_busy = false;
    log::warn("Actualizar: {}", t);
    tell(t, NotificationIcon::Error);
}
void askRestart() {
    createQuickPopup("Mod actualizado", LevelEditorLayer::get()
            ? "Hay que <cy>reiniciar el juego</c>.\n<cr>Lo que no hayas guardado en el editor se pierde</c>: si falta algo, toca Luego y guarda."
            : "Hay que <cy>reiniciar el juego</c> para usar la version nueva.",
        "Luego", "Reiniciar", [](auto, bool yes) { if (yes) game::restart(true); });
}

// Se prueba en una carpeta temporal; el mod instalado solo se cambia si el archivo es el esperado
Result<> install(std::string const& data, std::string const& hash, VersionInfo const& version) {
    if (geode::sha256(std::string_view(data)).toString() != hash) return Err("La descarga llego dañada. Prueba otra vez");
    ByteSpan bytes(reinterpret_cast<uint8_t const*>(data.data()), data.size());
    auto temp = dirs::getTempDir() / (std::string(Mod::get()->getID()) + ".nuevo.geode");
    if (file::writeBinary(temp, bytes).isErr()) return Err("No se pudo guardar la descarga");
    auto meta = ModMetadata::createFromGeodeFile(temp);
    bool good = !meta.hasErrors() && std::string(meta.getID()) == std::string(Mod::get()->getID()) && meta.getVersion() == version;
    std::error_code ec;
    std::filesystem::remove(std::filesystem::path(temp.string()), ec);
    if (!good) return Err("El archivo no es una version valida de este mod");
    if (file::writeBinarySafe(Mod::get()->getPackagePath(), bytes).isErr()) return Err("No se pudo instalar la version nueva");
    return Ok();
}

void download(std::string const& name, std::string const& hash, VersionInfo const& version) {
    s_busy = true;
    tell("Descargando " + version.toVString(), NotificationIcon::Loading);
    link::fetch(name, [hash, version](Result<std::string> r) {
        if (r.isErr()) return fail(r.unwrapErr());
        if (auto i = install(r.unwrap(), hash, version); i.isErr()) return fail(i.unwrapErr());
        s_busy = false;
        s_ready = true;
        askRestart();
    });
}
} // namespace

void check(bool asked) {
    if (s_ready) { if (asked) askRestart(); return; }
    if (s_busy || !link::ready()) return;
    s_busy = true;
    link::fetch("mod.json", [asked](Result<std::string> r) {
        s_busy = false;
        if (r.isErr()) { if (asked) tell("No se pudo buscar: el servidor no tiene versiones o no responde", NotificationIcon::Error); return; }
        auto js = matjson::parse(r.unwrap());
        auto get = [&](char const* k) { return js.isOk() ? js.unwrap()[k].asString().unwrapOr("") : std::string(); };
        auto name = get("archivo"), hash = get("sha256"), notes = get("notas");
        auto v = VersionInfo::parse(get("version"));
        if (v.isErr() || name.empty() || hash.size() != 64) { if (asked) tell("El servidor respondio algo raro", NotificationIcon::Error); return; }
        auto version = v.unwrap();
        if (!(version > Mod::get()->getVersion())) { if (asked) tell("Ya tienes la ultima: " + Mod::get()->getVersion().toVString(), NotificationIcon::Success); return; }
        // Sin pedirlo, solo se pregunta en el menú principal: nunca encima de una partida
        if (!asked && !CCScene::get()->getChildByType<MenuLayer>(0)) return;
        createQuickPopup("GD Ibis Paint", fmt::format("Hay una version nueva: <cg>{}</c> (tienes {}).\n{}", version.toVString(), Mod::get()->getVersion().toVString(), notes),
            "Ahora no", "Instalar", [name, hash, version](auto, bool yes) { if (yes) download(name, hash, version); });
    });
}
} // namespace update

class $modify(UpdateMenu, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        static bool once = false;       // una vez cada vez que se abre el juego
        if (!std::exchange(once, true)) this->runAction(CCSequence::create(CCDelayTime::create(1.5f), CCCallFunc::create(this, callfunc_selector(UpdateMenu::onLook)), nullptr));
        return true;
    }
    void onLook() { update::check(false); }
};
