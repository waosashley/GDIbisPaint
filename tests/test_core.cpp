// Pruebas del motor en PC:  cmake -S tests -B build-tests && cmake --build build-tests && ./build-tests/test_core [carpeta]
#include "../src/core/Anim.hpp"
#include "../src/core/Brush.hpp"
#include "../src/core/Export.hpp"
#include "../src/core/IO.hpp"
#include "../src/core/Layout.hpp"
#include "../src/core/Tools.hpp"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <tuple>
using namespace paint;

static int fails = 0, checks = 0;
#define CHECK(...) do { checks++; if (!(__VA_ARGS__)) { fails++; std::printf("FALLO %s:%d  %s\n", __FILE__, __LINE__, #__VA_ARGS__); } } while (0)
static bool same(Image const& a, Image const& b) { return a.w == b.w && a.h == b.h && a.px == b.px; }
static void png(std::string const& dir, char const* n, Image const& i) {
    if (dir.empty()) return;
    Image bg(i.w, i.h, {255, 255, 255, 255});
    for (size_t k = 0; k < i.px.size(); k++) bg.px[k] = blendPixel(bg.px[k], i.px[k], 1);
    auto b = encodePNG(bg);
    std::ofstream(dir + "/" + n, std::ios::binary).write((char*)b.data(), b.size());
}
static void curve(Stroke& s, float x0, float x1, float y, float amp) {
    s.begin({x0, y});
    for (int i = 1; i <= 24; i++) s.move({x0 + (x1 - x0) * i / 24, y + amp * std::sin(i * .5f)});
    s.end();
}

