#include <stdint.h>
#include <string.h>
#include "lg.h"
#include "2d.h"

static inline uint16_t d4x4_u16(const void *p) {
    uint16_t v = 0;
    memcpy(&v, p, sizeof(v));
    return v;
}

static inline uint32_t d4x4_u32(const void *p) {
    uint32_t v = 0;
    memcpy(&v, p, sizeof(v));
    return v;
}

static inline uint64_t d4x4_u64(const void *p) {
    uint64_t v = 0;
    memcpy(&v, p, sizeof(v));
    return v;
}

class BitstreamInfo {
    uint8_t *ptr;
    uint32_t word;
    int count;

public:
    explicit BitstreamInfo(uint8_t *p) : ptr(p), word(0), count(0) {}
    inline void reserve(int nbits) {
        while (count < nbits) {
            word = (word << 8) | *ptr++;
            count += 8;
        }
    }
    inline void skip(int nbits) { count -= nbits; }
    inline uint32_t peek(int nbits) {
        reserve(nbits);
        uint32_t const mask = ~(0xffffffffu << nbits);
        return (word >> (count - nbits)) & mask;
    }
    inline uint32_t take(int nbits) {
        uint32_t const value = peek(nbits);
        skip(nbits);
        return value;
    }
};

static uchar *d4x4_hufftab;
static uchar *d4x4_colorset;

static uchar *Draw4x4_InternalBeta(uint32_t *xtab, int b, uchar *bits, int d, uchar *mask_stream);
static void Draw4x4_InternalAlpha(uint32_t *xtab, int b, BitstreamInfo &bitstream);

extern "C" {

void Draw4x4Reset(uchar *colorset, uchar *hufftab) {
    d4x4_hufftab = hufftab;
    d4x4_colorset = colorset;
}

void Draw4x4(uchar *p, int width, int height) {
    uint32_t xtab[640 / 4];

    int cell_column;
    int row = grd_canvas->bm.row;
    cell_column = width / 4;
    BitstreamInfo bitstream(p + 2);
    uchar *mask_stream = (p + d4x4_u16(p));

    uchar *bits = grd_canvas->bm.bits;

    int row4 = row * 4;
    uint aligned_height = (uint)height & ~3u;
    for (uint y = 0; y < aligned_height; y += 4) {
        Draw4x4_InternalAlpha(xtab, cell_column, bitstream);
        mask_stream = Draw4x4_InternalBeta(xtab, cell_column, bits, row, mask_stream);
        bits += row4;
    }
}

} // extern "C"

static void Draw4x4_InternalAlpha(uint32_t *xtab, int b, BitstreamInfo &bitstream) {
    while (b > 0) {
        auto const hindex = bitstream.peek(12);
        uint8_t *huffptr = &d4x4_hufftab[hindex * 3];
        uint32_t huffword = d4x4_u32(huffptr) & 0x00FFFFFFu;
        auto count = (huffword & 0xf00000u) >> 20;
        if (count == 0) {
            bitstream.skip(12);

            while (count == 0) {
                huffptr = d4x4_hufftab + huffword * 3;
                auto const offset = bitstream.peek(4);

                huffptr += offset * 3;
                huffword = d4x4_u32(huffptr) & 0x00FFFFFFu;
                count = (huffword & 0xf00000u) >> 20;
                if (count == 0) {
                    bitstream.skip(4);
                }
            }
        }
        bitstream.skip(count);

        b--;
        auto const type = (huffword & 0x000e0000u) >> 17;
        switch (type) {
        case 5: {
            auto hcnt = bitstream.take(5);
            if (hcnt == 0x1fu) {
                hcnt = (uint32_t)b;
            }
            b -= (int)hcnt;
            *xtab++ = hcnt | 0x000a0000u;
            break;
        }
        case 6:
        case 7:
            *xtab = xtab[-1];
            ++xtab;
            break;
        default:
            *xtab++ = huffword;
            break;
        }
    }
}

