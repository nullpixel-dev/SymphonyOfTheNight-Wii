// SPDX-License-Identifier: GPL-3.0-only
// Symphony of the Night drawn by the Wii's GX as the game sends its picture (machine/psx_scene.h). The CPU makes no pixel, a movie's apart.
#include "gx_psx.h"
#include <gccore.h>
#include <malloc.h>
#include <string.h>
#include <new>
bool g_psxShort;
namespace {
enum { kSlots = 384, kWideSlots = 8 }; // (places in the texture memory's last 256 KB for sets of 16 colours, then of 256)
GXTlutRegion g_regions[kSlots + kWideSlots];
GXTlutRegion *Region(u32 name) { return &g_regions[name]; }
GXTexObj g_page[2][32], g_film;
uint8_t *g_filmPixels, *g_picture; // (g_picture: one frame buffer's, to move its rows, then pictures of true colours)
alignas(32) uint8_t g_tile[2][256 * 64 * 2]; // (a texture window's)
enum { kPicture = 640 * 240 * 2, kDirect = 256 * 256 * 2 * 2 };

class GxScene final : public PsxScene {
public:
    GxScene(Psx &m, uint8_t *sheet, uint8_t *colours) : PsxScene(m.vram, sheet, colours) { Forget(); }
    void Forget() { memset(m_slot, -1, sizeof m_slot), memset(m_in, -1, sizeof m_in); }
    void Begin() {
        GX_ClearVtxDesc();
        GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XY, GX_S16, 0);
        GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
        GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_POS, GX_POS_XY, GX_S16, 0);
        GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
        GX_SetVtxAttrFmt(GX_VTXFMT1, GX_VA_TEX0, GX_TEX_ST, GX_S16, 14); // (a page is 1: a texel 64)
        GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_POS, GX_POS_XY, GX_S16, 0);
        GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
        GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
        Mtx44 p;
        guOrtho(p, 0, static_cast<f32>(m_tall), 0, static_cast<f32>(m_wide), 0, 1);
        GX_LoadProjectionMtx(p, GX_ORTHOGRAPHIC);
        GX_SetViewport(0, 0, static_cast<f32>(m_wide * m_times), static_cast<f32>(m_half ? 240 : m_tall), 0, 1);
        GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
        GX_SetColorUpdate(GX_TRUE);
        GX_SetNumTevStages(1);
        GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
        GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
        GX_SetAlphaCompare(GX_GREATER, 0, GX_AOP_AND, GX_ALWAYS, 0);
        const GXColorS10 less = {-2, -2, -2, 0};
        GX_SetTevColorS10(GX_TEVREG1, less);
        m_kind = m_blend = -1, m_texture = ~0u;
        Scissor();
    }
    u32 vertices = 0;
    int Wide() const { return m_wide; }
    void Tall(int n) { m_tall = n; }
    bool Whole() const { return m_tall == 512; }
    void Fresh() { m_direct = 0; }

