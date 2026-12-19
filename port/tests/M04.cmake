# M04 SDL2 compatibility verification script
# Run from project root: cmake -P port/tests/M04.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required deliverables and build outputs
foreach(req_file
    "${ROOT_DIR}/port/psp/sdl_probe.c"
    "${ROOT_DIR}/port/services.md"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
    "${ROOT_DIR}/.port/psp/vprobe/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/sdl_video_probe.map"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M04 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify no SDL3 linkage and check GU symbol presence in isolated video probe map
foreach(map_file
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
    "${ROOT_DIR}/.port/psp/sdl_video_probe.map"
)
    file(READ "${map_file}" map_txt)
    string(TOLOWER "${map_txt}" map_lower)
    string(FIND "${map_lower}" "sdl3" sdl3_idx)
    if(NOT sdl3_idx EQUAL -1)
        message(FATAL_ERROR "M04 unexpected SDL3 reference in ${map_file}")
    endif()
    foreach(host_path "/usr/lib" "/lib/x86_64-linux-gnu")
        string(FIND "${map_txt}" "${host_path}" leak_idx)
        if(NOT leak_idx EQUAL -1)
            message(FATAL_ERROR "M04 host linker leakage in ${map_file}: ${host_path}")
        endif()
    endforeach()
endforeach()

file(READ "${ROOT_DIR}/.port/psp/sdl_video_probe.map" vmap_txt)
string(FIND "${vmap_txt}" "sceGuInit" gu_idx)
if(gu_idx EQUAL -1)
    message(FATAL_ERROR "M04 expected sceGuInit in sdl_video_probe.map confirming GU claim risk")
endif()
message(STATUS "M04 PASS: Zero SDL3 linkage and isolated video GU claim confirmed in map")

# 3. Boot non-video EBOOT.PBP in confined PPSSPPHeadless
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M04_memstick")
file(REMOVE_RECURSE "${MEMSTICK_DIR}")
file(MAKE_DIRECTORY "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE")
file(MAKE_DIRECTORY "${MEMSTICK_DIR}/PSP/GAME/VPROBE")
file(COPY_FILE "${ROOT_DIR}/.port/psp/EBOOT.PBP" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP")
file(COPY_FILE "${ROOT_DIR}/.port/psp/vprobe/EBOOT.PBP" "${MEMSTICK_DIR}/PSP/GAME/VPROBE/EBOOT.PBP")

execute_process(
    COMMAND "${ROOT_DIR}/.port/ppsspp/app/bin/PPSSPPHeadless"
        "--memstick=${MEMSTICK_DIR}"
        "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP"
    RESULT_VARIABLE rc_nv
    OUTPUT_VARIABLE out_nv
    ERROR_VARIABLE err_nv
)
if(NOT rc_nv EQUAL 0)
    file(REMOVE_RECURSE "${MEMSTICK_DIR}")
    message(FATAL_ERROR "M04 non-video probe failed (${rc_nv}):\n${out_nv}\n${err_nv}")
endif()

foreach(marker
    "BUILD_ID: shockolate-psp-0.7.8-m04"
    "ABI_PROBE: PASS (0)"
    "SDL_VER: compiled=2.32.10 linked=2.32.10"
    "SDL_TIMER: OK"
    "SDL_JOYSTICK: OK"
    "SDL_AUDIO: drv=psp open=OK"
    "SDL_SURFACE8: OK"
    "SDL_THREAD: OK"
    "SDL_FAIL_UNWIND: OK"
    "SDL_UNWIND_CLEAN: OK (was_init=0x0)"
    "SDL_NONVIDEO_PROBE: PASS (0)"
)
    string(FIND "${out_nv}" "${marker}" m_idx)
    if(m_idx EQUAL -1)
        file(REMOVE_RECURSE "${MEMSTICK_DIR}")
        message(FATAL_ERROR "M04 non-video output missing '${marker}':\n${out_nv}")
    endif()
endforeach()
message(STATUS "M04 PASS: Non-video SDL2 probe measured all services, unwound failures, and returned to hello")

# 4. Boot isolated video probe in confined PPSSPPHeadless
execute_process(
    COMMAND "${ROOT_DIR}/.port/ppsspp/app/bin/PPSSPPHeadless"
        "--memstick=${MEMSTICK_DIR}"
        "${MEMSTICK_DIR}/PSP/GAME/VPROBE/EBOOT.PBP"
    RESULT_VARIABLE rc_vid
    OUTPUT_VARIABLE out_vid
    ERROR_VARIABLE err_vid
)
file(REMOVE_RECURSE "${MEMSTICK_DIR}")
if(NOT rc_vid EQUAL 0)
    message(FATAL_ERROR "M04 video probe failed (${rc_vid}):\n${out_vid}\n${err_vid}")
endif()

foreach(vmarker
    "SDL_VIDEO_DRIVERS("
    "SDL_VIDEO_INIT: OK drv=PSP"
    "SDL_WINDOW: OK w=480 h=272"
    "SDL_RENDERER: OK name=PSP"
    "SDL_VIDEO_UNWIND: was_init=0x0"
)
    string(FIND "${out_vid}" "${vmarker}" vm_idx)
    if(vm_idx EQUAL -1)
        message(FATAL_ERROR "M04 video output missing '${vmarker}':\n${out_vid}")
    endif()
endforeach()
message(STATUS "M04 PASS: Isolated SDL2 video probe measured and unwound cleanly")
