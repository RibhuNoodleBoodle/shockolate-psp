# M03 Target structure and ABI verification script
# Run from project root: cmake -P port/tests/M03.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and generated artifacts
foreach(req_file
    "${ROOT_DIR}/port/psp/targets.cmake"
    "${ROOT_DIR}/port/psp/abi.cpp"
    "${ROOT_DIR}/port/psp/CMakeLists.txt"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/.port/psp/generated/shockolate_version.h"
    "${ROOT_DIR}/.port/psp/shockolate_psp"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M03 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Check ELF size / C++ runtime footprint and map containment
file(SIZE "${ROOT_DIR}/.port/psp/shockolate_psp" elf_bytes)
if(elf_bytes GREATER 524288)
    message(FATAL_ERROR "M03 shockolate_psp ELF unexpectedly large (${elf_bytes} bytes); check C++ runtime bloat")
endif()
file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" map_txt)
foreach(host_path "/usr/lib" "/lib/x86_64-linux-gnu")
    string(FIND "${map_txt}" "${host_path}" leak_idx)
    if(NOT leak_idx EQUAL -1)
        message(FATAL_ERROR "M03 host linker leakage detected in map: ${host_path}")
    endif()
endforeach()
message(STATUS "M03 PASS: C++ ELF size bounded (${elf_bytes} bytes) and link map clean")

# 3. Compile and run host ABI probe using identical abi.cpp + FIX/LG sources
set(HOST_PROBE_DIR "${ROOT_DIR}/.port/tmp/M03_host_probe")
file(REMOVE_RECURSE "${HOST_PROBE_DIR}")
file(MAKE_DIRECTORY "${HOST_PROBE_DIR}")

execute_process(
    COMMAND g++ -std=c++11 -fsigned-char -fno-strict-aliasing
        -D__STDC_LIMIT_MACROS -DSHOCKOLATE_ABI_HOST_MAIN
        "-I${ROOT_DIR}/.port/psp/generated"
        "-I${ROOT_DIR}/src/Libraries/H"
        "-I${ROOT_DIR}/src/Libraries/LG/Source"
        "-I${ROOT_DIR}/src/Libraries/LG/Source/LOG/src"
        "-I${ROOT_DIR}/src/Libraries/FIX/Source"
        "${ROOT_DIR}/port/psp/abi.cpp"
        -c -o "${HOST_PROBE_DIR}/abi.o"
    RESULT_VARIABLE rc_host_cxx
    OUTPUT_VARIABLE out_host_cxx
    ERROR_VARIABLE err_host_cxx
)
if(NOT rc_host_cxx EQUAL 0)
    file(REMOVE_RECURSE "${HOST_PROBE_DIR}")
    message(FATAL_ERROR "M03 host abi.cpp compile failed:\n${out_host_cxx}\n${err_host_cxx}")
endif()

execute_process(
    COMMAND gcc -std=c99 -fsigned-char -fno-strict-aliasing
        "-I${ROOT_DIR}/src/Libraries/H"
        "-I${ROOT_DIR}/src/Libraries/LG/Source"
        "-I${ROOT_DIR}/src/Libraries/LG/Source/LOG/src"
        "-I${ROOT_DIR}/src/Libraries/FIX/Source"
        "${ROOT_DIR}/src/Libraries/FIX/Source/fix.c"
        "${ROOT_DIR}/src/Libraries/FIX/Source/fix_sqrt.c"
        "${ROOT_DIR}/src/Libraries/FIX/Source/MakeTables.c"
        "${ROOT_DIR}/src/Libraries/LG/Source/LOG/src/log.c"
        -c
    WORKING_DIRECTORY "${HOST_PROBE_DIR}"
    RESULT_VARIABLE rc_host_c
    OUTPUT_VARIABLE out_host_c
    ERROR_VARIABLE err_host_c
)
if(NOT rc_host_c EQUAL 0)
    file(REMOVE_RECURSE "${HOST_PROBE_DIR}")
    message(FATAL_ERROR "M03 host FIX/LG C compile failed:\n${out_host_c}\n${err_host_c}")
endif()

execute_process(
    COMMAND g++
        "${HOST_PROBE_DIR}/abi.o"
        "${HOST_PROBE_DIR}/fix.o"
        "${HOST_PROBE_DIR}/fix_sqrt.o"
        "${HOST_PROBE_DIR}/MakeTables.o"
        "${HOST_PROBE_DIR}/log.o"
        -lm -o "${HOST_PROBE_DIR}/host_abi_probe"
    RESULT_VARIABLE rc_host_link
    OUTPUT_VARIABLE out_host_link
    ERROR_VARIABLE err_host_link
)
if(NOT rc_host_link EQUAL 0)
    file(REMOVE_RECURSE "${HOST_PROBE_DIR}")
    message(FATAL_ERROR "M03 host ABI probe link failed:\n${out_host_link}\n${err_host_link}")
endif()

execute_process(
    COMMAND "${HOST_PROBE_DIR}/host_abi_probe"
    RESULT_VARIABLE rc_host_run
    OUTPUT_VARIABLE host_out
    ERROR_VARIABLE host_err
)
file(REMOVE_RECURSE "${HOST_PROBE_DIR}")
if(NOT rc_host_run EQUAL 0)
    message(FATAL_ERROR "M03 host ABI probe failed (${rc_host_run}):\n${host_out}\n${host_err}")
endif()

# 4. Run PSP EBOOT.PBP in confined PPSSPPHeadless and compare vectors byte-for-byte
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M03_memstick")
file(REMOVE_RECURSE "${MEMSTICK_DIR}")
file(MAKE_DIRECTORY "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE")
file(COPY_FILE "${ROOT_DIR}/.port/psp/EBOOT.PBP" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP")

execute_process(
    COMMAND "${ROOT_DIR}/.port/ppsspp/app/bin/PPSSPPHeadless"
        "--memstick=${MEMSTICK_DIR}"
        "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP"
    RESULT_VARIABLE rc_psp_run
    OUTPUT_VARIABLE psp_out
    ERROR_VARIABLE psp_err
)
file(REMOVE_RECURSE "${MEMSTICK_DIR}")
if(NOT rc_psp_run EQUAL 0)
    message(FATAL_ERROR "M03 PPSSPPHeadless failed (${rc_psp_run}):\n${psp_out}\n${psp_err}")
endif()

string(FIND "${psp_out}" "BUILD_ID: shockolate-psp-0.7.8-m03" bid_idx)
if(bid_idx EQUAL -1)
    message(FATAL_ERROR "M03 PPSSPP output missing BUILD_ID:\n${psp_out}")
endif()

# Strip trailing CR if any and compare every ABI_ line between host and PSP
string(REPLACE "\r\n" "\n" host_norm "${host_out}")
string(REPLACE "\r\n" "\n" psp_norm "${psp_out}")
string(STRIP "${host_norm}" host_norm)
string(REPLACE "\n" ";" host_lines "${host_norm}")
foreach(hline ${host_lines})
    string(FIND "${psp_norm}" "${hline}" match_idx)
    if(match_idx EQUAL -1)
        message(FATAL_ERROR "M03 host/PSP ABI mismatch on line: ${hline}\nHost:\n${host_norm}\nPSP:\n${psp_norm}")
    endif()
endforeach()
message(STATUS "M03 PASS: PSP ABI probe matches host fixed-width, packed, and fix vectors")

# 5. Verify intentionally wrong width fails compilation
set(WRONG_OBJ "${ROOT_DIR}/.port/tmp/M03_wrong_width.o")
file(REMOVE "${WRONG_OBJ}")
execute_process(
    COMMAND "${ROOT_DIR}/.port/sdk/bin/psp-g++"
        -std=c++11 -fsigned-char -fno-strict-aliasing -fno-exceptions -fno-rtti
        -D__STDC_LIMIT_MACROS -DSHOCKOLATE_ABI_TEST_WRONG_WIDTH
        "-I${ROOT_DIR}/.port/psp/generated"
        "-I${ROOT_DIR}/src/Libraries/H"
        "-I${ROOT_DIR}/src/Libraries/LG/Source"
        "-I${ROOT_DIR}/src/Libraries/LG/Source/LOG/src"
        "-I${ROOT_DIR}/src/Libraries/FIX/Source"
        -c "${ROOT_DIR}/port/psp/abi.cpp"
        -o "${WRONG_OBJ}"
    RESULT_VARIABLE rc_wrong
    OUTPUT_VARIABLE out_wrong
    ERROR_VARIABLE err_wrong
)
file(REMOVE "${WRONG_OBJ}")
if(rc_wrong EQUAL 0)
    message(FATAL_ERROR "M03 expected wrong-width static_assert to fail compilation")
endif()
string(FIND "${err_wrong}" "Intentional wrong-width ABI failure test" assert_idx)
if(assert_idx EQUAL -1)
    message(FATAL_ERROR "M03 wrong-width compile failed for unexpected reason:\n${err_wrong}")
endif()
message(STATUS "M03 PASS: Intentionally wrong width fails static_assert at compile time")
