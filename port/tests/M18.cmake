# M18 Gameplay integration verification script
# Run from project root: cmake -P port/tests/M18.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/port/psp/play.c"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/src/GameSrc/mainloop.c"
    "${ROOT_DIR}/port/psp/targets.cmake"
    "${ROOT_DIR}/port/psp/CMakeLists.txt"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
    "${ROOT_DIR}/.port/psp/psp_shims/OpenGL.h"
    "${ROOT_DIR}/.port/psp/psp_shims/fr_precomp.h"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libEDMS_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libFIXPP_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/lib3D_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/lib2D_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libGR_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libFIX_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libLG_LIB.a"
    "${ROOT_DIR}/game/SSHOCK/DATA/ARCHIVE.DAT"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M18 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify shockolate_psp.map remains 100% native (zero libGL/libSDL2/libpspvram/opengl_*)
file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" map_txt)
foreach(unwanted "libGL.a" "libSDL2.a" "libpspvram.a" "opengl_start_frame" "opengl_draw_tmap" "glBegin" "SDL_RenderClear")
    string(FIND "${map_txt}" "${unwanted}" u_idx)
    if(NOT u_idx EQUAL -1)
        message(FATAL_ERROR "M18 unexpected OpenGL/SDL dependency in shockolate_psp.map: ${unwanted}")
    endif()
endforeach()
message(STATUS "M18 PASS: shockolate_psp.map confirms 100% native GE + mainloop + play integration")

# 3. Compile and run host play test against desktop libEDMS_LIB.a + libFIXPP_LIB.a + mainloop.c
set(HOST_DIR "${ROOT_DIR}/.port/tmp/M18_host")
file(REMOVE_RECURSE "${HOST_DIR}")
file(MAKE_DIRECTORY "${HOST_DIR}")

set(PLAY_HOST_C_SRCS
    "${ROOT_DIR}/src/GameSrc/archiveformat.c"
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
    "${ROOT_DIR}/src/GameSrc/gametime.c"
    "${ROOT_DIR}/src/GameSrc/pathfind.c"
    "${ROOT_DIR}/src/GameSrc/tfdirect.c"
    "${ROOT_DIR}/src/GameSrc/tfutil.c"
    "${ROOT_DIR}/src/Libraries/DSTRUCT/Source/pqueue.c"
)

set(PLAY_PORT_C_SRCS
    "${ROOT_DIR}/port/psp/play.c"
    "${ROOT_DIR}/port/psp/simulation.c"
    "${ROOT_DIR}/port/psp/world.c"
    "${ROOT_DIR}/port/psp/scene.c"
    "${ROOT_DIR}/port/psp/resources.c"
    "${ROOT_DIR}/port/psp/paths.c"
    "${ROOT_DIR}/port/psp/canvas.c"
    "${ROOT_DIR}/port/psp/present.c"
    "${ROOT_DIR}/port/psp/ge.c"
    "${ROOT_DIR}/port/pointer.c"
    "${ROOT_DIR}/port/pad.c"
)

