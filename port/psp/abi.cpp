#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "fix.h"
#include "lg_types.h"
#include "shockolate_version.h"

// Compile-time ABI invariants required by Shockolate on PSP (MIPS32r2 / Allegrex)
static_assert(CHAR_BIT == 8, "CHAR_BIT must be 8");
static_assert(CHAR_MIN == -128 && CHAR_MAX == 127, "signed char (-fsigned-char) required");
static_assert(static_cast<char>(-1) < 0, "char must be signed");

static_assert(sizeof(int8_t) == 1 && sizeof(uint8_t) == 1, "8-bit integer width mismatch");
static_assert(sizeof(int16_t) == 2 && sizeof(uint16_t) == 2, "16-bit integer width mismatch");
static_assert(sizeof(int32_t) == 4 && sizeof(uint32_t) == 4, "32-bit integer width mismatch");
static_assert(sizeof(int64_t) == 8 && sizeof(uint64_t) == 8, "64-bit integer width mismatch");

static_assert(sizeof(byte) == 1 && sizeof(ubyte) == 1, "lg_types byte/ubyte width mismatch");
static_assert(sizeof(ushort) == 2 && sizeof(uint) == 4, "lg_types ushort/uint width mismatch");
static_assert(sizeof(fix) == 4 && sizeof(fixang) == 2, "fix/fixang width mismatch");

static_assert(alignof(int16_t) == 2, "int16_t alignment mismatch");
static_assert(alignof(int32_t) == 4, "int32_t alignment mismatch");
static_assert(alignof(int64_t) == 8, "int64_t alignment mismatch");

#ifdef __PSP__
static_assert(sizeof(void *) == 4 && sizeof(uintptr_t) == 4, "PSP must be ILP32");
#endif

#ifdef SHOCKOLATE_ABI_TEST_WRONG_WIDTH
// Intentional compile-time failure probe for M03 verification.
static_assert(sizeof(fix) == 8, "Intentional wrong-width ABI failure test");
#endif

namespace {

uint16_t read_u16_le(const uint8_t *p) {
    return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8));
}

uint32_t read_u32_le(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

int32_t read_i32_le(const uint8_t *p) {
    uint32_t u = read_u32_le(p);
    int32_t s = 0;
    std::memcpy(&s, &u, sizeof(s));
    return s;
}

bool check_little_endian() {
    const uint32_t v = 0x11223344u;
    uint8_t bytes[4] = {};
    std::memcpy(bytes, &v, sizeof(bytes));
    return bytes[0] == 0x44 && bytes[1] == 0x33 && bytes[2] == 0x22 && bytes[3] == 0x11;
}

} // namespace

extern "C" int shockolate_psp_abi_probe(char *out_buf, size_t out_cap) {
    if (out_buf == nullptr || out_cap == 0) {
        return -1;
    }

    if (!check_little_endian()) {
        std::snprintf(out_buf, out_cap, "ABI_ERROR: non-little-endian host\n");
        return -2;
    }

    // Packed odd-offset unaligned load test (must never cause AdEL on MIPS).
    alignas(8) const uint8_t packed_buf[12] = {
        0xAA,                               // pad to force odd offset +1
        0x34, 0x12,                         // u16 = 0x1234
        0x78, 0x56, 0x34, 0x12,             // u32 = 0x12345678
        0xFF, 0xFF, 0xFE, 0xFF,             // i32 = -0x00010001 (-65537)
        0x55                                // trailing guard
    };
    const uint16_t u16_odd = read_u16_le(packed_buf + 1);
    const uint32_t u32_odd = read_u32_le(packed_buf + 3);
    const int32_t i32_odd = read_i32_le(packed_buf + 7);
    if (u16_odd != 0x1234u || u32_odd != 0x12345678u || i32_odd != -65537) {
        std::snprintf(out_buf, out_cap, "ABI_ERROR: packed unaligned read mismatch\n");
        return -3;
    }

    // Deterministic fixed-point arithmetic vectors shared between host and PSP.
    const fix a = fix_make(3, 0x8000);  // 3.5
    const fix b = fix_make(-2, 0x4000); // -1.75 (0xFFFE4000)
    const fix v_mul = fix_mul(a, b);
    const fix v_div = fix_div(fix_make(7, 0), fix_make(2, 0));
    const fix v_md = fix_mul_div(fix_make(5, 0), fix_make(3, 0), fix_make(4, 0));
    const fix v_sqrt = fix_sqrt(fix_make(9, 0));
    const fix v_sin = fix_sin(0x4000); // PI/2 -> ~1.0 (0x00010000)
    const fix v_cos = fix_cos(0x0000); // 0 -> 1.0 (0x00010000)

    const int written = std::snprintf(
        out_buf, out_cap,
        "ABI_VERSION: %s\n"
        "ABI_SIZES: c=%u s=%u i=%u fix=%u fixang=%u\n"
        "ABI_PACKED: u16=0x%04x u32=0x%08x i32=%d\n"
        "ABI_FIX: mul=0x%08x div=0x%08x md=0x%08x sqrt=0x%08x sin=0x%08x cos=0x%08x\n",
        SHOCKOLATE_VERSION, static_cast<unsigned>(sizeof(char)), static_cast<unsigned>(sizeof(short)),
        static_cast<unsigned>(sizeof(int)), static_cast<unsigned>(sizeof(fix)),
        static_cast<unsigned>(sizeof(fixang)), static_cast<unsigned>(u16_odd),
        static_cast<unsigned>(u32_odd), static_cast<int>(i32_odd), static_cast<unsigned>(v_mul),
        static_cast<unsigned>(v_div), static_cast<unsigned>(v_md), static_cast<unsigned>(v_sqrt),
        static_cast<unsigned>(v_sin), static_cast<unsigned>(v_cos));
    if (written < 0 || static_cast<size_t>(written) >= out_cap) {
        return -4;
    }

    return 0;
}

#ifdef SHOCKOLATE_ABI_HOST_MAIN
int main(void) {
    char buf[512];
    const int rc = shockolate_psp_abi_probe(buf, sizeof(buf));
    if (rc != 0) {
        std::fprintf(stderr, "ABI_PROBE_FAILED: %d\n%s", rc, buf);
        return 1;
    }
    std::printf("%sABI_PROBE: PASS\n", buf);
    return 0;
}
#endif
