// SPDX-License-Identifier: GPL-3.0-or-later
// The first texture of a BNTX file as ARGB pixels (Ocarina of Time's area maps, oot_map.c): block-linear storage through the replay's own offsets, BC1 to BC5, BC7 and ASTC through the
// decoders in dm/third_party. The largest mip only.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>
#include "bc_decoder.h"
#include "video_core/textures/astc.h"
extern "C" {
uint64_t nvn_bl_offset(uint32_t x, uint32_t y, uint32_t z, uint32_t row_bytes, uint32_t rows, unsigned th, unsigned td);
uint32_t *oot_bntx_argb(const uint8_t *file, size_t n, int *w, int *h, char *why, size_t why_n);
}

namespace {
struct Kind { int bytes, bw, bh; };
Kind kind_of(uint32_t type) {
    switch (type) {
    case 0x02: return {1, 1, 1};
    case 0x09: return {2, 1, 1};
    case 0x0b: return {4, 1, 1};
    case 0x1a: case 0x1d: return {8, 4, 4};
    case 0x1b: case 0x1c: case 0x1e: case 0x20: return {16, 4, 4};
    default: break;
    }
    static const uint8_t astc[14][2] = {{4, 4}, {5, 4}, {5, 5}, {6, 5}, {6, 6}, {8, 5}, {8, 6}, {8, 8}, {10, 5}, {10, 6}, {10, 8}, {10, 10}, {12, 10}, {12, 12}};
    if (type >= 0x2d && type < 0x2d + 14) return {16, astc[type - 0x2d][0], astc[type - 0x2d][1]};
    return {0, 0, 0};
}
template <class T> T rd(const uint8_t *f, size_t n, uint64_t at) { T v{}; if (at + sizeof v <= n) memcpy(&v, f + at, sizeof v); return v; }
}

uint32_t *oot_bntx_argb(const uint8_t *f, size_t n, int *pw, int *ph, char *why, size_t why_n) try {
    if (n < 0x40 || memcmp(f, "BNTX", 4)) { snprintf(why, why_n, "not a BNTX file"); return nullptr; }
    const uint64_t info = rd<uint64_t>(f, n, rd<uint64_t>(f, n, 0x28));
    if (info + 0x78 > n || memcmp(f + info, "BRTI", 4)) { snprintf(why, why_n, "no texture in it"); return nullptr; }
    const uint32_t fmt = rd<uint32_t>(f, n, info + 0x1c), w = rd<uint32_t>(f, n, info + 0x24), h = rd<uint32_t>(f, n, info + 0x28), th = rd<uint32_t>(f, n, info + 0x34) & 7;
    const uint64_t at = rd<uint64_t>(f, n, rd<uint64_t>(f, n, info + 0x70));
    const Kind k = kind_of(fmt >> 8);
    if (!k.bytes || !w || !h || w > 4096 || h > 4096) { snprintf(why, why_n, "format %#x, %u x %u: not read", fmt, w, h); return nullptr; }
    const uint32_t cols = (w + k.bw - 1) / k.bw, rows = (h + k.bh - 1) / k.bh, row = cols * k.bytes;
    std::vector<uint8_t> lin(size_t{row} * rows);
    const int piece = k.bytes < 16 ? k.bytes : 16;
    for (uint32_t y = 0; y < rows; y++) for (uint32_t x = 0; x < row; x += piece) {
        const uint64_t o = at + nvn_bl_offset(x, y, 0, row, rows, th, 0);
        if (o + piece <= n) memcpy(&lin[size_t{y} * row + x], f + o, piece);
    }
    auto *out = static_cast<uint32_t *>(malloc(size_t{w} * h * 4)); if (!out) { snprintf(why, why_n, "no memory"); return nullptr; }
    std::vector<uint8_t> rgba(size_t{w} * h * 4);
    const uint32_t type = fmt >> 8;
    if (type >= 0x2d) Tegra::Texture::ASTC::Decompress(lin, w, h, 1, k.bw, k.bh, rgba);
    else for (uint32_t y = 0; y < h; y += k.bh) for (uint32_t x = 0; x < w; x += k.bw) {
        const uint8_t *s = &lin[size_t{y / k.bh} * row + size_t{x / k.bw} * k.bytes];
        uint8_t b[4 * 4 * 4]; memset(b, 0, sizeof b);
        switch (type) {   // each writes a whole block of its own, cut to the picture below
        case 0x02: case 0x09: b[0] = s[0]; b[1] = type == 0x09 ? s[1] : 0; b[3] = 255; break;
        case 0x0b: memcpy(b, s, 4); break;
        case 0x1a: bcn::DecodeBc1(s, b, 0, 0, 4, 4); break;
        case 0x1b: bcn::DecodeBc2(s, b, 0, 0, 4, 4); break;
        case 0x1c: bcn::DecodeBc3(s, b, 0, 0, 4, 4); break;
        case 0x1d: { uint8_t r[16]; bcn::DecodeBc4(s, r, 0, 0, 4, 4, (fmt & 0xff) == 2); for (int i = 0; i < 16; i++) { b[4 * i] = r[i]; b[4 * i + 3] = 255; } break; }
        case 0x20: bcn::DecodeBc7(s, b, 0, 0, 4, 4); break;
        default: free(out); snprintf(why, why_n, "format %#x: not a colour picture", fmt); return nullptr;
        }
        for (int j = 0; j < k.bh && y + j < h; j++) for (int i = 0; i < k.bw && x + i < w; i++) memcpy(&rgba[(size_t{y + j} * w + x + i) * 4], b + (j * k.bw + i) * 4, 4);
    }
    uint8_t ch[4]; memcpy(ch, f + info + 0x58, 4);   // 0 zero, 1 one, 2 to 5 R to A
    for (size_t i = 0; i < size_t{w} * h; i++) {
        uint8_t c[4]; for (int j = 0; j < 4; j++) c[j] = ch[j] == 0 ? 0 : ch[j] == 1 ? 255 : ch[j] < 6 ? rgba[i * 4 + ch[j] - 2] : 0;
        out[i] = uint32_t{c[3]} << 24 | uint32_t{c[0]} << 16 | uint32_t{c[1]} << 8 | c[2];
    }
    *pw = int(w); *ph = int(h); snprintf(why, why_n, "format %#x, block height %u", fmt, 1u << th); return out;
} catch (...) { snprintf(why, why_n, "no memory"); return nullptr; }
