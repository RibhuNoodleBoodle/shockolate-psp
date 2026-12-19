# M02 SDK smoke verification script
# Run from project root: cmake -P port/tests/M02.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Required files and built artifacts
foreach(req_file
    "${ROOT_DIR}/port/psp/CMakeLists.txt"
    "${ROOT_DIR}/port/psp/main.c"
    "${ROOT_DIR}/port/sdk.lock"
    "${ROOT_DIR}/.port/sdk/bin/psp-gcc"
    "${ROOT_DIR}/.port/sdk/bin/psp-readelf"
    "${ROOT_DIR}/.port/ppsspp/app/bin/PPSSPPHeadless"
    "${ROOT_DIR}/.port/psp/shockolate_psp"
    "${ROOT_DIR}/.port/psp/EBOOT.PBP"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M02 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify SDK lock digests against .port/sdk
file(READ "${ROOT_DIR}/port/sdk.lock" lock_txt)
set(_lock_pairs
    "SHA256_PSP_GCC|${ROOT_DIR}/.port/sdk/bin/psp-gcc"
    "SHA256_PSP_LD|${ROOT_DIR}/.port/sdk/bin/psp-ld"
    "SHA256_PACK_PBP|${ROOT_DIR}/.port/sdk/bin/pack-pbp"
    "SHA256_MKSFOEX|${ROOT_DIR}/.port/sdk/bin/mksfoex"
    "SHA256_LIBPSPSDK|${ROOT_DIR}/.port/sdk/psp/sdk/lib/libpspsdk.a"
    "SHA256_LIBPSPUSER|${ROOT_DIR}/.port/sdk/psp/sdk/lib/libpspuser.a"
)
foreach(pair ${_lock_pairs})
    string(REPLACE "|" ";" parts "${pair}")
    list(GET parts 0 key)
    list(GET parts 1 fpath)
    file(SHA256 "${fpath}" actual_sha)
    string(FIND "${lock_txt}" "${key}=${actual_sha}" sha_idx)
    if(sha_idx EQUAL -1)
        message(FATAL_ERROR "M02 SDK lock mismatch for ${key} (${fpath}): actual=${actual_sha}")
    endif()
endforeach()
message(STATUS "M02 PASS: port/sdk.lock digests verified against .port/sdk")

# 3. Verify ELF header (MIPS ELF32), PBP magic header, and link map containment
execute_process(
    COMMAND "${ROOT_DIR}/.port/sdk/bin/psp-readelf" -h "${ROOT_DIR}/.port/psp/shockolate_psp"
    RESULT_VARIABLE rc_elf
    OUTPUT_VARIABLE out_elf
    ERROR_VARIABLE err_elf
)
if(NOT rc_elf EQUAL 0)
    message(FATAL_ERROR "M02 psp-readelf failed (${rc_elf}): ${err_elf}")
endif()
string(FIND "${out_elf}" "ELF32" elf32_idx)
string(FIND "${out_elf}" "MIPS R3000" mips_idx)
if(elf32_idx EQUAL -1 OR mips_idx EQUAL -1)
    message(FATAL_ERROR "M02 shockolate_psp is not ELF32 MIPS:\n${out_elf}")
endif()

file(READ "${ROOT_DIR}/.port/psp/EBOOT.PBP" pbp_magic LIMIT 4 HEX)
if(NOT pbp_magic STREQUAL "00504250")
    message(FATAL_ERROR "M02 EBOOT.PBP invalid magic header: ${pbp_magic}")
endif()

file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" map_txt)
string(FIND "${map_txt}" "${ROOT_DIR}/.port/sdk" sdk_map_idx)
if(sdk_map_idx EQUAL -1)
    message(FATAL_ERROR "M02 link map does not reference .port/sdk")
endif()
foreach(host_path "/usr/lib" "/lib/x86_64-linux-gnu")
    string(FIND "${map_txt}" "${host_path}" leak_idx)
    if(NOT leak_idx EQUAL -1)
        message(FATAL_ERROR "M02 host linker leakage detected in map: ${host_path}")
    endif()
endforeach()
message(STATUS "M02 PASS: ELF32 MIPS, EBOOT.PBP header, and link map verified")

# 4. Verify absent toolchain fails before host fallback
set(NO_TC_DIR "${ROOT_DIR}/.port/tmp/M02_no_toolchain")
file(REMOVE_RECURSE "${NO_TC_DIR}")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -S "${ROOT_DIR}/port/psp" -B "${NO_TC_DIR}"
    RESULT_VARIABLE rc_no_tc
    OUTPUT_VARIABLE out_no_tc
    ERROR_VARIABLE err_no_tc
)
file(REMOVE_RECURSE "${NO_TC_DIR}")
if(rc_no_tc EQUAL 0)
    message(FATAL_ERROR "M02 expected configure without toolchain to fail before host fallback")
endif()
string(FIND "${out_no_tc}${err_no_tc}" "refusing host fallback" guard_idx)
if(guard_idx EQUAL -1)
    message(FATAL_ERROR "M02 missing-toolchain failure did not hit host-fallback guard:\n${out_no_tc}\n${err_no_tc}")
endif()
message(STATUS "M02 PASS: Absent toolchain fails before host fallback")

# 5. Boot EBOOT.PBP in confined PPSSPPHeadless three times
set(MEMSTICK_DIR "${ROOT_DIR}/.port/tmp/M02_memstick")
file(REMOVE_RECURSE "${MEMSTICK_DIR}")
file(MAKE_DIRECTORY "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE")
file(COPY_FILE "${ROOT_DIR}/.port/psp/EBOOT.PBP" "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP")

foreach(run_idx 1 2 3)
    execute_process(
        COMMAND "${ROOT_DIR}/.port/ppsspp/app/bin/PPSSPPHeadless"
            "--memstick=${MEMSTICK_DIR}"
            "${MEMSTICK_DIR}/PSP/GAME/SHOCKOLATE/EBOOT.PBP"
        RESULT_VARIABLE rc_emu
        OUTPUT_VARIABLE out_emu
        ERROR_VARIABLE err_emu
    )
    if(NOT rc_emu EQUAL 0)
        file(REMOVE_RECURSE "${MEMSTICK_DIR}")
        message(FATAL_ERROR "M02 PPSSPP run ${run_idx} failed (${rc_emu}):\n${out_emu}\n${err_emu}")
    endif()
    string(FIND "${out_emu}${err_emu}" "BUILD_ID: shockolate-psp-0.7.8-m02" id_idx)
    if(id_idx EQUAL -1)
        file(REMOVE_RECURSE "${MEMSTICK_DIR}")
        message(FATAL_ERROR "M02 PPSSPP run ${run_idx} missing BUILD_ID output:\n${out_emu}\n${err_emu}")
    endif()
endforeach()
file(REMOVE_RECURSE "${MEMSTICK_DIR}")
message(STATUS "M02 PASS: PPSSPPHeadless printed BUILD_ID and exited cleanly 3/3 times")
