# M22 Renderer profile decision verification script
# Run from project root: cmake -P port/tests/M22.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/port/psp/ge_metrics.c"
    "${ROOT_DIR}/port/renderer-decision.md"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/port/psp/targets.cmake"
    "${ROOT_DIR}/port/psp/CMakeLists.txt"
    "${ROOT_DIR}/src/MacSrc/OpenGL.cc"
    "${ROOT_DIR}/src/GameSrc/frpipe.c"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
    "${ROOT_DIR}/.port/desktop/systemshock"
    "${ROOT_DIR}/.port/desktop/src/Libraries/lib3D_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/lib2D_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libGR_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libFIX_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libLG_LIB.a"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M22 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify shockolate_psp.map remains 100% native GE (zero GL/SDL/UI_LIB)
file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" map_txt)
foreach(unwanted "libGL.a" "libSDL2.a" "libpspvram.a" "libUI_LIB.a" "opengl_start_frame" "opengl_draw_tmap" "glBegin" "SDL_RenderClear")
    string(FIND "${map_txt}" "${unwanted}" u_idx)
    if(NOT u_idx EQUAL -1)
        message(FATAL_ERROR "M22 unexpected OpenGL/SDL/UI_LIB dependency in shockolate_psp.map: ${unwanted}")
    endif()
endforeach()
message(STATUS "M22 PASS: shockolate_psp.map confirms 100% native GE route")

# 3. Verify port/renderer-decision.md publishes required sections
file(READ "${ROOT_DIR}/port/renderer-decision.md" doc_txt)
foreach(doc_sec "GU_PSM_T8" "CPU16" "Draw-Bound" "Batch Experiment")
    string(TOLOWER "${doc_txt}" doc_low)
    string(TOLOWER "${doc_sec}" sec_low)
    string(FIND "${doc_low}" "${sec_low}" d_idx)
    if(d_idx EQUAL -1)
        message(FATAL_ERROR "M22 port/renderer-decision.md missing required section '${doc_sec}'")
    endif()
endforeach()

# 4. Compile and run host ge_metrics test against desktop 3D/2D/GR/FIX/LG + Shockolate fr*
set(HOST_DIR "${ROOT_DIR}/.port/tmp/M22_host")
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

set(GM_INC_FLAGS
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
        ${GM_INC_FLAGS}
        -include "${ROOT_DIR}/.port/psp/psp_shims/fr_precomp.h"
        ${FR_HOST_SRCS}
    WORKING_DIRECTORY "${HOST_DIR}"
    RESULT_VARIABLE rc_fr
    OUTPUT_VARIABLE out_fr
    ERROR_VARIABLE err_fr
)
if(NOT rc_fr EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M22 host fr* compile failed:\n${out_fr}\n${err_fr}")
endif()

file(GLOB FR_HOST_OBJS "${HOST_DIR}/*.o")

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing -Wall -Wextra -Werror
        -DSHOCKOLATE_GE_METRICS_HOST_MAIN
        ${GM_INC_FLAGS}
        "${ROOT_DIR}/port/psp/ge_metrics.c"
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
        -lm -o "${HOST_DIR}/host_ge_metrics_test"
    RESULT_VARIABLE rc_hm
    OUTPUT_VARIABLE out_hm
    ERROR_VARIABLE err_hm
)
if(NOT rc_hm EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M22 host ge_metrics compile failed:\n${out_hm}\n${err_hm}")
endif()

execute_process(
    COMMAND "${HOST_DIR}/host_ge_metrics_test"
    RESULT_VARIABLE rc_hr
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_DIR}")
if(NOT rc_hr EQUAL 0)
    message(FATAL_ERROR "M22 host ge_metrics test failed (${rc_hr}):\n${host_out}\n${host_err}")
endif()

# 5. Boot EBOOT.PBP in confined PPSSPPHeadless
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M22_memstick")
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
    message(FATAL_ERROR "M22 PPSSPPHeadless exited with ${rc_emu}\nOUT:\n${emu_out}\nERR:\n${emu_err}")
endif()

set(combined_out "${emu_out}\n${emu_err}")
foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m22"
    "AUDIO_TEST: PASS (0)"
    "GM_TIMING:"
    "GM_PROFILE:"
    "GE_METRICS_TEST: PASS (0)"
)
    string(FIND "${combined_out}" "${marker}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M22 missing marker '${marker}' in emulator output:\n${combined_out}")
    endif()
endforeach()

# 6. Verify exact structural parity on upload bytes, transitions, fallback equivalence, and incomplete-trace rejections
string(REGEX MATCH "GM_PROFILE:[^\n]+" host_prof "${host_out}")
string(REGEX MATCH "GM_PROFILE:[^\n]+" psp_prof "${combined_out}")
if("${host_prof}" STREQUAL "" OR NOT "${host_prof}" STREQUAL "${psp_prof}")
    message(FATAL_ERROR "M22 GM_PROFILE mismatch\nHOST: ${host_prof}\nPSP:  ${psp_prof}")
endif()

string(REGEX MATCH "GM_TIMING:[^\n]+" host_time "${host_out}")
string(REGEX MATCH "GM_TIMING:[^\n]+" psp_time "${combined_out}")
message(STATUS "M22 PASS: ${host_prof}")
message(STATUS "M22 HOST ${host_time}")
message(STATUS "M22 PSP  ${psp_time}")
