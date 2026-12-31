#include "Link.hpp"
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GJAccountManager.hpp>
#include <Geode/binding/LevelDownloadDelegate.hpp>
#include <Geode/binding/MusicDownloadManager.hpp>
#include <Geode/binding/SongInfoObject.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/web.hpp>
#include <asp/time/Duration.hpp>

using namespace geode::prelude;

namespace link {
namespace {
std::string setting(char const* k) {
    auto s = Mod::get()->getSettingValue<std::string>(k);
    auto a = s.find_first_not_of(" \r\n\t"), b = s.find_last_not_of(" \r\n\t/");
    return a == std::string::npos || b == std::string::npos || b < a ? "" : s.substr(a, b - a + 1);
}
web::WebRequest request() {
    web::WebRequest r;
    r.header("Authorization", "Bearer " + setting("clave"));
    r.timeout(asp::Duration::fromSecs(90));
    return r;
}
std::string problem(web::WebResponse const& r) {
    if (r.code() == 401) return "El servidor no acepta la clave";
    if (r.code() == 404) return "Ese nivel ya no esta en el servidor";
    return r.code() > 0 ? fmt::format("El servidor respondio {}", r.code()) : "No se pudo conectar con el servidor";
}

// Una prueba del nivel: por dónde pasó el jugador, cuándo tocó y si hubo tirones
struct Run {
    std::string file;
    bool on = false, editor = false, dead = false;
    double t = 0, next = 0, worst = 0;
    int frames = 0, slow = 0;
    Ref<GameObject> mark;         // centro de la doki, para saber si sigue al jugador
    matjson::Value path = matjson::Value::array(), taps = matjson::Value::array(), hits = matjson::Value::array();
} s_run;
bool s_auto = false, s_skip = false;

double r2(double v) { return std::round(v * 100) / 100; }
std::string key(GJGameLevel* l) { return "seguir-" + std::string(l->m_levelName); }

void start(GJBaseGameLayer* g, bool editor) {
    s_run = {};
    if (!g->m_level || !ready() || !Mod::get()->getSettingValue<bool>("enviar")) return;
    s_run.file = Mod::get()->getSavedValue<std::string>(key(g->m_level), "");
    if (s_run.file.empty()) return;
    s_run.on = true;
    s_run.editor = editor;
    for (auto o : CCArrayExt<GameObject*>(g->m_objects))
        if (o->m_objectID == 211 && o->m_startPosition.x < 10 && std::abs(o->m_scaleX) < .012f) { s_run.mark = o; break; }
}

void step(GJBaseGameLayer* g, float dt) {
    auto& r = s_run;
    auto p = g->m_player1;
    if (!r.on || r.dead || !p) return;
    r.t += dt;
    if (!std::exchange(s_skip, false)) { r.frames++; r.slow += dt > .025f; r.worst = std::max<double>(r.worst, dt); }
    if (r.t < r.next || r.path.size() >= 6000) return;
    r.next = r.t + 1 / 30.;
    auto q = p->getPosition();
    int mode = p->m_isShip ? 1 : p->m_isBall ? 2 : p->m_isBird ? 3 : p->m_isDart ? 4 : p->m_isRobot ? 5 : p->m_isSpider ? 6 : p->m_isSwing ? 7 : 0;
    auto v = matjson::Value::array();
    for (double n : {r2(r.t), r2(q.x), r2(q.y)}) v.push(n);
    v.push(mode);
    v.push(p->m_isUpsideDown ? -1 : 1);
    if (r.mark) { auto m = r.mark->getRealPosition(); v.push(r2(m.x)); v.push(r2(m.y)); }
    r.path.push(v);
}

void finish(GJBaseGameLayer* g) {
    if (!s_run.on) return;
    auto r = std::exchange(s_run, {});
    if (r.t < .5 || !g->m_player1) return;
    auto q = g->m_player1->getPosition();
    auto body = matjson::makeObject({
        {"archivo", r.file}, {"modo", r.editor ? "editor" : "juego"}, {"auto", s_auto}, {"murio", r.dead}, {"choques", r.hits},
        {"t", r2(r.t)}, {"x", r2(q.x)}, {"y", r2(q.y)},
        {"cuadros", r.frames}, {"lentos", r.slow}, {"peor_ms", r2(r.worst * 1000)},
        {"toques", r.taps}, {"ruta", r.path}});
    auto req = request();
    req.header("Content-Type", "application/json");
    req.bodyString(body.dump(matjson::NO_INDENTATION));
    async::spawn(req.post(setting("servidor") + "/partidas"), [](web::WebResponse res) {
        if (!res.ok()) log::warn("Partida no enviada: {}", problem(res));
    });
}
void died(PlayerObject* p) {
    if (!s_run.on) return;
    if (!s_auto) { s_run.dead = true; return; }
    if (!p || s_run.hits.size() >= 500) return;
    auto v = matjson::Value::array();
    v.push(r2(s_run.t)); v.push(r2(p->getPositionX())); v.push(r2(p->getPositionY()));
    s_run.hits.push(v);
}
}

bool ready() { return setting("servidor").starts_with("https://") && !setting("clave").empty(); }

void list(std::function<void(Result<std::vector<Item>>)> done) {
    async::spawn(request().get(setting("servidor") + "/niveles"), [done](web::WebResponse res) {
        if (!res.ok()) return done(Err(problem(res)));
        auto js = res.json();
        if (js.isErr() || !js.unwrap().isArray()) return done(Err("El servidor respondio algo raro"));
        std::vector<Item> v;
        for (auto const& i : js.unwrap()) {
            Item it{i["nombre"].asString().unwrapOr(""), i["fecha"].asString().unwrapOr("")};
            if (it.name.ends_with(".gdanim")) v.push_back(it);
        }
        std::ranges::sort(v, [](auto& a, auto& b) { return a.date > b.date; }); // fechas ISO: orden alfabético
        done(Ok(v));
    });
}

void fetch(std::string name, std::function<void(Result<std::string>)> done) {
    for (char c : name) if (!isalnum(uint8_t(c)) && !strchr("._-", c)) return done(Err("Nombre de nivel no valido"));
    async::spawn(request().get(setting("servidor") + "/niveles/" + name), [done](web::WebResponse res) {
        if (!res.ok()) return done(Err(problem(res)));
        auto const& d = res.data();
        done(Ok(std::string(d.begin(), d.end())));
    });
}

void upload(std::string name, std::vector<uint8_t> data, std::function<void(bool)> done) {
    auto req = request();
    req.body(std::move(data));
    async::spawn(req.put(setting("servidor") + "/niveles/" + name), [done](web::WebResponse res) {
        if (!res.ok()) log::warn("Subida rechazada: {}", problem(res));
        if (done) done(res.ok());
    });
}
void share(GJGameLevel* l, std::string const& data, std::string kind, std::function<void(bool)> done) {
    std::string name;
    for (char c : std::string(l->m_levelName)) if (isalnum(uint8_t(c)) && name.size() < 40) name += c;
    int id = l->m_levelID.value();
    auto info = matjson::makeObject({
        {"tipo", kind}, {"id", id}, {"nombre", std::string(l->m_levelName)}, {"autor", std::string(l->m_creatorName)},
        {"cancion", l->m_songID}, {"pista", l->m_audioTrack}, {"canciones", std::string(l->m_songIDs)},
        {"estrellas", l->m_stars.value()}, {"demon", l->m_demon.value()}, {"dificultad", int(l->m_difficulty)}});
    auto text = info.dump(matjson::NO_INDENTATION) + "\n" + data;
    upload(fmt::format("{}-{}-{}.nivel.txt", kind, id, name.empty() ? "nivel" : name), {text.begin(), text.end()}, std::move(done));
}
struct Download : LevelDownloadDelegate {
    int id = 0;
    std::function<void(Result<>)> done;
    std::function<Result<>(GJGameLevel*)> use;           // si no hay, el nivel se manda como referencia
    LevelDownloadDelegate* before = nullptr;
    void end(Result<> r) {
        auto m = GameLevelManager::get();
        if (m->m_levelDownloadDelegate == this) m->m_levelDownloadDelegate = before;
        if (auto f = std::exchange(done, {})) f(std::move(r));
    }
    void levelDownloadFinished(GJGameLevel* l) override {
        std::string data = l ? std::string(l->m_levelString) : "";
        if (data.empty()) return end(Err("El juego no pudo leer ese nivel"));
        if (use) return end(use(l));
        share(l, data, "ref", [this](bool ok) { ok ? end(Ok()) : end(Err("No se pudo enviar al servidor")); });
    }
    void levelDownloadFailed(int) override { end(Err("El juego no encontro ese nivel")); }
};
static void byID(int id, std::function<Result<>(GJGameLevel*)> use, std::function<void(Result<>)> done) {
    static Download d;                                  // una descarga a la vez
    auto m = GameLevelManager::get();
    static time_t since = 0;                            // si una descarga se quedó colgada, al minuto se olvida
    if (d.done && time(nullptr) - since > 60) d.end(Err("La descarga tardo demasiado"));
    if (d.done || m->m_levelDownloadDelegate) return done(Err("Espera a que termine la otra descarga"));
    since = time(nullptr);
    d.id = id;
    d.use = std::move(use);
    d.done = std::move(done);
    d.before = nullptr;
    m->m_levelDownloadDelegate = &d;
    m->downloadLevel(id, false, 0);
}
void shareByID(int id, std::function<void(Result<>)> done) { byID(id, {}, std::move(done)); }
void blank(int id, std::function<void(Result<>)> done) {
    byID(id, [id](GJGameLevel* l) -> Result<> {
        int me = GJAccountManager::sharedState()->m_accountID;
        if (me <= 0) return Err("Inicia sesion en tu cuenta de Geometry Dash primero");
        if (l->m_accountID.value() != me) return Err("Ese nivel no es de tu cuenta");
        if (l->m_stars.value() > 0) return Err("Ese nivel esta calificado: no se puede cambiar asi");
        // Unos bloques en alto: se pasa sin tocar nada
        std::string data = "kS38,1_40_2_125_3_255_11_255_12_255_13_255_4_-1_6_1000_7_1_15_1_18_0_8_1|1_0_2_102_3_255_11_255_12_255_13_255_4_-1_6_1001_7_1_15_1_18_0_8_1|"
            "1_0_2_102_3_255_11_255_12_255_13_255_4_-1_6_1009_7_1_15_1_18_0_8_1|1_255_2_255_3_255_11_255_12_255_13_255_4_-1_6_1002_5_1_7_1_15_1_18_0_8_1|,"
            "kA13,0,kA15,0,kA16,0,kA14,,kA6,0,kA7,0,kA17,0,kA18,0,kS39,0,kA2,0,kA3,0,kA8,0,kA4,0,kA9,0,kA10,0,kA11,0;";
        for (int i = 0; i < 10; i++) data += fmt::format("1,1,2,{},3,225;", 315 + 30 * i);
        std::string packed = ZipUtils::compressString(data, false, 6, 0);
        if (packed.empty() || std::string(ZipUtils::decompressString(packed, false, 0)) != data) return Err("No se pudo preparar el nivel");
        auto n = GameLevelManager::get()->createNewLevel();
        if (!n) return Err("No se pudo crear el nivel");
        n->m_levelName = l->m_levelName;            // mismo nombre y mismo ID: el servidor lo toma como actualización
        n->m_levelID = id;
        n->m_levelVersion = l->m_levelVersion + 1;
        n->m_originalLevel = l->m_originalLevel.value();
        n->m_levelDesc = "Tml2ZWwgcmV0aXJhZG8=";          // "Nivel retirado"
        n->m_levelString = packed;
        n->m_unlisted = true;
        return Ok();
    }, std::move(done));
}
void pending(std::function<void(std::vector<int>)> done) {
    fetch("pedidos.txt", [done](Result<std::string> r) {
        std::vector<int> v;
        if (r.isOk()) {
            std::string n;
            for (char c : r.unwrap() + " ") {
                if (isdigit(uint8_t(c)) && n.size() < 10) { n += c; continue; }
                auto id = numFromString<int>(n).unwrapOr(0);
                if (id > 0 && v.size() < 20 && !Mod::get()->getSavedValue<bool>("mandado-" + n, false)) v.push_back(id);
                n.clear();
            }
        }
        done(v);
    });
}
void say(GJGameLevel* l, std::string text, std::string id, CCPoint at, std::function<void(bool)> done) {
    auto req = request();
    req.header("Content-Type", "application/json");
    req.bodyString(matjson::makeObject({{"chat", text}, {"id", id}, {"archivo", Mod::get()->getSavedValue<std::string>(key(l), "")},
        {"x", r2(at.x)}, {"y", r2(at.y)}}).dump(matjson::NO_INDENTATION));
    async::spawn(req.post(setting("servidor") + "/partidas"), [done](web::WebResponse res) { done(res.ok()); });
}
struct Sending {
    FILE* f = nullptr;
    long size = 0;
    int part = 0, parts = 0;
    std::string name;
    std::function<void(int)> progress;
    std::function<void(Result<std::string>)> done;
    ~Sending() { if (f) fclose(f); }
};
constexpr long Part = 8 << 20, MaxFile = 200l << 20;
void nextPart(std::shared_ptr<Sending> s) {
    if (s->part == s->parts) return s->done(Ok(fmt::format("{} ({} partes)", s->name, s->parts)));
    s->progress(int(100l * s->part / s->parts));
    std::vector<uint8_t> v(size_t(std::min(Part, s->size - s->part * Part)));
    if (fread(v.data(), 1, v.size(), s->f) != v.size()) return s->done(Err("No se pudo leer el archivo"));
    upload(fmt::format("{}.parte{:02}", s->name, s->part), std::move(v), [s](bool ok) {
        if (!ok) return s->done(Err("Se corto el envio: revisa tu internet"));
        s->part++;
        nextPart(s);
    });
}
void sendFile(std::string path, std::function<void(int)> progress, std::function<void(Result<std::string>)> done) {
    auto s = std::make_shared<Sending>();
    std::string ext;
    if (auto dot = path.rfind('.'); dot != std::string::npos) for (char c : path.substr(dot + 1)) ext += char(tolower(uint8_t(c)));
    static char const* const Ok_[] = {"png", "jpg", "jpeg", "webp", "gif", "mp4", "mkv", "webm", "mov", "3gp", "mp3", "ogg", "wav", "m4a", "gmd", "gdlvl", "txt"};
    if (std::ranges::none_of(Ok_, [&](char const* e) { return ext == e; })) return done(Err("Elige un video, imagen, audio o nivel"));
    s->f = fopen(path.c_str(), "rb");
    if (!s->f || fseek(s->f, 0, SEEK_END) || (s->size = ftell(s->f)) <= 0) return done(Err("No se pudo leer el archivo"));
    if (s->size > MaxFile) return done(Err("Es muy grande: maximo 200 MB. Recortalo primero"));
    rewind(s->f);
    s->parts = int((s->size + Part - 1) / Part);
    s->name = fmt::format("material-{}.{}", int64_t(time(nullptr)), ext);
    s->progress = std::move(progress);
    s->done = std::move(done);
    nextPart(s);
}
void note(GJGameLevel* l, std::string text, CCPoint at, std::function<void(bool)> done) {
    auto req = request();
    req.header("Content-Type", "application/json");
    req.bodyString(matjson::makeObject({{"nota", text}, {"archivo", Mod::get()->getSavedValue<std::string>(key(l), "")},
        {"x", r2(at.x)}, {"y", r2(at.y)}}).dump(matjson::NO_INDENTATION));
    async::spawn(req.post(setting("servidor") + "/partidas"), [done](web::WebResponse res) { done(res.ok()); });
}
void automatic(bool on) { s_auto = on; }
void skipFrame() { s_skip = true; }

void song(GJGameLevel* level, std::string const& file, std::function<void(Result<Song>)> done) {
    if (!level || file.size() < 8 || !file.ends_with(".gdanim")) return done(Ok(Song::None));
    auto name = file.substr(0, file.size() - 7) + ".mp3";
    async::spawn(request().get(setting("servidor") + "/niveles/" + name), [level = Ref(level), name, done](web::WebResponse res) {
        if (res.code() == 404) return done(Ok(Song::None));
        if (!res.ok()) return done(Err(problem(res)));
        auto const& d = res.data();
        bool mp3 = d.size() > 1000 && ((d[0] == 'I' && d[1] == 'D' && d[2] == '3') || (d[0] == 0xFF && (d[1] & 0xE0) == 0xE0));
        if (!mp3) return done(Err("El audio del servidor no es un MP3"));
        auto mine = [](int id) { return Mod::get()->getSavedValue<bool>("cancion-" + std::to_string(id), false); };
        if (level->m_songID > 0 && !mine(level->m_songID)) return done(Ok(Song::Kept));
        // <nombre>.cancion.json {id, nombre, artista}: número de una canción real, para poder publicar el nivel
        auto stem = name.substr(0, name.size() - 4);
        fetch(stem + ".cancion.json", [level, stem, done, mine, d = d](Result<std::string> r) {
            int real = 0;
            std::string title = stem, artist = "Claude";
            if (r.isOk()) if (auto js = matjson::parse(r.unwrap()); js.isOk()) {
                auto const& o = js.unwrap();
                real = int(o["id"].asInt().unwrapOr(0));
                title = o["nombre"].asString().unwrapOr(title);
                artist = o["artista"].asString().unwrapOr(artist);
            }
            auto m = MusicDownloadManager::sharedState();
            std::error_code ec;
            std::filesystem::path path;
            int id = real;
            if (real > 0) {
                path = std::string(m->pathForSong(id));
                if (!mine(id) && std::filesystem::exists(path, ec)) return done(Err("Ya tienes descargada la cancion " + std::to_string(id) + ": borrala y prueba otra vez"));
            } else {
                // Sin número, sale del contenido: otro audio es otro número. Entre 9.000.000 y 9.899.999 no hay canciones de
                // Newgrounds ni de la biblioteca del juego; si aun así hay un archivo que no puso el mod, se busca otro hueco
                uint32_t h = 2166136261u;
                for (auto c : d) h = (h ^ c) * 16777619u;
                id = 9000000 + int(h % 900000);
                for (int i = 0;; i++, id++) {
                    if (i == 20) return done(Err("No hay sitio para guardar el audio"));
                    path = std::string(m->pathForSong(id));
                    if (mine(id) || !std::filesystem::exists(path, ec)) break;
                }
            }
            if (auto w = file::writeBinary(path.string(), d); w.isErr()) return done(Err("No se pudo guardar el audio"));
            Mod::get()->setSavedValue("cancion-" + std::to_string(id), true);
            if (auto info = SongInfoObject::create(id, title, artist, 0, float(d.size()) / 1048576.f, "", 0, "", false, 0, 0))
                m->m_songObjects->setObject(info, std::to_string(id));
            level->m_songID = id;
            level->m_songIDs = "";
            done(Ok(Song::Set));
        });
    });
}
void follow(GJGameLevel* level, std::string const& file) {
    if (level) Mod::get()->setSavedValue(key(level), file);
}
}

