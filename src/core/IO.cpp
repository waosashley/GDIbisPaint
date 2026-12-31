#include "IO.hpp"
#include <cstring>

namespace paint {
namespace {
struct W {
    std::vector<uint8_t> b;
    void u(uint8_t v) { b.push_back(v); }
    void n(uint32_t v) { for (int i = 0; i < 4; i++) u(uint8_t(v >> (8 * i))); }
    void be(uint32_t v) { for (int i = 3; i >= 0; i--) u(uint8_t(v >> (8 * i))); }
    void s(std::string const& t) { n(uint32_t(t.size())); b.insert(b.end(), t.begin(), t.end()); }
};
struct R {
    uint8_t const* p; size_t n, i = 0; bool ok = true;
    uint8_t u() { if (i >= n) { ok = false; return 0; } return p[i++]; }
    uint32_t v() { uint32_t r = 0; for (int k = 0; k < 4; k++) r |= uint32_t(u()) << (8 * k); return r; }
    std::string s() {
        uint32_t l = v();
        if (!ok || l > 4096 || l > n - i) { ok = false; return {}; }
        std::string t(reinterpret_cast<char const*>(p + i), l);
        i += l;
        return t;
    }
};
}

std::vector<uint8_t> saveProject(Document const& d) {
    W w;
    for (char c : std::string("GDIP1")) w.u(uint8_t(c));
    w.n(d.w); w.n(d.h); w.n(uint32_t(d.layers.size())); w.n(d.active); w.n(d.nextLayer);
    for (auto& l : d.layers) {
        w.s(l.name);
        w.u(uint8_t(l.visible | l.clip << 1 | l.alphaLock << 2 | l.locked << 3 | l.guide << 4));
        w.u(u8(l.opacity * 255)); w.u(uint8_t(l.blend));
        auto& px = l.px->px; // RLE por píxel: los dibujos tienen muchas zonas lisas
        for (size_t i = 0; i < px.size();) {
            size_t e = i + 1;
            while (e < px.size() && e - i < 65535 && px[e] == px[i]) e++;
            w.u(uint8_t(e - i)); w.u(uint8_t((e - i) >> 8));
            w.u(px[i].r); w.u(px[i].g); w.u(px[i].b); w.u(px[i].a);
            i = e;
        }
    }
    return w.b;
}

std::unique_ptr<Document> loadProject(uint8_t const* p, size_t n) {
    if (n < 5 || std::memcmp(p, "GDIP1", 5)) return nullptr;
    R r{p, n, 5};
    uint32_t w = r.v(), h = r.v(), c = r.v(), act = r.v(), nx = r.v();
    if (!r.ok || !w || !h || w > Document::MaxSize || h > Document::MaxSize || !c || c > Document::MaxLayers || act >= c) return nullptr;
    auto d = std::make_unique<Document>(int(w), int(h));
    d->layers.clear();
    for (uint32_t k = 0; k < c; k++) {
        Layer l;
        l.name = r.s();
        uint8_t f = r.u();
        l.visible = f & 1; l.clip = f & 2; l.alphaLock = f & 4; l.locked = f & 8; l.guide = f & 16;
        l.opacity = r.u() / 255.f;
        uint8_t b = r.u();
        l.blend = b < uint8_t(Blend::Count) ? Blend(b) : Blend::Normal;
        l.px = std::make_shared<Image>(int(w), int(h));
        for (size_t i = 0, t = size_t(w) * h; i < t;) {
            size_t run = r.u(); run |= size_t(r.u()) << 8;
            RGBA q; q.r = r.u(); q.g = r.u(); q.b = r.u(); q.a = r.u();
            if (!r.ok || !run || run > t - i) return nullptr;
            std::fill_n(l.px->px.begin() + i, run, q);
            i += run;
        }
        d->layers.push_back(std::move(l));
    }
    d->active = int(act);
    d->nextLayer = int(nx);
    return d;
}

static std::vector<uint8_t> writePNG(Image const& img, bool small) {
    auto crc = [](uint8_t const* p, size_t n) {
        uint32_t c = ~0u;
        while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; }
        return ~c;
    };
    std::vector<uint8_t> raw;
    for (int y = 0; y < img.h; y++) {
        raw.push_back(0);
        for (int x = 0; x < img.w; x++) {
            auto p = img.at(x, y);
            if (!small) { raw.insert(raw.end(), {p.r, p.g, p.b, p.a}); continue; }
            static int const Bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
            int d = Bayer[(y & 3) * 4 + (x & 3)] * 16 + 8;                          // 0..255: reparte el redondeo
            raw.push_back(uint8_t(((p.r * 5 + d) / 256) * 42 + ((p.g * 6 + d) / 256) * 6 + (p.b * 5 + d) / 256));
        }
    }
    W z; // zlib sin compresión: simple y siempre válido
    z.u(0x78); z.u(1);
    for (size_t i = 0; i < raw.size();) {
        size_t n = std::min<size_t>(65535, raw.size() - i);
        z.u(i + n == raw.size());
        z.u(uint8_t(n)); z.u(uint8_t(n >> 8)); z.u(uint8_t(~n)); z.u(uint8_t(~n >> 8));
        z.b.insert(z.b.end(), raw.begin() + i, raw.begin() + i + n);
        i += n;
    }
    uint32_t a = 1, b = 0;
    for (auto v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
    z.be(b << 16 | a);
    W o;
    for (uint8_t c : {137, 80, 78, 71, 13, 10, 26, 10}) o.u(c);
    auto chunk = [&](char const* t, std::vector<uint8_t> const& d) {
        o.be(uint32_t(d.size()));
        size_t st = o.b.size();
        for (int i = 0; i < 4; i++) o.u(uint8_t(t[i]));
        o.b.insert(o.b.end(), d.begin(), d.end());
        o.be(crc(&o.b[st], o.b.size() - st));
    };
    W h; h.be(img.w); h.be(img.h); h.u(8); h.u(small ? 3 : 6); h.u(0); h.u(0); h.u(0);
    chunk("IHDR", h.b);
    if (small) {
        std::vector<uint8_t> pal;
        for (int r = 0; r < 6; r++) for (int g = 0; g < 7; g++) for (int b = 0; b < 6; b++) pal.insert(pal.end(), {uint8_t(r * 51), uint8_t(g * 255 / 6), uint8_t(b * 51)});
        chunk("PLTE", pal);
    }
    chunk("IDAT", z.b); chunk("IEND", {});
    return o.b;
}
std::vector<uint8_t> encodePNG(Image const& img) { return writePNG(img, false); }
std::vector<uint8_t> encodePNG8(Image const& img) { return writePNG(img, true); }
} // namespace paint
