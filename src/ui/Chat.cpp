#include "Chat.hpp"
#include "Auto.hpp"
#include "Link.hpp"
#include "PaintLayer.hpp"
#include "Widgets.hpp"
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>

using namespace geode::prelude;

namespace chat {
namespace {
struct Msg { bool mine; std::string text, id; bool failed = false; };
std::vector<Msg> s_msgs, s_sending;     // lo que dice el servidor, y lo mandado que aún no aparece ahí
std::string s_state;
bool s_loaded = false;

// Líneas de como mucho `max` letras (cuenta letras y no bytes, por las tildes)
std::vector<std::string> wrap(std::string const& s, size_t max) {
    std::vector<std::string> out;
    std::string line, word;
    size_t ln = 0, wn = 0;
    auto flush = [&] {
        if (ln && ln + 1 + wn > max) { out.push_back(line); line.clear(); ln = 0; }
        if (wn) { line += (ln ? " " : "") + word; ln += wn + (ln ? 1 : 0); }
        word.clear(); wn = 0;
    };
    for (size_t i = 0; i < s.size();) {
        size_t n = 1;
        while (i + n < s.size() && (uint8_t(s[i + n]) & 0xC0) == 0x80) n++;
        if (s[i] == ' ' || s[i] == '\n') {
            flush();
            if (s[i] == '\n') { out.push_back(line); line.clear(); ln = 0; }
        } else {
            if (wn == max) flush();
            word.append(s, i, n); wn++;
        }
        i += n;
    }
    flush();
    if (ln) out.push_back(line);
    return out;
}

class ChatPopup : public Popup {
    LevelEditorLayer* m_lel = nullptr;
    ScrollLayer* m_list = nullptr;
    TextInput* m_input = nullptr;
    ui::Label* m_status = nullptr;
public:
    static inline ChatPopup* s_popup = nullptr;
    ~ChatPopup() override { if (s_popup == this) s_popup = nullptr; }
    bool setup(LevelEditorLayer* lel) {
        auto win = CCDirector::get()->getWinSize();
        if (!Popup::init(std::min(420.f, win.width - 40), win.height - 24, "square02b_001.png")) return false;
        m_lel = lel;
        m_bgSprite->setColor(ui::Bar);
        setTitle("Chat con Claude", "geode.loader/mdFontB.fnt", .5f, 15);
        float w = m_size.width, h = m_size.height;
        m_mainLayer->addChild(ui::panel({12, 48, w - 24, h - 92}, {30, 30, 34}));
        m_list = ScrollLayer::create({w - 24, h - 92});
        m_list->setAnchorPoint({0, 0});                 // la lista viene centrada en su posición
        m_list->setPosition({12, 48});
        m_mainLayer->addChild(m_list, 1);
        m_input = TextInput::create(w - 136, "Escribe aquí", "geode.loader/mdFont.fnt");
        m_input->setFilter("");
        m_input->setMaxCharCount(300);
        ui::place(m_mainLayer, m_input, {48, 12, w - 136, 30});
        ui::place(m_mainLayer, ui::button(70, 30, ui::text("Enviar", 14), [this] { send(); }, true), {w - 82, 12, 70, 30});
        ui::place(m_mainLayer, ui::button(32, 30, ui::icon("photo", 18), [this] { attach(m_lel); }), {12, 12, 32, 30});
        s_popup = this;
        refresh();
        return true;
    }
    void close() { onClose(nullptr); }
    void refresh() {
        if (m_status) m_status->removeFromParent();
        m_status = ui::text(s_state, 9, m_size.width - 40, ui::Dim);
        m_status->setPosition({m_size.width / 2, m_size.height - 34});
        m_mainLayer->addChild(m_status);
        auto box = m_list->m_contentLayer;
        box->removeAllChildren();
        float w = m_list->getContentWidth(), y = 6;
        size_t chars = size_t(w * .72f / 5.6f);
        auto all = s_msgs;
        all.insert(all.end(), s_sending.begin(), s_sending.end());
        for (size_t i = all.size(); i-- > 0;) {         // de abajo hacia arriba
            auto const& m = all[i];
            bool waiting = i >= s_msgs.size();
            auto lines = wrap(m.failed ? m.text + " (no se envió)" : m.text, chars);
            std::vector<ui::Label*> ls;
            float bw = 0;
            for (auto& l : lines) {
                auto t = ui::text(l.empty() ? " " : l, 11, w * .76f, waiting ? ui::Dim : ui::White);
                bw = std::max(bw, t->getScaledContentWidth());
                ls.push_back(t);
            }
            if (ls.empty()) continue;
            float bh = float(ls.size()) * 13 + 8, x = m.mine ? w - bw - 22 : 6;
            box->addChild(ui::panel({x, y, bw + 16, bh}, m.mine ? ui::Blue : ui::Btn, waiting ? 120 : 255));
            for (size_t k = 0; k < ls.size(); k++) {
                ls[k]->setAnchorPoint({0, .5f});
                ls[k]->setPosition({x + 8, y + bh - 10.5f - float(k) * 13});
                box->addChild(ls[k], 1);
            }
            y += bh + 5;
        }
        float vh = m_list->getContentHeight(), top = std::max(y, vh);
        if (y < vh) for (auto c : CCArrayExt<CCNode*>(box->getChildren())) c->setPositionY(c->getPositionY() + vh - y);
        box->setContentSize({w, top});
        box->setPositionY(0);                           // lo más nuevo a la vista
    }
    void send() {
        std::string t = m_input->getString();
        if (t.find_first_not_of(' ') == std::string::npos) return;
        m_input->setString("");
        post(m_lel, t);
    }
    static void post(LevelEditorLayer* lel, std::string const& t) {
        static int n = 0;
        auto id = fmt::format("{:x}-{:x}", int64_t(time(nullptr)), rand() * 100 + n++);
        std::erase_if(s_sending, [](Msg const& m) { return m.failed; });
        s_sending.push_back({true, t, id});
        auto at = lel->m_objectLayer->convertToNodeSpace(CCDirector::get()->getWinSize() / 2);
        link::say(lel->m_level, t, id, at, [id](bool ok) {
            if (!ok) for (auto& m : s_sending) if (m.id == id) m.failed = true;
            if (s_popup) s_popup->refresh();
        });
        if (s_popup) s_popup->refresh();
    }
};

// Consulta la conversación mientras el editor esté abierto y avisa si llega una respuesta con el chat cerrado
class Watcher : public CCNode {
    LevelEditorLayer* m_lel = nullptr;
    float m_wait = 0;
    bool m_busy = false;
    void got(Result<std::string> r) {
        m_busy = false;
        bool waiting = !s_sending.empty() || (!s_msgs.empty() && s_msgs.back().mine);
        m_wait = ChatPopup::s_popup ? 3 : waiting ? 8 : 30;
        auto old = s_state;
        if (r.isErr()) {
            s_state = r.unwrapErr().starts_with("Ese nivel") ? "Claude no está conectado" : r.unwrapErr();
            if (ChatPopup::s_popup && old != s_state) ChatPopup::s_popup->refresh();
            return;
        }
        auto js = matjson::parse(r.unwrap());
        if (js.isErr()) return;
        auto const& j = js.unwrap();
        std::vector<Msg> v;
        for (auto const& m : j["mensajes"]) v.push_back({m["de"].asString().unwrapOr("") == "yo", m["texto"].asString().unwrapOr(""), m["id"].asString().unwrapOr("")});
        // Niveles que Claude pide mirar; con el modo en vivo encendido ya se encarga él
        if (!autotest::active(m_lel)) for (auto const& p : j["pedidos"]) {
            int id = p.asInt().unwrapOr(0);
            auto k = "mandado-" + std::to_string(id);
            if (id <= 0 || Mod::get()->getSavedValue<bool>(k, false)) continue;
            Mod::get()->setSavedValue(k, true);
            link::shareByID(id, [id](Result<> r) {
                Notification::create(r.isOk() ? fmt::format("Nivel {} enviado a Claude", id) : r.unwrapErr(), r.isOk() ? NotificationIcon::Success : NotificationIcon::Error)->show();
            });
            break;
        }
        // Claude ofrece poner el último nivel: solo pasa si se acepta aquí
        if (auto offer = j["poner"].asString().unwrapOr(""); !offer.empty() && offer != Mod::get()->getSavedValue<std::string>("oferta", "") && m_lel->m_playbackMode == PlaybackMode::Not) {
            Mod::get()->setSavedValue("oferta", offer);
            createQuickPopup("Claude", "Quiero poner aqui el <cy>ultimo nivel</c> y mantenerlo al dia.\nTiene que ser un <cg>nivel vacio</c>, porque lo reemplaza todo.", "Ahora no", "Aceptar",
                [lel = Ref(m_lel)](auto, bool yes) {
                    if (!yes || !lel->getParent()) return;
                    if (auto r = autotest::start(lel, false); r.isErr()) return Notification::create(r.unwrapErr(), NotificationIcon::Error)->show();
                    if (ChatPopup::s_popup) ChatPopup::s_popup->close();
                    ui::PaintLayer::dismiss();
                });
        }
        bool alive = std::abs(double(time(nullptr)) - j["vivo"].asDouble().unwrapOr(0)) < 240;
        auto st = j["estado"].asString().unwrapOr("");
        s_state = !alive || st == "fuera" ? "Claude no está escuchando: avísale en su app" : st == "leyendo" ? "Claude leyó tu mensaje y está en eso..." : "Claude está escuchando";
        bool fresh = v.size() != s_msgs.size() || (!v.empty() && v.back().id != s_msgs.back().id);
        if (fresh && s_loaded && !ChatPopup::s_popup && !v.empty() && !v.back().mine) {
            auto l = wrap(v.back().text, 46);
            Notification::create("Claude: " + (l.empty() ? "" : l[0]) + (l.size() > 1 ? "..." : ""), NotificationIcon::Info, 4)->show();
        }
        s_loaded = true;
        s_msgs = std::move(v);
        auto n = s_sending.size();
        std::erase_if(s_sending, [](Msg const& m) { return std::ranges::any_of(s_msgs, [&](Msg const& o) { return o.id == m.id; }); });
        if (ChatPopup::s_popup && (fresh || n != s_sending.size() || old != s_state)) ChatPopup::s_popup->refresh();
    }
public:
    void soon() { m_wait = 0; }
    void update(float dt) override {
        if (ChatPopup::s_popup) m_wait = std::min(m_wait, 3.f);
        if (m_busy || (m_wait -= dt) > 0) return;
        m_busy = true;
        link::fetch("chat.json", [self = Ref(this)](Result<std::string> r) { if (self->getParent()) self->got(std::move(r)); });
    }
    static Watcher* create(LevelEditorLayer* lel) {
        auto w = new Watcher;
        w->m_lel = lel;
        w->init();
        w->autorelease();
        w->setID("chat"_spr);
        w->scheduleUpdate();
        return w;
    }
};
} // namespace

void watch(LevelEditorLayer* lel) {
    if (auto w = lel->getChildByID("chat"_spr)) static_cast<Watcher*>(w)->soon();
    else lel->addChild(Watcher::create(lel));
}
void attach(LevelEditorLayer* lel) {
    static bool busy = false;
    if (busy) return Notification::create("Espera a que termine el otro archivo", NotificationIcon::Info)->show();
    async::spawn(file::pick(file::PickMode::OpenFile, {}), [lel = Ref(lel)](file::PickResult res) {
        if (res.isErr()) return Notification::create("No se pudo abrir el selector de archivos", NotificationIcon::Error)->show();
        auto path = res.unwrap();
        if (!path || busy) return;
        busy = true;
        link::sendFile(path->string(), [](int pct) {
            Notification::create(fmt::format("Enviando archivo... {}%", pct), NotificationIcon::Loading, 2)->show();
        }, [lel](Result<std::string> r) {
            busy = false;
            if (r.isErr()) return Notification::create(r.unwrapErr(), NotificationIcon::Error)->show();
            Notification::create("Archivo enviado a Claude", NotificationIcon::Success)->show();
            if (!lel->getParent()) return;
            watch(lel);
            ChatPopup::post(lel, "[archivo] " + r.unwrap());
        });
    });
}
void open(LevelEditorLayer* lel) {
    if (ChatPopup::s_popup || !lel) return;
    watch(lel);
    if (s_state.empty()) s_state = "Conectando...";
    auto p = new ChatPopup;
    if (!p->setup(lel)) { delete p; return; }
    p->autorelease();
    p->show();
}
} // namespace chat