private:
    int16_t m_slot[kColours + kWideColours], m_in[kSlots + kWideSlots]; int m_next[2] = {};  // where a set of colours is, what a place has
    int m_kind = -1, m_blend = -1; uint32_t m_texture = ~0u; // what the chip is set to
    int m_area[4] = {0, 0, 319, 239}, m_wide = 320, m_times = 2; bool m_half = false; int m_tall = 480; // (256 are doubled; 512 across are drawn one to one, and the video chip spreads them)
    void SetWidth(int w) override { m_wide = w, m_times = w == 512 ? 1 : 2; Begin(); }
    void Scissor() {
        int x0 = m_area[0], y0 = m_area[1], x1 = m_area[2] + 1, y1 = m_area[3] + 1;
        x0 = x0 > m_wide - 1 ? m_wide - 1 : x0, y0 = y0 > m_tall - 1 ? m_tall - 1 : y0, x1 = x1 > m_wide ? m_wide : x1 <= x0 ? x0 + 1 : x1, y1 = y1 > m_tall ? m_tall : y1 <= y0 ? y0 + 1 : y1;
        if (m_half) y0 /= 2, y1 = (y1 + 1) / 2;
        GX_SetScissor(static_cast<u32>(x0 * m_times), static_cast<u32>(y0), static_cast<u32>((x1 - x0) * m_times), static_cast<u32>(y1 - y0));
    }
    void SetArea(int x0, int y0, int x1, int y1) override { m_area[0] = x0, m_area[1] = y0, m_area[2] = x1, m_area[3] = y1; Scissor(); }
    void Holes(bool on, bool tint) { // (a picture without a see-through colour of its own, taken from the screen: the TEV looks whether a texel is more than black)
        GX_SetNumTevStages(on && tint ? 2 : 1);
        if (!on) { GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV); return; }
        GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_TEXC, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO);
        GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
        GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_A0, GX_CA_ZERO);
        GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_COMP_BGR24_GT, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
        if (!tint) return;
        GX_SetTevOrder(GX_TEVSTAGE1, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
        GX_SetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_CPREV, GX_CC_RASC, GX_CC_ZERO);
        GX_SetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, GX_TRUE, GX_TEVPREV);
        GX_SetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV);
        GX_SetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    }
    void Kind(int k) {
        if (k == m_kind) return;
        const bool holes = k == 3 || k == 4;
        if (holes || m_kind == 3 || m_kind == 4) Holes(holes, k == 4), m_kind = -1;
        if (holes) {
            m_kind = k;
            GX_ClearVtxDesc();
            GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
            if (k == 4) GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
            GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
            GX_SetNumChans(k == 4);
            if (k == 4) GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_VTX, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
            GX_SetNumTexGens(1);
            GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLORNULL);
            return;
        }
        m_kind = k;
        GX_ClearVtxDesc();
        GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
        GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, k == 2 || k == 5 ? GX_CS_SCALE_2 : GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
        if (k == 2 || k == 5) { // (a texture by its corners' colours, 128 as it is)
            GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
            GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
            GX_SetNumChans(1);
            GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_VTX, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
            GX_SetNumTexGens(1);
            GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
            GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_RASC, k == 5 ? GX_CC_C1 : GX_CC_ZERO); // (5: and a little less)
            GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_A0, GX_CA_ZERO);
        } else if (k) {
            GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
            GX_SetNumChans(0);
            GX_SetNumTexGens(1);
            GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLORNULL);
            GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXC);
            GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_A0, GX_CA_ZERO);
        } else {
            GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
            GX_SetNumChans(1);
            GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_VTX, GX_SRC_VTX, GX_LIGHTNULL, GX_DF_NONE, GX_AF_NONE);
            GX_SetNumTexGens(0);
            GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
            GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC);
            GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_A0);
        }
    }
    void Over(int b) {
        if (b == m_blend) return;
        m_blend = b;
        const u8 a = b == kHalf ? 128 : b == kQuarter ? 64 : 255;
        const GXColor c = {0, 0, 0, a};
        GX_SetTevColor(GX_TEVREG0, c);
        switch (b) {
        case kSolid: GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR); break;
        case kHalf: GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR); break;
        case kAdd: GX_SetBlendMode(GX_BM_BLEND, GX_BL_ONE, GX_BL_ONE, GX_LO_CLEAR); break;
        case kSubtract: GX_SetBlendMode(GX_BM_SUBTRACT, GX_BL_ONE, GX_BL_ONE, GX_LO_CLEAR); break;
        default: GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_ONE, GX_LO_CLEAR); break;
        }
    }
    void Texture(int page, bool wide, int pal) {
        int s = m_slot[pal];
        if (s < 0) { // (a place for these colours, the one given longest ago)
            s = wide ? kSlots + m_next[1] : m_next[0], m_next[wide] = (m_next[wide] + 1) % (wide ? kWideSlots : kSlots);
            if (m_in[s] >= 0) m_slot[m_in[s]] = -1;
            m_in[s] = static_cast<int16_t>(pal), m_slot[pal] = static_cast<int16_t>(s);
            GXTlutObj t;
            GX_InitTlutObj(&t, m_colours + ColoursAt(pal), GX_TL_RGB5A3, wide ? 256 : 16);
            GX_LoadTlut(&t, static_cast<u32>(s));
            m_texture = ~0u;
        }
        const uint32_t want = static_cast<uint32_t>(page + (wide ? 32 : 0)) << 16 | static_cast<uint32_t>(s);
        if (want == m_texture) return;
        m_texture = want;
        GX_InitTexObjTlut(&g_page[wide][page], static_cast<u32>(s));
        GX_LoadTexObj(&g_page[wide][page], GX_TEXMAP0);
    }
    void Run(const State &s, const Vertex *v, int n) override {
        if (s.tile) {
            Load(g_tile[m_tileAt], m_tileW, m_tileH, GX_TF_RGB5A3, GX_REPEAT);
            Kind(s.tint ? 2 : 1), Over(s.blend);
            Corners(v, n, m_tileW, m_tileH, s.tint);
            vertices += static_cast<u32>(n);
            return;
        }
        Kind(s.tex ? s.tint ? s.dim ? 5 : 2 : 1 : 0);
        Over(s.blend);
        vertices += static_cast<u32>(n);
        if (s.tex) {
            Texture(s.page, s.wide, s.pal);
            GX_Begin(s.quads ? GX_QUADS : GX_TRIANGLES, GX_VTXFMT1, static_cast<u16>(n));
            if (s.tint) for (const Vertex *e = v + n; v != e; v++) GX_Position2s16(v->x, v->y), GX_Color1u32(v->rgba), GX_TexCoord2s16(v->u, v->v);
            else for (const Vertex *e = v + n; v != e; v++) GX_Position2s16(v->x, v->y), GX_TexCoord2s16(v->u, v->v);
        } else {
            GX_Begin(s.quads ? GX_QUADS : GX_TRIANGLES, GX_VTXFMT0, static_cast<u16>(n));
            for (const Vertex *e = v + n; v != e; v++) GX_Position2s16(v->x, v->y), GX_Color1u32(v->rgba);
        }
        GX_End();
    }
    void Clear(int x, int y, int w, int h, uint16_t c) override {
        if (h >= 200 && (h >= 480 && g_psxShort) != m_half) m_half = !m_half, Begin();
        GX_SetScissor(0, 0, 640, 528);
        Kind(0);
        Over(kSolid);
        const u32 k = static_cast<u32>((c & 31) << 27 | (c >> 5 & 31) << 19 | (c >> 10 & 31) << 11 | 255);
        const s16 x0 = static_cast<s16>(x), y0 = static_cast<s16>(y), x1 = static_cast<s16>(x + w), y1 = static_cast<s16>(y + h);
        GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
        GX_Position2s16(x0, y0), GX_Color1u32(k), GX_Position2s16(x1, y0), GX_Color1u32(k), GX_Position2s16(x1, y1), GX_Color1u32(k), GX_Position2s16(x0, y1), GX_Color1u32(k);
        GX_End();
        Scissor();
    }
    void Strip(int x0, int y0, int x1, int y1, f32 u0, f32 v0, f32 u1, f32 v1) {
        const s16 a = static_cast<s16>(x0), b = static_cast<s16>(y0), c = static_cast<s16>(x1), d = static_cast<s16>(y1);
        GX_Position2s16(a, b), GX_TexCoord2f32(u0, v0), GX_Position2s16(c, b), GX_TexCoord2f32(u1, v0), GX_Position2s16(c, d), GX_TexCoord2f32(u1, v1), GX_Position2s16(a, d), GX_TexCoord2f32(u0, v1);
    }
    int m_tileAt = 0, m_tileW = 4, m_tileH = 4;
    void Tile(const uint16_t *t, int w, int h) override { // (made again as a rule once a frame at the most: the chip may still have the one before)
        m_tileAt ^= 1, m_tileW = w, m_tileH = h;
        uint8_t *o = g_tile[m_tileAt];
        for (int by = 0; by < h; by += 4) for (int bx = 0; bx < w; bx += 4) for (int j = by; j < by + 4; j++) for (int i = bx; i < bx + 4; i++) {
            const uint32_t v = t[j * w + i], g = v ? 0x8000 | (v & 31) << 10 | (v & 0x3E0) | (v >> 10 & 31) : 0;
            *o++ = static_cast<uint8_t>(g >> 8), *o++ = static_cast<uint8_t>(g);
        }
        DCFlushRange(g_tile[m_tileAt], static_cast<u32>(w * h * 2));
        GX_InvalidateTexAll();
    }
    void Load(void *pixels, int w, int h, int format, int wrap = GX_CLAMP) {
        GXTexObj t;
        GX_InitTexObj(&t, pixels, static_cast<u16>(w), static_cast<u16>(h), static_cast<u8>(format), static_cast<u8>(wrap), static_cast<u8>(wrap), GX_FALSE);
        GX_InitTexObjFilterMode(&t, GX_NEAR, GX_NEAR);
        GX_LoadTexObj(&t, GX_TEXMAP0);
        m_texture = ~0u;
        Kind(1), Over(kSolid);
    }
    int m_direct = 0;
    void Direct(int x, int y, int w, int h, const uint16_t *from, bool solid) override { // into 4 x 4 blocks
        const int bw = (w + 3) & ~3, bh = (h + 3) & ~3, bytes = bw * bh * 2;
        if (m_direct + bytes > kDirect) GX_DrawDone(), m_direct = 0;
        uint8_t *at = g_picture + kPicture + m_direct, *o = at;
        m_direct += (bytes + 31) & ~31;
        for (int by = 0; by < bh; by += 4)
            for (int bx = 0; bx < bw; bx += 4)
                for (int j = by; j < by + 4; j++)
                    for (int i = bx; i < bx + 4; i++) {
                        const uint32_t v = i < w && j < h ? from[j * 1024 + i] | (solid ? 0x8000u : 0u) : 0, g = v ? 0x8000 | (v & 31) << 10 | (v & 0x3E0) | (v >> 10 & 31) : 0;
                        *o++ = static_cast<uint8_t>(g >> 8), *o++ = static_cast<uint8_t>(g);
                    }
        DCFlushRange(at, static_cast<u32>(bytes));
        GX_InvalidateTexAll();
        Load(at, bw, bh, GX_TF_RGB5A3);
        GX_Begin(GX_QUADS, GX_VTXFMT2, 4);
        Strip(x, y, x + w, y + h, 0, 0, static_cast<f32>(w) / static_cast<f32>(bw), static_cast<f32>(h) / static_cast<f32>(bh));
        GX_End();
    }
    // What has been drawn, as a texture: copied out of the EFB, 256 x 256 at most
    void Copied(int x, int y, int w, int h) {
        GX_SetCopyFilter(GX_FALSE, nullptr, GX_FALSE, nullptr);
        GX_SetTexCopySrc(static_cast<u16>(x), static_cast<u16>(y), static_cast<u16>(w), static_cast<u16>(h));
        GX_SetTexCopyDst(static_cast<u16>(w), static_cast<u16>(h), GX_TF_RGB565, GX_FALSE);
        GX_CopyTex(g_picture, GX_FALSE);
        GX_PixModeSync();
        GX_InvalidateTexAll();
    }
    bool m_grabbed = false;
    void Grab(int x, int y, int w, int h, bool again) override { m_grabbed = true; if (again) Copied(x, y, w, h); }
    void Back(int x, int y, int w, int h, uint16_t *to, bool full) override { // (a rare thing: the chip is waited for)
        for (int top = 0; top < h; top += 240) {
            const int n = h - top < 240 ? h - top : 240, x0 = x & ~1, y0 = (y + top) & ~1, bw = (x + w - x0 + 3) & ~3, bh = (y + top + n - y0 + 3) & ~3;
            Copied(x0, y0, bw, bh);
            GX_DrawDone();
            DCInvalidateRange(g_picture, static_cast<u32>(bw * bh * 2));
            for (int j = 0; j < n; j++) {
                const int v = y + top + j - y0;
                const uint8_t *row = g_picture + (v >> 2) * (bw * 8) + (v & 3) * 8;
                uint16_t *o = to + (top + j) * 1024;
                for (int i = 0; i < w; i++) {
                    const int u = x + i - x0;
                    const uint8_t *t = row + (u >> 2) * 32 + (u & 3) * 2;
                    const uint32_t c = static_cast<uint32_t>(t[0] << 8 | t[1]);
                    *o++ = c ? static_cast<uint16_t>(c >> 11 | (c >> 6 & 31) << 5 | (c & 31) << 10) : full ? 0x8000 : 0; // (black, or a hole)
                }
            }
        }
    }
    void Move(int sx, int sy, int dx, int dy, int w, int h) override {
        Copied(sx & ~1, sy & ~1, (w + 1) & ~1, (h + 1) & ~1);
        Load(g_picture, (w + 1) & ~1, (h + 1) & ~1, GX_TF_RGB565);
        GX_SetScissor(0, 0, 640, 528);
        GX_Begin(GX_QUADS, GX_VTXFMT2, 4);
        Strip(dx, dy, dx + w, dy + h, 0, 0, static_cast<f32>(w) / static_cast<f32>((w + 1) & ~1), static_cast<f32>(h) / static_cast<f32>((h + 1) & ~1));
        GX_End();
        Scissor();
    }
    void Corners(const Vertex *v, int n, int w, int h, bool tint) {
        const f32 ku = 1.0f / static_cast<f32>(64 * w), kv = 1.0f / static_cast<f32>(64 * h);
        GX_Begin(GX_TRIANGLES, GX_VTXFMT2, static_cast<u16>(n));
        for (const Vertex *e = v + n; v != e; v++) {
            GX_Position2s16(v->x, v->y);
            if (tint) GX_Color1u32(v->rgba);
            GX_TexCoord2f32(static_cast<f32>(v->u) * ku, static_cast<f32>(v->v) * kv);
        }
        GX_End();
    }
    void True(const Vertex *v, int n, const uint16_t *from, int w, int h, int which, Blend blend, bool tint) override {
        if (m_grabbed) { // (black is a hole)
            m_grabbed = false;
            Load(g_picture, w, h, GX_TF_RGB565);
            Kind(tint ? 4 : 3), Over(blend);
            Corners(v, n, w, h, tint);
            return;
        }
        const int bw = (w + 3) & ~3, bh = (h + 3) & ~3, bytes = bw * bh * 2;
        if (m_direct + bytes > kDirect) GX_DrawDone(), m_direct = 0;
        uint8_t *at = g_picture + kPicture + m_direct, *o = at;
        m_direct += (bytes + 31) & ~31;
        for (int by = 0; by < bh; by += 4)
            for (int bx = 0; bx < bw; bx += 4)
                for (int j = by; j < by + 4; j++)
                    for (int i = bx; i < bx + 4; i++) {
                        uint32_t t = from[(j < h ? j : h - 1) * 1024 + (i < w ? i : w - 1)];
                        if ((which == 1 && t & 0x8000) || (which == 2 && !(t & 0x8000))) t = 0;
                        const uint32_t g = t ? 0x8000 | (t & 31) << 10 | (t & 0x3E0) | (t >> 10 & 31) : 0;
                        *o++ = static_cast<uint8_t>(g >> 8), *o++ = static_cast<uint8_t>(g);
                    }
        DCFlushRange(at, static_cast<u32>(bytes));
        GX_InvalidateTexAll();
        Load(at, bw, bh, GX_TF_RGB5A3);
        Kind(tint ? 2 : 1), Over(blend);
        Corners(v, n, bw, bh, tint);
    }
    void Shift(const Line *l, int y0, int y1) override { // (the picture so far, copied out, and its rows drawn over it)
        for (int top = 0; top < 480; top += 240) {
            const int a = y0 > top ? y0 : top, b = y1 < top + 240 ? y1 : top + 240;
            if (a >= b) continue;
            GX_SetCopyFilter(GX_FALSE, nullptr, GX_FALSE, nullptr);
            GX_SetTexCopySrc(0, static_cast<u16>(top), 640, 240);
            GX_SetTexCopyDst(640, 240, GX_TF_RGB565, GX_FALSE);
            GX_CopyTex(g_picture, GX_FALSE);
            GX_PixModeSync();
            GX_InvalidateTexAll();
            Load(g_picture, 640, 240, GX_TF_RGB565);
            GX_SetScissor(0, 0, 640, 480);
            for (int y = a, n; y < b; y += n) {
                for (n = 1; y + n < b && l[y + n] == l[y]; n++) {}
                const int by = l[y].by;
                if (!by) continue;
                const f32 v0 = static_cast<f32>(y - top) / 240, v1 = static_cast<f32>(y + n - top) / 240, u = static_cast<f32>(by) / static_cast<f32>(m_wide);
                GX_Begin(GX_QUADS, GX_VTXFMT2, l[y].round ? 8 : 4);
                Strip(0, y, m_wide - by, y + n, u, v0, 1, v1);
                if (l[y].round) Strip(m_wide - by, y, m_wide, y + n, 0, v0, u, v1);
                GX_End();
            }
        }
        Scissor();
    }
    void Wait() override { GX_DrawDone(); }
    void Changed(uint8_t *p, int bytes) override {
        DCFlushRange(p, static_cast<u32>(bytes));
        if (p >= m_colours && p < m_colours + kColourBytes) { const int at = static_cast<int>(p - m_colours), k = at < kColours * 32 ? at / 32 : kColours + (at - kColours * 32) / 512, s = m_slot[k]; if (s >= 0) m_in[s] = -1, m_slot[k] = -1; }
        else GX_InvalidateTexAll();
    }
};
GxScene *g_scene;
} // namespace

