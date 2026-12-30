// SPDX-License-Identifier: GPL-3.0-only
// The PlayStation's second processor, for turning and projecting points (the GTE). Source: Martin Korth's nocash PSX specifications
#include "../runtime/mips.h"
#include <algorithm>
namespace {
struct {
    int16_t v[3][3]; uint32_t rgbc; uint32_t otz; int32_t ir[4]; int16_t sx[3], sy[3]; uint32_t sz[4]; uint32_t rgb[3]; uint32_t res1; int32_t mac[4]; uint32_t lzcs, lzcr;
    int16_t m[3][3][3]; int32_t tr[3][3]; // (matrices: turning, light, colour; what is added: place, background, far)
    int32_t ofx, ofy; uint32_t h; int16_t dqa; int32_t dqb; int16_t zsf3, zsf4; uint32_t flag;
} g;
int16_t S(uint32_t v) { return static_cast<int16_t>(v); }
uint32_t Pair(int16_t a, int16_t b) { return static_cast<uint16_t>(a) | static_cast<uint32_t>(static_cast<uint16_t>(b)) << 16; }
void Flag(int b) { g.flag |= 1u << b; }
int64_t Wide(int i, int64_t v) { if (v > 0x7FFFFFFFFFFll) Flag(31 - i); else if (v < -0x80000000000ll) Flag(28 - i); return v << 20 >> 20; } // (44 bits)
void Mac(int i, int64_t v, int sf) { g.mac[i] = static_cast<int32_t>(v >> sf); }
void Ir(int i, int32_t v, bool lm) { const int32_t lo = lm ? 0 : -0x8000; if (v < lo) v = lo, Flag(25 - i); else if (v > 0x7FFF) v = 0x7FFF, Flag(25 - i); g.ir[i] = v; }
void MacIr(int i, int64_t v, int sf, bool lm) { Mac(i, v, sf), Ir(i, g.mac[i], lm); }
uint32_t Colour(int32_t v, int b) { if (v < 0) { Flag(b); return 0; } if (v > 255) { Flag(b); return 255; } return static_cast<uint32_t>(v); }
void PushColour() { const uint32_t r = Colour(g.mac[1] >> 4, 21), n = Colour(g.mac[2] >> 4, 20), b = Colour(g.mac[3] >> 4, 19); g.rgb[0] = g.rgb[1], g.rgb[1] = g.rgb[2], g.rgb[2] = r | n << 8 | b << 16 | (g.rgbc & 0xFF000000u); }
void PushZ(int64_t z) { uint32_t v; if (z < 0) v = 0, Flag(18); else if (z > 0xFFFF) v = 0xFFFF, Flag(18); else v = static_cast<uint32_t>(z); g.sz[0] = g.sz[1], g.sz[1] = g.sz[2], g.sz[2] = g.sz[3], g.sz[3] = v; }
int16_t Screen(int64_t v, int b) { if (v < -0x400) { Flag(b); return -0x400; } if (v > 0x3FF) { Flag(b); return 0x3FF; } return static_cast<int16_t>(v); }
uint8_t g_unr[257]; bool g_made;
void MakeUnr() { for (int i = 0; i < 257; i++) g_unr[i] = static_cast<uint8_t>(std::max(0, (0x40000 / (i + 0x100) + 1) / 2 - 0x101)); g_made = true; }
uint32_t Divide(uint32_t h, uint32_t z) {
    if (h >= z * 2) { Flag(17); return 0x1FFFF; }
    if (!g_made) MakeUnr();
    const int s = __builtin_clz(z) - 16; const uint64_t n = static_cast<uint64_t>(h) << s; uint32_t d = z << s;
    const uint32_t u = g_unr[(d - 0x7FC0) >> 7] + 0x101u; d = (0x2000080 - d * u) >> 8; d = (0x0000080 + d * u) >> 8;
    return static_cast<uint32_t>(std::min<uint64_t>(0x1FFFF, (n * d + 0x8000) >> 16));
}
// a matrix by a vector and something added
void Turn(const int16_t (&m)[3][3], int32_t x, int32_t y, int32_t z, const int32_t *t, int sf, bool lm) {
    for (int i = 0; i < 3; i++) { int64_t a = t ? static_cast<int64_t>(t[i]) << 12 : 0; a = Wide(i + 1, a + static_cast<int64_t>(m[i][0]) * x), a = Wide(i + 1, a + static_cast<int64_t>(m[i][1]) * y), a = Wide(i + 1, a + static_cast<int64_t>(m[i][2]) * z); MacIr(i + 1, a, sf, lm); }
}
void Perspective(const int16_t *v, int sf, bool lm, bool last) {
    int64_t z = 0;
    for (int i = 0; i < 3; i++) {
        int64_t a = static_cast<int64_t>(g.tr[0][i]) << 12; for (int k = 0; k < 3; k++) a = Wide(i + 1, a + static_cast<int64_t>(g.m[0][i][k]) * v[k]);
        Mac(i + 1, a, sf); if (i < 2) Ir(i + 1, g.mac[i + 1], lm); else { z = a >> 12; const int32_t lo = lm ? 0 : -0x8000; if (z < -0x8000 || z > 0x7FFF) Flag(22); g.ir[3] = std::clamp(g.mac[3], lo, 0x7FFF); }
    }
    PushZ(z);
    const int64_t n = Divide(g.h, g.sz[3]);
    auto over = [](int64_t v) { if (v > 0x7FFFFFFFll) Flag(16); else if (v < -0x80000000ll) Flag(15); return v; };
    const int64_t x = over(n * g.ir[1] + g.ofx), y = over(n * g.ir[2] + g.ofy);
    g.sx[0] = g.sx[1], g.sx[1] = g.sx[2], g.sy[0] = g.sy[1], g.sy[1] = g.sy[2]; g.sx[2] = Screen(x >> 16, 14), g.sy[2] = Screen(y >> 16, 13);
    if (last) { const int64_t p = over(n * g.dqa + g.dqb); g.mac[0] = static_cast<int32_t>(p); int64_t q = p >> 12; if (q < 0) q = 0, Flag(12); else if (q > 0x1000) q = 0x1000, Flag(12); g.ir[0] = static_cast<int32_t>(q); }
}
void Mac0(int64_t v) { if (v > 0x7FFFFFFFll) Flag(16); else if (v < -0x80000000ll) Flag(15); g.mac[0] = static_cast<int32_t>(v); }
void Otz(int64_t v) { Mac0(v); int64_t z = v >> 12; if (z < 0) z = 0, Flag(18); else if (z > 0xFFFF) z = 0xFFFF, Flag(18); g.otz = static_cast<uint32_t>(z); }
void Fade(int sf, bool lm, const int64_t (&in)[3]) { // towards the far colour by IR0
    for (int i = 0; i < 3; i++) { const int64_t a = Wide(i + 1, (static_cast<int64_t>(g.tr[2][i]) << 12) - in[i]); MacIr(i + 1, a, sf, false); }
    for (int i = 0; i < 3; i++) MacIr(i + 1, Wide(i + 1, static_cast<int64_t>(g.ir[i + 1]) * g.ir[0] + in[i]), sf, lm);
}
int32_t C(int i) { return static_cast<int32_t>(g.rgbc >> 8 * i & 255); }
void Light(const int16_t *v, int sf, bool lm) { Turn(g.m[1], v[0], v[1], v[2], nullptr, sf, lm); Turn(g.m[2], g.ir[1], g.ir[2], g.ir[3], g.tr[1], sf, lm); }
void Tinted(int sf, bool lm) { const int32_t k[3] = {g.ir[1], g.ir[2], g.ir[3]}; for (int i = 0; i < 3; i++) MacIr(i + 1, static_cast<int64_t>(C(i) * k[i]) << 4, sf, lm); }
void TintedFade(int sf, bool lm) { const int64_t in[3] = {static_cast<int64_t>(C(0) * g.ir[1]) << 4, static_cast<int64_t>(C(1) * g.ir[2]) << 4, static_cast<int64_t>(C(2) * g.ir[3]) << 4}; Fade(sf, lm, in); }
} // namespace
uint32_t GteRead(Cpu &, int n) {
    switch (n) {
    case 0: case 2: case 4: return Pair(g.v[n / 2][0], g.v[n / 2][1]); case 1: case 3: case 5: return static_cast<uint32_t>(static_cast<int32_t>(g.v[n / 2][2]));
    case 6: return g.rgbc; case 7: return g.otz; case 8: case 9: case 10: case 11: return static_cast<uint32_t>(g.ir[n - 8]);
    case 12: case 13: case 14: return Pair(g.sx[n - 12], g.sy[n - 12]); case 15: return Pair(g.sx[2], g.sy[2]); case 16: case 17: case 18: case 19: return g.sz[n - 16];
    case 20: case 21: case 22: return g.rgb[n - 20]; case 23: return g.res1; case 24: case 25: case 26: case 27: return static_cast<uint32_t>(g.mac[n - 24]);
    case 28: case 29: { auto k = [](int32_t v) { return static_cast<uint32_t>(std::clamp(v >> 7, 0, 31)); }; return k(g.ir[1]) | k(g.ir[2]) << 5 | k(g.ir[3]) << 10; }
    case 30: return g.lzcs; case 31: return g.lzcr;
    case 63: return g.flag; case 56: return static_cast<uint32_t>(g.ofx); case 57: return static_cast<uint32_t>(g.ofy); case 58: return static_cast<uint32_t>(static_cast<int32_t>(S(g.h)));
    case 59: return static_cast<uint32_t>(static_cast<int32_t>(g.dqa)); case 60: return static_cast<uint32_t>(g.dqb); case 61: return static_cast<uint32_t>(static_cast<int32_t>(g.zsf3)); case 62: return static_cast<uint32_t>(static_cast<int32_t>(g.zsf4));
    default: { const int k = (n - 32) / 8, i = (n - 32) % 8; if (i >= 5) return static_cast<uint32_t>(g.tr[k][i - 5]); const int16_t *m = &g.m[k][0][0]; return i == 4 ? static_cast<uint32_t>(static_cast<int32_t>(m[8])) : Pair(m[i * 2], m[i * 2 + 1]); }
    }
}
void GteWrite(Cpu &, int n, uint32_t v) {
    switch (n) {
    case 0: case 2: case 4: g.v[n / 2][0] = S(v), g.v[n / 2][1] = S(v >> 16); break; case 1: case 3: case 5: g.v[n / 2][2] = S(v); break;
    case 6: g.rgbc = v; break; case 7: g.otz = v & 0xFFFF; break; case 8: case 9: case 10: case 11: g.ir[n - 8] = S(v); break;
    case 12: case 13: case 14: g.sx[n - 12] = S(v), g.sy[n - 12] = S(v >> 16); break; case 15: g.sx[0] = g.sx[1], g.sx[1] = g.sx[2], g.sy[0] = g.sy[1], g.sy[1] = g.sy[2], g.sx[2] = S(v), g.sy[2] = S(v >> 16); break;
    case 16: case 17: case 18: case 19: g.sz[n - 16] = v & 0xFFFF; break; case 20: case 21: case 22: g.rgb[n - 20] = v; break; case 23: g.res1 = v; break; case 24: case 25: case 26: case 27: g.mac[n - 24] = static_cast<int32_t>(v); break;
    case 28: g.ir[1] = static_cast<int32_t>(v & 31) << 7, g.ir[2] = static_cast<int32_t>(v >> 5 & 31) << 7, g.ir[3] = static_cast<int32_t>(v >> 10 & 31) << 7; break; case 29: case 31: break;
    case 30: g.lzcs = v; { const uint32_t k = v & 0x80000000u ? ~v : v; g.lzcr = k ? static_cast<uint32_t>(__builtin_clz(k)) : 32; } break;
    case 63: g.flag = v & 0x7FFFF000u; if (g.flag & 0x7F87E000u) g.flag |= 0x80000000u; break; case 56: g.ofx = static_cast<int32_t>(v); break; case 57: g.ofy = static_cast<int32_t>(v); break; case 58: g.h = v & 0xFFFF; break;
    case 59: g.dqa = S(v); break; case 60: g.dqb = static_cast<int32_t>(v); break; case 61: g.zsf3 = S(v); break; case 62: g.zsf4 = S(v); break;
    default: { const int k = (n - 32) / 8, i = (n - 32) % 8; if (i >= 5) { g.tr[k][i - 5] = static_cast<int32_t>(v); break; } int16_t *m = &g.m[k][0][0]; if (i == 4) m[8] = S(v); else m[i * 2] = S(v), m[i * 2 + 1] = S(v >> 16); }
    }
}
void Gte(Cpu &, uint32_t op) {
    const int sf = op & 0x80000 ? 12 : 0; const bool lm = op & 0x400; g.flag = 0;
    switch (op & 63) {
    case 0x01: Perspective(g.v[0], sf, lm, true); break;
    case 0x30: for (int i = 0; i < 3; i++) Perspective(g.v[i], sf, lm, i == 2); break;
    case 0x06: Mac0(static_cast<int64_t>(g.sx[0]) * (g.sy[1] - g.sy[2]) + static_cast<int64_t>(g.sx[1]) * (g.sy[2] - g.sy[0]) + static_cast<int64_t>(g.sx[2]) * (g.sy[0] - g.sy[1])); break;
    case 0x2D: Otz(static_cast<int64_t>(g.zsf3) * (static_cast<int64_t>(g.sz[1]) + g.sz[2] + g.sz[3])); break;
    case 0x2E: Otz(static_cast<int64_t>(g.zsf4) * (static_cast<int64_t>(g.sz[0]) + g.sz[1] + g.sz[2] + g.sz[3])); break;
    case 0x0C: { const int32_t a = g.m[0][0][0], b = g.m[0][1][1], c = g.m[0][2][2], x = g.ir[1], y = g.ir[2], z = g.ir[3]; MacIr(1, static_cast<int64_t>(z) * b - static_cast<int64_t>(y) * c, sf, lm), MacIr(2, static_cast<int64_t>(x) * c - static_cast<int64_t>(z) * a, sf, lm), MacIr(3, static_cast<int64_t>(y) * a - static_cast<int64_t>(x) * b, sf, lm); break; }
    case 0x12: {
        const int mx = op >> 17 & 3, vx = op >> 15 & 3, cv = op >> 13 & 3; int32_t x, y, z; if (vx < 3) x = g.v[vx][0], y = g.v[vx][1], z = g.v[vx][2]; else x = g.ir[1], y = g.ir[2], z = g.ir[3];
        int16_t odd[3][3]; if (mx == 3) { const int16_t r = static_cast<int16_t>(C(0) << 4); odd[0][0] = static_cast<int16_t>(-r), odd[0][1] = r, odd[0][2] = S(static_cast<uint32_t>(g.ir[0])); for (int k = 0; k < 3; k++) odd[1][k] = g.m[0][0][2], odd[2][k] = g.m[0][1][1]; }
        const int16_t (&m)[3][3] = mx == 3 ? odd : g.m[mx];
        if (cv == 2) { for (int i = 0; i < 3; i++) { int64_t a = Wide(i + 1, (static_cast<int64_t>(g.tr[2][i]) << 12) + static_cast<int64_t>(m[i][0]) * x); Mac(i + 1, a, sf), Ir(i + 1, g.mac[i + 1], false); a = Wide(i + 1, static_cast<int64_t>(m[i][1]) * y), a = Wide(i + 1, a + static_cast<int64_t>(m[i][2]) * z); MacIr(i + 1, a, sf, lm); } }
        else Turn(m, x, y, z, cv < 2 ? g.tr[cv] : nullptr, sf, lm);
        break; }
    case 0x28: for (int i = 1; i < 4; i++) MacIr(i, static_cast<int64_t>(g.ir[i]) * g.ir[i], sf, lm); break;
    case 0x3D: for (int i = 1; i < 4; i++) MacIr(i, static_cast<int64_t>(g.ir[0]) * g.ir[i], sf, lm); PushColour(); break;
    case 0x3E: for (int i = 1; i < 4; i++) MacIr(i, Wide(i, (static_cast<int64_t>(g.mac[i]) << sf) + static_cast<int64_t>(g.ir[0]) * g.ir[i]), sf, lm); PushColour(); break;
    case 0x10: { const int64_t in[3] = {static_cast<int64_t>(C(0)) << 16, static_cast<int64_t>(C(1)) << 16, static_cast<int64_t>(C(2)) << 16}; Fade(sf, lm, in); PushColour(); break; }
    case 0x2A: for (int k = 0; k < 3; k++) { const uint32_t c = g.rgb[0]; const int64_t in[3] = {static_cast<int64_t>(c & 255) << 16, static_cast<int64_t>(c >> 8 & 255) << 16, static_cast<int64_t>(c >> 16 & 255) << 16}; Fade(sf, lm, in); PushColour(); } break;
    case 0x11: { const int64_t in[3] = {static_cast<int64_t>(g.ir[1]) << 12, static_cast<int64_t>(g.ir[2]) << 12, static_cast<int64_t>(g.ir[3]) << 12}; Fade(sf, lm, in); PushColour(); break; }
    case 0x29: TintedFade(sf, lm); PushColour(); break;
    case 0x1E: Light(g.v[0], sf, lm); PushColour(); break; case 0x20: for (auto &v : g.v) Light(v, sf, lm), PushColour(); break;
    case 0x1B: Light(g.v[0], sf, lm); Tinted(sf, lm); PushColour(); break; case 0x3F: for (auto &v : g.v) Light(v, sf, lm), Tinted(sf, lm), PushColour(); break;
    case 0x13: Light(g.v[0], sf, lm); TintedFade(sf, lm); PushColour(); break; case 0x16: for (auto &v : g.v) Light(v, sf, lm), TintedFade(sf, lm), PushColour(); break;
    case 0x1C: Turn(g.m[2], g.ir[1], g.ir[2], g.ir[3], g.tr[1], sf, lm); Tinted(sf, lm); PushColour(); break;
    case 0x14: Turn(g.m[2], g.ir[1], g.ir[2], g.ir[3], g.tr[1], sf, lm); TintedFade(sf, lm); PushColour(); break;
    default: break;
    }
    if (g.flag & 0x7F87E000u) g.flag |= 0x80000000u;
}
