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

project(shockolate_psp VERSION 0.7.8 LANGUAGES C)

if(NOT PLATFORM_PSP OR NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "mips")
    message(FATAL_ERROR "Target is not PSP MIPS toolchain (PLATFORM_PSP=${PLATFORM_PSP}, proc=${CMAKE_SYSTEM_PROCESSOR}); refusing host fallback.")
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(SHOCKOLATE_PSP_BUILD_ID "shockolate-psp-0.7.8-m02")

add_executable(shockolate_psp
    main.c
)

target_compile_definitions(shockolate_psp PRIVATE
    SHOCKOLATE_PSP_BUILD_ID="${SHOCKOLATE_PSP_BUILD_ID}"
)

target_compile_options(shockolate_psp PRIVATE
    -Wall
    -Wextra
    -Werror
    -fsigned-char
    -fno-strict-aliasing
)

target_link_options(shockolate_psp PRIVATE
    "-Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/shockolate_psp.map"
)

target_link_libraries(shockolate_psp PRIVATE
    pspdebug
    pspdisplay
    pspge
    pspctrl
)

create_pbp_file(
    TARGET shockolate_psp
    TITLE "Shockolate PSP M02"
    VERSION "00.78"
)
