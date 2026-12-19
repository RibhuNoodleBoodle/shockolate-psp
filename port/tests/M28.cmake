# M28 Package and device verification script
# Run from project root: cmake -P port/tests/M28.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Stage clean package via port/package.cmake and verify files & SHA256
execute_process(
    COMMAND "${CMAKE_COMMAND}" -P "${ROOT_DIR}/port/package.cmake"
    RESULT_VARIABLE rc_pkg
    OUTPUT_VARIABLE out_pkg
    ERROR_VARIABLE err_pkg
)
if(NOT rc_pkg EQUAL 0)
    message(FATAL_ERROR "M28 package.cmake failed (${rc_pkg}):\n${out_pkg}\n${err_pkg}")
endif()

foreach(req_file
    "${ROOT_DIR}/port/package.cmake"
    "${ROOT_DIR}/port/device.md"
    "${ROOT_DIR}/.port/package/PACKAGE_SHA256.txt"
    "${ROOT_DIR}/.port/package/PSP/GAME/SHOCKOLATE/EBOOT.PBP"
    "${ROOT_DIR}/.port/package/PSP/GAME/SHOCKOLATE/COPYING.txt"
    "${ROOT_DIR}/.port/package/PSP/GAME/SHOCKOLATE/LICENSE"
    "${ROOT_DIR}/.port/package/PSP/GAME/SHOCKOLATE/README.md"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
    "${ROOT_DIR}/.port/desktop/systemshock"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M28 missing required artifact: ${req_file}")
    endif()
endforeach()

file(SHA256 "${ROOT_DIR}/.port/psp/EBOOT.PBP" built_sha)
file(SHA256 "${ROOT_DIR}/.port/package/PSP/GAME/SHOCKOLATE/EBOOT.PBP" staged_sha)
if(NOT "${built_sha}" STREQUAL "${staged_sha}")
    message(FATAL_ERROR "M28 EBOOT SHA256 mismatch: built=${built_sha} staged=${staged_sha}")
endif()

# Verify no commercial data shipped anywhere inside .port/package
file(GLOB_RECURSE pkg_all "${ROOT_DIR}/.port/package/*")
foreach(pf ${pkg_all})
    string(TOUPPER "${pf}" pf_up)
    foreach(forb "ARCHIVE.DAT" "CURRSAVE.DAT" ".RES" ".XMI")
        string(FIND "${pf_up}" "${forb}" fx)
        if(NOT fx EQUAL -1)
            message(FATAL_ERROR "M28 prohibited commercial asset found in package: ${pf}")
        endif()
    endforeach()
endforeach()

# 2. Boot clean staged EBOOT.PBP WITHOUT commercial data -> verify DATA_CHECK: MISSING message
set(MS_MISSING "${ROOT_DIR}/.port/tmp/M28_missing")
file(REMOVE_RECURSE "${MS_MISSING}")
file(MAKE_DIRECTORY "${MS_MISSING}/PSP/GAME/SHOCKOLATE/DATA")
file(COPY_FILE "${ROOT_DIR}/.port/package/PSP/GAME/SHOCKOLATE/EBOOT.PBP"
    "${MS_MISSING}/PSP/GAME/SHOCKOLATE/EBOOT.PBP")

execute_process(
    COMMAND "${ROOT_DIR}/.port/ppsspp/app/bin/PPSSPPHeadless"
        "--memstick=${MS_MISSING}"
        "${MS_MISSING}/PSP/GAME/SHOCKOLATE/EBOOT.PBP"
    RESULT_VARIABLE rc_miss
    OUTPUT_VARIABLE miss_out
    ERROR_VARIABLE miss_err
    TIMEOUT 30
)
file(REMOVE_RECURSE "${MS_MISSING}")
if(NOT rc_miss EQUAL 0)
    message(FATAL_ERROR "M28 missing-data boot failed (${rc_miss}):\n${miss_out}\n${miss_err}")
endif()
set(miss_comb "${miss_out}\n${miss_err}")
foreach(m "BUILD_ID: shockolate-psp-0.7.8-m28" "DATA_CHECK: MISSING" "AUDIO_TEST: PASS (0)" "METRICS_TEST: PASS (0)")
    string(FIND "${miss_comb}" "${m}" midx)
    if(midx EQUAL -1)
        message(FATAL_ERROR "M28 missing-data boot lacked '${m}':\n${miss_comb}")
    endif()
endforeach()
message(STATUS "M28 PASS: Clean missing-data boot verified")

# 3. Execute 3 consecutive cold boots of staged EBOOT.PBP with private DATA/ mounted
set(boot_crcs "")
foreach(boot_idx 1 2 3)
    set(MS_BOOT "${ROOT_DIR}/.port/tmp/M28_boot_${boot_idx}")
    file(REMOVE_RECURSE "${MS_BOOT}")
    file(MAKE_DIRECTORY "${MS_BOOT}/PSP/GAME/SHOCKOLATE/DATA")
    file(COPY_FILE "${ROOT_DIR}/.port/package/PSP/GAME/SHOCKOLATE/EBOOT.PBP"
        "${MS_BOOT}/PSP/GAME/SHOCKOLATE/EBOOT.PBP")
    file(COPY_FILE "${ROOT_DIR}/game/SSHOCK/DATA/ARCHIVE.DAT"
        "${MS_BOOT}/PSP/GAME/SHOCKOLATE/DATA/ARCHIVE.DAT")
    file(COPY_FILE "${ROOT_DIR}/game/SSHOCK/DATA/CURRSAVE.DAT"
        "${MS_BOOT}/PSP/GAME/SHOCKOLATE/DATA/CURRSAVE.DAT")

    execute_process(
        COMMAND "${ROOT_DIR}/.port/ppsspp/app/bin/PPSSPPHeadless"
            "--memstick=${MS_BOOT}"
            "${MS_BOOT}/PSP/GAME/SHOCKOLATE/EBOOT.PBP"
        RESULT_VARIABLE rc_b
        OUTPUT_VARIABLE b_out
        ERROR_VARIABLE b_err
        TIMEOUT 30
    )
    file(REMOVE_RECURSE "${MS_BOOT}")
    if(NOT rc_b EQUAL 0)
        message(FATAL_ERROR "M28 cold boot #${boot_idx} failed (${rc_b}):\n${b_out}\n${b_err}")
    endif()
    set(b_comb "${b_out}\n${b_err}")
    foreach(marker
        "BUILD_ID: shockolate-psp-0.7.8-m28"
        "DATA_CHECK: PRESENT"
        "LIFECYCLE_TEST: PASS (0)"
        "STORAGE_TEST: PASS (0)"
        "METRICS_TEST: PASS (0)"
        "CAMP_TEST: PASS (0)"
    )
        string(FIND "${b_comb}" "${marker}" idx)
        if(idx EQUAL -1)
            message(FATAL_ERROR "M28 cold boot #${boot_idx} missing '${marker}':\n${b_comb}")
        endif()
    endforeach()
    string(REGEX MATCH "CAMP_CHECK:[^\n]+" c_line "${b_comb}")
    if(boot_idx EQUAL 1)
        set(first_camp "${c_line}")
    elseif(NOT "${c_line}" STREQUAL "${first_camp}")
        message(FATAL_ERROR "M28 boot #${boot_idx} determinism mismatch:\n1: ${first_camp}\n${boot_idx}: ${c_line}")
    endif()
endforeach()

# 4. Confirm device.md explicitly documents emulator limits and unverified physical hardware protocol
file(READ "${ROOT_DIR}/port/device.md" dev_txt)
string(FIND "${dev_txt}" "UNVERIFIED ON PHYSICAL HARDWARE" hw_idx)
if(hw_idx EQUAL -1)
    message(FATAL_ERROR "M28 port/device.md must explicitly record UNVERIFIED ON PHYSICAL HARDWARE status")
endif()

message(STATUS "M28 PASS: Clean package SHA256=${staged_sha}, missing-data boot + 3 cold private-data boots identical (${first_camp})")
