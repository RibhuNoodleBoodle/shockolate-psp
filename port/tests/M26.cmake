# M26 Memory and timing verification script
# Run from project root: cmake -P port/tests/M26.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/port/psp/metrics.c"
    "${ROOT_DIR}/port/benchmark.md"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/port/psp/targets.cmake"
    "${ROOT_DIR}/port/psp/CMakeLists.txt"
    "${ROOT_DIR}/src/GameSrc/cybmem.c"
    "${ROOT_DIR}/src/GameSrc/frsetup.c"
    "${ROOT_DIR}/src/Libraries/RES/Source/resload.c"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
    "${ROOT_DIR}/.port/desktop/systemshock"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M26 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify shockolate_psp.map native GE and static section envelope (<= 5 MiB)
file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" map_txt)
foreach(unwanted "libGL.a" "libSDL2.a" "libpspvram.a" "libUI_LIB.a" "opengl_start_frame" "opengl_draw_tmap" "glBegin" "SDL_RenderClear")
    string(FIND "${map_txt}" "${unwanted}" u_idx)
    if(NOT u_idx EQUAL -1)
        message(FATAL_ERROR "M26 unexpected OpenGL/SDL/UI_LIB dependency in shockolate_psp.map: ${unwanted}")
    endif()
endforeach()

execute_process(
    COMMAND "${ROOT_DIR}/.port/sdk/bin/psp-size" "${ROOT_DIR}/.port/psp/shockolate_psp"
    RESULT_VARIABLE rc_sz
    OUTPUT_VARIABLE sz_out
    ERROR_VARIABLE sz_err
)
if(NOT rc_sz EQUAL 0)
    message(FATAL_ERROR "M26 psp-size failed: ${sz_err}")
endif()
string(REGEX MATCH "[0-9]+[ \t]+[0-9]+[ \t]+[0-9]+[ \t]+([0-9]+)" _m "${sz_out}")
set(elf_dec "${CMAKE_MATCH_1}")
if(elf_dec GREATER 5242880)
    message(FATAL_ERROR "M26 static ELF+BSS size ${elf_dec} exceeds 5 MiB envelope!")
endif()
message(STATUS "M26 PASS: ELF static+BSS=${elf_dec} bytes (< 5 MiB budget), native map verified")

# 3. Compile and run host metrics test against desktop 3D/2D/GR/FIX/LG + Shockolate fr*
set(HOST_DIR "${ROOT_DIR}/.port/tmp/M26_host")
file(REMOVE_RECURSE "${HOST_DIR}")
file(MAKE_DIRECTORY "${HOST_DIR}")

set(FR_HOST_SRCS
    "${ROOT_DIR}/src/GameSrc/cone.c"
    "${ROOT_DIR}/src/GameSrc/frcamera.c"
    "${ROOT_DIR}/src/GameSrc/frclip.c"
    "${ROOT_DIR}/src/GameSrc/frcompil.c"
    "${ROOT_DIR}/src/GameSrc/frmain.c"
    "${ROOT_DIR}/src/GameSrc/frobj.c"
    "${ROOT_DIR}/src/GameSrc/frpipe.c"
    "${ROOT_DIR}/src/GameSrc/frpts.c"
    "${ROOT_DIR}/src/GameSrc/frsetup.c"
    "${ROOT_DIR}/src/GameSrc/frtables.c"
    "${ROOT_DIR}/src/GameSrc/frterr.c"
    "${ROOT_DIR}/src/GameSrc/frutil.c"
)

