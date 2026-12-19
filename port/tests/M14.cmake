# M14 World frame verification script
# Run from project root: cmake -P port/tests/M14.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/port/psp/scene.h"
    "${ROOT_DIR}/port/psp/scene.c"
    "${ROOT_DIR}/port/psp/targets.cmake"
    "${ROOT_DIR}/port/psp/CMakeLists.txt"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
    "${ROOT_DIR}/.port/psp/psp_shims/OpenGL.h"
    "${ROOT_DIR}/.port/psp/psp_shims/fr_precomp.h"
    "${ROOT_DIR}/.port/desktop/src/Libraries/lib3D_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/lib2D_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libGR_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libFIX_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libLG_LIB.a"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M14 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Hidden GL dependency check: verify shockolate_psp.map has ZERO libGL / libSDL2 / libpspvram / opengl_*
file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" map_txt)
foreach(unwanted "libGL.a" "libSDL2.a" "libpspvram.a" "opengl_start_frame" "opengl_draw_tmap" "glBegin")
    string(FIND "${map_txt}" "${unwanted}" u_idx)
    if(NOT u_idx EQUAL -1)
        message(FATAL_ERROR "M14 unexpected OpenGL/SDL dependency in shockolate_psp.map: ${unwanted}")
    endif()
endforeach()
message(STATUS "M14 PASS: shockolate_psp.map confirms zero OpenGL/SDL/VRAM dependencies (100% native GE + fr*)")

# 3. Compile and run host world frame test against desktop 3D/2D/GR/FIX/LG + Shockolate fr* traversal
set(HOST_DIR "${ROOT_DIR}/.port/tmp/M14_host")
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

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing -c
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
        -include "${ROOT_DIR}/.port/psp/psp_shims/fr_precomp.h"
        ${FR_HOST_SRCS}
    WORKING_DIRECTORY "${HOST_DIR}"
    RESULT_VARIABLE rc_fr
    OUTPUT_VARIABLE out_fr
    ERROR_VARIABLE err_fr
)
if(NOT rc_fr EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M14 host fr* compile failed:\n${out_fr}\n${err_fr}")
endif()

file(GLOB FR_HOST_OBJS "${HOST_DIR}/*.o")

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing -Wall -Wextra -Werror
        -DSHOCKOLATE_SCENE_HOST_MAIN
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
        -lm -o "${HOST_DIR}/host_scene_test"
    RESULT_VARIABLE rc_hs
    OUTPUT_VARIABLE out_hs
    ERROR_VARIABLE err_hs
)
if(NOT rc_hs EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M14 host scene compile failed:\n${out_hs}\n${err_hs}")
endif()

execute_process(
    COMMAND "${HOST_DIR}/host_scene_test"
    RESULT_VARIABLE rc_hr
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_DIR}")
if(NOT rc_hr EQUAL 0)
    message(FATAL_ERROR "M14 host scene test failed (${rc_hr}):\n${host_out}\n${host_err}")
endif()

# 4. Boot EBOOT.PBP in confined PPSSPPHeadless
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M14_memstick")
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
    message(FATAL_ERROR "M14 PPSSPPHeadless exited with ${rc_emu}\nOUT:\n${emu_out}\nERR:\n${emu_err}")
endif()

set(combined_out "${emu_out}\n${emu_err}")
foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m14"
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
    "SCENE_TEST: PASS (0)"
)
    string(FIND "${combined_out}" "${marker}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M14 missing marker '${marker}' in emulator output:\n${combined_out}")
    endif()
endforeach()

# 5. Verify exact host-vs-PSP parity across static room, yaw, HUD, overlap inset, palette SFX, and GE output
string(REGEX MATCH "SCENE_ROOM:[^\n]+" host_room "${host_out}")
string(REGEX MATCH "SCENE_SFX:[^\n]+" host_sfx "${host_out}")
string(REGEX MATCH "SCENE_ROOM:[^\n]+" psp_room "${combined_out}")
string(REGEX MATCH "SCENE_SFX:[^\n]+" psp_sfx "${combined_out}")

if("${host_room}" STREQUAL "" OR NOT "${host_room}" STREQUAL "${psp_room}")
    message(FATAL_ERROR "M14 room/overlap/HUD parity mismatch!\nHOST: ${host_room}\nPSP:  ${psp_room}")
endif()
if("${host_sfx}" STREQUAL "" OR NOT "${host_sfx}" STREQUAL "${psp_sfx}")
    message(FATAL_ERROR "M14 SFX/camera/GE parity mismatch!\nHOST: ${host_sfx}\nPSP:  ${psp_sfx}")
endif()

message(STATUS "M14 PASS: Host and PSP parity verified (${host_room}; ${host_sfx})")
