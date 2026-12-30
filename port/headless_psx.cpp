// SPDX-License-Identifier: GPL-3.0-only
// The game with no window: OUT disc.bin --frames N [--press frame:buttons:frames ...] [--shots every dir] [--wav f] [--states] [--vram f] [--card f]
#include "../machine/psx.h"
#include "soft_scene.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifdef FAKEGX
#include "gccore.h"
#include "../wii/gx_psx.h"
#endif
extern void (*g_instead)(Cpu &); void Interpret(Cpu &), InterpretSetup(const char *);
struct File : Disc { FILE *f; bool Read(uint32_t l, uint8_t *t) override { fseek(f, long(l) * 2352, SEEK_SET); return fread(t, 1, 2352, f) == 2352; } };
#ifdef PIECES
alignas(4096) uint8_t g_pieceRoom[1536 * 1024];
#include <sys/mman.h>
static const NativePiece *Fetch(int n, uint32_t) { char t[200]; snprintf(t, sizeof t, "%s/%03d.bin", getenv("PIECES"), n); FILE *f = fopen(t, "rb"); if (!f) return nullptr; const size_t k = fread(g_pieceRoom, 1, sizeof g_pieceRoom, f); fclose(f); __builtin___clear_cache(reinterpret_cast<char *>(g_pieceRoom), reinterpret_cast<char *>(g_pieceRoom + k)); auto *p = reinterpret_cast<const NativePiece *>(g_pieceRoom); printf("[piece file %d: %zu bytes, magic %08X number %d count %u]\n", n, k, p->magic, p->number, p->count); return p->magic == 0x50495843 && p->number == n ? p : nullptr; }
#endif
int main(int argc, char **argv) {
#ifdef PIECES
    mprotect(g_pieceRoom, sizeof g_pieceRoom, PROT_READ | PROT_WRITE | PROT_EXEC); g_fetch = Fetch;
#endif

    static File d; d.f = fopen(argv[1], "rb"); if (!d.f) return 1; fseek(d.f, 0, SEEK_END); d.sectors = ftell(d.f) / 2352;
    static Psx m(d, PsxGame{"SLUS_000.67", "Symphony of the Night's US disc"}); m.log = [](const char *t) { printf("[%s]\n", t); }; std::string p; int frames = 600, every = 0, from = 0; const char *dir = ".", *wav = nullptr, *vf = nullptr, *cf = nullptr, *hf = nullptr; bool states = false; int seed = 0; uint32_t rnd = 0; uint16_t held = 0; struct P { int at, n; uint16_t b; }; std::vector<P> press;
    if (const char *g = getenv("SPARE")) m.spare = static_cast<uint32_t>(Psx::kLine * Psx::kLines * atof(g)); // (part of a frame)
    m.whole = false; bool scene = false; struct K { uint32_t a; int v, at, to; }; std::vector<K> poke; g_census = Count;
    for (int i = 2; i < argc; i++) { std::string a = argv[i];
        if (a == "--scene") { scene = true; continue; } if (a == "--swap") { K k; sscanf(argv[++i], "%x:%i:%i", &k.a, &k.v, &k.at); k.to = -1000000; poke.push_back(k); continue; } if (a == "--poke") { K k; sscanf(argv[++i], "%x:%i:%d:%d", &k.a, &k.v, &k.at, &k.to); poke.push_back(k); continue; } // --scene: drawn the Wii's way too, and compared; --poke address:byte:from:to (to: -N until N pieces of the program are in)
        if (a == "--frames") frames = atoi(argv[++i]); else if (a == "--shots") every = atoi(argv[++i]), dir = argv[++i]; else if (a == "--from") from = atoi(argv[++i]); else if (a == "--wav") wav = argv[++i]; else if (a == "--auto") seed = atoi(argv[++i]); else if (a == "--states") states = true; else if (a == "--vram") vf = argv[++i]; else if (a == "--card") cf = argv[++i]; else if (a == "--hashes") hf = argv[++i];
        else if (a == "--press") { P q{}; char b[20]; sscanf(argv[++i], "%d:%19[^:]:%d", &q.at, b, &q.n); static const char n[] = "s__SURDLzcqrTOXQ"; for (char *c = b; *c; c++) if (const char *w = strchr(n, *c)) q.b |= 1 << (w - n); press.push_back(q); } } // s select, S start, URDL, z L2 c R2 q L1 r R1, Triangle O X Q(square)
    if (cf) if (FILE *g = fopen(cf, "rb")) { if (fread(m.card, 1, sizeof m.card, g)) {} fclose(g); }
    if (const char *g = getenv("INTERPRET")) InterpretSetup(g), g_instead = Interpret;
    if (!m.Boot(&p)) return printf("%s\n", p.c_str()), 1;
    FILE *w = wav ? fopen(wav, "wb") : nullptr, *h = hf ? fopen(hf, "w") : nullptr;
    SoftScene *ss = scene ? new SoftScene(m) : nullptr;
#ifdef FAKEGX
    ss = nullptr; PsxScene *gx = GxPsxInit(m); g_psxShort = getenv("SHORT"); GxPsxBegin(); if (getenv("WHOLE")) GxPsxWhole(); m.painter = gx, m.both = true; int gmost = 0, gat = 0; long gbad = 0, seen = 0;
#endif
    if (ss) m.painter = ss, m.both = !getenv("ALONE"), ss->Whole(); long wrongs = 0; int most = 0, mostAt = 0;
    for (int f = 0; f < frames && !m.stopped; f++) {
        uint16_t b = 0; for (auto &q : press) if (f >= q.at && f < q.at + q.n) b |= q.b; if (seed) { // made-up play: through the menus with X, then mostly to the right, firing and jumping
            if (!f) rnd = static_cast<uint32_t>(seed) * 2654435761u;
            if (f % 16 == 0) { rnd ^= rnd << 13, rnd ^= rnd >> 17, rnd ^= rnd << 5; const uint32_t k = rnd >> 8; held = static_cast<uint16_t>((f < 3000 ? 0 : (k & 7) < 5 ? 0x20 : (k & 7) == 5 ? 0x80 : (k & 7) == 6 ? 0x10 : 0x40) | (k >> 3 & 1 ? 0x4000 : 0) | (k >> 4 & 3 ? 0x8000 : 0) | (k >> 6 & 7 ? 0 : 0x1000) | (k >> 9 & 3 ? 0 : 0x2000) | (k >> 11 & 31 ? 0 : 0x400)); if (f < 1400 && f % 64 == 0) held = 8; else if (f < 1400) held = 0; }
            if (kOverlayCount) held = f < 1000 ? (f % 64 == 0 ? 8 : 0) : f < 1100 ? 0 : f < 1200 ? (seed & 1 && f < 1150 ? 0x40 : 0) : f < 1300 ? 0x4000 : f < 6500 ? (f / 16 % 2 ? 0x4000 : f / 16 % 8 == 0 ? 8 : 0) : held;
            else if (seed & 1 && f >= 1400 && f < 1500) held = f / 16 % 2 ? 0x20 : 0; // (the other hero)
            b |= f % 16 < (f < (kOverlayCount ? 6500 : 3000) ? 4 : 13) ? held : 0;
        }
        m.pads[0] = static_cast<uint16_t>(~b);
        for (auto &k : poke) if (k.to == -1000000) { if (m.ram[k.a & 0x1FFFFF] == k.v) m.ram[k.a & 0x1FFFFF] = uint8_t(k.at); } else if (f >= k.at && (k.to < 0 ? m.pieces < uint64_t(-k.to) : f < k.to)) m.ram[k.a & 0x1FFFFF] = uint8_t(k.v);
        const uint64_t c0 = m.cpu.cycles, i0 = m.idle, h0 = m.hops; const uint32_t gt = L32(m.ram + 0x3C998); m.Frame(); if (getenv("LAG") && f >= from) { static int n, k; n += static_cast<int>(L32(m.ram + 0x3C998) - gt); if (++k == 60) printf("frame %d: %d of 60 moved, late %u helped %u, work %d%%\n", f, n, m.late, m.helped, int((m.cpu.cycles - m.idle) / 1000000 % 1000)), n = k = 0; } { static uint64_t w, wi, sum, hs; static int k; const uint64_t u = m.cpu.cycles - c0 - (m.idle - i0); sum += u; hs += m.hops - h0; if (u > w) w = u, wi = f; if (++k % 1000 == 0) printf("work to frame %d: %llu cycles a frame, most %llu in %llu, %llu hops\n", f, (unsigned long long)sum / 1000, (unsigned long long)w, (unsigned long long)wi, (unsigned long long)hs / 1000), sum = hs = w = 0; }
#ifdef FAKEGX
        gx->Finish(); { static uint64_t o; static int told; if (gx->odd != o && told++ < 60) printf("odd at %d: %s (%llu)\n", f, gx->what, (unsigned long long)(gx->odd - o)); o = gx->odd; } if (!m.disp24 && m.dispOn && m.dispX + m.dispW <= 512) { int bad = 0; for (int y = 0; y < m.dispH; y++) for (int x = 0; x < m.dispW; x++) { const uint16_t c = m.vram[(m.dispY + y) * 1024 + m.dispX + x]; const uint8_t *o = fakegx::efb[m.dispY + y][m.dispX + x]; for (int i = 0; i < 3; i++) if (abs(int(c >> 5 * i & 31) - (o[i] >> 3)) > 2) { bad++; break; } } seen++; gbad += bad > 100; if (bad > gmost) { gmost = bad, gat = f; if (getenv("WORST")) fakegx::Shot(getenv("WORST"), 640, 480); } }
        else if (f % 100 == 0 && getenv("OTHER")) { GxPsxMovie(m); char n[99]; snprintf(n, 99, "%s/%05d.ppm", getenv("OTHER"), f); fakegx::Shot(n, 640, 480); }
        GxPsxDrawn(); if (f == frames - 1) printf("the Wii's own file: %ld pictures, %ld with over 100 pixels wrong, the most %d in frame %d; %u misuses; %llu it cannot draw\n", seen, gbad, gmost, gat, fakegx::errors, (unsigned long long)gx->odd);
#endif
        if (ss) { ss->Finish(); ss->NextFrame(); if (!m.disp24 && m.dispOn && m.dispX + m.dispW <= 512) { int bad = 0; for (int y = 0; y < m.dispH; y++) for (int x = 0; x < m.dispW; x++) { const uint16_t c = m.vram[(m.dispY + y) * 1024 + m.dispX + x]; const uint8_t *o = &ss->fb[((m.dispY + y) * 1024 + m.dispX + x) * 3]; for (int i = 0; i < 3; i++) if (abs(int(c >> 5 * i & 31) - (o[i] >> 3)) > 2) { bad++; break; } } if (bad > 60) { wrongs++; if (wrongs < 40 || bad > most) printf("frame %d: %d pixels differ (%s)\n", f, bad, ss->what); } if (bad > most) { most = bad, mostAt = f; if (getenv("WORST")) { FILE *o = fopen(getenv("WORST"), "wb"); fprintf(o, "P6 %d %d 255\n", m.dispW * 2, m.dispH); for (int y = 0; y < m.dispH; y++) { for (int x = 0; x < m.dispW; x++) { const uint16_t c = m.vram[(m.dispY + y) * 1024 + m.dispX + x]; const uint8_t q[3] = {uint8_t((c & 31) << 3), uint8_t((c >> 5 & 31) << 3), uint8_t((c >> 10 & 31) << 3)}; fwrite(q, 1, 3, o); } fwrite(&ss->fb[((m.dispY + y) * 1024 + m.dispX) * 3], 3, m.dispW, o); } fclose(o); } } } }
        if (states && f >= from) printf("%s prims %llu\n", m.State().c_str(), (unsigned long long)m.prims), m.prims = 0;
        if (w) fwrite(m.out.data(), 2, m.out.size(), w);
        auto px = [&](int x, int y, uint8_t *o) { x &= 1023, y &= 511; const uint16_t c = m.vram[y * 1024 + x]; o[0] = (c & 31) << 3, o[1] = (c >> 5 & 31) << 3, o[2] = (c >> 10 & 31) << 3; if (ss && !m.disp24 && x < 512) memcpy(o, &ss->fb[(y * 1024 + x) * 3], 3); };
        if (h) { uint64_t x = 1469598103934665603ull; for (int Y = 0; Y < m.dispH; Y++) for (int X = 0; X < m.dispW; X++) x = (x ^ m.vram[((m.dispY + Y) & 511) * 1024 + ((m.dispX + X) & 1023)]) * 1099511628211ull; for (int i = 0; i < 0x200000; i += 4) x = (x ^ L32(m.ram + i)) * 1099511628211ull; for (int i = 0; i < 1024; i++) x = (x ^ m.pad[i]) * 1099511628211ull; x = (x ^ m.cpu.cycles) * 1099511628211ull; for (int16_t v : m.out) x = (x ^ static_cast<uint16_t>(v)) * 1099511628211ull; fprintf(h, "%d %016llx\n", f, (unsigned long long)x); }
        if (every && f >= from && f % every == 0) { char n[256]; snprintf(n, sizeof n, "%s/f%05d.ppm", dir, f); FILE *o = fopen(n, "wb"); fprintf(o, "P6 %d %d 255\n", m.dispW, m.dispH); for (int y = 0; y < m.dispH; y++) for (int x = 0; x < m.dispW; x++) { uint8_t c[3] = {}; if (m.dispOn) { if (m.disp24) { const uint8_t *r = reinterpret_cast<uint8_t *>(m.vram + ((m.dispY + y) & 511) * 1024 + m.dispX) + x * 3; memcpy(c, r, 3); } else px(m.dispX + x, m.dispY + y, c); } fwrite(c, 1, 3, o); } fclose(o); }
    }
    if (vf) { FILE *o = fopen(vf, "wb"); fprintf(o, "P6 1024 512 255\n"); for (int i = 0; i < 1024 * 512; i++) { const uint16_t c = m.vram[i]; const uint8_t q[3] = {uint8_t((c & 31) << 3), uint8_t((c >> 5 & 31) << 3), uint8_t((c >> 10 & 31) << 3)}; fwrite(q, 1, 3, o); } fclose(o); }
    if (cf && m.cardChanged) { FILE *g = fopen(cf, "wb"); fwrite(m.card, 1, sizeof m.card, g); fclose(g); }
    printf("%s%s\n%s\n%llu waits skipped, %llu hops\n", m.stopped ? "stopped: " : "ran", m.why.c_str(), m.State().c_str(), (unsigned long long)m.skipped, (unsigned long long)m.hops);
    if (const char *rf = getenv("RAMDUMP")) { FILE *g = fopen(rf, "wb"); fwrite(m.ram, 1, 0x200000, g); fclose(g); }
    for (auto &[k, v] : Census()) printf("%8ld %s\n", v, k.c_str());
    if (ss) printf("the Wii's way: %ld frames with over 60 pixels wrong, the most %d in frame %d; %llu things it cannot draw (%s)\n", wrongs, most, mostAt, (unsigned long long)ss->odd, ss->what);
}
