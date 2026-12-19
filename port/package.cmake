# Clean redistributable PSP package staging script (allowlist only, zero commercial data)
# Run from project root: cmake -P port/package.cmake

cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/..")
get_filename_component(ROOT_DIR "${ROOT_DIR}" ABSOLUTE)

set(PKG_ROOT "${ROOT_DIR}/.port/package")
set(APP_DIR "${PKG_ROOT}/PSP/GAME/SHOCKOLATE")

file(REMOVE_RECURSE "${PKG_ROOT}")
file(MAKE_DIRECTORY "${APP_DIR}")
file(MAKE_DIRECTORY "${APP_DIR}/DATA")

# Explicit allowlist ONLY (code binary + open-source licenses + instructions)
if(NOT EXISTS "${ROOT_DIR}/.port/psp/EBOOT.PBP")
    message(FATAL_ERROR "package.cmake: missing built .port/psp/EBOOT.PBP")
endif()
foreach(lic_file "COPYING.txt" "LICENSE" "README.md" "port/benchmark.md" "port/renderer-decision.md")
    if(NOT EXISTS "${ROOT_DIR}/${lic_file}")
        message(FATAL_ERROR "package.cmake: missing allowlisted doc/license: ${lic_file}")
    endif()
endforeach()

file(COPY_FILE "${ROOT_DIR}/.port/psp/EBOOT.PBP" "${APP_DIR}/EBOOT.PBP")
file(COPY_FILE "${ROOT_DIR}/COPYING.txt" "${APP_DIR}/COPYING.txt")
file(COPY_FILE "${ROOT_DIR}/LICENSE" "${APP_DIR}/LICENSE")
file(COPY_FILE "${ROOT_DIR}/README.md" "${APP_DIR}/README.md")

file(WRITE "${APP_DIR}/DATA/README_DATA.txt"
    "Shockolate PSP does NOT ship commercial System Shock assets.\n"
    "Copy your legal System Shock CD-ROM or Enhanced Edition DATA/* files\n"
    "(e.g. ARCHIVE.DAT, TEXTURE.RES, GAMEPAL.RES) into PSP/GAME/SHOCKOLATE/DATA/.\n"
)

# Record SHA-256 digests and sizes inside PACKAGE_SHA256.txt
set(digest_report "")
file(GLOB_RECURSE pkg_files RELATIVE "${PKG_ROOT}" "${PKG_ROOT}/*")
list(SORT pkg_files)
foreach(rel ${pkg_files})
    # Strict commercial asset forbid check inside staged package
    string(TOUPPER "${rel}" rel_up)
    foreach(forbidden ".RES" ".DAT" ".XMI" ".EXE" ".BAT" ".MDI" ".DIG" "ARCHIVE" "CURRSAVE")
        string(FIND "${rel_up}" "${forbidden}" f_idx)
        if(NOT f_idx EQUAL -1)
            file(REMOVE_RECURSE "${PKG_ROOT}")
            message(FATAL_ERROR "package.cmake: commercial/prohibited asset staged: ${rel}")
        endif()
    endforeach()
    file(SHA256 "${PKG_ROOT}/${rel}" fhash)
    file(SIZE "${PKG_ROOT}/${rel}" fsize)
    string(APPEND digest_report "${fhash}  ${fsize}  ${rel}\n")
endforeach()

file(WRITE "${PKG_ROOT}/PACKAGE_SHA256.txt" "${digest_report}")
file(SHA256 "${ROOT_DIR}/.port/psp/EBOOT.PBP" eboot_sha)
message(STATUS "PACKAGE PASS: staged allowlist clean (0 commercial assets) at ${APP_DIR} EBOOT_SHA256=${eboot_sha}")
