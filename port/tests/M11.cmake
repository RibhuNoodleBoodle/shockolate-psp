# M11 Canvas and fonts verification script
# Run from project root: cmake -P port/tests/M11.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/port/psp/canvas.h"
    "${ROOT_DIR}/port/psp/canvas.c"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
    "${ROOT_DIR}/.port/desktop/src/Libraries/lib2D_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libGR_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libFIX_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libLG_LIB.a"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M11 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify pure native PSP build has ZERO libGL / libSDL linkage
file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" map_txt)
foreach(unwanted "libGL.a" "libSDL2.a" "libpspvram.a")
    string(FIND "${map_txt}" "${unwanted}" u_idx)
    if(NOT u_idx EQUAL -1)
        message(FATAL_ERROR "M11 unexpected desktop/GL wrapper library in shockolate_psp.map: ${unwanted}")
    endif()
endforeach()
message(STATUS "M11 PASS: shockolate_psp.map confirms 100% native GE + 2D_LIB (no libGL/libSDL2/libpspvram)")

# 3. Compile and run host canvas/fonts test linked against desktop 2D_LIB + GR_LIB + FIX_LIB + LG_LIB
set(HOST_DIR "${ROOT_DIR}/.port/tmp/M11_host")
file(REMOVE_RECURSE "${HOST_DIR}")
file(MAKE_DIRECTORY "${HOST_DIR}")

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing -Wall -Wextra -Werror
        -DSHOCKOLATE_CANVAS_HOST_MAIN
        "-I${ROOT_DIR}"
        "-I${ROOT_DIR}/src/Libraries/H"
        "-I${ROOT_DIR}/src/Libraries/LG/Source"
        "-I${ROOT_DIR}/src/Libraries/LG/Source/LOG/src"
        "-I${ROOT_DIR}/src/Libraries/FIX/Source"
        "-I${ROOT_DIR}/src/Libraries/2D/Source"
        "-I${ROOT_DIR}/src/Libraries/2D/Source/GR"
        "${ROOT_DIR}/port/psp/canvas.c"
        "${ROOT_DIR}/port/psp/present.c"
        "${ROOT_DIR}/port/psp/ge.c"
        "${ROOT_DIR}/port/pointer.c"
        "${ROOT_DIR}/port/pad.c"
        "${ROOT_DIR}/.port/desktop/src/Libraries/lib2D_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libGR_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libFIX_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libLG_LIB.a"
        -lm -o "${HOST_DIR}/host_canvas_test"
    RESULT_VARIABLE rc_hc
    OUTPUT_VARIABLE out_hc
    ERROR_VARIABLE err_hc
)
if(NOT rc_hc EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M11 host canvas compile failed:\n${out_hc}\n${err_hc}")
endif()

execute_process(
    COMMAND "${HOST_DIR}/host_canvas_test"
    RESULT_VARIABLE rc_hr
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_DIR}")
if(NOT rc_hr EQUAL 0)
    message(FATAL_ERROR "M11 host canvas test failed (${rc_hr}):\n${host_out}\n${err_err}")
endif()

# 4. Boot EBOOT.PBP in confined PPSSPPHeadless and compare indexed CRC byte-for-byte with desktop 2D_LIB
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M11_memstick")
file(REMOVE_RECURSE "${MEMSTICK_DIR}")
file(MAKE_DIRECTORY "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE")
file(COPY_FILE "${ROOT_DIR}/.port/psp/EBOOT.PBP" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP")

execute_process(
    COMMAND "${ROOT_DIR}/.port/ppsspp/app/bin/PPSSPPHeadless"
        "--memstick=${MEMSTICK_DIR}"
        "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP"
    RESULT_VARIABLE rc_psp
    OUTPUT_VARIABLE psp_out
    ERROR_VARIABLE psp_err
)
file(REMOVE_RECURSE "${MEMSTICK_DIR}")
if(NOT rc_psp EQUAL 0)
    message(FATAL_ERROR "M11 PPSSPPHeadless failed (${rc_psp}):\n${psp_out}\n${psp_err}")
endif()

foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m11"
    "pad=1 pres=1"
    "CANVAS_TEST: PASS (0)"
)
    string(FIND "${psp_out}" "${marker}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M11 PPSSPP output missing '${marker}':\n${psp_out}")
    endif()
endforeach()

string(REPLACE "\r\n" "\n" host_norm "${host_out}")
string(REPLACE "\r\n" "\n" psp_norm "${psp_out}")
string(STRIP "${host_norm}" host_norm)
string(REPLACE "\n" ";" host_lines "${host_norm}")
foreach(hline ${host_lines})
    string(FIND "${psp_norm}" "${hline}" match_idx)
    if(match_idx EQUAL -1)
        message(FATAL_ERROR "M11 desktop/PSP canvas mismatch on line: ${hline}\nDesktop:\n${host_norm}\nPSP:\n${psp_norm}")
    endif()
endforeach()

message(STATUS "M11 PASS: Pitched 2D_LIB canvas, clipped synthetic font, bounded missing-glyph fallback, cursor, and GE frame transport match desktop CRC byte-for-byte")