int main(int argc, char** argv) {
    std::string dir = argc > 1 ? argv[1] : "";

    { // trazo continuo con el dedo, deshacer y rehacer
        Document d(200, 100);
        Image empty = *d.cur().px;
        Stroke s(d, {.size = 4, .color = {255, 0, 0, 255}});
        s.begin({10, 50}); s.move({100, 50}); s.move({190, 50}); s.end();
        bool cont = true;
        for (int x = 12; x < 188; x++) cont &= d.cur().px->at(x, 50).a > 200;
        CHECK(cont);
        CHECK(d.cur().px->at(100, 60).a == 0);
        Image after = *d.cur().px;
        CHECK(d.undo() && same(*d.cur().px, empty));
        CHECK(d.redo() && same(*d.cur().px, after));
        CHECK(!d.redo());
        // cancelar (segundo dedo) no deja rastro ni pierde el "rehacer"
        d.undo();
        Stroke c(d, {.size = 9});
        c.begin({20, 20}); c.move({80, 80}); c.cancel();
        CHECK(same(*d.cur().px, empty) && d.canRedo() && !d.canUndo());
    }
    { // todos los pinceles pintan, también fuera de los bordes; un toque deja marca
        Document sheet(300, 32 * int(brushPresets().size()));
        for (int i = 0; i < int(brushPresets().size()); i++) {
            Stroke s(sheet, {.preset = i, .size = std::min(16.f, brushPresets()[i].defSize), .color = {30, 60, 200, 255}});
            curve(s, 15, 285, 16 + 32 * i, 8);
            Document d(40, 40);
            Stroke t(d, {.preset = i, .size = std::max(4.f, brushPresets()[i].defSize)});
            t.begin({20, 20}); t.end();
            CHECK(!d.contentBounds(*d.cur().px).empty());
            Stroke o(d, {.preset = i, .size = 60, .stabilizer = 10});
            o.begin({-50, -50}); o.move({90, 95}); o.move({-1e4f, 300}); o.end();
            CHECK(d.undo() && d.undo() && !d.canUndo());
        }
        png(dir, "pinceles.png", sheet.flatten());
    }
    { // estabilizador: menos temblor y llega hasta el dedo
        auto wobble = [](int st) {
            Document d(300, 60);
            Stroke s(d, {.size = 2, .stabilizer = st});
            s.begin({5, 30});
            for (int i = 1; i < 100; i++) s.move({5 + i * 2.9f, 30 + (i % 2 ? 4.f : -4.f)});
            s.end();
            Rect r = d.contentBounds(*d.cur().px);
            CHECK(r.x1 > 288);
            int n = 0;
            for (int x = 40; x < 250; x++) for (int y = 0; y < 60; y++) if (d.cur().px->at(x, y).a > 60 && std::abs(y - 30) > 2) n++;
            return n;
        };
        CHECK(wobble(8) < wobble(0));
    }
    { // borrador, opacidad del trazo sin acumular, bloqueo alfa, selección
        Document d(50, 50);
        Stroke p(d, {.size = 20, .opacity = .5f, .color = {0, 0, 0, 255}});
        p.begin({10, 25}); p.move({40, 25}); p.move({10, 25}); p.end();
        CHECK(std::abs(d.cur().px->at(25, 25).a - 128) <= 1);
        Stroke e(d, {.kind = StrokeKind::Erase, .size = 8});
        e.begin({25, 25}); e.end();
        CHECK(d.cur().px->at(25, 25).a == 0);
        d.cur().alphaLock = true;
        Image b = *d.cur().px;
        Stroke l(d, {.size = 60, .color = {255, 0, 0, 255}});
        l.begin({25, 25}); l.end();
        bool ok = true;
        for (size_t i = 0; i < b.px.size(); i++) ok &= b.px[i].a == d.cur().px->px[i].a;
        CHECK(ok && d.cur().px->at(15, 25).r == 255);
        d.cur().alphaLock = false;
        d.clearLayer();
        selectMask(d, rectMask(50, 50, {10, 10}, {20, 20}), SelMode::Replace);
        Stroke s(d, {.size = 200});
        s.begin({25, 25}); s.end();
        Rect r = d.contentBounds(*d.cur().px);
        CHECK(r.x0 == 10 && r.y0 == 10 && r.x1 == 20 && r.y1 == 20);
    }
    { // cubo: dentro de un círculo dibujado, con hueco, con expansión, en otra capa
        Document d(120, 120);
        Image b = *d.cur().px;
        d.checkpoint();
        drawShape(d, b, Shape::Ellipse, {20, 20}, {100, 100}, 3, {0, 0, 0, 255}, 1, true);
        d.addLayer();
        FillOptions f{.color = {255, 200, 0, 255}, .tolerance = 60, .expand = 1};
        CHECK(bucketFill(d, 60, 60, f));
        CHECK(d.cur().px->at(60, 60).r == 255 && d.cur().px->at(2, 2).a == 0);
        CHECK(!d.layers[0].px->at(60, 60).a);
        // sin costura transparente entre relleno y línea
        Image c = d.flatten();
        bool solid = true;
        for (int x = 25; x < 95; x++) solid &= c.at(x, 60).a > 200;
        CHECK(solid);
        png(dir, "cubo.png", c);
        CHECK(!bucketFill(d, 60, 60, {.color = {255, 200, 0, 255}, .tolerance = 0, .allLayers = false}));
        d.undo();
        for (int y = 58; y < 62; y++) for (int x = 95; x < 105; x++) d.edit(0).at(x, y) = {}; // hueco de 4 px
        bucketFill(d, 60, 60, {.tolerance = 60});
        CHECK(d.cur().px->at(2, 2).a == 255); // se escapa
        d.undo();
        bucketFill(d, 60, 60, {.tolerance = 60, .gap = 3});
        CHECK(d.cur().px->at(60, 60).a == 255 && d.cur().px->at(2, 2).a == 0 && d.cur().px->at(30, 60).a == 255);
        CHECK(!bucketFill(d, -5, 500, f));
    }
    { // capas, mezcla, recorte, guía
        Document d(10, 10);
        for (auto& p : d.edit().px) p = {200, 100, 50, 255};
        d.addLayer();
        for (auto& p : d.edit().px) p = {128, 128, 128, 255};
        d.cur().blend = Blend::Multiply;
        RGBA m = d.flatten().at(0, 0);
        CHECK(std::abs(m.r - 100) <= 1 && std::abs(m.g - 50) <= 1 && std::abs(m.b - 25) <= 1);
        for (int b = 0; b < int(Blend::Count); b++) { d.cur().blend = Blend(b); CHECK(d.flatten().at(3, 3).a == 255); }
        d.cur().blend = Blend::Multiply;
        Image before = d.flatten();
        d.mergeDown();
        CHECK(d.layers.size() == 1 && same(before, d.flatten()));
        d.undo();
        CHECK(d.layers.size() == 2);
        d.cur().guide = true;
        CHECK(d.flattenForExport().at(0, 0).r == 200 && d.flatten().at(0, 0).r != 200);
        d.cur().guide = false; d.cur().blend = Blend::Normal; d.cur().clip = true;
        d.edit(0).at(5, 5) = {};
        CHECK(d.flatten().at(5, 5).a == 0 && d.flatten().at(4, 4).r == 128);
        CHECK(d.moveLayer(1, 0) && d.active == 0 && !d.moveLayer(0, 7));
        while (d.addLayer()) {}
        CHECK(int(d.layers.size()) == Document::MaxLayers);
        while (d.removeLayer()) {}
        CHECK(d.layers.size() == 1 && d.active == 0);
    }
    { // importar imagen a capa y transformarla
        Document d(100, 100);
        d.addLayer();
        Image pic(40, 20, {10, 200, 30, 255});
        auto f = Floating::place(d, pic, 1);
        f->render(d);
        Rect r = d.contentBounds(*d.cur().px);
        CHECK(r.x0 == 30 && r.x1 == 70 && r.y0 == 40 && r.y1 == 60);
        f->angle = 3.14159265f / 2; f->render(d);
        r = d.contentBounds(*d.cur().px);
        CHECK(std::abs(r.w() - 20) <= 2 && std::abs(r.h() - 40) <= 2);
        f->angle = 0; f->scaleX = f->scaleY = 2; f->center = {50, 50}; f->render(d);
        r = d.contentBounds(*d.cur().px);
        CHECK(std::abs(r.w() - 80) <= 2);
        // levantar y soltar en el mismo sitio no cambia nada
        Document e(60, 60);
        Stroke s(e, {.size = 9, .color = {90, 10, 10, 255}}); curve(s, 10, 50, 30, 6);
        Image b = *e.cur().px;
        auto g = Floating::lift(e); g->render(e);
        CHECK(same(b, *e.cur().px));
        g->center = {500, 500}; g->render(e); g->cancel(e);
        CHECK(same(b, *e.cur().px));
        Document z(5, 5); CHECK(!Floating::lift(z));
    }
    { // filtros, difuminar, licuar
        Document d(120, 60);
        Image b0 = *d.cur().px; d.checkpoint();
        drawShape(d, b0, Shape::RectFill, {20, 10}, {60, 50}, 1, {220, 40, 40, 255}, 1, true);
        Image b = *d.cur().px;
        for (int i = 0; i < int(Filter::Count); i++) for (float a : {0.f, .5f, 1.f}) { applyFilter(d, b, Filter(i), a, a, {0, 0, 0, 255}); CHECK(filterInfo(Filter(i)).name); }
        applyFilter(d, b, Filter::BrightContrast, .5f, .5f, {});
        CHECK(same(*d.cur().px, b));
        d.edit() = b;
        for (auto k : {StrokeKind::Smudge, StrokeKind::Blur, StrokeKind::Liquify}) {
            Stroke s(d, {.kind = k, .size = 24});
            s.begin({50, 30}); for (int i = 1; i <= 20; i++) s.move({50 + i * 2.f, 30}); s.end();
            CHECK(!same(*d.cur().px, b));
            if (k != StrokeKind::Blur) CHECK(d.cur().px->at(66, 30).a > 40);
            CHECK(d.cur().px->at(25, 12) == b.at(25, 12));
            d.undo(); CHECK(same(*d.cur().px, b));
        }
    }
    { // simetría
        Document d(100, 100);
        Stroke s(d, {.preset = 2, .size = 1, .symmetry = {Symmetry::Vertical, {50, 50}}});
        s.begin({20.5f, 20.5f}); s.move({40.5f, 33.5f}); s.end();
        bool ok = true;
        for (int y = 0; y < 100; y++) for (int x = 0; x < 100; x++) ok &= d.cur().px->at(x, y).a == d.cur().px->at(99 - x, y).a;
        CHECK(ok);
        for (int m = 0; m < Symmetry::Count; m++) CHECK(!Symmetry{Symmetry::Mode(m), {5, 5}}.apply({1, 1}).empty());
    }
    { // guardar y abrir; archivo dañado
        Document d(64, 48);
        Stroke s(d, {.preset = 6, .size = 20, .color = {1, 2, 3, 255}}); curve(s, 5, 60, 24, 9);
        d.addLayer(); d.cur().guide = true; d.cur().opacity = .4f; d.cur().blend = Blend::Screen;
        auto f = saveProject(d);
        auto e = loadProject(f.data(), f.size());
        CHECK(e && e->layers.size() == 2 && same(*e->layers[0].px, *d.layers[0].px) && e->layers[1].guide && e->layers[1].blend == Blend::Screen);
        for (size_t n = 0; n < f.size(); n += 7) CHECK(!loadProject(f.data(), n));
        for (size_t i = 0; i < f.size(); i++) { auto g = f; g[i] ^= 0x5a; loadProject(g.data(), g.size()); } // no debe romperse
    }
    { // pasar al nivel: las piezas reconstruyen exactamente el dibujo
        Document d(160, 90);
        Image b = *d.cur().px; d.checkpoint();
        drawShape(d, b, Shape::EllipseFill, {30, 10}, {110, 80}, 1, {250, 180, 20, 255}, 1, true);
        b = *d.cur().px;
        drawShape(d, b, Shape::Ellipse, {30, 10}, {110, 80}, 4, {20, 20, 20, 255}, 1, true);
        Stroke s(d, {.preset = 6, .size = 40, .color = {40, 90, 220, 255}}); curve(s, 20, 140, 45, 20);
        Image img = d.flattenForExport();
        for (int lv : {1, 4}) for (int cols : {2, 8, 64}) {
            auto r = buildBlocks(img, {.colors = cols, .alphaLevels = lv});
            Image re(img.w, img.h); std::vector<int> cover(img.px.size());
            for (auto& k : r.blocks) for (int y = k.y; y < k.y + k.h; y++) for (int x = k.x; x < k.x + k.w; x++) { re.at(x, y) = k.color; cover[size_t(y) * img.w + x]++; }
            bool ok = true;
            for (size_t i = 0; i < cover.size(); i++) {
                int lvl = lv == 1 ? img.px[i].a >= 128 : int(std::lround(img.px[i].a / 255.f * 4));
                ok &= cover[i] == (lvl > 0) && (!lvl || re.px[i].a == lvl);
            }
            CHECK(ok && r.colors <= cols);
            std::printf("  %3d colores, %d alfas -> %zu objetos\n", cols, lv, r.blocks.size());
            if (cols == 8 && lv == 1) { for (auto& p : re.px) if (p.a) p.a = 255; png(dir, "nivel.png", re); png(dir, "lienzo.png", img); }
        }
        Image sq(4, 2, {255, 0, 0, 255});
        auto r = buildBlocks(sq, {});
        CHECK(r.blocks.size() == 1);
        CHECK(objectString(r.blocks, 0, 9, 4, 2, {.centerX = 300, .centerY = 105, .pixel = 15, .editorLayer = 2, .group = 7}) ==
            "1,211,2,300,3,15,128,2,129,1,21,990,41,1,43,0a1a1a0a0,24,3,25,0,20,2,57,7,64,1,67,1,96,1,121,1;");
        CHECK(buildBlocks(Image(9, 9), {}).blocks.empty());
        int worst = 0;
        for (int i = 0; i < 4096; i++) {
            RGBA c{uint8_t((i & 15) * 17), uint8_t((i >> 4 & 15) * 17), uint8_t((i >> 8) * 17), 255}, g = gameColor(c);
            worst = std::max({worst, std::abs(c.r - g.r), std::abs(c.g - g.g), std::abs(c.b - g.b)});
        }
        std::printf("  error maximo de color en el juego: %d/255\n", worst);
        CHECK(worst <= 5);
    }
    { // la interfaz cabe y no se solapa en móviles anchos, tabletas y con cámara en pantalla
        auto inside = [](Box a, Box b) { return a.x >= b.x - .01f && a.y >= b.y - .01f && a.x + a.w <= b.x + b.w + .01f && a.y + a.h <= b.y + b.h + .01f; };
        auto hit = [](Box a, Box b) { return a.x < b.x + b.w - .01f && b.x < a.x + a.w - .01f && a.y < b.y + b.h - .01f && b.y < a.y + a.h - .01f; };
        for (float W : {427.f, 480.f, 569.f, 693.f, 780.f}) for (float safe : {0.f, 45.f}) {
            Layout l(W, 320, safe, safe / 2);
            Box scr{0, 0, W, 320};
            for (auto b : {l.top, l.sliders, l.bottom, l.canvas, l.layers, l.chips}) CHECK(inside(b, scr) && b.w > 0 && b.h > 0);
            CHECK(!hit(l.top, l.canvas) && !hit(l.sliders, l.canvas) && !hit(l.bottom, l.sliders));
            CHECK(!hit(l.layerActions(), l.layerList()) && !hit(l.layerProps(), l.layerList()) && !hit(l.layerActions(), l.layerProps()));
            for (auto b : {l.layerActions(), l.layerList(), l.layerProps()}) CHECK(inside(b, l.layers));
            CHECK(l.visibleRows() >= 4);
            for (auto [bar, n, w] : {std::tuple{l.top, 9, 52.f}, {l.bottom, 7, 60.f}}) {
                auto c = Layout::spread(bar, n, w);
                for (int i = 0; i < n; i++) { CHECK(inside(c[i], bar) && c[i].w >= 30); if (i) CHECK(!hit(c[i - 1], c[i])); }
            }
        }
    }
    { // archivo de animación
        AnimInfo a;
        CHECK(readAnim("GDANIM1 12 14.5\n1,211,21,@C,57,@G1@;1,1049,51,@G12@,56,0;", a) && a.groups == 12 && a.objects == 2);
        CHECK(expandAnim(a, 996, 40) == "1,211,21,996,57,40;1,1049,51,51,56,0;");
        for (auto bad : {"@", "@G", "@G5", "@G13@;", "@G0@;", "@X;", "@G999999@;"}) {
            std::string t = std::string("GDANIM1 12 1\n1;") + bad;
            CHECK(readAnim(t, a) && expandAnim(a, 1, 1).empty());
        }
        for (auto bad : {"", "hola", "GDANIM1 0 1\n1;", "GDANIM1 5 -1\n1;", "GDANIM1 5 1\n", "GDANIM1 5 1"}) CHECK(!readAnim(bad, a));
    }
    { // lienzo: redimensionar / voltear
        Document d(20, 10); d.edit().at(0, 0) = {9, 9, 9, 255};
        d.flipCanvas(true); CHECK(d.cur().px->at(19, 0).a);
        d.resizeCanvas(40, 20, true); CHECK(d.w == 40 && d.cur().px->w == 40);
        d.undo(); CHECK(d.w == 20);
        d.resizeCanvas(40, 20, false); CHECK(d.cur().px->at(29, 5).a);
    }
    { // rapidez en un lienzo grande con varias capas
        Document d(512, 288);
        for (int i = 0; i < 7; i++) { d.addLayer(); for (auto& p : d.edit().px) p = {uint8_t(i * 30), 90, 90, 120}; }
        Image out;
        auto now = [] { return std::chrono::steady_clock::now(); };
        auto ms = [](auto t) { return std::chrono::duration<double, std::milli>(t).count(); };
        auto t = now(); d.composite(out, {0, 0, 512, 288}); double full = ms(now() - t);
        Stroke s(d, {.preset = 6, .size = 40}); s.begin({10, 100});
        double worst = 0;
        for (int i = 1; i < 60; i++) { t = now(); s.move({10 + i * 8.f, 100 + 30 * std::sin(i * .3f)}); d.composite(out, s.takeDirty()); worst = std::max(worst, ms(now() - t)); }
        s.end();
        std::printf("  8 capas 512x288: completo %.1f ms, peor evento de trazo %.1f ms\n", full, worst);
    }
    std::printf("%d comprobaciones, %d fallos\n", checks, fails);
    return fails != 0;
}
