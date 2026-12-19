# M29 Release record verification script
# Run from project root with PSPDEV/PATH configured: cmake -P port/tests/M29.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

# 1. Verify required docs, licenses, and build records exist
foreach(req_file
    "${ROOT_DIR}/COPYING.txt"
    "${ROOT_DIR}/LICENSE"
    "${ROOT_DIR}/README.md"
    "${ROOT_DIR}/port/requirements.md"
    "${ROOT_DIR}/port/sdk.lock"
    "${ROOT_DIR}/port/device.md"
    "${ROOT_DIR}/port/package.cmake"
    "${ROOT_DIR}/port/release.md"
    "${ROOT_DIR}/port/manifest.tsv"
    "${ROOT_DIR}/.port/psp/shockolate_psp.map"
    "${ROOT_DIR}/.port/desktop/systemshock"
)
    if(NOT EXISTS "${req_file}")
        message(FATAL_ERROR "M29 missing required artifact: ${req_file}")
    endif()
endforeach()

# 2. Verify GPL-3.0 licenses match verbatim across root and staged clean package
file(SHA256 "${ROOT_DIR}/COPYING.txt" copy_sha)
file(SHA256 "${ROOT_DIR}/LICENSE" lic_sha)
file(SHA256 "${ROOT_DIR}/.port/package/PSP/GAME/SHOCKOLATE/COPYING.txt" pkg_copy_sha)
file(SHA256 "${ROOT_DIR}/.port/package/PSP/GAME/SHOCKOLATE/LICENSE" pkg_lic_sha)
if(NOT "${copy_sha}" STREQUAL "${lic_sha}" OR
   NOT "${copy_sha}" STREQUAL "${pkg_copy_sha}" OR
   NOT "${copy_sha}" STREQUAL "${pkg_lic_sha}")
    message(FATAL_ERROR "M29 license mismatch: COPYING=${copy_sha} LICENSE=${lic_sha} pkg=${pkg_copy_sha}/${pkg_lic_sha}")
endif()
file(READ "${ROOT_DIR}/LICENSE" lic_head LIMIT 256)
string(FIND "${lic_head}" "GNU GENERAL PUBLIC LICENSE" gpl_idx)
string(FIND "${lic_head}" "Version 3" gpl3_idx)
if(gpl_idx EQUAL -1 OR gpl3_idx EQUAL -1)
    message(FATAL_ERROR "M29 LICENSE does not contain expected GNU GPL v3 header")
endif()

# 3. Verify every entry in port/manifest.tsv matches exact size and SHA-256 on disk
file(STRINGS "${ROOT_DIR}/port/manifest.tsv" manifest_lines ENCODING UTF-8)
list(LENGTH manifest_lines manifest_len)
if(manifest_len LESS 15)
    message(FATAL_ERROR "M29 port/manifest.tsv unexpectedly short (${manifest_len} lines)")
endif()
set(eboot_manifest_sha "")
set(row_idx 0)
foreach(line ${manifest_lines})
    if(row_idx EQUAL 0)
        if(NOT "${line}" STREQUAL "category\tpath\tsize_bytes\tsha256\tlicense_or_origin\tnotes")
            message(FATAL_ERROR "M29 unexpected manifest header: ${line}")
        endif()
    else()
        string(REPLACE "\t" ";" cols "${line}")
        list(LENGTH cols ncols)
        if(NOT ncols EQUAL 6)
            message(FATAL_ERROR "M29 malformed manifest row ${row_idx}: ${line}")
        endif()
        list(GET cols 1 rel_path)
        list(GET cols 2 exp_size)
        list(GET cols 3 exp_sha)
        set(abs_path "${ROOT_DIR}/${rel_path}")
        if(NOT EXISTS "${abs_path}")
            message(FATAL_ERROR "M29 manifest file missing: ${rel_path}")
        endif()
        file(SIZE "${abs_path}" act_size)
        file(SHA256 "${abs_path}" act_sha)
        if(NOT "${act_size}" STREQUAL "${exp_size}" OR NOT "${act_sha}" STREQUAL "${exp_sha}")
            message(FATAL_ERROR "M29 manifest mismatch on ${rel_path}: size=${act_size}/${exp_size} sha=${act_sha}/${exp_sha}")
        endif()
        if("${rel_path}" STREQUAL ".port/psp/EBOOT.PBP")
            set(eboot_manifest_sha "${act_sha}")
        endif()
    endif()
    math(EXPR row_idx "${row_idx} + 1")
