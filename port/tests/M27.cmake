# M27 Campaign regression verification script
# Run from project root: cmake -P port/tests/M27.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/port/campaign.md"
    "${ROOT_DIR}/port/tests/campaign.tsv"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/port/psp/targets.cmake"
    "${ROOT_DIR}/port/psp/CMakeLists.txt"
    "${ROOT_DIR}/src/GameSrc/mainloop.c"
    "${ROOT_DIR}/src/GameSrc/gamewrap.c"
    "${ROOT_DIR}/src/GameSrc/cyber.c"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
    "${ROOT_DIR}/.port/desktop/systemshock"
    "${ROOT_DIR}/game/SSHOCK/DATA/ARCHIVE.DAT"
    "${ROOT_DIR}/game/SSHOCK/DATA/CURRSAVE.DAT"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M27 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify campaign.tsv contains all 7 stages
file(READ "${ROOT_DIR}/port/tests/campaign.tsv" tsv_txt)
foreach(st
    "01_new_game"
    "02_hack_keypad"
    "03_level_return"
    "04_cyberspace"
    "05_late_scripted"
    "06_death_corrupt_reload"
    "07_end_restart"
)
    string(FIND "${tsv_txt}" "${st}" s_idx)
    if(s_idx EQUAL -1)
        message(FATAL_ERROR "M27 campaign.tsv missing required stage '${st}'")
    endif()
endforeach()

# 3. Verify shockolate_psp.map remains 100% native GE
file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" map_txt)
foreach(unwanted "libGL.a" "libSDL2.a" "libpspvram.a" "libUI_LIB.a" "opengl_start_frame" "opengl_draw_tmap" "glBegin" "SDL_RenderClear")
    string(FIND "${map_txt}" "${unwanted}" u_idx)
    if(NOT u_idx EQUAL -1)
        message(FATAL_ERROR "M27 unexpected OpenGL/SDL/UI_LIB dependency in shockolate_psp.map: ${unwanted}")
    endif()
endforeach()
message(STATUS "M27 PASS: campaign.tsv complete and shockolate_psp.map confirms 100% native GE")

# 4. Compile and run host campaign regression binary
set(HOST_DIR "${ROOT_DIR}/.port/tmp/M27_host")
file(REMOVE_RECURSE "${HOST_DIR}")
file(MAKE_DIRECTORY "${HOST_DIR}")

set(FR_HOST_SRCS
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
)

set(CAMP_INC_FLAGS
    "-I${ROOT_DIR}/.port/psp/psp_shims"
    "-I${ROOT_DIR}"
    "-I${ROOT_DIR}/.port/psp/generated"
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
        ${CAMP_INC_FLAGS}
        -include "${ROOT_DIR}/.port/psp/psp_shims/fr_precomp.h"
        ${FR_HOST_SRCS}
    WORKING_DIRECTORY "${HOST_DIR}"
    RESULT_VARIABLE rc_fr
    OUTPUT_VARIABLE out_fr
    ERROR_VARIABLE err_fr
)
if(NOT rc_fr EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M27 host fr* compile failed:\n${out_fr}\n${err_fr}")
endif()

file(GLOB FR_HOST_OBJS "${HOST_DIR}/*.o")

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing -Wall -Wextra -Werror
        -DSHOCKOLATE_CAMPAIGN_HOST_MAIN
        ${CAMP_INC_FLAGS}
        -include "${ROOT_DIR}/.port/psp/psp_shims/fr_precomp.h"
        "${ROOT_DIR}/port/psp/main.c"
        "${ROOT_DIR}/port/psp/storage.c"
        "${ROOT_DIR}/port/psp/stream.c"
        "${ROOT_DIR}/port/psp/audio.c"
        "${ROOT_DIR}/port/psp/world.c"
        "${ROOT_DIR}/port/psp/scene.c"
        "${ROOT_DIR}/port/psp/resources.c"
        "${ROOT_DIR}/port/psp/paths.c"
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
        -lm -o "${HOST_DIR}/host_campaign_test"
    RESULT_VARIABLE rc_hc
    OUTPUT_VARIABLE out_hc
    ERROR_VARIABLE err_hc
)
if(NOT rc_hc EQUAL 0)
    file(REMOVE_RECURSE "${HOST_DIR}")
    message(FATAL_ERROR "M27 host campaign build failed:\n${out_hc}\n${err_hc}")
endif()

execute_process(
    COMMAND "${HOST_DIR}/host_campaign_test" "${ROOT_DIR}/game/SSHOCK" "${HOST_DIR}/w"
    RESULT_VARIABLE rc_hr
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_DIR}")
if(NOT rc_hr EQUAL 0)
    message(FATAL_ERROR "M27 host campaign test failed (${rc_hr}):\n${host_out}\n${host_err}")
endif()

# 5. Boot EBOOT.PBP in confined PPSSPPHeadless with real ARCHIVE.DAT + CURRSAVE.DAT
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M27_memstick")
file(REMOVE_RECURSE "${MEMSTICK_DIR}")
file(MAKE_DIRECTORY "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/DATA")
file(COPY_FILE "${ROOT_DIR}/.port/psp/EBOOT.PBP" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP")
file(COPY_FILE "${ROOT_DIR}/game/SSHOCK/DATA/ARCHIVE.DAT" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/DATA/ARCHIVE.DAT")
file(COPY_FILE "${ROOT_DIR}/game/SSHOCK/DATA/CURRSAVE.DAT" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/DATA/CURRSAVE.DAT")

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
    message(FATAL_ERROR "M27 PPSSPPHeadless exited with ${rc_emu}\nOUT:\n${emu_out}\nERR:\n${emu_err}")
endif()

set(combined_out "${emu_out}\n${emu_err}")
foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m27"
    "METRICS_TEST: PASS (0)"
    "CAMP_RUN:"
    "CAMP_CHECK:"
    "CAMP_TEST: PASS (0)"
)
    string(FIND "${combined_out}" "${marker}" idx)
    if(idx EQUAL -1)
        message(FATAL_ERROR "M27 missing marker '${marker}' in emulator output:\n${combined_out}")
    endif()
endforeach()

# 6. Verify exact host-vs-PSP parity across all 7 campaign regression stages & corrupted slot rejection
foreach(tag "CAMP_RUN:" "CAMP_CHECK:")
    string(REGEX MATCH "${tag}[^\n]+" host_line "${host_out}")
    string(REGEX MATCH "${tag}[^\n]+" psp_line "${combined_out}")
    if("${host_line}" STREQUAL "" OR NOT "${host_line}" STREQUAL "${psp_line}")
        message(FATAL_ERROR "M27 parity mismatch for ${tag}\nHOST: ${host_line}\nPSP:  ${psp_line}")
    endif()
endforeach()

string(REGEX MATCH "CAMP_RUN:[^\n]+" verified_run "${host_out}")
string(REGEX MATCH "CAMP_CHECK:[^\n]+" verified_chk "${host_out}")
message(STATUS "M27 PASS: Host and PSP parity verified (${verified_run}; ${verified_chk})")