set(MET_INC_FLAGS
    "-I${ROOT_DIR}/.port/psp/psp_shims"
    "-I${ROOT_DIR}"
    "-I${ROOT_DIR}/src/Libraries/H"
    "-I${ROOT_DIR}/src/Libraries/LG/Source"
    "-I${ROOT_DIR}/src/Libraries/LG/Source/LOG/src"
    "-I${ROOT_DIR}/src/Libraries/FIX/Source"
    "-I${ROOT_DIR}/src/Libraries/2D/Source"
    "-I${ROOT_DIR}/src/Libraries/2D/Source/GR"
    "-I${ROOT_DIR}/src/Libraries/3D/Source"
    "-I${ROOT_DIR}/src/Libraries/DSTRUCT/Source"
    "-I${ROOT_DIR}/src/Libraries/RES/Source"
    "-I${ROOT_DIR}/src/Libraries/UI/Source"
    "-I${ROOT_DIR}/src/Libraries/RND/Source"
    "-I${ROOT_DIR}/src/Libraries/INPUT/Source"
    "-I${ROOT_DIR}/src/Libraries/PALETTE/Source"
    "-I${ROOT_DIR}/src/Libraries/EDMS/Source"
    "-I${ROOT_DIR}/src/Libraries/VOX/Source"
    "-I${ROOT_DIR}/src/GameSrc/Headers"
)

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing -c
        ${MET_INC_FLAGS}
        -include "${ROOT_DIR}/.port/psp/psp_shims/fr_precomp.h"
        ${FR_HOST_SRCS}
    WORKING_DIRECTORY "${HOST_DIR}"
    RESULT_VARIABLE rc_fr
    OUTPUT_VARIABLE out_fr
    ERROR_VARIABLE err_fr
)
if(NOT rc_fr EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M26 host fr* compile failed:\n${out_fr}\n${err_fr}")
endif()

file(GLOB FR_HOST_OBJS "${HOST_DIR}/*.o")

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing -Wall -Wextra -Werror
        -DSHOCKOLATE_METRICS_HOST_MAIN
        ${MET_INC_FLAGS}
        "${ROOT_DIR}/port/psp/metrics.c"
        "${ROOT_DIR}/port/psp/scene.c"
        "${ROOT_DIR}/port/psp/canvas.c"
        "${ROOT_DIR}/port/psp/present.c"
        "${ROOT_DIR}/port/psp/ge.c"
        "${ROOT_DIR}/port/pointer.c"
        "${ROOT_DIR}/port/pad.c"
        ${FR_HOST_OBJS}
        "${ROOT_DIR}/.port/desktop/src/Libraries/lib3D_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/lib2D_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libGR_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libFIX_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libLG_LIB.a"
        -lm -o "${HOST_DIR}/host_metrics_test"
    RESULT_VARIABLE rc_hm
    OUTPUT_VARIABLE out_hm
    ERROR_VARIABLE err_hm
)
if(NOT rc_hm EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M26 host metrics build failed:\n${out_hm}\n${err_hm}")
endif()

execute_process(
    COMMAND "${HOST_DIR}/host_metrics_test"
    RESULT_VARIABLE rc_hr
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_DIR}")
if(NOT rc_hr EQUAL 0)
    message(FATAL_ERROR "M26 host metrics test failed (${rc_hr}):\n${host_out}\n${err_err}")
endif()

# 4. Boot EBOOT.PBP in confined PPSSPPHeadless
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M26_memstick")
file(REMOVE_RECURSE "${MEMSTICK_DIR}")
file(MAKE_DIRECTORY "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/DATA")
file(COPY_FILE "${ROOT_DIR}/.port/psp/EBOOT.PBP" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP")
if(EXISTS "${ROOT_DIR}/game/SSHOCK/DATA/ARCHIVE.DAT")
    file(COPY_FILE "${ROOT_DIR}/game/SSHOCK/DATA/ARCHIVE.DAT" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/DATA/ARCHIVE.DAT")
endif()
if(EXISTS "${ROOT_DIR}/game/SSHOCK/DATA/CURRSAVE.DAT")
    file(COPY_FILE "${ROOT_DIR}/game/SSHOCK/DATA/CURRSAVE.DAT" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/DATA/CURRSAVE.DAT")
endif()

execute_process(
    COMMAND "${ROOT_DIR}/.port/ppsspp/app/bin/PPSSPPHeadless"
        "--memstick=${MEMSTICK_DIR}"
        "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP"
    RESULT_VARIABLE rc_emu
    OUTPUT_VARIABLE emu_out
    ERROR_VARIABLE emu_err
    TIMEOUT 30
)
file(REMOVE_RECURSE "${MEMSTICK_DIR}")

if(NOT rc_emu EQUAL 0)
    message(FATAL_ERROR "M26 PPSSPPHeadless exited with ${rc_emu}\nOUT:\n${emu_out}\nERR:\n${emu_err}")
endif()

set(combined_out "${emu_out}\n${emu_err}")
foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m26"
    "STORAGE_TEST: PASS (0)"
    "MET_MEM:"
    "MET_FIX:"
    "MET_PCT:"
    "METRICS_TEST: PASS (0)"
)
    string(FIND "${combined_out}" "${marker}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M26 missing marker '${marker}' in emulator output:\n${combined_out}")
    endif()
endforeach()

# 5. Verify exact host-vs-PSP parity on allocation fix & CRC (MET_FIX:)
string(REGEX MATCH "MET_FIX:[^\n]+" host_fix "${host_out}")
string(REGEX MATCH "MET_FIX:[^\n]+" psp_fix "${combined_out}")
if("${host_fix}" STREQUAL "" OR NOT "${host_fix}" STREQUAL "${psp_fix}")
    message(FATAL_ERROR "M26 MET_FIX parity mismatch\nHOST: ${host_fix}\nPSP:  ${psp_fix}")
endif()

string(REGEX MATCH "MET_MEM:[^\n]+" psp_mem "${combined_out}")
string(REGEX MATCH "MET_PCT:[^\n]+" host_pct "${host_out}")
string(REGEX MATCH "MET_PCT:[^\n]+" psp_pct "${combined_out}")
message(STATUS "M26 PASS: ${host_fix}; ${psp_mem}")
message(STATUS "M26 HOST ${host_pct}")
message(STATUS "M26 PSP  ${psp_pct}")
