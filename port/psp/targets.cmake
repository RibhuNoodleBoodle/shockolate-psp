# Shockolate PSP split target manifest (M03+)
# Kept strictly separate from desktop CMakeLists.txt and src/Libraries/CMakeLists.txt.
# No desktop SDL_mixer, FluidSynth, OpenGL, or ALSA discovery occurs here.

get_filename_component(SHOCKOLATE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

set(SHOCKOLATE_PSP_INCLUDE_DIRS
    "${SHOCKOLATE_ROOT}"
    "${SHOCKOLATE_ROOT}/src/Libraries/H"
    "${SHOCKOLATE_ROOT}/src/Libraries/LG/Source"
    "${SHOCKOLATE_ROOT}/src/Libraries/LG/Source/LOG/src"
    "${SHOCKOLATE_ROOT}/src/Libraries/FIX/Source"
    "${SHOCKOLATE_ROOT}/src/Libraries/FIXPP/Source"
    "${SHOCKOLATE_ROOT}/src/GameSrc/Headers"
)

set(SHOCKOLATE_PSP_LG_SOURCES
    "${SHOCKOLATE_ROOT}/src/Libraries/LG/Source/LOG/src/log.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/LG/Source/memall.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/LG/Source/stack.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/LG/Source/tmpalloc.c"
)

set(SHOCKOLATE_PSP_FIX_SOURCES
    "${SHOCKOLATE_ROOT}/src/Libraries/FIX/Source/f_exp.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/FIX/Source/fix.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/FIX/Source/fix_pow.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/FIX/Source/fix_sqrt.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/FIX/Source/MakeTables.c"
)

set(SHOCKOLATE_PSP_HARNESS_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/abi.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/sdl_probe.c"
    "${CMAKE_CURRENT_LIST_DIR}/lifecycle.c"
    "${CMAKE_CURRENT_LIST_DIR}/paths.c"
    "${SHOCKOLATE_ROOT}/port/pad.c"
    "${SHOCKOLATE_ROOT}/port/pointer.c"
    "${CMAKE_CURRENT_LIST_DIR}/controller.c"
    "${CMAKE_CURRENT_LIST_DIR}/ge.c"
    "${CMAKE_CURRENT_LIST_DIR}/present.c"
)

function(shockolate_psp_apply_common_flags target_name)
    target_compile_options(${target_name} PRIVATE
        -fsigned-char
        -fno-strict-aliasing
        $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
        $<$<COMPILE_LANGUAGE:CXX>:-D__STDC_LIMIT_MACROS>
    )
endfunction()

function(shockolate_psp_register_libraries)
    add_library(shockolate_psp_lg STATIC ${SHOCKOLATE_PSP_LG_SOURCES})
    target_include_directories(shockolate_psp_lg PUBLIC ${SHOCKOLATE_PSP_INCLUDE_DIRS})
    shockolate_psp_apply_common_flags(shockolate_psp_lg)

    add_library(shockolate_psp_fix STATIC ${SHOCKOLATE_PSP_FIX_SOURCES})
    target_include_directories(shockolate_psp_fix PUBLIC ${SHOCKOLATE_PSP_INCLUDE_DIRS})
    target_link_libraries(shockolate_psp_fix PUBLIC shockolate_psp_lg m)
    shockolate_psp_apply_common_flags(shockolate_psp_fix)
endfunction()