set(PLAY_INC_FLAGS
    "-I${ROOT_DIR}/.port/psp/psp_shims"
    "-I${ROOT_DIR}"
    "-I${ROOT_DIR}/src/Libraries/H"
    "-I${ROOT_DIR}/src/Libraries/LG/Source"
    "-I${ROOT_DIR}/src/Libraries/LG/Source/LOG/src"
    "-I${ROOT_DIR}/src/Libraries/FIX/Source"
    "-I${ROOT_DIR}/src/Libraries/FIXPP/Source"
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
    "-I${ROOT_DIR}/src/Libraries/EDMS/Source/MODELS"
    "-I${ROOT_DIR}/src/Libraries/VOX/Source"
    "-I${ROOT_DIR}/src/GameSrc/Headers"
    "-I${ROOT_DIR}/src/MacSrc"
    "-I/usr/include/SDL2"
)

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing -c
        ${PLAY_INC_FLAGS}
        -include "${ROOT_DIR}/.port/psp/psp_shims/actors_precomp.h"
        ${PLAY_HOST_C_SRCS}
    WORKING_DIRECTORY "${HOST_DIR}"
    RESULT_VARIABLE rc_c1
    OUTPUT_VARIABLE out_c1
    ERROR_VARIABLE err_c1
)
if(NOT rc_c1 EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M18 host C game compile failed:\n${out_c1}\n${err_c1}")
endif()

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing -DSHOCKOLATE_PSP_MAINLOOP=1 -c
        ${PLAY_INC_FLAGS}
        -include "${ROOT_DIR}/.port/psp/psp_shims/fr_precomp.h"
        "${ROOT_DIR}/src/GameSrc/mainloop.c"
    WORKING_DIRECTORY "${HOST_DIR}"
    RESULT_VARIABLE rc_ml
    OUTPUT_VARIABLE out_ml
    ERROR_VARIABLE err_ml
)
if(NOT rc_ml EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M18 host mainloop.c compile failed:\n${out_ml}\n${err_ml}")
endif()

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing -Wall -Wextra -Werror
        -DSHOCKOLATE_PLAY_HOST_MAIN -c
        ${PLAY_INC_FLAGS}
        ${PLAY_PORT_C_SRCS}
    WORKING_DIRECTORY "${HOST_DIR}"
    RESULT_VARIABLE rc_c2
    OUTPUT_VARIABLE out_c2
    ERROR_VARIABLE err_c2
)
if(NOT rc_c2 EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M18 host C port compile failed:\n${out_c2}\n${err_c2}")
endif()

file(GLOB HOST_OBJS "${HOST_DIR}/*.o")

execute_process(
    COMMAND g++ -std=c++11 -fsigned-char -fno-strict-aliasing -fno-exceptions -fno-rtti
        -D__STDC_LIMIT_MACROS -Wall -Wextra -Werror
        ${PLAY_INC_FLAGS}
        "${ROOT_DIR}/port/psp/actors.cpp"
        ${HOST_OBJS}
        "${ROOT_DIR}/.port/desktop/src/Libraries/libEDMS_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libFIXPP_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/lib3D_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/lib2D_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libGR_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libFIX_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libLG_LIB.a"
        -lm -o "${HOST_DIR}/host_play_test"
    RESULT_VARIABLE rc_hp
    OUTPUT_VARIABLE out_hp
    ERROR_VARIABLE err_hp
)
if(NOT rc_hp EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M18 host play link failed:\n${out_hp}\n${err_hp}")
endif()

execute_process(
    COMMAND "${HOST_DIR}/host_play_test" "${ROOT_DIR}/game/SSHOCK"
    RESULT_VARIABLE rc_hr
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_DIR}")
if(NOT rc_hr EQUAL 0)
    message(FATAL_ERROR "M18 host play test failed (${rc_hr}):\n${host_out}\n${host_err}")
endif()

# 4. Boot EBOOT.PBP in confined PPSSPPHeadless with private ARCHIVE.DAT mounted
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M18_memstick")
file(REMOVE_RECURSE "${MEMSTICK_DIR}")
file(MAKE_DIRECTORY "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/DATA")
file(COPY_FILE "${ROOT_DIR}/.port/psp/EBOOT.PBP" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP")
file(COPY_FILE "${ROOT_DIR}/game/SSHOCK/DATA/ARCHIVE.DAT" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/DATA/ARCHIVE.DAT")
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
    message(FATAL_ERROR "M18 PPSSPPHeadless exited with ${rc_emu}\nOUT:\n${emu_out}\nERR:\n${emu_err}")
endif()

set(combined_out "${emu_out}\n${emu_err}")
foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m18"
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
    "WORLD_TEST: PASS (0)"
    "SIM_TEST: PASS (0)"
    "ACTORS_TEST: PASS (0)"
    "PLAY_MODE: LIVE_L1"
    "PLAY_TEST: PASS (0)"
)
    string(FIND "${combined_out}" "${marker}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M18 missing marker '${marker}' in emulator output:\n${combined_out}")
    endif()
endforeach()

# 5. Verify exact host-vs-PSP parity across mode dispatch, single pump, SDLDraw & all 11 gameplay cases
foreach(tag "PLAY_MODE:" "PLAY_ACTIONS:")
    string(REGEX MATCH "${tag}[^\n]+" host_line "${host_out}")
    string(REGEX MATCH "${tag}[^\n]+" psp_line "${combined_out}")
    if("${host_line}" STREQUAL "" OR NOT "${host_line}" STREQUAL "${psp_line}")
        message(FATAL_ERROR "M18 parity mismatch for ${tag}\nHOST: ${host_line}\nPSP:  ${psp_line}")
    endif()
endforeach()

string(REGEX MATCH "PLAY_MODE:[^\n]+" verified_mode "${host_out}")
string(REGEX MATCH "PLAY_ACTIONS:[^\n]+" verified_acts "${host_out}")
message(STATUS "M18 PASS: Host and PSP parity verified (${verified_mode}; ${verified_acts})")
