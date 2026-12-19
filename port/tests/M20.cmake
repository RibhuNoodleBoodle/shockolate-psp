# M20 Mini-games and text verification script
# Run from project root: cmake -P port/tests/M20.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/src/GameSrc/mfdgames.c"
    "${ROOT_DIR}/src/GameSrc/gamewrap.c"
    "${ROOT_DIR}/port/psp/minigame.c"
    "${ROOT_DIR}/port/psp/text.c"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/port/psp/targets.cmake"
    "${ROOT_DIR}/port/psp/CMakeLists.txt"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
    "${ROOT_DIR}/.port/desktop/systemshock"
    "${ROOT_DIR}/.port/desktop/libGAME_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/lib2D_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libGR_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libFIX_LIB.a"
    "${ROOT_DIR}/.port/desktop/src/Libraries/libLG_LIB.a"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M20 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify shockolate_psp.map remains 100% native GE (zero GL/SDL/UI_LIB)
file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" map_txt)
foreach(unwanted "libGL.a" "libSDL2.a" "libpspvram.a" "libUI_LIB.a" "opengl_start_frame" "opengl_draw_tmap" "glBegin" "SDL_RenderClear")
    string(FIND "${map_txt}" "${unwanted}" u_idx)
    if(NOT u_idx EQUAL -1)
        message(FATAL_ERROR "M20 unexpected OpenGL/SDL/UI_LIB dependency in shockolate_psp.map: ${unwanted}")
    endif()
endforeach()
message(STATUS "M20 PASS: shockolate_psp.map confirms 100% native GE + pure-native M20 minigames/text")

# 3. Verify extracted helpers exist in desktop libGAME_LIB.a (mfdgames.c)
execute_process(
    COMMAND nm -g --defined-only "${ROOT_DIR}/.port/desktop/libGAME_LIB.a"
    RESULT_VARIABLE rc_nm
    OUTPUT_VARIABLE nm_out
    ERROR_VARIABLE nm_err
)
if(NOT rc_nm EQUAL 0)
    message(FATAL_ERROR "M20 nm on libGAME_LIB.a failed: ${nm_err}")
endif()
foreach(sym "mfd_games_enter_menu" "mfd_games_stop_to_menu" "mfd_games_split_modified_click")
    string(FIND "${nm_out}" "${sym}" s_idx)
    if(s_idx EQUAL -1)
        message(FATAL_ERROR "M20 missing extracted mfdgames.c symbol '${sym}' in libGAME_LIB.a")
    endif()
endforeach()

# 4. Compile and run host minigame + text test against desktop 2D_LIB/GR_LIB/FIX_LIB/LG_LIB
set(HOST_DIR "${ROOT_DIR}/.port/tmp/M20_host")
file(REMOVE_RECURSE "${HOST_DIR}")
file(MAKE_DIRECTORY "${HOST_DIR}")

set(M20_PORT_C_SRCS
    "${ROOT_DIR}/port/psp/minigame.c"
    "${ROOT_DIR}/port/psp/text.c"
    "${ROOT_DIR}/port/psp/canvas.c"
    "${ROOT_DIR}/port/psp/present.c"
    "${ROOT_DIR}/port/psp/ge.c"
    "${ROOT_DIR}/port/pointer.c"
    "${ROOT_DIR}/port/pad.c"
)

set(M20_INC_FLAGS
    "-I${ROOT_DIR}"
    "-I${ROOT_DIR}/src/Libraries/H"
    "-I${ROOT_DIR}/src/Libraries/LG/Source"
    "-I${ROOT_DIR}/src/Libraries/LG/Source/LOG/src"
    "-I${ROOT_DIR}/src/Libraries/FIX/Source"
    "-I${ROOT_DIR}/src/Libraries/2D/Source"
    "-I${ROOT_DIR}/src/Libraries/2D/Source/GR"
    "-I${ROOT_DIR}/src/Libraries/RND/Source"
    "-I${ROOT_DIR}/src/Libraries/PALETTE/Source"
)

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing -Wall -Wextra -Werror
        -DSHOCKOLATE_M20_HOST_MAIN
        ${M20_INC_FLAGS}
        ${M20_PORT_C_SRCS}
        "${ROOT_DIR}/.port/desktop/src/Libraries/lib2D_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libGR_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libFIX_LIB.a"
        "${ROOT_DIR}/.port/desktop/src/Libraries/libLG_LIB.a"
        -lm -o "${HOST_DIR}/host_m20_test"
    RESULT_VARIABLE rc_hm
    OUTPUT_VARIABLE out_hm
    ERROR_VARIABLE err_hm
)
if(NOT rc_hm EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M20 host build failed:\n${out_hm}\n${err_hm}")
endif()

execute_process(
    COMMAND "${HOST_DIR}/host_m20_test"
    RESULT_VARIABLE rc_hr
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_DIR}")
if(NOT rc_hr EQUAL 0)
    message(FATAL_ERROR "M20 host test failed (${rc_hr}):\n${host_out}\n${host_err}")
endif()

# 5. Boot EBOOT.PBP in confined PPSSPPHeadless
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M20_memstick")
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
    message(FATAL_ERROR "M20 PPSSPPHeadless exited with ${rc_emu}\nOUT:\n${emu_out}\nERR:\n${emu_err}")
endif()

set(combined_out "${emu_out}\n${emu_err}")
foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m20"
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
    "MENU_TEST: PASS (0)"
    "MG_PONG:"
    "MG_CTRL:"
    "MINIGAME_TEST: PASS (0)"
    "TEXT_FIELDS:"
    "TEXT_TEST: PASS (0)"
)
    string(FIND "${combined_out}" "${marker}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M20 missing marker '${marker}' in emulator output:\n${combined_out}")
    endif()
endforeach()

# 6. Verify exact host-vs-PSP parity across Pong physics, Triangle mod-click, Circle stop-once, full-length text accept/cancel & overflow guards
foreach(tag "MG_PONG:" "MG_CTRL:" "TEXT_FIELDS:")
    string(REGEX MATCH "${tag}[^\n]+" host_line "${host_out}")
    string(REGEX MATCH "${tag}[^\n]+" psp_line "${combined_out}")
    if("${host_line}" STREQUAL "" OR NOT "${host_line}" STREQUAL "${psp_line}")
        message(FATAL_ERROR "M20 parity mismatch for ${tag}\nHOST: ${host_line}\nPSP:  ${psp_line}")
    endif()
endforeach()

string(REGEX MATCH "MG_PONG:[^\n]+" verified_pong "${host_out}")
string(REGEX MATCH "MG_CTRL:[^\n]+" verified_ctrl "${host_out}")
string(REGEX MATCH "TEXT_FIELDS:[^\n]+" verified_txt "${host_out}")
message(STATUS "M20 PASS: Host and PSP parity verified (${verified_pong}; ${verified_ctrl}; ${verified_txt})")