endforeach()
if("${eboot_manifest_sha}" STREQUAL "")
    message(FATAL_ERROR "M29 manifest missing .port/psp/EBOOT.PBP row")
endif()

# 4. Verify zero forbidden OpenGL / SDL / UI_LIB / vram objects in PSP link map
file(READ "${ROOT_DIR}/.port/psp/shockolate_psp.map" psp_map)
foreach(forb "libGL.a" "libSDL2.a" "libpspvram.a" "libUI_LIB.a")
    string(FIND "${psp_map}" "${forb}" fidx)
    if(NOT fidx EQUAL -1)
        message(FATAL_ERROR "M29 forbidden wrapper library '${forb}' found in shockolate_psp.map")
    endif()
endforeach()

# 5. Independent clean rebuild from scratch + package re-stage reproducibility check
if(NOT DEFINED ENV{PSPDEV} OR "$ENV{PSPDEV}" STREQUAL "")
    message(FATAL_ERROR "M29 PSPDEV environment variable must be set for independent rebuild test")
endif()
set(INDEP_DIR "${ROOT_DIR}/.port/tmp/M29_indep_psp")
file(REMOVE_RECURSE "${INDEP_DIR}")
execute_process(
    COMMAND "$ENV{PSPDEV}/bin/psp-cmake"
        -S "${ROOT_DIR}/port/psp"
        -B "${INDEP_DIR}"
        -DCMAKE_BUILD_TYPE=Release
    RESULT_VARIABLE rc_cfg
    OUTPUT_VARIABLE out_cfg
    ERROR_VARIABLE err_cfg
)
if(NOT rc_cfg EQUAL 0)
    file(REMOVE_RECURSE "${INDEP_DIR}")
    message(FATAL_ERROR "M29 independent psp-cmake failed (${rc_cfg}):\n${out_cfg}\n${err_cfg}")
endif()
execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${INDEP_DIR}" -j4
    RESULT_VARIABLE rc_bld
    OUTPUT_VARIABLE out_bld
    ERROR_VARIABLE err_bld
)
if(NOT rc_bld EQUAL 0)
    file(REMOVE_RECURSE "${INDEP_DIR}")
    message(FATAL_ERROR "M29 independent PSP build failed (${rc_bld}):\n${out_bld}\n${err_bld}")
endif()
file(SHA256 "${INDEP_DIR}/EBOOT.PBP" indep_sha)
file(REMOVE_RECURSE "${INDEP_DIR}")
if(NOT "${indep_sha}" STREQUAL "${eboot_manifest_sha}")
    message(FATAL_ERROR "M29 reproducibility failure: indep=${indep_sha} manifest=${eboot_manifest_sha}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" -P "${ROOT_DIR}/port/package.cmake"
    RESULT_VARIABLE rc_pkg
    OUTPUT_VARIABLE out_pkg
    ERROR_VARIABLE err_pkg
)
if(NOT rc_pkg EQUAL 0)
    message(FATAL_ERROR "M29 clean package restage failed (${rc_pkg}):\n${out_pkg}\n${err_pkg}")
endif()
file(SHA256 "${ROOT_DIR}/.port/package/PSP/GAME/SHOCKOLATE/EBOOT.PBP" pkg_eboot_sha)
if(NOT "${pkg_eboot_sha}" STREQUAL "${eboot_manifest_sha}")
    message(FATAL_ERROR "M29 packaged EBOOT SHA mismatch: pkg=${pkg_eboot_sha} manifest=${eboot_manifest_sha}")
endif()

# Verify clean package contains zero commercial assets
file(GLOB_RECURSE pkg_all "${ROOT_DIR}/.port/package/*")
foreach(pf ${pkg_all})
    string(TOUPPER "${pf}" pf_up)
    foreach(forb "ARCHIVE.DAT" "CURRSAVE.DAT" ".RES" ".XMI" ".EXE")
        string(FIND "${pf_up}" "${forb}" fx)
        if(NOT fx EQUAL -1)
            message(FATAL_ERROR "M29 commercial asset leaked into package: ${pf}")
        endif()
    endforeach()
endforeach()

# 6. Clean-install verification in PPSSPPHeadless v2.0.1 (missing data + private data)
set(MS_MISS "${ROOT_DIR}/.port/tmp/M29_clean_missing")
file(REMOVE_RECURSE "${MS_MISS}")
file(MAKE_DIRECTORY "${MS_MISS}/PSP/GAME/SHOCKOLATE")
file(COPY "${ROOT_DIR}/.port/package/PSP/GAME/SHOCKOLATE/"
    DESTINATION "${MS_MISS}/PSP/GAME/SHOCKOLATE")