static uint8_t *Draw4x4_InternalBeta(uint32_t *xtab, int framesize, uint8_t *bits, int row,
                                     uint8_t *mask_stream) {
    uint8_t *tbits;
    int i;

    auto const end = bits + 4 * framesize;
    while (bits < end) {
        auto const xtype = (*xtab >> 17) & 0x07u;
        auto const xparam = *xtab & 0x01ffffu;

        switch (xtype) {
        case 0: {
            uint8_t ctab[2] = {uint8_t(xparam & 0xffu), uint8_t((xparam & 0xff00u) >> 8)};
            tbits = bits;
            for (i = 0; i < 4; ++i) {
                tbits[0] = ctab[0];
                tbits[1] = ctab[1];
                tbits[2] = ctab[0];
                tbits[3] = ctab[1];
                tbits += row;
            }
            break;
        }
        case 1: {
            uint8_t ctab[2] = {uint8_t(xparam & 0xffu), uint8_t((xparam & 0xff00u) >> 8)};
            uint16_t mask = d4x4_u16(mask_stream);
            mask_stream += 2;
            tbits = bits;
            if (ctab[0] != 0) {
                for (i = 0; i < 4; ++i) {
                    *tbits = ctab[mask & 1];
                    tbits[1] = ctab[(mask >> 1) & 1];
                    tbits[2] = ctab[(mask >> 2) & 1];
                    tbits[3] = ctab[(mask >> 3) & 1];
                    mask >>= 4;
                    tbits += row;
                }
            } else {
                for (i = 0; i < 4; ++i) {
                    if (mask & 1) *tbits = ctab[mask & 1];
                    if (mask & 2) tbits[1] = ctab[(mask >> 1) & 1];
                    if (mask & 4) tbits[2] = ctab[(mask >> 2) & 1];
                    if (mask & 8) tbits[3] = ctab[(mask >> 3) & 1];
                    mask >>= 4;
                    tbits += row;
                }
            }
            break;
        }
        case 2: {
            uint32_t mask = d4x4_u32(mask_stream);
            mask_stream += 4;
            tbits = bits;
            auto const ctab = d4x4_colorset + xparam;
            if (ctab[0] != 0) {
                for (i = 0; i < 4; ++i) {
                    tbits[0] = ctab[mask & 3];
                    tbits[1] = ctab[(mask >> 2) & 3];
                    tbits[2] = ctab[(mask >> 4) & 3];
                    tbits[3] = ctab[(mask >> 6) & 3];
                    mask >>= 8;
                    tbits += row;
                }
            } else {
                for (i = 0; i < 4; ++i) {
                    if (mask & 0x03) tbits[0] = ctab[mask & 0x03];
                    if (mask & 0x0c) tbits[1] = ctab[(mask & 0x0c) >> 2];
                    if (mask & 0x30) tbits[2] = ctab[(mask & 0x30) >> 4];
                    if (mask & 0xc0) tbits[3] = ctab[(mask & 0xc0) >> 6];
                    mask >>= 8;
                    tbits += row;
                }
            }
            break;
        }
        case 3: {
            uint64_t mask = d4x4_u64(mask_stream);
            mask_stream += 6;
            tbits = bits;
            auto const ctab = d4x4_colorset + xparam;
            if (ctab[0] != 0) {
                for (i = 0; i < 4; ++i) {
                    tbits[0] = ctab[mask & 7];
                    tbits[1] = ctab[(mask >> 3) & 7];
                    tbits[2] = ctab[(mask >> 6) & 7];
                    tbits[3] = ctab[(mask >> 9) & 7];
                    mask >>= 12;
                    tbits += row;
                }
            } else {
                for (i = 0; i < 4; ++i) {
                    if (mask & 0x007) tbits[0] = ctab[mask & 0x007];
                    if (mask & 0x038) tbits[1] = ctab[(mask & 0x038) >> 3];
                    if (mask & 0x1c0) tbits[2] = ctab[(mask & 0x1c0) >> 6];
                    if (mask & 0xe00) tbits[3] = ctab[(mask & 0xe00) >> 9];
                    mask >>= 12;
                    tbits += row;
                }
            }
            break;
        }
        case 4: {
            uint64_t mask = d4x4_u64(mask_stream);
            mask_stream += 8;
            tbits = bits;
            auto const ctab = d4x4_colorset + xparam;
            if (ctab[0] != 0) {
                for (i = 0; i < 4; ++i) {
                    tbits[0] = ctab[mask & 0xf];
                    tbits[1] = ctab[(mask >> 4) & 0xf];
                    tbits[2] = ctab[(mask >> 8) & 0xf];
                    tbits[3] = ctab[(mask >> 12) & 0xf];
                    mask >>= 16;
                    tbits += row;
                }
            } else {
                for (i = 0; i < 4; ++i) {
                    if (mask & 0x000f) tbits[0] = ctab[mask & 0x000f];
                    if (mask & 0x00f0) tbits[1] = ctab[(mask & 0x00f0) >> 4];
                    if (mask & 0x0f00) tbits[2] = ctab[(mask & 0x0f00) >> 8];
                    if (mask & 0xf000) tbits[3] = ctab[(mask & 0xf000) >> 12];
                    mask >>= 16;
                    tbits += row;
                }
            }
            break;
        }
        case 5:
            bits += xparam * 4;
            break;
        }
        ++xtab;
        bits += 4;
    }
    return mask_stream;
}
