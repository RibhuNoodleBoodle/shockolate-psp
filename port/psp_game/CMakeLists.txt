cmake_minimum_required(VERSION 3.28)

if(NOT DEFINED ENV{PSPDEV} OR "$ENV{PSPDEV}" STREQUAL "")
    message(FATAL_ERROR "PSPDEV environment variable is not set; refusing host fallback.")
endif()
if(NOT CMAKE_TOOLCHAIN_FILE OR NOT EXISTS "${CMAKE_TOOLCHAIN_FILE}")
    message(FATAL_ERROR "CMAKE_TOOLCHAIN_FILE is missing (use psp-cmake).")
endif()

project(shockolate_psp_game VERSION 0.7.8 LANGUAGES C CXX)
add_compile_definitions(PSP_FULL_GAME=1)

if(NOT PLATFORM_PSP OR NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "mips")
    message(FATAL_ERROR "Target is not PSP MIPS toolchain.")
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

get_filename_component(SHOCKOLATE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
get_filename_component(_psp_dir "${CMAKE_CURRENT_LIST_DIR}/../psp" ABSOLUTE)

# Reuse Shockolate PSP split libraries (LG, FIX, GR, 2D, 3D, FR, SIM, FIXPP, EDMS, ACTORS_C, PLAY, ADLMIDI).
# Point PSP_SDL2_INCLUDE_DIRS strictly to our pure PSP shims (zero libSDL2/libGL linkage).
set(PSP_SDL2_INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/shims")
include("${_psp_dir}/targets.cmake")
list(REMOVE_ITEM SHOCKOLATE_PSP_2D_SOURCES
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/RSD/RSDUnpack.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/RSD/rsdcvt.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8dbl.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8rsd8.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8g24.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genrsd8.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/StateStk.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/tluctab.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/mode.c"
)

file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims")
file(READ "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/RSD/rsd.h" _raw_rsd_h)
string(REPLACE
    "      ushort *rsd_usrc = (ushort *)++rsd_src;         \\"
    "      ushort _rsd_tok; rsd_src++; memcpy(&_rsd_tok, rsd_src, 2); ushort *rsd_usrc = &_rsd_tok; \\"
    _patched_rsd_h "${_raw_rsd_h}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/rsd_psp.h" "#include <string.h>\n${_patched_rsd_h}")

foreach(_rsd_name IN ITEMS "Flat8/fl8rsd8.c" "Gen/genrsd8.c" "RSD/rsdcvt.c")
    get_filename_component(_rsd_base "${_rsd_name}" NAME_WE)
    file(READ "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/${_rsd_name}" _raw_rsd_c)
    string(REPLACE "#include \"rsd.h\"" "#include \"rsd_psp.h\"" _patched_rsd_c "${_raw_rsd_c}")
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/${_rsd_base}_psp.c" "#include <string.h>\n${_patched_rsd_c}")
endforeach()

file(READ "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8g24.c" _raw_fl8g24_c)
string(REPLACE
    "    r = (long *)(grd_pal + 3 * i);\n    return *r & 0x00ffffff;"
    "    long _rv; memcpy(&_rv, grd_pal + 3 * i, sizeof(_rv)); (void)r;\n    return _rv & 0x00ffffff;"
    _patched_fl8g24_c "${_raw_fl8g24_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/fl8g24_psp.c" "#include <string.h>\n${_patched_fl8g24_c}")

file(READ "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/StateStk.c" _raw_statestk_c)
string(REPLACE
    "* (long *) grd_state_stack_p = bytes;"
    "memcpy(grd_state_stack_p, &bytes, sizeof(bytes));"
    _patched_statestk_c "${_raw_statestk_c}")
string(REPLACE
    "bytes = * (long *) grd_state_stack_p;"
    "memcpy(&bytes, grd_state_stack_p, sizeof(bytes));"
    _patched_statestk_c "${_patched_statestk_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/StateStk_psp.c" "#include <string.h>\n${_patched_statestk_c}")

file(READ "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/tluctab.c" _raw_tluctab_c)
string(REPLACE "*(int *)buf = p-buf;" "{ int _v = (int)(p - buf); memcpy(buf, &_v, sizeof(_v)); }" _patched_tluctab_c "${_raw_tluctab_c}")
string(REPLACE "end = buf + *(int *)buf;" "{ int _v; memcpy(&_v, buf, sizeof(_v)); end = buf + _v; }" _patched_tluctab_c "${_patched_tluctab_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/tluctab_psp.c" "#include <string.h>\n${_patched_tluctab_c}")

file(READ "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8dbl.c" _raw_fl8dbl_c)
string(REPLACE
    "        curpix = *(short *)src;"
    "        memcpy(&curpix, src, 2);"
    _patched_fl8dbl_c "${_raw_fl8dbl_c}")
string(REPLACE
    "            *(ushort *)dst = tempshort;"
    "            memcpy(dst, &tempshort, 2);"
    _patched_fl8dbl_c "${_patched_fl8dbl_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/fl8dbl_psp.c" "${_patched_fl8dbl_c}")

file(READ "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/mode.c" _raw_mode_c)
string(REPLACE
    "\tgrd_mode_cap.aspect = 0x010000; // fixed 1:1 aspect ratio on Mac"
    "\tgrd_mode_cap.aspect = (fix)(((int64_t)272 * (int64_t)grd_mode_cap.w << 16) / ((int64_t)480 * (int64_t)grd_mode_cap.h));"
    _patched_mode_c "${_raw_mode_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/mode_psp.c" "${_patched_mode_c}")

list(APPEND SHOCKOLATE_PSP_2D_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/psp_rsd8.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/fl8rsd8_psp.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/genrsd8_psp.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/rsdcvt_psp.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/fl8g24_psp.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/StateStk_psp.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/tluctab_psp.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/fl8dbl_psp.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/mode_psp.c"
)

# Version header
set(PROJECT_REVERSION_STRING "-g-psp")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(
    "${SHOCKOLATE_ROOT}/src/GameSrc/Headers/shockolate_version.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/shockolate_version.h"
)

shockolate_psp_register_libraries()

set(_SHIM_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/shims"
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_shims"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims"
    "${SHOCKOLATE_ROOT}/src/Libraries/AFILE/Source"
    "${SHOCKOLATE_ROOT}/src/Libraries/RES/Source"
    "${SHOCKOLATE_ROOT}/src/Libraries/SND/Source"
    "${SHOCKOLATE_ROOT}/src/MacSrc"
    "${SHOCKOLATE_ROOT}/src/MusicSrc"
    ${SHOCKOLATE_PSP_INCLUDE_DIRS}
)

# Remaining upstream static libraries (skipping pqueue.c already in shockolate_psp_sim)
add_library(psp_game_dstruct STATIC
    "${SHOCKOLATE_ROOT}/src/Libraries/DSTRUCT/Source/array.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/DSTRUCT/Source/hash.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/DSTRUCT/Source/rect.c"
)
target_include_directories(psp_game_dstruct BEFORE PUBLIC ${_SHIM_DIRS})
shockolate_psp_apply_common_flags(psp_game_dstruct)

add_library(psp_game_palette STATIC
    "${SHOCKOLATE_ROOT}/src/Libraries/PALETTE/Source/palette.c"
)
target_include_directories(psp_game_palette BEFORE PUBLIC ${_SHIM_DIRS})
shockolate_psp_apply_common_flags(psp_game_palette)

add_library(psp_game_rnd STATIC
    "${SHOCKOLATE_ROOT}/src/Libraries/RND/Source/rnd.c"
)
target_include_directories(psp_game_rnd BEFORE PUBLIC ${_SHIM_DIRS})
shockolate_psp_apply_common_flags(psp_game_rnd)

add_library(psp_game_vox STATIC
    "${SHOCKOLATE_ROOT}/src/Libraries/VOX/Source/vox2d.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/VOX/Source/vox3d.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/VOX/Source/voxinit.c"
)
target_include_directories(psp_game_vox BEFORE PUBLIC ${_SHIM_DIRS})
shockolate_psp_apply_common_flags(psp_game_vox)

file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims")
file(READ "${SHOCKOLATE_ROOT}/src/Libraries/RES/Source/resacc.c" _raw_resacc_c)
string(REPLACE
    "*(uint16_t*)bp = (uint16_t)rp[0] | ((uint16_t)rp[1] << 8);"
    "{ uint16_t _v = (uint16_t)rp[0] | ((uint16_t)rp[1] << 8); memcpy(bp, &_v, 2); }"
    _patched_resacc_c "${_raw_resacc_c}")
string(REPLACE
    "*(uint32_t*)bp = (uint32_t)rp[0] | ((uint32_t)rp[1] << 8) |\n                    ((uint32_t)rp[2] << 16) | ((uint32_t)rp[3] << 24);"
    "{ uint32_t _v = (uint32_t)rp[0] | ((uint32_t)rp[1] << 8) | ((uint32_t)rp[2] << 16) | ((uint32_t)rp[3] << 24); memcpy(bp, &_v, 4); }"
    _patched_resacc_c "${_patched_resacc_c}")
string(REPLACE
    "*(uintptr_t*)bp = (uint32_t)rp[0] | ((uint32_t)rp[1] << 8) |\n                    ((uint32_t)rp[2] << 16) | ((uint32_t)rp[3] << 24);"
    "{ uintptr_t _v = (uintptr_t)((uint32_t)rp[0] | ((uint32_t)rp[1] << 8) | ((uint32_t)rp[2] << 16) | ((uint32_t)rp[3] << 24)); memcpy(bp, &_v, sizeof(_v)); }"
    _patched_resacc_c "${_patched_resacc_c}")
string(REPLACE
    "\t\t*rp++ = (*(uint16_t*)bp) & 0xff;\n\t\t*rp++ = (*(uint16_t*)bp) >> 8;"
    "\t\t{ uint16_t _v; memcpy(&_v, bp, 2); *rp++ = _v & 0xff; *rp++ = _v >> 8; }"
    _patched_resacc_c "${_patched_resacc_c}")
string(REPLACE
    "\t\t*rp++ = (*(uint32_t*)bp) & 0xff;\n\t\t*rp++ = ((*(uint32_t*)bp) >> 8) & 0xff;\n\t\t*rp++ = ((*(uint32_t*)bp) >> 16) & 0xff;\n\t\t*rp++ = ((*(uint32_t*)bp) >> 24) & 0xff;"
    "\t\t{ uint32_t _v; memcpy(&_v, bp, 4); *rp++ = _v & 0xff; *rp++ = (_v >> 8) & 0xff; *rp++ = (_v >> 16) & 0xff; *rp++ = (_v >> 24) & 0xff; }"
    _patched_resacc_c "${_patched_resacc_c}")
string(REPLACE
    "\t\t*rp++ = (*(uintptr_t*)bp) & 0xff;\n\t\t*rp++ = ((*(uintptr_t*)bp) >> 8) & 0xff;\n\t\t*rp++ = ((*(uintptr_t*)bp) >> 16) & 0xff;\n\t\t*rp++ = ((*(uintptr_t*)bp) >> 24) & 0xff;"
    "\t\t{ uintptr_t _v; memcpy(&_v, bp, sizeof(_v)); *rp++ = _v & 0xff; *rp++ = (_v >> 8) & 0xff; *rp++ = (_v >> 16) & 0xff; *rp++ = (_v >> 24) & 0xff; }"
    _patched_resacc_c "${_patched_resacc_c}")
string(REPLACE
    "\tvoid *tbuf = malloc(size);\n\tif (ResRetrieve(id, tbuf)) {"
    "\tvoid *tbuf = malloc(size);\n\tif (!tbuf) return NULL;\n\tif (ResRetrieve(id, tbuf)) {"
    _patched_resacc_c "${_patched_resacc_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/resacc_psp.c" "${_patched_resacc_c}")

file(READ "${SHOCKOLATE_ROOT}/src/Libraries/RES/Source/refacc.c" _raw_refacc_c)
string(REPLACE
    "    RefTable *prt = malloc(REFTABLESIZE(numRefs));\n    prt->numRefs = numRefs;\n    // Copy the raw data out of the original resource (it'll be deleted once\n    // decoding is done).\n    size_t rawSize = *size - startOffset;\n    prt->raw_data = malloc(rawSize);\n    memcpy(prt->raw_data, (uint8_t*)raw + startOffset, rawSize);"
    "    RefTable *prt = malloc(REFTABLESIZE(numRefs));\n    if (!prt) { *size = 0; return NULL; }\n    prt->numRefs = numRefs;\n    size_t rawSize = (*size > startOffset) ? (*size - startOffset) : 0;\n    prt->raw_data = rawSize ? malloc(rawSize) : NULL;\n    if (rawSize && !prt->raw_data) { free(prt); *size = 0; return NULL; }\n    if (rawSize) memcpy(prt->raw_data, (uint8_t*)raw + startOffset, rawSize);"
    _patched_refacc_c "${_raw_refacc_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/refacc_psp.c" "${_patched_refacc_c}")

file(READ "${SHOCKOLATE_ROOT}/src/Libraries/RES/Source/resload.c" _raw_resload_c)
string(REPLACE
    "numRefs = *(uint16_t *)p;"
    "memcpy(&numRefs, p, 2);"
    _patched_resload_c "${_raw_resload_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/resload_psp.c" "${_patched_resload_c}")

add_library(psp_game_res STATIC
    "${SHOCKOLATE_ROOT}/src/Libraries/RES/Source/caseless.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/RES/Source/lzw.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/refacc_psp.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/resacc_psp.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/RES/Source/resbuild.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/RES/Source/res.c"
    archive.c
    "${SHOCKOLATE_ROOT}/src/Libraries/RES/Source/resfile.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/RES/Source/resformat.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/resload_psp.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/RES/Source/resmake.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/RES/Source/restypes.c"
)
target_include_directories(psp_game_res BEFORE PUBLIC ${_SHIM_DIRS})
shockolate_psp_apply_common_flags(psp_game_res)

file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims")
file(READ "${SHOCKOLATE_ROOT}/src/Libraries/AFILE/Source/afile.c" _raw_afile_c)
string(REPLACE "int AfileGetAudio(" "int32_t AfileGetAudio(" _patched_afile_c "${_raw_afile_c}")
string(REPLACE "int AfileReadReset(" "int32_t AfileReadReset(" _patched_afile_c "${_patched_afile_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/afile_psp.c" "${_patched_afile_c}")

file(READ "${SHOCKOLATE_ROOT}/src/Libraries/AFILE/Source/amov.c" _raw_amov_c)
string(REPLACE
    "    paf->pspec = malloc(sizeof(AmovInfo));\n    pmi = (AmovInfo *)paf->pspec;"
    "    paf->pspec = malloc(sizeof(AmovInfo));\n    if (!paf->pspec) return (-1);\n    pmi = (AmovInfo *)paf->pspec;"
    _patched_amov_c "${_raw_amov_c}")
string(REPLACE
    "    pmi->pmc = (MovieChunk *)malloc(pmi->movieHdr.sizeChunks);\n    mfread(pmi->pmc, pmi->movieHdr.sizeChunks, paf->mf);"
    "    pmi->pmc = (MovieChunk *)malloc(pmi->movieHdr.sizeChunks);\n    if (!pmi->pmc) { free(pmi); paf->pspec = NULL; return (-1); }\n    mfread(pmi->pmc, pmi->movieHdr.sizeChunks, paf->mf);"
    _patched_amov_c "${_patched_amov_c}")
string(REPLACE
    "    AmovInfo *pmi;\n    uint32_t i = 0, size;\n    void *p = (uint8_t *)malloc(MOVIE_DEFAULT_BLOCKLEN);\n\n    pmi = (AmovInfo *)paf->pspec;"
    "    AmovInfo *pmi;\n    uint32_t i = 0, size;\n    if (!paf || !paf->pspec || !paudio) return (-1);\n    void *p = (uint8_t *)malloc(MOVIE_DEFAULT_BLOCKLEN);\n    if (!p) return (-1);\n\n    pmi = (AmovInfo *)paf->pspec;"
    _patched_amov_c "${_patched_amov_c}")
string(REPLACE
    "    AmovInfo *pmi = (AmovInfo *)paf->pspec;\n\n    free(pmi->pmc);\n    free(pmi);\n\n\tfree(paf->mf->p);\n\tfree(paf->mf);"
    "    AmovInfo *pmi = paf ? (AmovInfo *)paf->pspec : NULL;\n    if (pmi) {\n        if (pmi->pmc) free(pmi->pmc);\n        free(pmi);\n        paf->pspec = NULL;\n    }\n    if (paf && paf->mf) {\n        if (paf->mf->p) free(paf->mf->p);\n        free(paf->mf);\n        paf->mf = NULL;\n    }"
    _patched_amov_c "${_patched_amov_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/amov_psp.c" "${_patched_amov_c}")

file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/movie_psp.c" "
#include \"afile.h\"
#include \"res.h\"
#include \"res_.h\"
#include <stdlib.h>
#include <string.h>

int32_t AfilePrepareRes(Id id, Afile *afile) {
    if (!ResInUse(id) || !ResCheckId(id) || !afile) {
        return -1;
    }
    ResDesc *prd = RESDESC(id);
    ResDesc2 *prd2 = RESDESC2(id);
    MFILE *mf = (MFILE *)malloc(sizeof(MFILE));
    if (!mf) {
        return -1;
    }
    mf->p = NULL;
    int size = 0;
    if (prd->ptr == NULL && !(prd2->flags & (RDF_COMPOUND | RDF_LZW))) {
        size = (int)prd->fsize;
        if (size <= 0) {
            free(mf);
            return -1;
        }
        mf->p = (unsigned char *)malloc((size_t)size);
        if (!mf->p) {
            free(mf);
            return -1;
        }
        if (!ResRetrieve(id, mf->p)) {
            free(mf->p);
            free(mf);
            return -1;
        }
    } else {
        uint8_t *ptr = (uint8_t *)ResLock(id);
        size = ResSize(id);
        if (!ptr || size <= 0) {
            if (ptr) {
                ResUnlock(id);
                ResDrop(id);
            }
            free(mf);
            return -1;
        }
        mf->p = (unsigned char *)malloc((size_t)size);
        if (!mf->p) {
            ResUnlock(id);
            ResDrop(id);
            free(mf);
            return -1;
        }
        memcpy(mf->p, ptr, (size_t)size);
        ResUnlock(id);
        ResDrop(id);
    }
    mf->size = size;
    mf->pos = 0;
    int32_t error = AfileOpen(afile, mf, AFILE_MOV);
    if (error < 0) {
        free(mf->p);
        free(mf);
    }
    return error;
}
")

file(READ "${SHOCKOLATE_ROOT}/src/GameSrc/tools.c" _raw_tools_c)
string(REPLACE
    "    short *temp_pall;\n    byte pal_id;"
    "    short *temp_pall = NULL;\n    byte pal_id = 0;"
    _patched_tools_c "${_raw_tools_c}")
string(REPLACE
    "        gr_set_pal(*temp_pall, *(temp_pall + 1), (uchar *)(temp_pall + 2));"
    "        short _p0, _p1; memcpy(&_p0, temp_pall, 2); memcpy(&_p1, temp_pall + 1, 2);\n        gr_set_pal(_p0, _p1, (uchar *)(temp_pall + 2));"
    _patched_tools_c "${_patched_tools_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/tools_psp.c" "${_patched_tools_c}")

file(READ "${SHOCKOLATE_ROOT}/src/MacSrc/Xmi.c" _raw_xmi_c)
string(REPLACE
    "    InitDecXMI();\n\n    MyMutex = SDL_CreateMutex();"
    "    MyMutex = SDL_CreateMutex();\n\n    InitDecXMI();"
    _patched_xmi_c "${_raw_xmi_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/Xmi_psp.c" "${_patched_xmi_c}")

file(READ "${SHOCKOLATE_ROOT}/src/GameSrc/setup.c" _raw_setup_c)
string(REPLACE
    "    player_struct.name[0] = 0;"
    "    strcpy(player_struct.name, \"Hacker\");"
    _patched_setup_c "${_raw_setup_c}")
string(REPLACE
    "    if (strlen(player_struct.name) == 0) {\n        flash_username();\n        return;\n    }"
    "    if (strlen(player_struct.name) == 0) {\n        strcpy(player_struct.name, \"Hacker\");\n    }"
    _patched_setup_c "${_patched_setup_c}")
string(REPLACE
    "        if (!save_game_exists && start_first_time) {"
    "        if (!save_game_exists && start_first_time && gShockPrefs.prefPlayIntro) {"
    _patched_setup_c "${_patched_setup_c}")
string(REPLACE
    "void setup_start(void) {\n    int do_i_svg = -1, i_invuln = 0;"
    "void setup_start(void) {\n    int do_i_svg = -1, i_invuln = 0;\n    psp_boot_trace(\"setup_start: 0_enter\");"
    _patched_setup_c "${_patched_setup_c}")
string(REPLACE
    "    empty_slate();"
    "    empty_slate();\n    psp_boot_trace(\"setup_start: 1_empty_slate\");"
    _patched_setup_c "${_patched_setup_c}")
string(REPLACE
    "    change_svga_screen_mode();"
    "    psp_boot_trace(\"setup_start: 2_before_svga\");\n    change_svga_screen_mode();\n    psp_boot_trace(\"setup_start: 3_after_svga\");"
    _patched_setup_c "${_patched_setup_c}")
string(REPLACE
    "    // flush the keyboard and mouse - so we don't read old events\n    kb_flush();\n    mouse_flush();\n\n    intro_num = ResOpenFile(\"res/data/intro.res\");"
    "    psp_boot_trace(\"setup_start: 3a_before_slab\");\n    kb_flush();\n    mouse_flush();\n    psp_boot_trace(\"setup_start: 3b_before_intro\");\n\n    intro_num = ResOpenFile(\"res/data/intro.res\");"
    _patched_setup_c "${_patched_setup_c}")
string(REPLACE
    "    // clear the screen\n    gr_clear(0);\n\n    HotkeyContext = SETUP_CONTEXT;\n    uiSetCurrentSlab(&setup_slab);"
    "    psp_boot_trace(\"setup_start: 3z_before_gr_clear\");\n    gr_clear(0);\n    psp_boot_trace(\"setup_start: 3z_after_gr_clear\");\n\n    HotkeyContext = SETUP_CONTEXT;\n    uiSetCurrentSlab(&setup_slab);"
    _patched_setup_c "${_patched_setup_c}")
string(REPLACE
    "    intro_num = ResOpenFile(\"res/data/intro.res\");"
    "    intro_num = ResOpenFile(\"res/data/intro.res\");\n    psp_boot_trace(\"setup_start: 4_intro_res\");"
    _patched_setup_c "${_patched_setup_c}")
string(REPLACE
    "    load_da_palette();"
    "    load_da_palette();\n    psp_boot_trace(\"setup_start: 5_da_palette\");"
    _patched_setup_c "${_patched_setup_c}")
string(REPLACE
    "            journey_draw(0);"
    "            psp_boot_trace(\"setup_start: 6_before_journey\");\n            journey_draw(0);\n            psp_boot_trace(\"setup_start: 7_after_journey\");"
    _patched_setup_c "${_patched_setup_c}")
string(REPLACE
    "    if (music_on)\n        MacTuneLoadTheme(\"titloop\", 0);"
    "    psp_boot_trace(\"setup_start: 8_before_tune\");\n    if (music_on)\n        MacTuneLoadTheme(\"titloop\", 0);\n    psp_boot_trace(\"setup_start: 9_after_tune\");"
    _patched_setup_c "${_patched_setup_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/setup_psp.c" "#include \"Prefs.h\"\nextern void psp_boot_trace(const char *step);\n${_patched_setup_c}")

file(READ "${SHOCKOLATE_ROOT}/src/GameSrc/criterr.c" _raw_criterr_c)
string(REPLACE
    "    if (code == NO_CRITICAL_ERROR)\n        return;"
    "    if (code == NO_CRITICAL_ERROR)\n        return;\n    { extern void psp_boot_trace(const char *step); char _ce[64]; snprintf(_ce, sizeof(_ce), \"CRITERR: %u\", (unsigned)code); psp_boot_trace(_ce); }"
    _patched_criterr_c "${_raw_criterr_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/criterr_psp.c" "${_patched_criterr_c}")

file(READ "${SHOCKOLATE_ROOT}/src/GameSrc/audiolog.c" _raw_audiolog_c)
string(REPLACE
    "    palog = malloc(sizeof(Afile));\n    if (AfilePrepareRes(AUDIOLOG_BASE_ID + email_id, palog) < 0) {\n        WARN(\"%s: Cannot open Afile by id $%x\", __FUNCTION__, AUDIOLOG_BASE_ID + email_id);\n        free(palog);\n        return ERR_FREAD;\n    }\n\n    audiolog_audiobuffer_size = AfileAudioLength(palog);\n    audiolog_audiobuffer = (uint8_t *)malloc(audiolog_audiobuffer_size * MOVIE_DEFAULT_BLOCKLEN);\n    AfileGetAudio(palog, audiolog_audiobuffer);\n\n    DEBUG(\"%s: Playing email\", __FUNCTION__);\n\n    SDL_PauseAudioDevice(device, 1);\n    SDL_Delay(1);\n\n    cutscene_audiostream = SDL_NewAudioStream(AUDIO_U8, 1, fix_int(palog->a.sampleRate), AUDIO_S16SYS, 2, 48000);\n\n    audiolog_audiobuffer_pos = audiolog_audiobuffer;"
    "    palog = calloc(1, sizeof(Afile));\n    if (!palog || AfilePrepareRes(AUDIOLOG_BASE_ID + email_id, palog) < 0) {\n        WARN(\"%s: Cannot open Afile by id $%x\", __FUNCTION__, AUDIOLOG_BASE_ID + email_id);\n        if (palog) free(palog);\n        ResCloseFile(alog_fn); alog_fn = -1;\n        end_wait();\n        return ERR_FREAD;\n    }\n\n    audiolog_audiobuffer_size = AfileAudioLength(palog);\n    if (audiolog_audiobuffer_size <= 0) {\n        AfileFree(palog); free(palog);\n        ResCloseFile(alog_fn); alog_fn = -1;\n        end_wait();\n        return ERR_FREAD;\n    }\n    audiolog_audiobuffer = (uint8_t *)malloc((size_t)audiolog_audiobuffer_size * MOVIE_DEFAULT_BLOCKLEN);\n    if (!audiolog_audiobuffer) {\n        AfileFree(palog); free(palog);\n        ResCloseFile(alog_fn); alog_fn = -1;\n        end_wait();\n        return ERR_FREAD;\n    }\n    AfileGetAudio(palog, audiolog_audiobuffer);\n\n    DEBUG(\"%s: Playing email\", __FUNCTION__);\n\n    SDL_PauseAudioDevice(device, 1);\n    SDL_Delay(1);\n\n    cutscene_audiostream = SDL_NewAudioStream(AUDIO_U8, 1, fix_int(palog->a.sampleRate), AUDIO_S16SYS, 2, 48000);\n    AfileFree(palog); free(palog);\n\n    audiolog_audiobuffer_pos = audiolog_audiobuffer;"
    _patched_audiolog_c "${_raw_audiolog_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/audiolog_psp.c" "${_patched_audiolog_c}")

# Skip automatic online-help tutorial overlay after New Game on PSP
file(READ "${SHOCKOLATE_ROOT}/src/GameSrc/gamewrap.c" _raw_gamewrap_c)
string(REPLACE
    "    // KLC - if not already on, turn on-line help on.\n    if (!olh_active)\n        toggle_olh_func(0, 0, 0);"
    "    // PSP: leave on-line tutorial disabled unless manually toggled"
    _patched_gamewrap_c "${_raw_gamewrap_c}")
string(REPLACE
    "    // turn on help overlay.\n    olh_overlay_on = olh_active;"
    "    // PSP: skip initial tutorial overlay after New Game.\n    olh_overlay_on = FALSE;"
    _patched_gamewrap_c "${_patched_gamewrap_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/gamewrap_psp.c" "${_patched_gamewrap_c}")

# Alignment-safe MIPS patches for sequential byte-stream reads and unaligned player/MFD fields
file(READ "${SHOCKOLATE_ROOT}/src/GameSrc/objsim.c" _raw_objsim_c)
set(_psp_unaligned_helpers "\nstatic inline short psp_read_s16(const void *p) { short _v; memcpy(&_v, p, 2); return _v; }\nstatic inline int psp_read_s32(const void *p) { int _v; memcpy(&_v, p, 4); return _v; }\n")
string(REPLACE "*(short *)cp" "psp_read_s16(cp)" _patched_objsim_c "${_raw_objsim_c}")
string(REPLACE "*(int *)cp" "psp_read_s32(cp)" _patched_objsim_c "${_patched_objsim_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/objsim_psp.c" "${_psp_unaligned_helpers}\n${_patched_objsim_c}")

file(READ "${SHOCKOLATE_ROOT}/src/GameSrc/player.c" _raw_player_c)
string(REPLACE
    "    tmpdiff = *(long *)pplr->difficulty;"
    "    memcpy(&tmpdiff, pplr->difficulty, sizeof(tmpdiff));"
    _patched_player_c "${_raw_player_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/player_psp.c" "${_patched_player_c}")

file(READ "${SHOCKOLATE_ROOT}/src/GameSrc/plotware.c" _raw_plotware_c)
string(REPLACE
    "                val = *(short *)(((char *)&player_struct) + dp->questvar);"
    "                memcpy(&val, ((char *)&player_struct) + dp->questvar, sizeof(val));"
    _patched_plotware_c "${_raw_plotware_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/plotware_psp.c" "${_patched_plotware_c}")

file(READ "${SHOCKOLATE_ROOT}/src/GameSrc/bark.c" _raw_bark_c)
string(REPLACE
    "    mfd_bark_string = string_id;"
    "    { int _v = string_id; memcpy(&player_struct.mfd_func_data[MFD_BARK_FUNC][0], &_v, sizeof(_v)); }"
    _patched_bark_c "${_raw_bark_c}")
string(REPLACE
    "mfd_bark_string"
    "({ int _v; memcpy(&_v, &player_struct.mfd_func_data[MFD_BARK_FUNC][0], sizeof(_v)); _v; })"
    _patched_bark_c "${_patched_bark_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/bark_psp.c" "${_patched_bark_c}")

file(READ "${SHOCKOLATE_ROOT}/src/GameSrc/cardmfd.c" _raw_cardmfd_c)
string(REPLACE
    "        uint32_t lastbits = LAST_BITS(mfd->id);"
    "        uint32_t lastbits; memcpy(&lastbits, &player_struct.mfd_func_data[MFD_CARD_FUNC][mfd->id * sizeof(uint32_t)], sizeof(lastbits));"
    _patched_cardmfd_c "${_raw_cardmfd_c}")
string(REPLACE
    "            LAST_BITS(mfd->id) = bits;"
    "            memcpy(&player_struct.mfd_func_data[MFD_CARD_FUNC][mfd->id * sizeof(uint32_t)], &bits, sizeof(bits));"
    _patched_cardmfd_c "${_patched_cardmfd_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/cardmfd_psp.c" "${_patched_cardmfd_c}")

file(READ "${SHOCKOLATE_ROOT}/src/GameSrc/email.c" _raw_email_c)
string(REPLACE
    "        if (mugnum != LAST_MUG(mfd->id))\n            full = TRUE;\n        LAST_MUG(mfd->id) = mugnum;"
    "        { short _lm; memcpy(&_lm, &player_struct.mfd_func_data[MFD_EMAILMUG_FUNC][mfd->id * 2], sizeof(_lm)); if ((short)mugnum != _lm) full = TRUE; _lm = (short)mugnum; memcpy(&player_struct.mfd_func_data[MFD_EMAILMUG_FUNC][mfd->id * 2], &_lm, sizeof(_lm)); }"
    _patched_email_c "${_raw_email_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/email_psp.c" "${_patched_email_c}")

file(READ "${SHOCKOLATE_ROOT}/src/GameSrc/mfdfunc.c" _raw_mfdfunc_c)
string(REPLACE
    "            if (full || drugbits != LAST_DRUGBITS(m->id)) {\n                short savey = y;\n                LAST_DRUGBITS(m->id) = drugbits;"
    "            ushort _ldb; memcpy(&_ldb, &mfd_fdata[MFD_BIOWARE_FUNC][2 + 4 * m->id], sizeof(_ldb));\n            if (full || drugbits != _ldb) {\n                short savey = y;\n                memcpy(&mfd_fdata[MFD_BIOWARE_FUNC][2 + 4 * m->id], &drugbits, sizeof(drugbits));"
    _patched_mfdfunc_c "${_raw_mfdfunc_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/mfdfunc_psp.c" "${_patched_mfdfunc_c}")

file(READ "${SHOCKOLATE_ROOT}/src/GameSrc/cutsloop.c" _raw_cutsloop_c)
string(REPLACE
    "  if (amovie != NULL) {free(amovie); amovie = NULL;}"
    "  if (cutscene_audiobuffer != NULL) { free(cutscene_audiobuffer); cutscene_audiobuffer = NULL; }\n  if (amovie != NULL) { AfileFree(amovie); free(amovie); amovie = NULL; }"
    _patched_cutsloop_c "${_raw_cutsloop_c}")
string(REPLACE
    "  MacTuneKillCurrentTheme();\n\n  cutscene_filehandle = ResOpenFile(cutscene_files[id]);"
    "  MacTuneKillCurrentTheme();\n\n  if (cutscene_filehandle > 0 || amovie != NULL || cutscene_audiobuffer != NULL) {\n      cutscene_exit();\n  }\n\n  cutscene_filehandle = ResOpenFile(cutscene_files[id]);"
    _patched_cutsloop_c "${_patched_cutsloop_c}")
string(REPLACE
    "    free(amovie);\n    amovie = NULL;\n    return ERR_FREAD;"
    "    free(amovie);\n    amovie = NULL;\n    if (cutscene_filehandle > 0) { ResCloseFile(cutscene_filehandle); cutscene_filehandle = 0; }\n    _new_mode = SETUP_LOOP;\n    chg_set_flg(GL_CHG_LOOP);\n    return ERR_FREAD;"
    _patched_cutsloop_c "${_patched_cutsloop_c}")
string(REPLACE
    "  cutscene_audiobuffer_size = AfileAudioLength(amovie);\n  cutscene_audiobuffer = (uint8_t *)malloc(cutscene_audiobuffer_size * MOVIE_DEFAULT_BLOCKLEN);\n  AfileGetAudio(amovie, cutscene_audiobuffer);"
    "  cutscene_audiobuffer_size = AfileAudioLength(amovie);\n  cutscene_audiobuffer = (cutscene_audiobuffer_size > 0) ? (uint8_t *)malloc((size_t)cutscene_audiobuffer_size * MOVIE_DEFAULT_BLOCKLEN) : NULL;\n  if (cutscene_audiobuffer != NULL) {\n      AfileGetAudio(amovie, cutscene_audiobuffer);\n  } else if (cutscene_audiobuffer_size > 0) {\n      WARN(\"Cutscene audio OOM (%d blocks), playing muted\", cutscene_audiobuffer_size);\n      cutscene_audiobuffer_size = 0;\n  }"
    _patched_cutsloop_c "${_patched_cutsloop_c}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/cutsloop_psp.c" "${_patched_cutsloop_c}")

add_library(psp_game_afile STATIC
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/afile_psp.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/amov_psp.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/AFILE/Source/compose.c"
    "${CMAKE_CURRENT_LIST_DIR}/psp_draw4x4.cpp"
    "${SHOCKOLATE_ROOT}/src/Libraries/AFILE/Source/huffde.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/movie_psp.c"
)
target_include_directories(psp_game_afile BEFORE PUBLIC ${_SHIM_DIRS})
target_compile_options(psp_game_afile PRIVATE
    $<$<COMPILE_LANGUAGE:C>:-Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration>
)
shockolate_psp_apply_common_flags(psp_game_afile)

add_library(psp_game_ui STATIC
    "${SHOCKOLATE_ROOT}/src/Libraries/UI/Source/curdrw.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/UI/Source/cursors.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/UI/Source/event.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/UI/Source/hotkey.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/UI/Source/region.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/UI/Source/slab.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/UI/Source/vmouse.c"
)
target_include_directories(psp_game_ui BEFORE PUBLIC ${_SHIM_DIRS})
shockolate_psp_apply_common_flags(psp_game_ui)

add_library(psp_game_input STATIC
    "${SHOCKOLATE_ROOT}/src/Libraries/INPUT/Source/kbcook.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/INPUT/Source/mouse.c"
    "${CMAKE_CURRENT_LIST_DIR}/psp_events.c"
)
target_include_directories(psp_game_input BEFORE PUBLIC ${_SHIM_DIRS})
target_compile_options(psp_game_input PRIVATE
    $<$<COMPILE_LANGUAGE:C>:-include "${SHOCKOLATE_ROOT}/src/GameSrc/Headers/precompiled.h" -Wno-implicit-function-declaration -Wno-int-conversion -Wno-incompatible-pointer-types>
)
shockolate_psp_apply_common_flags(psp_game_input)

# Full GAME_SRC excluding the 17 files already compiled in fr/sim/actors_c/play
set(PSP_GAME_CORE_SRCS
    "${SHOCKOLATE_ROOT}/src/GameSrc/ai.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/airupt.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/amap.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/amaploop.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/ammomfd.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/anim.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/audiolog_psp.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/automap.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/bark_psp.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/biohelp.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/cardmfd_psp.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/citres.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/combat.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/criterr_psp.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/cyber.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/cybermfd.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/cybmem.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/cybrnd.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/cutsloop_psp.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/damage.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/digifx.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/drugs.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/effect.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/email_psp.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/faceobj.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/fixtrmfd.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/FrUtils.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/froslew.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/fullamap.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/fullscrn.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/gameloop.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/gameobj.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/gamesort.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/gamestrn.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/gamesys.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/gamewrap_psp.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/gearmfd.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/gr2ss.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/grenades.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/hand.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/hflip.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/hkeyfunc.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/hud.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/hudobj.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/init.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/input.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/invent.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/leanmetr.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/mainloop.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/map.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/mfdfunc_psp.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/mfdgadg.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/mfdgames.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/mfdgump.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/mfdpanel.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/minimax.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/mlimbs.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/movekeys.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/musicai.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/newai.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/newmfd.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/objapp.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/objects.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/objload.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/objprop.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/objsim_psp.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/objuse.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/olh.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/olhscan.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/palfx.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/physics.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/player_psp.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/plotware_psp.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/popups.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/render.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/rendtool.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/saveload.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/schedule.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/screen.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/setup_psp.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/shodan.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/sideicon.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/sndcall.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/star.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/statics.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/status.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/target.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/textmaps.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/tickcount.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/tools_psp.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/trigger.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/view360.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/viewhelp.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/vitals.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/vmail.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/wares.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/weapons.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/wrapper.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/gamerend.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/mouselook.c"
)

add_library(psp_game_lib STATIC ${PSP_GAME_CORE_SRCS})
target_include_directories(psp_game_lib PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_include_directories(psp_game_lib BEFORE PUBLIC ${_SHIM_DIRS})
target_compile_definitions(psp_game_lib PUBLIC SVGA_SUPPORT USE_SDL_MIXER=1)
target_compile_options(psp_game_lib PRIVATE
    -include "${SHOCKOLATE_ROOT}/src/GameSrc/Headers/precompiled.h"
    -Wno-implicit-function-declaration
    -Wno-int-conversion
    -Wno-incompatible-pointer-types
)
shockolate_psp_apply_common_flags(psp_game_lib)

add_executable(shockolate_psp_game
    "${CMAKE_CURRENT_LIST_DIR}/psp_shock.c"
    "${CMAKE_CURRENT_LIST_DIR}/profile.c"
    "${CMAKE_CURRENT_LIST_DIR}/psp_bitmap.c"
    "${CMAKE_CURRENT_LIST_DIR}/psp_sound.c"
    "${CMAKE_CURRENT_LIST_DIR}/edms_bridge.cc"
    "${SHOCKOLATE_ROOT}/src/MacSrc/InitMac.c"
    "${SHOCKOLATE_ROOT}/src/MacSrc/Modding.c"
    "${SHOCKOLATE_ROOT}/src/MacSrc/Prefs.c"
    "${SHOCKOLATE_ROOT}/src/MacSrc/MacTune.c"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_game_shims/Xmi_psp.c"
    "${SHOCKOLATE_ROOT}/src/MusicSrc/MusicDevice.c"
    "${SHOCKOLATE_ROOT}/port/pad.c"
    "${SHOCKOLATE_ROOT}/port/pointer.c"
    "${_psp_dir}/ge.c"
    "${CMAKE_CURRENT_LIST_DIR}/psp_present.c"
    "${_psp_dir}/lifecycle.c"
)
target_include_directories(shockolate_psp_game BEFORE PRIVATE ${_SHIM_DIRS})
target_compile_definitions(shockolate_psp_game PRIVATE SVGA_SUPPORT USE_SDL_MIXER=1)
target_compile_options(shockolate_psp_game PRIVATE
    $<$<COMPILE_LANGUAGE:C>:-include "${SHOCKOLATE_ROOT}/src/GameSrc/Headers/precompiled.h" -Wno-implicit-function-declaration -Wno-int-conversion -Wno-incompatible-pointer-types>
)
shockolate_psp_apply_common_flags(shockolate_psp_game)

target_link_options(shockolate_psp_game PRIVATE
    "-Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/shockolate_psp_game.map"
)

target_link_libraries(shockolate_psp_game PRIVATE
    psp_game_lib
    psp_game_ui
    psp_game_input
    psp_game_afile
    psp_game_res
    psp_game_palette
    psp_game_rnd
    psp_game_vox
    psp_game_dstruct
    shockolate_psp_actors_c
    shockolate_psp_edms
    shockolate_psp_fixpp
    shockolate_psp_sim
    shockolate_psp_fr
    shockolate_psp_3d
    shockolate_psp_2d
    shockolate_psp_gr
    shockolate_psp_fix
    shockolate_psp_lg
    shockolate_psp_adlmidi
    pspdebug
    pspdisplay
    pspge
    pspgu
    pspctrl
    psppower
    pspaudio
    m
    stdc++
)

# Keep locally supplied XMB artwork optional for source-only checkouts.
set(xmb_art)
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/ICON0.PNG")
    list(APPEND xmb_art ICON_PATH "${CMAKE_CURRENT_LIST_DIR}/ICON0.PNG")
endif()
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/PIC1.PNG")
    list(APPEND xmb_art BACKGROUND_PATH "${CMAKE_CURRENT_LIST_DIR}/PIC1.PNG")
endif()

create_pbp_file(
    TARGET shockolate_psp_game
    TITLE "System Shock PSP"
    ${xmb_art}
    VERSION "00.78"
    MEMSIZE 1
)

option(PSP_TEST_NEW_GAME "Start a new game automatically on a disposable test installation" OFF)
if(PSP_TEST_NEW_GAME)
    target_compile_definitions(shockolate_psp_game PRIVATE PSP_TEST_NEW_GAME=1)
    target_compile_definitions(shockolate_psp_fr PRIVATE PSP_TEST_NEW_GAME=1)
endif()
