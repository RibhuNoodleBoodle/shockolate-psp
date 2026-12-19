cmake_minimum_required(VERSION 3.28)

# Refuse host fallback if invoked without PSPDEV and pspdev.cmake toolchain.
if(NOT DEFINED ENV{PSPDEV} OR "$ENV{PSPDEV}" STREQUAL "")
    message(FATAL_ERROR "PSPDEV environment variable is not set; refusing host fallback.")
endif()
if(NOT CMAKE_TOOLCHAIN_FILE)
    message(FATAL_ERROR "CMAKE_TOOLCHAIN_FILE is not set (use psp-cmake); refusing host fallback.")
endif()
if(NOT EXISTS "${CMAKE_TOOLCHAIN_FILE}")
    message(FATAL_ERROR "CMAKE_TOOLCHAIN_FILE does not exist (${CMAKE_TOOLCHAIN_FILE}); refusing host fallback.")
endif()

project(shockolate_psp VERSION 0.7.8 LANGUAGES C CXX)

if(NOT PLATFORM_PSP OR NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "mips")
    message(FATAL_ERROR "Target is not PSP MIPS toolchain (PLATFORM_PSP=${PLATFORM_PSP}, proc=${CMAKE_SYSTEM_PROCESSOR}); refusing host fallback.")
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include("${CMAKE_CURRENT_LIST_DIR}/targets.cmake")

# Generate version header from repository template (matches CMakeLists.txt:185-202).
set(PROJECT_REVERSION_STRING "")
find_package(Git)
if(GIT_FOUND)
    execute_process(COMMAND ${GIT_EXECUTABLE} describe --dirty
        WORKING_DIRECTORY "${SHOCKOLATE_ROOT}"
        OUTPUT_VARIABLE git_describe_out
        ERROR_VARIABLE git_describe_error
        RESULT_VARIABLE git_describe_result
    )
    string(REGEX MATCH "[a-z|0-9|.]*-[0-9]*-g([a-z|0-9]*)([-|a-z]*)" git_commit "${git_describe_out}")
    set(git_commit ${CMAKE_MATCH_1})
    set(git_dirty ${CMAKE_MATCH_2})
    set(PROJECT_REVERSION_STRING "-g${git_commit}${git_dirty}")
endif()

file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(
    "${SHOCKOLATE_ROOT}/src/GameSrc/Headers/shockolate_version.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/shockolate_version.h"
)

# Discover PSPDEV SDL2 via psp-pkg-config (no desktop SDL2 or SDL3).
find_package(PkgConfig REQUIRED)
pkg_check_modules(PSP_SDL2 REQUIRED sdl2>=2.32.10 sdl2<3.0.0)
set(PSP_SDL2_LINK_LIBS ${PSP_SDL2_LIBRARIES})
list(REMOVE_ITEM PSP_SDL2_LINK_LIBS SDL2main)

shockolate_psp_register_libraries()

set(SHOCKOLATE_PSP_BUILD_ID "shockolate-psp-0.7.8-m24")

add_executable(shockolate_psp
    ${SHOCKOLATE_PSP_HARNESS_SOURCES}
)

target_include_directories(shockolate_psp PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
    "${CMAKE_CURRENT_BINARY_DIR}/psp_shims"
    ${SHOCKOLATE_PSP_INCLUDE_DIRS}
    ${PSP_SDL2_INCLUDE_DIRS}
)

target_compile_definitions(shockolate_psp PRIVATE
    SHOCKOLATE_PSP_BUILD_ID="${SHOCKOLATE_PSP_BUILD_ID}"
)

shockolate_psp_apply_common_flags(shockolate_psp)
target_compile_options(shockolate_psp PRIVATE
    -Wall
    -Wextra
    -Werror
)

target_link_options(shockolate_psp PRIVATE
    "-Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/shockolate_psp.map"
)

target_link_libraries(shockolate_psp PRIVATE
    shockolate_psp_play
    shockolate_psp_adlmidi
    shockolate_psp_edms
    shockolate_psp_actors_c
    shockolate_psp_fixpp
    shockolate_psp_sim
    shockolate_psp_fr
    shockolate_psp_3d
    shockolate_psp_2d
    shockolate_psp_fix
    pspdebug
    pspdisplay
    pspge
    pspgu
    pspctrl
    psppower
    pspaudio
    m
)

create_pbp_file(
    TARGET shockolate_psp
    TITLE "Shockolate PSP M24"
    VERSION "00.78"
)

# Isolated SDL video probe executable (kept strictly separate from main hello/game target).
add_executable(sdl_video_probe
    "${CMAKE_CURRENT_LIST_DIR}/sdl_probe.c"
)

target_include_directories(sdl_video_probe PRIVATE
    ${PSP_SDL2_INCLUDE_DIRS}
)

target_compile_definitions(sdl_video_probe PRIVATE
    SHOCKOLATE_SDL_VIDEO_PROBE_MAIN=1
)

shockolate_psp_apply_common_flags(sdl_video_probe)
target_compile_options(sdl_video_probe PRIVATE
    -Wall
    -Wextra
    -Werror
)

target_link_options(sdl_video_probe PRIVATE
    "-Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/sdl_video_probe.map"
)

target_link_libraries(sdl_video_probe PRIVATE
    ${PSP_SDL2_LINK_LIBS}
)

create_pbp_file(
    TARGET sdl_video_probe
    TITLE "Shockolate SDL Video Probe"
    VERSION "00.78"
    OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/vprobe"
)
