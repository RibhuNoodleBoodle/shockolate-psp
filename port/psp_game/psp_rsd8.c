#include <string.h>
#include "grs.h"

// Alignment-safe MIPS implementation of Shockolate's gr_rsd8_unpack.
uchar *gr_rsd8_unpack(uchar *src, uchar *dest) {
    for (;;) {
        uchar code = *src++;
        if (code == 0) {
            uchar count = *src++;
            uchar val = *src++;
            if (count > 0) {
                memset(dest, val, count);
                dest += count;
            }
        } else if (code < 0x80) {
            memcpy(dest, src, code);
            dest += code;
            src += code;
        } else if (code > 0x80) {
            uchar count = (uchar)(code & 0x7Fu);
            if (count > 0) {
                memset(dest, 0, count);
                dest += count;
            }
        } else {
            ushort longcode = (ushort)src[0] | ((ushort)src[1] << 8);
            src += 2;
            if (longcode == 0) {
                break;
            } else if (longcode < 0x8000u) {
                memset(dest, 0, longcode);
                dest += longcode;
            } else if (longcode < 0xC000u) {
                ushort count = (ushort)(longcode & 0x7FFFu);
                memcpy(dest, src, count);
                dest += count;
                src += count;
            } else {
                ushort count = (ushort)(longcode & 0x3FFFu);
                uchar val = *src++;
                memset(dest, val, count);
                dest += count;
            }
        }
    }
    return dest;
}
