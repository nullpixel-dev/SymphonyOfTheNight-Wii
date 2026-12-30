// SPDX-License-Identifier: GPL-3.0-only
// What the Wii's chip does with machine/psx_scene.h's runs, by this computer: to hold against the PlayStation's own picture
#pragma once
#include "../machine/psx_scene.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>
struct SoftScene final : PsxScene {
    std::vector<uint8_t> fb = std::vector<uint8_t>(1024 * 512 * 3); int wide = 320, a[4] = {0, 0, 319, 239};
    static uint8_t *mem(size_t n) { return static_cast<uint8_t *>(calloc(1, n)); }
    explicit SoftScene(Psx &m) : PsxScene(m.vram, mem(kSheetBytes), mem(kColourBytes)) {}
    void Put(int x, int y, int r, int g, int b, Blend k) {
        uint8_t *o = &fb[(y * 1024 + x) * 3]; const int c[3] = {r, g, b};
        for (int i = 0; i < 3; i++) { const int B = o[i], F = c[i]; const int v = k == kSolid ? F : k == kHalf ? (B + F) / 2 : k == kAdd ? B + F : k == kSubtract ? B - F : B + F / 4; o[i] = static_cast<uint8_t>(std::clamp(v, 0, 255)); }
    }
    void Pixel(const State &s, int x, int y, float u, float v, float cr, float cg, float cb) {
        if (x < std::max(a[0], 0) || x > std::min(a[2], wide - 1) || y < std::max(a[1], 0) || y > std::min(a[3], 511)) return;
        if (!s.tex) { Put(x, y, int(cr), int(cg), int(cb), s.blend); return; }
        const int U = static_cast<int>(std::floor(u / 64)) & 255, V = static_cast<int>(std::floor(v / 64)) & 255; int t;
        if (grabbed) { const uint8_t *g = &gb[(std::clamp(V, 0, gh - 1) * 256 + std::clamp(U, 0, gw - 1)) * 3]; if (!(g[0] >> 3 | g[1] >> 3 | g[2] >> 3)) return; int R = g[0], G = g[1], B = g[2]; if (s.tint) R = std::min(255, int(R * cr) >> 7), G = std::min(255, int(G * cg) >> 7), B = std::min(255, int(B * cb) >> 7); Put(x, y, R, G, B, s.blend); return; }
        if (s.tile) { const int c = tile[(V & (tileH - 1)) * tileW + (U & (tileW - 1))]; if (!c) return; int R = (c & 31) << 3, G = (c >> 5 & 31) << 3, B = (c >> 10 & 31) << 3; if (s.tint) R = std::min(255, int(R * cr) >> 7), G = std::min(255, int(G * cg) >> 7), B = std::min(255, int(B * cb) >> 7); Put(x, y, R, G, B, s.blend); return; }
        if (tf) {
            const int c = tf[std::clamp(V, 0, th - 1) * 1024 + std::clamp(U, 0, tw - 1)]; if (!c || (tk == 1 && c & 0x8000) || (tk == 2 && !(c & 0x8000))) return;
            int R = (c & 31) << 3, G = (c >> 5 & 31) << 3, B = (c >> 10 & 31) << 3; if (s.tint) R = std::min(255, int(R * cr) >> 7), G = std::min(255, int(G * cg) >> 7), B = std::min(255, int(B * cb) >> 7); Put(x, y, R, G, B, s.blend); return;
        }
        if (s.wide) t = m_sheet[32 * kPageBytes + s.page * kWidePage + ((V >> 2) * 32 + (U >> 3)) * 32 + (V & 3) * 8 + (U & 7)];
        else { const int q = m_sheet[s.page * kPageBytes + ((V >> 3) * 32 + (U >> 3)) * 32 + (V & 7) * 4 + (U & 7) / 2]; t = U & 1 ? q & 15 : q >> 4; }
        const uint8_t *c = m_colours + ColoursAt(s.pal) + t * 2; const int g = c[0] << 8 | c[1]; if (!(g & 0x8000)) return;
        int R = g >> 10 & 31, G = g >> 5 & 31, B = g & 31; R = R << 3 | R >> 2, G = G << 3 | G >> 2, B = B << 3 | B >> 2;
        if (s.tint) { auto by = [](int t, float c) { int k = int(c); k += k >> 7; return std::min(255, t * k * 2 >> 8); }; R = by(R, cr), G = by(G, cg), B = by(B, cb); if (s.dim) R = std::max(0, R - 4), G = std::max(0, G - 4), B = std::max(0, B - 4); }
        Put(x, y, R, G, B, s.blend);
    }
    void Tri(const State &s, const Vertex &p, const Vertex &q, const Vertex &r) {
        const float d = float((q.x - p.x) * (r.y - p.y) - (r.x - p.x) * (q.y - p.y)); if (d == 0) return;
        for (int y = std::max<int>(0, std::min({p.y, q.y, r.y})); y < std::min<int>(512, std::max({p.y, q.y, r.y})); y++) for (int x = std::max<int>(0, std::min({p.x, q.x, r.x})); x < std::min<int>(wide, std::max({p.x, q.x, r.x})); x++) {
            const float X = x + .5f, Y = y + .5f, i = ((q.x - X) * (r.y - Y) - (r.x - X) * (q.y - Y)) / d, j = ((r.x - X) * (p.y - Y) - (p.x - X) * (r.y - Y)) / d, k = 1 - i - j; if (i < 0 || j < 0 || k < 0) continue;
            if ((i == 0 && !Edge(q, r, d)) || (j == 0 && !Edge(r, p, d)) || (k == 0 && !Edge(p, q, d))) continue;
            auto c = [&](int sh) { return i * (p.rgba >> sh & 255) + j * (q.rgba >> sh & 255) + k * (r.rgba >> sh & 255); };
            Pixel(s, x, y, i * p.u + j * q.u + k * r.u, i * p.v + j * q.v + k * r.v, c(24), c(16), c(8));
        }
    }
    static bool Edge(const Vertex &a, const Vertex &b, float d) { const int dx = d > 0 ? b.x - a.x : a.x - b.x, dy = d > 0 ? b.y - a.y : a.y - b.y; return dy < 0 || (dy == 0 && dx > 0); }
    void Run(const State &s, const Vertex *v, int n) override { if (s.quads) for (int i = 0; i < n; i += 4) Tri(s, v[i], v[i + 1], v[i + 2]), Tri(s, v[i], v[i + 2], v[i + 3]); else for (int i = 0; i < n; i += 3) Tri(s, v[i], v[i + 1], v[i + 2]); }
    void SetArea(int x0, int y0, int x1, int y1) override { a[0] = x0, a[1] = y0, a[2] = x1, a[3] = y1; }
    void SetWidth(int w) override { wide = w; }
    void Clear(int x, int y, int w, int h, uint16_t c) override { const int R = (c & 31) << 3, G = (c >> 5 & 31) << 3, B = (c >> 10 & 31) << 3; for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) Put(i, j, R, G, B, kSolid); }
    std::vector<uint16_t> tile; int tileW = 1, tileH = 1; void Tile(const uint16_t *t, int w, int h) override { tile.assign(t, t + w * h), tileW = w, tileH = h; }
    void Wait() override {} void Changed(uint8_t *, int) override {}
    void Direct(int x, int y, int w, int h, const uint16_t *f, bool solid) override { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) if (const int c = f[j * 1024 + i] | (solid ? 0x8000 : 0)) if (x + i >= std::max(0, a[0]) && x + i <= std::min(a[2], wide - 1) && y + j >= std::max(0, a[1]) && y + j <= std::min(511, a[3])) Put(x + i, y + j, (c & 31) << 3, (c >> 5 & 31) << 3, (c >> 10 & 31) << 3, kSolid); }
    const uint16_t *tf = nullptr; int tw = 0, th = 0, tk = 0;
    void True(const Vertex *v, int n, const uint16_t *f, int w, int h, int which, Blend b, bool tint) override { State s; s.tex = true, s.blend = b, s.tint = tint; tf = f, tw = w, th = h, tk = which; for (int i = 0; i < n; i += 3) Tri(s, v[i], v[i + 1], v[i + 2]); tf = nullptr, grabbed = false; }
    std::vector<uint8_t> gb = std::vector<uint8_t>(256 * 256 * 3); bool grabbed = false; int gw = 0, gh = 0;
    void Grab(int x, int y, int w, int h, bool again) override { grabbed = true; gw = w, gh = h; if (again) for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) memcpy(&gb[(j * 256 + i) * 3], &fb[((y + j) * 1024 + x + i) * 3], 3); }
    void Back(int x, int y, int w, int h, uint16_t *to, bool full) override { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) { const uint8_t *o = &fb[((y + j) * 1024 + x + i) * 3]; const uint16_t c = static_cast<uint16_t>(o[0] >> 3 | o[1] >> 3 << 5 | o[2] >> 3 << 10); to[j * 1024 + i] = c || !full ? c : 0x8000; } }
    void Move(int sx, int sy, int dx, int dy, int w, int h) override { std::vector<uint8_t> t(w * h * 3); for (int j = 0; j < h; j++) memcpy(&t[j * w * 3], &fb[((sy + j) * 1024 + sx) * 3], w * 3); for (int j = 0; j < h; j++) memcpy(&fb[((dy + j) * 1024 + dx) * 3], &t[j * w * 3], w * 3); }
    void Shift(const Line *l, int y0, int y1) override { std::vector<uint8_t> r(3 * 1024); for (int y = y0; y < y1; y++) if (l[y].by) { uint8_t *o = &fb[y * 1024 * 3]; memcpy(r.data(), o, 3 * 1024); const int by = l[y].by; memcpy(o, r.data() + by * 3, (wide - by) * 3); if (l[y].round) memcpy(o + (wide - by) * 3, r.data(), by * 3); } }
};
extern void (*g_census)(Psx &, const uint32_t *f, uint32_t mode, const int *area);
inline std::map<std::string, long> &Census() { static std::map<std::string, long> m; return m; }
inline void Count(Psx &, const uint32_t *f, uint32_t mode, const int *) {
    const uint32_t c = f[0] >> 24; char t[120]; static int polys; if (getenv("POLYS") && (c & 0xFC) == 0x2C && polys++ > atoi(getenv("POLYS")) && polys < atoi(getenv("POLYS")) + 40) printf("poly %02X (%d,%d %d,%d) (%d,%d %d,%d) (%d,%d %d,%d) (%d,%d %d,%d)\n", c, (int16_t)f[1], (int16_t)(f[1] >> 16), f[2] & 255, f[2] >> 8 & 255, (int16_t)f[3], (int16_t)(f[3] >> 16), f[4] & 255, f[4] >> 8 & 255, (int16_t)f[5], (int16_t)(f[5] >> 16), f[6] & 255, f[6] >> 8 & 255, (int16_t)f[7], (int16_t)(f[7] >> 16), f[8] & 255, f[8] >> 8 & 255); if (c < 0x20 || c >= 0xE0) { if (c != 2) return; snprintf(t, sizeof t, "fill %d,%d %dx%d", f[1] & 1023, f[1] >> 16, f[2] & 1023, f[2] >> 16); }
    else if (c < 0x40) snprintf(t, sizeof t, "poly %02X%s%s%s", c & 0xFE, (c & 4) && !(c & 1) && ((f[0] & 0xFFFFFF) != 0x808080 || c & 16) ? " tint" : "", mode >> 16 & 3 ? " mask" : "", mode >> 18 ? " window" : "");
    else if (c < 0x60) snprintf(t, sizeof t, "line %02X", c);
    else if (c < 0x80) snprintf(t, sizeof t, "rect %02X%s flip%d bits%d%s%s", c & 0xFE, (c & 4) && !(c & 1) && (f[0] & 0xFFFFFF) != 0x808080 ? " tint" : "", mode >> 12 & 3, c & 4 ? mode >> 7 & 3 : 9, mode >> 16 & 3 ? " mask" : "", mode >> 18 ? " window" : "");
    else if (c < 0xA0) snprintf(t, sizeof t, "copy %d,%d to %d,%d %dx%d", f[1] & 1023, f[1] >> 16, f[2] & 1023, f[2] >> 16, f[3] & 1023, f[3] >> 16);
    else snprintf(t, sizeof t, "%s", c < 0xC0 ? (f[1] & 1023) < 512 && (f[1] >> 16) < 480 ? "load onto the screens" : "load" : (f[1] & 1023) < 512 && (f[1] >> 16) < 480 ? "read of the screens" : "read");
    Census()[t]++;
}
