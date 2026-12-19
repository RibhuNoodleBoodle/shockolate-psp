# M13 Object interpreter safety verification script
# Run from project root: cmake -P port/tests/M13.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/port/model_read.h"
    "${ROOT_DIR}/src/Libraries/3D/Source/interp.c"
    "${ROOT_DIR}/port/psp/targets.cmake"
    "${ROOT_DIR}/port/psp/CMakeLists.txt"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
    "${ROOT_DIR}/.port/desktop/src/Libraries/lib3D_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/lib2D_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libGR_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libFIX_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libLG_LIB.a"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M13 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify pure native PSP build has ZERO libGL / libSDL2 / libpspvram linkage
file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" map_txt)
foreach(unwanted "libGL.a" "libSDL2.a" "libpspvram.a")
    string(FIND "${map_txt}" "${unwanted}" u_idx)
    if(NOT u_idx EQUAL -1)
        message(FATAL_ERROR "M13 unexpected desktop/GL wrapper library in shockolate_psp.map: ${unwanted}")
    endif()
endforeach()
message(STATUS "M13 PASS: shockolate_psp.map confirms 100% native 3D_LIB + 2D_LIB + GE (no libGL/libSDL2/libpspvram)")

# 3. Compile and run host 3D interpreter safety test against desktop 3D_LIB + 2D_LIB + GR_LIB + FIX_LIB + LG_LIB
set(HOST_DIR "${ROOT_DIR}/.port/tmp/M13_host")
file(REMOVE_RECURSE "${HOST_DIR}")
file(MAKE_DIRECTORY "${HOST_DIR}")

file(WRITE "${HOST_DIR}/host_model_main.c"
    "#include <stdio.h>\n"
    "#define SHOCKOLATE_PORT_MODEL_SELF_TEST\n"
    "#include \"port/model_read.h\"\n"
    "int main(void) {\n"
    "    char buf[512];\n"
    "    int rc = port_model_run_self_test(buf, sizeof(buf));\n"
    "    if (rc != 0) {\n"
    "        fprintf(stderr, \"MODEL_TEST: FAIL (%d)\\n%s\", rc, buf);\n"
    "        return 1;\n"
    "    }\n"
    "    printf(\"%sMODEL_TEST: PASS (0)\\n\", buf);\n"
    "    return 0;\n"
    "}\n"
)

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing -Wall -Wextra -Werror
        "-I${ROOT_DIR}"
        "-I${ROOT_DIR}/src/Libraries/H"
        "-I${ROOT_DIR}/src/Libraries/LG/Source"
        "-I${ROOT_DIR}/src/Libraries/LG/Source/LOG/src"
        "-I${ROOT_DIR}/src/Libraries/FIX/Source"
        "-I${ROOT_DIR}/src/Libraries/2D/Source"
        "-I${ROOT_DIR}/src/Libraries/2D/Source/GR"
        "-I${ROOT_DIR}/src/Libraries/3D/Source"
        "${HOST_DIR}/host_model_main.c"
        "${ROOT_DIR}/port/psp/canvas.c"
        "${ROOT_DIR}/port/psp/present.c"
        "${ROOT_DIR}/port/psp/ge.c"
        "${ROOT_DIR}/port/pointer.c"
        "${ROOT_DIR}/port/pad.c"
        "${ROOT_DIR}/.port/desktop/src/Libraries/lib3D_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/lib2D_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libGR_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libFIX_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libLG_LIB.a"
        -lm -o "${HOST_DIR}/host_model_test"
    RESULT_VARIABLE rc_hm
    OUTPUT_VARIABLE out_hm
    ERROR_VARIABLE err_hm
)
if(NOT rc_hm EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M13 host model compile failed:\n${out_hm}\n${err_hm}")
endif()

execute_process(
    COMMAND "${HOST_DIR}/host_model_test"
    RESULT_VARIABLE rc_hr
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_DIR}")
if(NOT rc_hr EQUAL 0)
    message(FATAL_ERROR "M13 host model test failed (${rc_hr}):\n${host_out}\n${host_err}")
endif()

# 4. Boot EBOOT.PBP in confined PPSSPPHeadless
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M13_memstick")
file(REMOVE_RECURSE "${MEMSTICK_DIR}")
file(MAKE_DIRECTORY "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE")
file(COPY_FILE "${ROOT_DIR}/.port/psp/EBOOT.PBP" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP")

execute_process(
    COMMAND "${ROOT_DIR}/.port/ppsspp/app/bin/PPSSPPHeadless"
        "--memstick=${MEMSTICK_DIR}"
        "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP"
    RESULT_VARIABLE rc_emu
    OUTPUT_VARIABLE emu_out
    ERROR_VARIABLE emu_err
    TIMEOUT 20
)
file(REMOVE_RECURSE "${MEMSTICK_DIR}")

if(NOT rc_emu EQUAL 0)
    message(FATAL_ERROR "M13 PPSSPPHeadless exited with ${rc_emu}\nOUT:\n${emu_out}\nERR:\n${emu_err}")
endif()

set(combined_out "${emu_out}\n${emu_err}")
foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m13"
    "ABI_PROBE: PASS (0)"
    "LIFECYCLE_TEST: PASS (0)"
    "PATHS_TEST: PASS (0)"
    "PAD_TEST: PASS (0)"
    "CTRL_TEST: PASS (0)"
    "GE_TEST: PASS (0)"
    "PRESENT_TEST: PASS (0)"
    "CANVAS_TEST: PASS (0)"
    "RES_TEST: PASS (0)"
    "MODEL_TEST: PASS (0)"
)
    string(FIND "${combined_out}" "${marker}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M13 missing marker '${marker}' in emulator output:\n${combined_out}")
    endif()
endforeach()

# 5. Verify exact host-vs-PSP parity across polygon order, aligned & odd-address raster CRC, landmarks, and rejections
string(REGEX MATCH "MODEL_ALIGN:[^\n]+" host_align "${host_out}")
string(REGEX MATCH "MODEL_ODD:[^\n]+" host_odd "${host_out}")
string(REGEX MATCH "MODEL_REJECT:[^\n]+" host_rej "${host_out}")
string(REGEX MATCH "MODEL_ALIGN:[^\n]+" psp_align "${combined_out}")
string(REGEX MATCH "MODEL_ODD:[^\n]+" psp_odd "${combined_out}")
string(REGEX MATCH "MODEL_REJECT:[^\n]+" psp_rej "${combined_out}")

if("${host_align}" STREQUAL "" OR NOT "${host_align}" STREQUAL "${psp_align}")
    message(FATAL_ERROR "M13 aligned model parity mismatch!\nHOST: ${host_align}\nPSP:  ${psp_align}")
endif()
if("${host_odd}" STREQUAL "" OR NOT "${host_odd}" STREQUAL "${psp_odd}")
    message(FATAL_ERROR "M13 odd-address/landmark parity mismatch!\nHOST: ${host_odd}\nPSP:  ${psp_odd}")
endif()
if("${host_rej}" STREQUAL "" OR NOT "${host_rej}" STREQUAL "${psp_rej}")
    message(FATAL_ERROR "M13 rejection parity mismatch!\nHOST: ${host_rej}\nPSP:  ${psp_rej}")
endif()

message(STATUS "M13 PASS: Host and PSP parity verified (${host_align}; ${host_odd}; ${host_rej})")
