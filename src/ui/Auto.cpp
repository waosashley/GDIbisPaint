#include "Auto.hpp"
#include "LevelExport.hpp"
#include "Link.hpp"
#include "PaintLayer.hpp"
#include "../core/IO.hpp"
#include <Geode/modify/GJBaseGameLayer.hpp>

using namespace geode::prelude;

namespace autotest {
namespace {
constexpr int CapW = 256, CapH = 116, CapCols = 4, CapMax = 64;

struct Bot {
    std::vector<std::pair<float, bool>> taps;   // x del jugador, pulsar o soltar
    std::vector<CCPoint> ship;                  // por dónde debe volar la nave
    size_t next = 0;
    float lastY = 0;
    bool held = false, on = false;

    static float num(matjson::Value const& v) { return float(v.asDouble().unwrapOr(0)); }
    bool load(std::string const& text) {
        *this = {};
        auto r = matjson::parse(text);
        if (r.isErr()) return false;
        auto js = r.unwrap();
        for (auto const& t : js["toques"]) if (t.isArray() && t.size() == 2) taps.push_back({num(t[0]), num(t[1]) > .5f});
        for (auto const& t : js["nave"]) if (t.isArray() && t.size() == 2) ship.push_back({num(t[0]), num(t[1])});
        return !taps.empty() || !ship.empty();
    }
    void press(GJBaseGameLayer* g, bool down) {
        if (down == held) return;
        held = down;
        g->handleButton(down, 1, true);
    }
    void tick(GJBaseGameLayer* g) {
        auto p = g->m_player1->getPosition();
        while (next < taps.size() && taps[next].first <= p.x) press(g, taps[next++].second);
        if (ship.size() > 1 && p.x >= ship.front().x && p.x <= ship.back().x && g->m_player1->m_isShip) {
            // Sigue la altura marcada, adelantándose según la velocidad que lleva
            auto i = std::ranges::upper_bound(ship, p.x, {}, &CCPoint::x);
            if (i != ship.begin() && i != ship.end()) {
                auto a = *(i - 1), b = *i;
                float want = a.y + (b.y - a.y) * (p.x - a.x) / std::max(.01f, b.x - a.x);
                press(g, p.y + (p.y - lastY) * 14 < want);
            }
        } else if (ship.size() > 1 && lastX <= ship.back().x && p.x > ship.back().x) press(g, false);
        lastX = p.x; lastY = p.y;
    }
    float lastX = 0;
} s_bot;

paint::Image shot() {
    auto win = CCDirector::get()->getWinSize();
    float k = .5f;
    int w = int(win.width * k), h = int(win.height * k);
    auto rt = CCRenderTexture::create(w, h, kCCTexture2DPixelFormat_RGBA8888);
    if (!rt) return paint::Image(1, 1);
    rt->beginWithClear(0, 0, 0, 1);
    kmGLPushMatrix();
    kmGLScalef(k, k, 1);
    CCDirector::get()->getRunningScene()->visit();
    kmGLPopMatrix();
    auto tex = rt->getSprite()->getTexture();
    int pw = tex->getPixelsWide(), ph = tex->getPixelsHigh();
    std::vector<uint8_t> px(size_t(pw) * ph * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, pw, ph, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    rt->end();
    paint::Image out(CapW, CapH);
    for (int y = 0; y < CapH; y++) for (int x = 0; x < CapW; x++) {
        auto s = &px[(size_t(CapH - 1 - y) * ph / CapH * pw + size_t(x) * pw / CapW) * 4];
        out.px[size_t(y) * CapW + x] = {s[0], s[1], s[2], 255};
    }
    return out;
}

class Runner : public CCNode {
    enum class State { Wait, Busy, Ready, Playing };
    LevelEditorLayer* m_lel = nullptr;
    State m_state = State::Wait;
    float m_busy = 0, m_timer = 0, m_shotAt = 0, m_length = 0;
    size_t m_placed = 0;
    size_t m_safeCount = 0, m_safeUndo = 0;     // cómo estaba el nivel al copiarlo
    bool m_oldIgnore = false;
    bool m_play = true;
    std::string m_name, m_seen;
    std::string m_only;                         // un nivel elegido de la lista: se pone una vez y termina
    float m_notice = 0;
    std::vector<paint::Image> m_shots;

    void say(std::string const& t, NotificationIcon i = NotificationIcon::Info) { Notification::create(t, i, 2)->show(); }
    std::string saved(char const* k) { return std::string(k) + "-" + std::string(m_lel->m_level->m_levelName); }
    void remember() {
        Mod::get()->setSavedValue<int64_t>(saved("puestos"), int64_t(m_placed));
        Mod::get()->setSavedValue(saved("visto"), m_seen);
    }
    void idle(float wait) { m_state = State::Wait; m_timer = wait; }
    // Un nivel elegido a mano no se reintenta solo: se dice por qué no se puso, en una ventana que no se pierda
    void failed(std::string const& why) {
        if (m_only.empty()) { say(why, NotificationIcon::Error); return idle(15); }
        FLAlertLayer::create("No se puso el nivel", why, "OK")->show();
        quit();
    }

    // Primero los niveles que se hayan pedido por ID (uno por vuelta), luego lo nuevo que haya para probar
    void look() {
        if (m_lel->m_playbackMode != PlaybackMode::Not) return idle(2);     // está probando el nivel: se espera
        m_state = State::Busy;
        if (!m_only.empty()) return chosen();
        link::pending([self = Ref(this)](std::vector<int> ids) {
            if (!self->getParent()) return;
            if (ids.empty()) return self->newest();
            auto id = ids.front();
            // Aunque falle no se repite: así no se insiste al servidor del juego
            Mod::get()->setSavedValue("mandado-" + std::to_string(id), true);
            link::shareByID(id, [self, id](Result<> r) {
                if (!self->getParent()) return;
                self->say(r.isOk() ? fmt::format("Referencia {} enviada", id) : r.unwrapErr(), r.isOk() ? NotificationIcon::Success : NotificationIcon::Error);
                self->idle(12);
            });
        });
    }
    void chosen() {
        m_name = m_only;
        m_notice = 0;
        say("Descargando " + m_name, NotificationIcon::Loading);
        link::fetch(m_name, [self = Ref(this)](Result<std::string> level) {
            if (!self->getParent()) return;
            if (level.isErr()) return self->failed(level.unwrapErr());
            self->withSong(level.unwrap());
        });
    }
    void newest() {
        link::list([self = Ref(this)](Result<std::vector<link::Item>> r) {
            if (!self->getParent()) return;
            if (r.isErr() || r.unwrap().empty()) return self->idle(15);
            auto it = r.unwrap().front();
            if (it.name + it.date == self->m_seen) return self->idle(10);
            self->m_seen = it.name + it.date;
            self->m_name = it.name;
            self->say("Descargando " + it.name, NotificationIcon::Loading);
            link::fetch(it.name, [self](Result<std::string> level) {
                if (!self->getParent()) return;
                if (level.isErr()) { self->say(level.unwrapErr(), NotificationIcon::Error); return self->idle(15); }
                if (!self->m_play) return self->withSong(level.unwrap());
                auto stem = self->m_name.substr(0, self->m_name.size() - 7);
                link::fetch(stem + ".toques.json", [self, text = level.unwrap()](Result<std::string> taps) {
                    if (!self->getParent()) return;
                    if (taps.isErr() || !s_bot.load(taps.unwrap())) { self->say("Ese nivel no trae los toques para jugarlo solo", NotificationIcon::Error); return self->idle(15); }
                    self->withSong(text);
                });
            });
        });
    }
    // Lo que no puso este modo es trabajo del usuario: antes de reemplazarlo se guarda una copia en sus niveles
    bool backup() {
        std::string data = m_lel->getLevelString();
        if (data.empty()) return false;
        if (!data.starts_with("H4sI")) {        // sin comprimir: se comprime y se comprueba que vuelve igual
            std::string packed = ZipUtils::compressString(data, false, 6, 0);
            if (packed.empty() || std::string(ZipUtils::decompressString(packed, false, 0)) != data) return false;
            data = packed;
        }
        auto from = m_lel->m_level;
        auto copy = GameLevelManager::get()->createNewLevel();
        if (!copy) return false;
        copy->m_levelName = std::string(from->m_levelName).substr(0, 14) + " copia";
        copy->m_levelDesc = from->m_levelDesc;
        copy->m_levelString = data;
        copy->m_audioTrack = from->m_audioTrack;
        copy->m_songID = from->m_songID;
        copy->m_songIDs = from->m_songIDs;
        copy->m_sfxIDs = from->m_sfxIDs;
        say("Copia guardada: " + std::string(copy->m_levelName), NotificationIcon::Success);
        return true;
    }
    void withSong(std::string const& text) {
        m_busy = 0;
        if (m_lel->m_playbackMode != PlaybackMode::Not) { m_seen.clear(); return idle(2); }
        size_t n = m_lel->m_objects->count(), undo = m_lel->m_undoObjects->count();
        bool mine = n == m_placed && !undo;
        if (n && !mine && !(n == m_safeCount && undo == m_safeUndo)) {
            if (!backup()) {
                if (!m_only.empty()) return failed("No se pudo guardar la copia de lo que habia, asi que no se toco nada.");
                say("No se pudo guardar la copia: no se toca el nivel", NotificationIcon::Error);
                return autotest::stop(m_lel);
            }
        }
        m_safeCount = n; m_safeUndo = undo;
        link::song(m_lel->m_level, m_name, [self = Ref(this), text](Result<link::Song> r) {
            if (!self->getParent()) return;
            if (r.isErr()) self->say(r.unwrapErr(), NotificationIcon::Warning);    // sin audio el nivel sirve igual
            self->put(text);
        });
    }
    void put(std::string const& text) {
        if (m_lel->m_playbackMode != PlaybackMode::Not) { m_seen.clear(); return idle(2); }
        // Si se editó mientras bajaba el audio, se vuelve a empezar para copiar también eso
        if (m_lel->m_objects->count() != m_safeCount || m_lel->m_undoObjects->count() != m_safeUndo) { m_seen.clear(); return idle(2); }
        paint::AnimInfo a;
        if (!paint::readAnim(text, a)) return failed("El nivel descargado no es valido");
        if (m_lel->m_objects->count()) {
            m_lel->m_editorUI->deselectAll();
            m_lel->removeAllObjects();
        }
        auto r = level::placeAnim(m_lel, a);
        m_placed = m_lel->m_objects->count();
        m_lel->m_undoObjects->removeAllObjects();       // desde aquí, algo que deshacer significa que alguien editó a mano
        m_lel->m_redoObjects->removeAllObjects();
        m_safeCount = m_placed; m_safeUndo = 0;
        remember();
        if (r.isErr()) return failed(r.unwrapErr());
        link::follow(m_lel->m_level, m_name);
        if (!m_only.empty()) { say(fmt::format("Nivel puesto: {} objetos", r.unwrap()), NotificationIcon::Success); return quit(); }
        m_length = a.seconds;
        if (!m_play) { say("Nivel actualizado", NotificationIcon::Success); return idle(6); }
        m_state = State::Ready;
        m_timer = 2;
    }
    void play() {
        if (m_lel->m_playbackMode != PlaybackMode::Not) return idle(5);
        m_shots.clear();
        m_shotAt = .1f;
        m_oldIgnore = m_lel->m_ignoreDamage;
        m_lel->m_ignoreDamage = true;           // se ve el nivel entero; los choques se apuntan aparte
        link::automatic(true);
        s_bot.next = 0; s_bot.held = false; s_bot.lastX = 0; s_bot.lastY = 105;
        s_bot.on = true;
        m_state = State::Playing;
        m_timer = 0;
        m_lel->m_editorUI->onPlaytest(nullptr);
    }
    // Las capturas van en hojas de 16 y de una en una: todas juntas tardaban demasiado con datos móviles
    void sendShots(size_t from, int sheetNo, bool again) {
        if (from >= m_shots.size()) {
            m_shots.clear();
            say("Autoprueba enviada", NotificationIcon::Success);
            return idle(10);
        }
        size_t n = std::min<size_t>(CapCols * CapCols, m_shots.size() - from);
        paint::Image sheet(CapW * CapCols, CapH * int((n + CapCols - 1) / CapCols));
        for (size_t i = 0; i < n; i++) {
            auto const& s = m_shots[from + i];
            if (s.w != CapW || s.h != CapH) continue;
            for (int y = 0; y < CapH; y++) std::copy_n(&s.px[size_t(y) * CapW], CapW, &sheet.px[(i / CapCols * CapH + y) * size_t(sheet.w) + i % CapCols * CapW]);
        }
        m_busy = 0;
        link::upload(fmt::format("{}.{}.captura.png", m_name.substr(0, m_name.size() - 7), sheetNo), paint::encodePNG8(sheet), [self = Ref(this), from, n, sheetNo, again](bool ok) {
            if (!self->getParent()) return;
            if (!ok && again) { self->say("No se pudieron enviar las capturas", NotificationIcon::Warning); self->m_shots.clear(); return self->idle(10); }
            ok ? self->sendShots(from + n, sheetNo + 1, false) : self->sendShots(from, sheetNo, true);
        });
    }
    void done() {
        restore();
        m_state = State::Busy;
        sendShots(0, 1, false);
    }
public:
    // Vale cualquier nivel; si es uno que puso este modo y sigue igual, no hace falta copiarlo
    void begin(bool play) {
        size_t n = m_lel->m_objects->count();
        if (n && !m_placed && int64_t(n) == Mod::get()->getSavedValue<int64_t>(saved("puestos"), 0) && !m_lel->m_undoObjects->count()) {
            m_placed = n;
            if (!play) m_seen = Mod::get()->getSavedValue<std::string>(saved("visto"), "");
        }
        if (play && !m_play) m_seen.clear();            // para que juegue también lo que ya está puesto
        m_play = play;
    }
    void beginOnly(std::string const& name) {
        begin(false);
        m_seen.clear();
        m_only = name;
    }
    ~Runner() override { s_bot.on = false; link::automatic(false); }
    void restore() {
        if (!s_bot.on) return;
        if (s_bot.held && m_lel->m_player1) s_bot.press(m_lel, false);
        s_bot.on = false;
        m_lel->m_ignoreDamage = m_oldIgnore;
        link::automatic(false);
    }
    void quit() {
        bool playing = m_state == State::Playing;
        restore();
        if (playing && m_lel->m_playbackMode != PlaybackMode::Not) m_lel->m_editorUI->onStopPlaytest(nullptr);
        removeFromParent();
    }
    void update(float dt) override {
        if (m_state == State::Busy) {           // sin respuesta en tres minutos: se vuelve a intentar
            if ((m_busy += dt) > 200) { m_busy = 0; idle(10); }
            if (!m_only.empty() && (m_notice += dt) > 5) { m_notice = 0; say("Sigue descargando...", NotificationIcon::Loading); }
            return;
        }
        m_busy = 0;
        if (m_state == State::Playing) {
            m_timer += dt;
            bool over = m_timer > m_length + 1.5f;
            if (over && m_lel->m_playbackMode != PlaybackMode::Not) m_lel->m_editorUI->onStopPlaytest(nullptr);
            if (over || (m_timer > 1 && m_lel->m_playbackMode == PlaybackMode::Not)) return done();
            if (m_timer >= m_shotAt && m_shots.size() < CapMax) { m_shotAt += .5f; m_shots.push_back(shot()); link::skipFrame(); }
            return;
        }
        if ((m_timer -= dt) > 0 || ui::PaintLayer::isOpen()) return;
        m_state == State::Ready ? play() : look();
    }
    static Runner* create(LevelEditorLayer* lel) {
        auto r = new Runner;
        r->init();
        r->autorelease();
        r->m_lel = lel;
        r->setID("autotest"_spr);
        r->scheduleUpdate();
        return r;
    }
};
Runner* find(LevelEditorLayer* lel) { return static_cast<Runner*>(lel->getChildByID("autotest"_spr)); }
}

bool active(LevelEditorLayer* lel) { return find(lel); }
void start(LevelEditorLayer* lel, bool play) {
    auto old = find(lel);
    Ref<Runner> r = old ? old : Runner::create(lel);
    r->begin(play);
    if (!old) lel->addChild(r);
}
void bring(LevelEditorLayer* lel, std::string const& name) {
    stop(lel);                                  // el modo en vivo lo cambiaría luego por el más nuevo
    Ref<Runner> r = Runner::create(lel);
    r->beginOnly(name);
    lel->addChild(r);
}
void stop(LevelEditorLayer* lel) { if (auto r = find(lel)) r->quit(); }
}

class $modify(AutoInput, GJBaseGameLayer) {
    void processCommands(float dt, bool half, bool last) {
        // Solo en el editor: nunca juega niveles normales ni en línea
        if (autotest::s_bot.on && m_isEditor && m_player1) autotest::s_bot.tick(this);
        GJBaseGameLayer::processCommands(dt, half, last);
    }
};