PsxScene *GxPsxInit(Psx &m) {
    auto *sheet = static_cast<uint8_t *>(memalign(32, PsxScene::kSheetBytes)), *colours = static_cast<uint8_t *>(memalign(32, PsxScene::kColourBytes));
    g_filmPixels = static_cast<uint8_t *>(memalign(32, 320 * 240 * 4));
    g_picture = static_cast<uint8_t *>(memalign(32, kPicture + kDirect));
    void *p = memalign(32, sizeof(GxScene));
    if (!sheet || !colours || !g_filmPixels || !g_picture || !p) return nullptr;
    memset(sheet, 0, PsxScene::kSheetBytes);
    DCFlushRange(sheet, PsxScene::kSheetBytes);
    DCInvalidateRange(g_picture, kPicture);
    for (int i = 0; i < kSlots; i++) GX_InitTlutRegion(&g_regions[i], 0xC0000 + static_cast<u32>(i) * 512, GX_TLUT_16);
    for (int i = 0; i < kWideSlots; i++) GX_InitTlutRegion(&g_regions[kSlots + i], 0xC0000 + kSlots * 512 + static_cast<u32>(i) * 8192, GX_TLUT_256);
    GX_SetTlutRegionCallback(Region);
    for (int i = 0; i < 32; i++) {
        GX_InitTexObjCI(&g_page[0][i], sheet + i * PsxScene::kPageBytes, 256, 256, GX_TF_CI4, GX_REPEAT, GX_REPEAT, GX_FALSE, 0);
        GX_InitTexObjCI(&g_page[1][i], sheet + 32 * PsxScene::kPageBytes + i * PsxScene::kWidePage, 256, 256, GX_TF_CI8, GX_REPEAT, GX_REPEAT, GX_FALSE, 0);
        GX_InitTexObjFilterMode(&g_page[0][i], GX_NEAR, GX_NEAR);
        GX_InitTexObjFilterMode(&g_page[1][i], GX_NEAR, GX_NEAR);
    }
    GX_InitTexObj(&g_film, g_filmPixels, 320, 240, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
    GX_InitTexObjFilterMode(&g_film, GX_NEAR, GX_NEAR);
    g_scene = new (p) GxScene(m, sheet, colours);
    return g_scene;
}
void GxPsxWhole() { g_scene->Tall(512); g_scene->PsxScene::Whole(); }
int GxPsxWide() { return g_scene->Wide(); }
void GxPsxBegin() { g_scene->Begin(); }
void GxPsxDrawn() { g_scene->Finish(); GX_DrawDone(); g_scene->NextFrame(); g_scene->Fresh(); }

bool GxPsxMovie(const Psx &m) {
    if (!m.disp24) return false;
    static uint32_t made; static int madeAt = -1;
    if (made != g_scene->Written() || madeAt != m.dispY) { // (three bytes a pixel into 4 x 4 blocks of alpha and red, then green and blue)
        made = g_scene->Written(), madeAt = m.dispY;
        uint8_t *o = g_filmPixels;
        for (int y = 0; y < 240; y += 4) {
            const uint16_t *r[4];
            for (int j = 0; j < 4; j++) r[j] = m.vram + ((m.dispY + y + j) & 511) * 1024 + m.dispX;
            for (int x = 0; x < 320; x += 4, o += 64)
                for (int j = 0; j < 4; j++) {
                    const uint16_t *h = r[j]; r[j] += 6;
                    uint8_t *a = o + j * 8, *b = a + 32;
                    for (int k = 0; k < 2; k++, h += 3, a += 4, b += 4) {
                        a[0] = a[2] = 255;
                        a[1] = static_cast<uint8_t>(h[0]), b[0] = static_cast<uint8_t>(h[0] >> 8), b[1] = static_cast<uint8_t>(h[1]);
                        a[3] = static_cast<uint8_t>(h[1] >> 8), b[2] = static_cast<uint8_t>(h[2]), b[3] = static_cast<uint8_t>(h[2] >> 8);
                    }
                }
        }
        DCFlushRange(g_filmPixels, 320 * 240 * 4);
        GX_InvalidateTexAll();
    }
    GX_SetScissor(0, 0, 640, 480);
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetNumChans(0);
    GX_SetNumTexGens(1);
    GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLORNULL);
    GX_SetTevOp(GX_TEVSTAGE0, GX_REPLACE);
    GX_SetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
    const bool whole = g_scene->Whole(); // (then the film is 320 across at the top)
    const s16 y0 = static_cast<s16>(m.dispY >= 240 && !whole ? 240 : 0), y1 = static_cast<s16>(y0 + 240), w = static_cast<s16>(whole ? 320 : g_scene->Wide());
    GX_InitTexObjFilterMode(&g_film, whole || g_scene->Wide() == 320 ? GX_NEAR : GX_LINEAR, whole || g_scene->Wide() == 320 ? GX_NEAR : GX_LINEAR);
    GX_LoadTexObj(&g_film, GX_TEXMAP0);
    GX_Begin(GX_QUADS, GX_VTXFMT1, 4);
    GX_Position2s16(0, y0), GX_TexCoord2s16(0, 0), GX_Position2s16(w, y0), GX_TexCoord2s16(16384, 0), GX_Position2s16(w, y1), GX_TexCoord2s16(16384, 16384), GX_Position2s16(0, y1), GX_TexCoord2s16(0, 16384);
    GX_End();
    g_scene->Begin();
    return true;
}
