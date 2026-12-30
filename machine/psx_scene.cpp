// SPDX-License-Identifier: GPL-3.0-only
#include "psx_scene.h"
#include <algorithm>
#include <cmath>
PsxScene::PsxScene(const uint16_t *vram, uint8_t *sheet, uint8_t *colours) : m_sheet(sheet), m_colours(colours), m_vram(vram) {
    for (auto &r : m_row) r = 1;
    for (Box &b : m_dirty[0]) b = {0, 0, 64, 256, true};
    for (Box &b : m_dirty[1]) b = {0, 0, 128, 256, true};
}
void PsxScene::Shown(int x, int y, int w, int h) { if (x != m_shows[0].x || y != m_shows[0].y || w != m_shows[0].w) m_shows[1] = m_shows[0]; m_shows[0] = {x, y, w, h}; }
void PsxScene::Read(int x, int y, int w, int h) { if (m_whole && x + w <= 512 && y + h <= 512 && Drawn(x, y, w, h)) Flush(), Back(x, y, w, h, const_cast<uint16_t *>(m_vram) + y * 1024 + x, Seen(x, y)); }
void PsxScene::Wrote(int x, int y, int w, int h) {
    if (m_whole && x < 512) for (Shows &s : m_held) if (s.w && x < s.x + s.w && x + w > s.x && y < s.y + s.h && y + h > s.y) s = {}, m_fresh = true;
    if (m_whole && x < 512 && m_shows[0].w) { // (a picture put straight on a screen: drawn there too)
        const int d[3][4] = {{m_shows[0].x, m_shows[0].y, m_shows[0].x + m_shows[0].w, m_shows[0].y + m_shows[0].h}, {m_shows[1].x, m_shows[1].y, m_shows[1].x + m_shows[1].w, m_shows[1].y + m_shows[1].h}, {m_area[0], m_area[1], m_area[2], m_area[3]}};
        bool on = false; for (auto &r : d) on |= x < r[2] && x + w > r[0] && y < r[3] && y + h > r[1];
        if (on) { Flush(); const int x1 = std::min(x + w, 512), y1 = std::min(y + h, 512); SetArea(0, 0, 511, 511); for (int b = y; b < y1; b += 256) for (int a = x; a < x1; a += 256) Direct(a, b, std::min(256, x1 - a), std::min(256, y1 - b), m_vram + b * 1024 + a, true); SetArea(m_area[0], m_area[1], m_area[2] - 1, m_area[3] - 1); }
    }
    m_stamp++;
    for (int j = 0; j < h; j++) m_row[(y + j) & 511] = m_stamp;
    if (y + h > 512 || x + w > 1024) x = y = 0, w = 1024, h = 512; // (round the edge: all of it)
    for (int r = y >> 8; r <= (y + h - 1) >> 8; r++) for (int c = x >> 6; c <= (x + w - 1) >> 6; c++) {
        const int x0 = std::max(x - c * 64, 0), x1 = std::min(x + w - c * 64, 64), y0 = std::max(y - r * 256, 0), y1 = std::min(y + h - r * 256, 256);
auto add = [&](Box &b, int by) { if (!b.any) b = {x0 + by, y0, x1 + by, y1, true}; else b.x0 = std::min(b.x0, x0 + by), b.y0 = std::min(b.y0, y0), b.x1 = std::max(b.x1, x1 + by), b.y1 = std::max(b.y1, y1); };
        add(m_dirty[0][r * 16 + c], 0), add(m_dirty[1][r * 16 + c], 0), add(m_dirty[1][r * 16 + ((c - 1) & 15)], 64); // (a page of 256 colours is two columns)
    }
}
// What was written of a page since it was last drawn with, made into blocks: 8 x 8 texels, 32 bytes, the left texel in the high four bits
void PsxScene::Page(int p, bool wide) {
    Box &b = m_dirty[wide][p]; if (!b.any) return;
    if (m_state.page == p && m_state.wide == wide) Flush();
    if (m_used[wide] >> p & 1) Wait(), m_used[0] = m_used[1] = 0, waits++;
    b.any = false; pages++;
    if (wide) { // 8 x 4 texels, 32 bytes
        const uint16_t *line = m_vram + (p >> 4) * 256 * 1024; const int px = (p & 15) * 64; uint8_t *to = m_sheet + 32 * kPageBytes + p * kWidePage;
        for (int by = b.y0 >> 2; by < (b.y1 + 3) >> 2; by++) for (int bx = b.x0 >> 2; bx < (b.x1 + 3) >> 2; bx++) {
            uint8_t *o = to + (by * 32 + bx) * 32; const uint16_t *i = line + by * 4 * 1024 + ((px + bx * 4) & 1023);
            for (int y = 0; y < 4; y++, i += 1024) for (int k = 0; k < 4; k++) *o++ = static_cast<uint8_t>(i[k]), *o++ = static_cast<uint8_t>(i[k] >> 8);
        }
        const int r0 = b.y0 >> 2, r1 = (b.y1 + 3) >> 2; Changed(to + r0 * 1024, (r1 - r0) * 1024); return;
    }
    const uint16_t *from = m_vram + (p >> 4) * 256 * 1024 + (p & 15) * 64; uint8_t *to = m_sheet + p * kPageBytes;
    for (int by = b.y0 >> 3; by < (b.y1 + 7) >> 3; by++) for (int bx = b.x0 >> 1; bx < (b.x1 + 1) >> 1; bx++) {
        uint8_t *o = to + (by * 32 + bx) * 32; const uint16_t *i = from + by * 8 * 1024 + bx * 2;
        for (int y = 0; y < 8; y++, i += 1024) for (int k = 0; k < 2; k++) { const uint32_t v = i[k]; *o++ = static_cast<uint8_t>((v & 15) << 4 | (v >> 4 & 15)); *o++ = static_cast<uint8_t>((v >> 8 & 15) << 4 | v >> 12); }
    }
    const int r0 = b.y0 >> 3, r1 = (b.y1 + 7) >> 3; Changed(to + r0 * 1024, (r1 - r0) * 1024);
}
const PsxScene::Set &PsxScene::Colours(uint32_t clut, bool wide) {
    clut &= 0x7FFF; const uint32_t row = clut >> 6;
    uint32_t h = (clut * 40503u >> 4) & 2047; while (m_sets[wide][h].clut != clut && m_sets[wide][h].clut != ~0u) h = (h + 1) & 2047;
    Set &s = m_sets[wide][h]; const int n = wide ? 256 : 16, first = wide ? kColours : 0;
    if (s.clut == clut && s.stamp == m_row[row]) return s;
    const uint16_t *c = m_vram + row * 1024 + (clut & 63) * 16;
    uint64_t sum = 0xCBF29CE484222325ull; for (int i = 0; i < n; i += 4) sum = (sum ^ (static_cast<uint64_t>(c[i]) << 48 | static_cast<uint64_t>(c[i + 1]) << 32 | static_cast<uint64_t>(c[i + 2]) << 16 | c[i + 3])) * 0x9E3779B97F4A7C15ull, sum ^= sum >> 29;
    if (s.clut == clut && s.sum == sum) { s.stamp = m_row[row]; return s; } // (something else in that row was written)
    if (m_given[wide] + 2 > (wide ? kWideColours : kColours)) { // (no room: what was drawn with them has to be done first)
        Flush(), Wait(), waits++, full++; m_used[0] = m_used[1] = m_given[0] = m_given[1] = 0; for (auto &k : m_sets) for (Set &e : k) e = {};
        return Colours(clut, wide);
    }
    s.clut = clut, s.stamp = m_row[row], s.sum = sum, s.solid = s.seen = -1;
    for (int kind = 0; kind < 2; kind++) { // the colours without the top bit, and those with it
        uint8_t *o = m_colours + ColoursAt(first + m_given[wide]); bool any = false;
        for (int i = 0; i < n; i++) { const uint32_t v = c[i]; const bool in = v && (v >> 15) == static_cast<uint32_t>(kind); any |= in; const uint32_t g = in ? 0x8000 | (v & 31) << 10 | (v & 0x3E0) | (v >> 10 & 31) : 0; *o++ = static_cast<uint8_t>(g >> 8), *o++ = static_cast<uint8_t>(g); }
        if (any) Changed(m_colours + ColoursAt(first + m_given[wide]), n * 2), (kind ? s.seen : s.solid) = first + m_given[wide]++;
    }
    return s;
}
void PsxScene::NextFrame() {
    Shifted(); m_fresh = true;
    m_used[0] = m_used[1] = 0;
    if (m_given[0] < kColours * 3 / 4 && m_given[1] < kWideColours * 3 / 4) return; // (sets of colours are kept from frame to frame while there is room)
    Flush(); m_given[0] = m_given[1] = 0; for (auto &k : m_sets) for (Set &s : k) s = {};
}
void PsxScene::Fill(int x, int y, int w, int h, uint16_t c) { // (a game clears each frame buffer before it draws: how wide it is, then)
    Shifted(), Flush();
    if (m_whole) { if (x < 512) Clear(x, y, std::min(w, 512 - x), std::min(h, 512 - y), c); const bool w0 = m_whole; m_whole = false; Wrote(x, y, w, h); m_whole = w0; return; }
    if (!x && y < 480 && h >= 200 && (w == 256 || w == 320 || w == 512) && w != m_width) SetWidth(m_width = w);
    if (x + w <= m_width && y + h <= 480) { Clear(x, y, w, h, c); return; }
    if (x < m_width && y < 480) Clear(x, y, std::min(w, m_width - x), std::min(h, 480 - y), c);
    Wrote(x, y, w, h);
}
bool PsxScene::Tiled(uint32_t clut, uint32_t page) { // the texture window's own texels, taken out of the page
    const int mx = (m_window & 31) * 8, my = (m_window >> 5 & 31) * 8, ox = static_cast<int>(m_window >> 10 & 31) * 8 & mx, oy = static_cast<int>(m_window >> 15 & 31) * 8 & my, w = 256 - mx, h = 256 - my;
    if ((w & (w - 1)) || (h & (h - 1)) || w * h > 256 * 64) { odd++, what = "a texture window"; return false; }
    const int row = static_cast<int>(clut >> 6 & 511), top = static_cast<int>(page >> 4 & 1) * 256 + oy; uint32_t stamp = m_row[row]; for (int y = 0; y < h; y++) stamp = std::max(stamp, m_row[top + y]);
    if (m_tiled.page == (page & 0x9F) && m_tiled.clut == clut && m_tiled.window == m_window && m_tiled.stamp == stamp) return true;
    m_tiled = {page & 0x9F, clut, m_window, stamp}; Flush();
    const uint16_t *c = m_vram + row * 1024 + (clut & 63) * 16; const bool wide = page >> 7 & 1; const int x0 = static_cast<int>(page & 15) * 64;
    for (int y = 0; y < h; y++) { const uint16_t *l = m_vram + (top + y) * 1024; for (int x = 0; x < w; x++) { const int u = ox + x; m_tile[y * w + x] = c[wide ? l[(x0 + u / 2) & 1023] >> (u & 1) * 8 & 255 : l[(x0 + u / 4) & 1023] >> (u & 3) * 4 & 15]; } }
    Tile(m_tile, w, h); return true;
}
template <class F> void PsxScene::Textured(bool semi, uint32_t clut, uint32_t page, bool quads, bool tint, F put) {
    static const Blend kinds[4] = {kHalf, kAdd, kSubtract, kQuarter};
    if ((page >> 7 & 3) > 1) odd++, what = "a texture of true colours";
    const int p = page & 31; const bool wide = page >> 7 & 1; Page(p, wide); const Set &c = Colours(clut, wide); State s; s.tex = true, s.wide = wide, s.page = static_cast<uint8_t>(p), s.quads = quads, s.tint = tint;
    // (seen through: only the texels whose colour has the top bit)
    if (m_apart) m_topClear |= c.solid >= 0, m_topSet |= c.seen >= 0;
    if (c.solid >= 0) { s.pal = c.solid, s.blend = kSolid; Use(s); put(); }
    if (c.seen >= 0) { s.pal = c.seen, s.blend = semi ? kinds[page >> 5 & 3] : kSolid, s.dim = m_apart && tint && s.blend == kAdd; Use(s); put(); } // (dim: gathered frame upon frame out of sight, where the PlayStation loses what is under one of its 32 steps each time)
}
static inline uint32_t Rgba(int r, int g, int b) { return static_cast<uint32_t>(r) << 24 | static_cast<uint32_t>(g) << 16 | static_cast<uint32_t>(b) << 8 | 255; }
static PsxScene::Blend Flat(bool semi, uint32_t mode) { static const PsxScene::Blend k[4] = {PsxScene::kHalf, PsxScene::kAdd, PsxScene::kSubtract, PsxScene::kQuarter}; return semi ? k[mode >> 5 & 3] : PsxScene::kSolid; }
// Copies inside the video memory. A game moves rows of its picture sideways so (Mega Man 8's water): gathered, and done at once
bool PsxScene::Copy(int sx, int sy, int dx, int dy, int w, int h) {
    if (sx == dx && sy == dy) return true; // (onto itself: Castlevania waits so)
    if (m_whole) {
        if (sx >= 512 || !Drawn(sx, sy, w, h)) return false;
        if (sx + w > 512 || sy + h > 512 || dx + w > 1024 || dy + h > 512 || (dx < 512 && dx + w > 512)) { odd++, what = "a copy of the screen"; return false; }
        if (dx >= 512) { Flush(), Back(sx, sy, w, h, const_cast<uint16_t *>(m_vram) + dy * 1024 + dx, Seen(sx, sy)), Wrote(dx, dy, w, h); return true; } // (to where textures are)
        Flush(), Move(sx, sy, dx, dy, w, h), m_fresh = true; m_held[m_holds++ & 3] = {dx, dy, w, h}; return true;
    }
    const bool from = sx + w <= m_width && sy + h <= 480, to = dx + w <= m_width && dy + h <= 480;
    if (!from && !to) return false;
    if (from && dy >= 480 && dx + w <= m_width && !sx && h == 1) { m_kept[dy & 31].y = static_cast<int16_t>(sy), m_kept[dy & 31].w = static_cast<int16_t>(w); return true; }
    if (from && to && sy == dy && !dx && sx && sx + w == m_width) {
        Flush();
        for (int y = dy; y < dy + h; y++) if (m_line[y].by) { Shifted(); break; }
        for (int y = dy; y < dy + h; y++) m_line[y].by = static_cast<int16_t>(sx);
        m_y0 = std::min(m_y0, dy), m_y1 = std::max(m_y1, dy + h); return true;
    }
    if (to && sy >= 480 && !sx && h == 1 && m_kept[sy & 31].y == dy && m_kept[sy & 31].w == w && dx + w == m_width && m_line[dy].by == w) { m_line[dy].round = true; return true; }
    odd++, what = "a copy of the screen"; return false;
}
// (the PlayStation leaves out a triangle this large)
static bool Large(const PsxVertex &a, const PsxVertex &b, const PsxVertex &c) { return std::max({a.x, b.x, c.x}) - std::min({a.x, b.x, c.x}) > 1023 || std::max({a.y, b.y, c.y}) - std::min({a.y, b.y, c.y}) > 511; }
void PsxScene::TrueColours(const PsxVertex *p, int n, bool shade, bool semi, bool raw, uint32_t page) {
    static const Blend kinds[4] = {kHalf, kAdd, kSubtract, kQuarter};
    int u0 = 255, v0 = 255, u1 = 0, v1 = 0; for (int i = 0; i < n; i++) u0 = std::min(u0, p[i].u), u1 = std::max(u1, p[i].u), v0 = std::min(v0, p[i].v), v1 = std::max(v1, p[i].v);
    u1 = std::min(u1, 255), v1 = std::min(v1, 255); const int x = static_cast<int>(page & 15) * 64 + u0, y = static_cast<int>(page >> 4 & 1) * 256 + v0, w = std::min(u1 - u0 + 1, 1024 - x), h = v1 - v0 + 1; if (w <= 0 || h <= 0) return;
    const bool tint = !raw && (shade || p[0].r != 128 || p[0].g != 128 || p[0].b != 128); Vertex t[6]; int k = 0;
    for (int i = 0; i < n - 2; i++) if (!Large(p[i], p[i + 1], p[i + 2])) for (int j = 0; j < 3; j++) { const PsxVertex &q = p[i + j], &c = shade ? q : p[0]; t[k++] = {static_cast<int16_t>(q.x), static_cast<int16_t>(q.y), static_cast<int16_t>((q.u - u0) * 64 + 2), static_cast<int16_t>((q.v - v0) * 64 + 2), Rgba(c.r, c.g, c.b)}; }
    if (!k) return;
    Flush(); const uint16_t *from = m_vram + y * 1024 + x;
    if (m_whole && x < 512 && Drawn(x, y, w, h)) { // (what the PlayStation keeps in the top bit is known only where one thing was drawn: else taken as clear)
        const int px = static_cast<int>(page & 7) * 64, py = static_cast<int>(page >> 4 & 1) * 256; const Shows want{px, py, std::min(256, 512 - px), 256};
        const bool same = !m_fresh && want.x == m_took.x && want.y == m_took.y; Grab(want.x, want.y, want.w, want.h, !same); m_took = want, m_fresh = false;
        for (int i = 0; i < k; i++) t[i].u = static_cast<int16_t>(t[i].u + u0 * 64), t[i].v = static_cast<int16_t>(t[i].v + v0 * 64);
        True(t, k, nullptr, want.w, want.h, 0, semi && m_topSet && !m_topClear && y >= 240 ? kinds[page >> 5 & 3] : kSolid, tint); return; // (the warg's end: taken from the picture, as all it was drawn with had that bit)
    }
    if (!semi) { True(t, k, from, w, h, 0, kSolid, tint); return; }
    True(t, k, from, w, h, 1, kSolid, tint), True(t, k, from, w, h, 2, kinds[page >> 5 & 3], tint);
}
void PsxScene::Rect(int x, int y, int w, int h, int u, int v, uint32_t col, bool tex, bool semi, bool raw, uint32_t clut, uint32_t mode) {
    Shifted(); if (tex) Offs();
    if (tex && (mode >> 7 & 3) > 1 && !semi && raw && w && h && u + w <= 256 && v + h <= 256 && (mode & 15) * 64 + static_cast<uint32_t>(u + w) <= 1024) { Flush(), Direct(x, y, w, h, m_vram + ((mode >> 4 & 1) * 256 + static_cast<uint32_t>(v)) * 1024 + (mode & 15) * 64 + u); return; }
    if (tex && (mode >> 7 & 3) > 1) { const int r = col & 255, g = col >> 8 & 255, b = col >> 16 & 255; const PsxVertex q[4] = {{x, y, u, v, r, g, b}, {x + w, y, u + w, v, r, g, b}, {x, y + h, u, v + h, r, g, b}, {x + w, y + h, u + w, v + h, r, g, b}}; TrueColours(q, 4, false, semi, raw, mode); return; }
    auto four = [&](int u0, int v0, int u1, int v1, uint32_t c) {
        Vertex *o = m_v + m_n; const auto s = [](int n) { return static_cast<int16_t>(n); };
        o[0] = {s(x), s(y), s(u0), s(v0), c}, o[1] = {s(x + w), s(y), s(u1), s(v0), c}, o[2] = {s(x + w), s(y + h), s(u1), s(v1), c}, o[3] = {s(x), s(y + h), s(u0), s(v1), c}; m_n += 4;
    };
    if (!tex) { State s; s.blend = Flat(semi, mode); Use(s); four(0, 0, 0, 0, Rgba(col & 255, col >> 8 & 255, col >> 16 & 255)); return; }
    Screen(mode, u, v, std::min(255, u + w - 1), std::min(255, v + h - 1));
    const bool tint = !raw && (col & 0xFFFFFF) != 0x808080; const uint32_t by = tint ? Rgba(col & 255, col >> 8 & 255, col >> 16 & 255) : 0;
    if (mode & 0x3000) odd++, what = "a turned rectangle";
    Textured(semi, clut, mode, true, tint, [&] { four(u * 64, v * 64, (u + w) * 64, (v + h) * 64, by); });
}
void PsxScene::Poly(const PsxVertex *p, int n, bool shade, bool tex, bool semi, bool raw, uint32_t clut, uint32_t page) {
    Shifted(); if (tex) Offs();
    if (!tex) {
        State s; s.blend = Flat(semi, page), s.quads = false; Use(s);
        for (int t = 0; t < n - 2; t++) if (!Large(p[t], p[t + 1], p[t + 2])) for (int k = 0; k < 3; k++) { const PsxVertex &q = p[t + k], &c = shade ? q : p[0]; m_v[m_n++] = {static_cast<int16_t>(q.x), static_cast<int16_t>(q.y), 0, 0, Rgba(c.r, c.g, c.b)}; }
        return;
    }
    if ((page >> 7 & 3) > 1) { TrueColours(p, n, shade, semi, raw, page); return; }
    if (m_whole && (page & 15) < 8) { int u0 = 255, v0 = 255, u1 = 0, v1 = 0; for (int i = 0; i < n; i++) u0 = std::min(u0, p[i].u), u1 = std::max(u1, p[i].u), v0 = std::min(v0, p[i].v), v1 = std::max(v1, p[i].v); Screen(page, u0, v0, u1, v1); }
    const bool tint = !raw && (shade || p[0].r != 128 || p[0].g != 128 || p[0].b != 128);
    const auto put = [&] {
        for (int t = 0; t < n - 2; t++) {
            // The PlayStation takes the texel at a pixel's corner, the Wii at its middle: the difference, along each way
            const PsxVertex &a = p[t], &b = p[t + 1], &c = p[t + 2]; const float d = static_cast<float>((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)); if (d == 0 || Large(a, b, c)) continue;
            auto off = [&](int A, int B, int C) {
                const float gx = static_cast<float>((B - A) * (c.y - a.y) - (C - A) * (b.y - a.y)) / d, gy = static_cast<float>((C - A) * (b.x - a.x) - (B - A) * (c.x - a.x)) / d;
                auto whole = [](float g) { return g == 0 || g == 1 || g == -1; };
                return static_cast<int>(std::lround(64 * ((whole(gx) && whole(gy) ? 0.5f : 0.03f) - 0.5f * (gx + gy))));
            };
            const int du = off(a.u, b.u, c.u), dv = off(a.v, b.v, c.v);
            for (int k = 0; k < 3; k++) { const PsxVertex &q = p[t + k]; m_v[m_n++] = {static_cast<int16_t>(q.x), static_cast<int16_t>(q.y), static_cast<int16_t>(q.u * 64 + du), static_cast<int16_t>(q.v * 64 + dv), tint ? Rgba((shade ? q : p[0]).r, (shade ? q : p[0]).g, (shade ? q : p[0]).b) : 0}; }
        }
    };
    if (m_window && Tiled(clut, page)) { // (Dracula's whirl)
        static const Blend kinds[4] = {kHalf, kAdd, kSubtract, kQuarter};
        State s; s.tex = s.tile = true, s.quads = false, s.tint = tint, s.blend = semi ? kinds[page >> 5 & 3] : kSolid; Use(s); put(); return;
    }
    Textured(semi, clut, page, false, tint, put);
}