execute_process(
    COMMAND "${ROOT_DIR}/.port/ppsspp/app/bin/PPSSPPHeadless"
        "--memstick=${MS_MISS}"
        "${MS_MISS}/PSP/GAME/SHOCKOLATE/EBOOT.PBP"
    RESULT_VARIABLE rc_miss
    OUTPUT_VARIABLE miss_out
    ERROR_VARIABLE miss_err
    TIMEOUT 30
)
file(REMOVE_RECURSE "${MS_MISS}")
if(NOT rc_miss EQUAL 0)
    message(FATAL_ERROR "M29 clean-install missing-data boot failed (${rc_miss}):\n${miss_out}\n${miss_err}")
endif()
set(miss_comb "${miss_out}\n${miss_err}")
foreach(m "BUILD_ID: shockolate-psp-0.7.8-m29" "DATA_CHECK: MISSING" "METRICS_TEST: PASS (0)")
    string(FIND "${miss_comb}" "${m}" midx)
    if(midx EQUAL -1)
        message(FATAL_ERROR "M29 clean-install missing-data boot lacked '${m}':\n${miss_comb}")
    endif()
endforeach()

set(MS_PRIV "${ROOT_DIR}/.port/tmp/M29_clean_private")
file(REMOVE_RECURSE "${MS_PRIV}")
file(MAKE_DIRECTORY "${MS_PRIV}/PSP/GAME/SHOCKOLATE")
file(COPY "${ROOT_DIR}/.port/package/PSP/GAME/SHOCKOLATE/"
    DESTINATION "${MS_PRIV}/PSP/GAME/SHOCKOLATE")
file(COPY_FILE "${ROOT_DIR}/game/SSHOCK/DATA/ARCHIVE.DAT"
    "${MS_PRIV}/PSP/GAME/SHOCKOLATE/DATA/ARCHIVE.DAT")
file(COPY_FILE "${ROOT_DIR}/game/SSHOCK/DATA/CURRSAVE.DAT"
    "${MS_PRIV}/PSP/GAME/SHOCKOLATE/DATA/CURRSAVE.DAT")
execute_process(
    COMMAND "${ROOT_DIR}/.port/ppsspp/app/bin/PPSSPPHeadless"
        "--memstick=${MS_PRIV}"
        "${MS_PRIV}/PSP/GAME/SHOCKOLATE/EBOOT.PBP"
    RESULT_VARIABLE rc_priv
    OUTPUT_VARIABLE priv_out
    ERROR_VARIABLE priv_err
    TIMEOUT 30
)
file(REMOVE_RECURSE "${MS_PRIV}")
if(NOT rc_priv EQUAL 0)
    message(FATAL_ERROR "M29 clean-install private-data boot failed (${rc_priv}):\n${priv_out}\n${priv_err}")
endif()
set(priv_comb "${priv_out}\n${priv_err}")
foreach(m
    "BUILD_ID: shockolate-psp-0.7.8-m29"
    "DATA_CHECK: PRESENT"
    "LIFECYCLE_TEST: PASS (0)"
    "STORAGE_TEST: PASS (0)"
    "METRICS_TEST: PASS (0)"
    "CAMP_TEST: PASS (0)"
)
    string(FIND "${priv_comb}" "${m}" pidx)
    if(pidx EQUAL -1)
        message(FATAL_ERROR "M29 clean-install private-data boot lacked '${m}':\n${priv_comb}")
    endif()
endforeach()

# 7. Verify release.md contains mandatory sections and honest hardware status
file(READ "${ROOT_DIR}/port/release.md" rel_txt)
foreach(sec
    "UNVERIFIED ON PHYSICAL HARDWARE"
    "PSP Controls Reference"
    "Save Backup"
    "Clean Setup"
    "Known Limitations"
    "Rollback Procedure"
)
    string(FIND "${rel_txt}" "${sec}" sidx)
    if(sidx EQUAL -1)
        message(FATAL_ERROR "M29 port/release.md missing required section '${sec}'")
    endif()
endforeach()

math(EXPR checked_rows "${row_idx} - 1")
message(STATUS "M29 PASS: Manifest (${checked_rows} entries), GPL-3.0 licenses, independent rebuild (EBOOT_SHA256=${eboot_manifest_sha}), and clean-install PPSSPPHeadless v2.0.1 boots verified")