class $modify(LinkEditor, LevelEditorLayer) {
    void onPlaytest() {
        LevelEditorLayer::onPlaytest();
        link::start(this, true);
    }
    void onStopPlaytest() {
        link::finish(this);
        LevelEditorLayer::onStopPlaytest();
    }
    void playerTookDamage(PlayerObject* p) {
        LevelEditorLayer::playerTookDamage(p);
        link::died(p);
    }
    void postUpdate(float dt) {
        LevelEditorLayer::postUpdate(dt);
        if (m_playbackMode == PlaybackMode::Playing) link::step(this, dt);
    }
};

class $modify(LinkEditorUI, EditorUI) {
    void playtestStopped() {
        link::finish(m_editorLayer);
        EditorUI::playtestStopped();
    }
};

class $modify(LinkPlay, PlayLayer) {
    void resetLevel() {
        link::finish(this);
        PlayLayer::resetLevel();
        link::start(this, false);
    }
    void destroyPlayer(PlayerObject* p, GameObject* o) {
        PlayLayer::destroyPlayer(p, o);
        if (p && p->m_isDead) link::died(p);
    }
    void levelComplete() {
        link::finish(this);
        PlayLayer::levelComplete();
    }
    void onQuit() {
        link::finish(this);
        PlayLayer::onQuit();
    }
    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        link::step(this, dt);
    }
};

class $modify(LinkInput, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool p1) {
        GJBaseGameLayer::handleButton(down, button, p1);
        auto& r = link::s_run;
        if (!r.on || r.dead || r.taps.size() >= 4000) return;
        auto v = matjson::Value::array();
        v.push(link::r2(r.t)); v.push(down ? 1 : 0);
        r.taps.push(v);
    }
};
