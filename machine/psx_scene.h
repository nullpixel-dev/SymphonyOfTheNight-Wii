// SPDX-License-Identifier: GPL-3.0-only
// A PlayStation game's drawing in terms of a chip that has the PlayStation's textures as the GameCube's keeps them: 32 pages of
// 256 x 256, four bits a texel in blocks of 8 x 8 or eight in blocks of 8 x 4, and sets of 16 or 256 colours as RGB5A3. A tinted
// texture (Castlevania's fades): each vertex's rgba times two over it. The games test no mask; what they do that this cannot is counted in `odd`. Gives runs of quads and
// triangles to Run, in order.
#pragma once
#include "psx.h"
#include <algorithm>
class PsxScene : public PsxPainter {
public:
    enum Blend : uint8_t { kSolid, kHalf, kAdd, kSubtract, kQuarter };   // over what is there: as is, (B + F) / 2, B + F, B - F, B + F / 4
    enum { kPageBytes = 32768, kColours = 1024, kWidePage = 65536, kWideColours = 64, kSheetBytes = 32 * (kPageBytes + kWidePage), kColourBytes = kColours * 32 + kWideColours * 512 };
    static int ColoursAt(int pal) { return pal < kColours ? pal * 32 : kColours * 32 + (pal - kColours) * 512; } // (a set of 256: from kColours up)
    struct Vertex { int16_t x, y, u, v; uint32_t rgba; };                // u and v in 64ths of a texel
    struct State { bool tex = false, quads = true, wide = false, tint = false, tile = false, dim = false; Blend blend = kSolid; uint8_t page = 0; int pal = 0; bool operator==(const State &) const = default; };
    PsxScene(const uint16_t *vram, uint8_t *sheet, uint8_t *colours);    // sheet: kSheetBytes, the pages of 16 colours, then those of 256; colours: kColourBytes
    // The left half of the video memory, 512 x 512, all of it a screen: for a game that keeps its frame buffers side by side (Symphony of the Night)
    void Whole() { m_whole = true, m_width = 512; SetWidth(512); }
    void Flush() { if (m_n) { if (m_state.tex && !m_state.tile) m_used[m_state.wide] |= 1u << m_state.page; Run(m_state, m_v, m_n); runs++, verts += static_cast<uint64_t>(m_n); m_n = 0; } }
    void Window(uint32_t w) override { m_window = m_whole ? w : 0; }
    void Finish() { Shifted(), Flush(); }                                // the frame is drawn
    uint32_t Written() const { return m_stamp; }                         // (changes whenever the video memory is written)
    void NextFrame();                                                    // everything drawn has been: the sets of colours may be written again
    uint64_t odd = 0, runs = 0, verts = 0, pages = 0, waits = 0, full = 0; const char *what = "";
    void Fill(int x, int y, int w, int h, uint16_t colour) override;
    bool Off(int x0, int y0, int x1, int y1) override { // (drawn among the textures, by the chip here: Symphony's melting screen, and what is gone of its gauge)
        if (!m_whole || (m_area[0] < 512 && x0 < 512 && !m_strip)) return false;
        x0 = std::max(x0, m_area[0]), y0 = std::max(y0, m_area[1]), x1 = std::min({x1, m_area[2], 1024}), y1 = std::min({y1, m_area[3], 512}); if (x0 >= x1 || y0 >= y1) return true;
        if (!m_off) m_offs = {x0, y0, x1 - x0, y1 - y0}, m_off = true; else { const int a = std::min(m_offs.x, x0), b = std::min(m_offs.y, y0); m_offs.w = std::max(m_offs.x + m_offs.w, x1) - a, m_offs.h = std::max(m_offs.y + m_offs.h, y1) - b, m_offs.x = a, m_offs.y = b; }
        return true;
    }
    void Offs() { if (m_off) m_off = false, Wrote(m_offs.x, m_offs.y, m_offs.w, m_offs.h); }
    void Area(int x0, int y0, int x1, int y1) override { Offs(), Shifted(), Flush(); m_area[0] = x0, m_area[1] = y0, m_area[2] = x1 + 1, m_area[3] = y1 + 1; m_apart = false; m_strip = m_whole && x0 < 512 && x1 > x0 && x1 - x0 < 64 && y1 > y0 && !Shows2(x0, y0, x1 + 1 - x0, y1 + 1 - y0); if (m_whole && !m_strip && x0 < 512 && x1 > x0 && y1 > y0) Hold(x0, y0, x1 + 1 - x0, y1 + 1 - y0); SetArea(x0, y0, x1, y1); }
    void Poly(const PsxVertex *p, int n, bool shade, bool tex, bool semi, bool raw, uint32_t clut, uint32_t page) override;
    void Rect(int x, int y, int w, int h, int u, int v, uint32_t colour, bool tex, bool semi, bool raw, uint32_t clut, uint32_t mode) override;
    void Wrote(int x, int y, int w, int h) override;
    void Shown(int x, int y, int w, int h) override;
    void Read(int x, int y, int w, int h) override;
    bool Copy(int sx, int sy, int dx, int dy, int w, int h) override;
protected:
    virtual void Run(const State &s, const Vertex *v, int n) = 0;
    virtual void SetArea(int x0, int y0, int x1, int y1) = 0;
    virtual void SetWidth(int w) = 0;                                    // the frame buffers are 256, 320 or 512 across from now on
    virtual void Clear(int x, int y, int w, int h, uint16_t colour) = 0;
    virtual void Tile(const uint16_t *texels, int w, int h) = 0;         // what a run of State::tile has over and over: w x h, each a power of two
    virtual void Wait() = 0;                                             // until all that Run was given is drawn
    virtual void Changed(uint8_t *p, int bytes) = 0;                     // the sheet's or the colours' memory written: to where the chip sees it
    virtual void Direct(int x, int y, int w, int h, const uint16_t *from, bool solid = false) = 0; // a picture of true colours, from the video memory (0: see through, or black)
    // Triangles with a texture of true colours, w x h of the video memory from `from`: u and v from its corner. which: 0 every texel but 0, 1 those without the top bit, 2 those with
    virtual void True(const Vertex *v, int n, const uint16_t *from, int w, int h, int which, Blend blend, bool tint) = 0;
    virtual void Grab(int x, int y, int w, int h, bool again) = 0;          // the next True takes its texture from what has been drawn, there (again: it may have changed)
    virtual void Back(int x, int y, int w, int h, uint16_t *to, bool full) = 0; // what has been drawn, read back: rows of 1024 at `to`, each pixel as the PlayStation has it; full: black there is black, not a hole
    virtual void Move(int sx, int sy, int dx, int dy, int w, int h) = 0;    // what has been drawn, copied to another place on the screens
    struct Line { int16_t by = 0; bool round = false; bool operator==(const Line &) const = default; };
    virtual void Shift(const Line *l, int y0, int y1) = 0;               // rows y0 to y1 of the frame buffers moved left, each by its own; round: what leaves comes in at the right
    uint8_t *m_sheet, *m_colours;
private:
    const uint16_t *m_vram;
    enum { kMost = 2048 }; int m_width = 320; bool m_whole = false; struct Shows { int x, y, w, h; } m_shows[2] = {}, m_held[4] = {}, m_took = {}, m_offs = {}; int m_holds = 0; bool m_fresh = true; // (held: parts of the picture copied elsewhere on the screens; took: what was grabbed last)
    bool Drawn(int x, int y, int w, int h) const { auto in = [&](const Shows &s) { return s.w && x < s.x + s.w && x + w > s.x && y < s.y + s.h && y + h > s.y; }; if (in(m_shows[0]) || in(m_shows[1])) return true; for (const Shows &s : m_held) if (in(s)) return true; return false; }
    bool Shows2(int x, int y, int w, int h) const { for (const Shows &s : m_shows) if (s.w && x < s.x + s.w && x + w > s.x && y < s.y + s.h && y + h > s.y) return true; return false; }
    bool Seen(int x, int y) const { for (const Shows &s : m_shows) if (s.w && x >= s.x && x < s.x + s.w && y >= s.y && y < s.y + s.h) return true; return false; } // (on a screen that is shown: all of it was drawn. Elsewhere a figure is drawn on nothing: Dracula, as he changes)
    void Hold(int x, int y, int w, int h) { for (const Shows &s : m_shows) if (x < s.x + s.w && x + w > s.x && y < s.y + s.h && y + h > s.y) return; m_fresh = true; if (w < 1000) m_apart = true, m_topSet = m_topClear = false; for (const Shows &s : m_held) if (s.x == x && s.y == y && s.w == w && s.h == h) return; m_held[m_holds++ & 3] = {x, y, w, h}; } // (drawn to, and not shown: Cerberus's fire)
    void Screen(uint32_t page, int u0, int v0, int u1, int v1) { if (!m_whole || (page & 15) > 7 || (!(page & 16) && v1 < 16)) return;  const int k = page >> 7 & 1 ? 2 : 4; if (Drawn(static_cast<int>(page & 15) * 64 + u0 / k, static_cast<int>(page >> 4 & 1) * 256 + v0, (u1 - u0) / k + 1, v1 - v0 + 1)) odd++, what = "the screen as a texture of few colours"; }
     int m_area[4] = {}; bool m_off = false, m_strip = false /* (what is drawn now is a texture in the making: the chain of the Outer Wall's lift, painted with texels as they are and then had as one of 16 colours) */, m_apart = false, m_topSet = false, m_topClear = false; // (apart: what is drawn now is not shown; since then, texels with the top bit, and without)
    Vertex m_v[kMost + 8]; int m_n = 0; State m_state;
    uint32_t m_window = 0; struct { uint32_t page = ~0u, clut = 0, window = 0, stamp = 0; } m_tiled; uint16_t m_tile[256 * 64]; bool Tiled(uint32_t clut, uint32_t page);
    uint32_t m_used[2] = {};                                              // the pages that what is not surely drawn yet has
    struct Box { int x0 = 0, y0 = 0, x1 = 0, y1 = 0; bool any = true; } m_dirty[2][32];
    uint32_t m_stamp = 1, m_row[512];
    struct Set { uint32_t clut = ~0u, stamp = 0; uint64_t sum = 0; int solid = -1, seen = -1; }; // where its colours of each kind are: -1 none
    Set m_sets[2][2048]; int m_given[2] = {};
    void Use(const State &s) { if (!(s == m_state) || m_n >= kMost) { Flush(); m_state = s; } }
    void Page(int p, bool wide); const Set &Colours(uint32_t clut, bool wide);
    Line m_line[480]; int m_y0 = 480, m_y1 = 0; struct { int16_t y = -1, w = 0; } m_kept[32]; // the rows to move, and those whose left end is kept below the screen
    void Shifted() { if (m_y1) { const int a = m_y0, b = m_y1; m_y0 = 480, m_y1 = 0; Shift(m_line, a, b); for (int y = a; y < b; y++) m_line[y] = {}; } }
    void TrueColours(const PsxVertex *p, int n, bool shade, bool semi, bool raw, uint32_t page);
    template <class F> void Textured(bool semi, uint32_t clut, uint32_t page, bool quads, bool tint, F put);
};
