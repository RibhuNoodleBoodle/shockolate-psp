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
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/GR"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Clip"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/RSD"
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source"
    "${SHOCKOLATE_ROOT}/src/Libraries/DSTRUCT/Source"
    "${SHOCKOLATE_ROOT}/src/Libraries/RES/Source"
    "${SHOCKOLATE_ROOT}/src/Libraries/UI/Source"
    "${SHOCKOLATE_ROOT}/src/Libraries/RND/Source"
    "${SHOCKOLATE_ROOT}/src/Libraries/INPUT/Source"
    "${SHOCKOLATE_ROOT}/src/Libraries/PALETTE/Source"
    "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source"
    "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/MODELS"
    "${SHOCKOLATE_ROOT}/src/Libraries/VOX/Source"
    "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/include"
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

set(SHOCKOLATE_PSP_GR_SOURCES
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/GR/grd.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/GR/grilin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/GR/grmalloc.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/GR/grnull.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/GR/gruilin.c"
)

set(SHOCKOLATE_PSP_2D_SOURCES
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/bit.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/bitmap.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/blend.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/canvas.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/close.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/cnvtab.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/context.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/detect.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/devtab.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/fcntab.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/init.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/lintab.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/mode.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/pal.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/permap.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/persetup.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/pertol.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/rgb.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/screen.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/sscrn.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/StateStk.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/svgainit.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/tempbm.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/temptm.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/tlucdat.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/tluctab.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/valloc.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/vtab.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/MacDev.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/gendisk.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/gentm.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genwclin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genuclin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genrsd8.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genuvlin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genhlin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genrsdbm.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genvlin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genvcply.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genclin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genfl8c.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genrsdtm.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genel.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genwlin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genpix.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genuhlin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genhfl8.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genov.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/gente.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genlin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/gencwlin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genchfl8.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/gengfl8.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genbox.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genmono.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genulin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/gencnv.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genuslin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genvpoly.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/general.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/gencirc.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genfl8.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genf24.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/gentl8.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genrect.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genvrect.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Gen/genslin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8vlin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/FL8OPL.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8cply.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8clin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8lp.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8lf.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8ll.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8s.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8hfl8.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8pnt.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8fl8m.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8ltp.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8fl8c.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8w.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8cop.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8wlin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8lw.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8pix.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8row.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8ft.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8rsd8.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/Fl8F.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8bldbl.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8clear.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8p.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8wclin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8hlin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8bl.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8gpix.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8ns.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8lnop.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8dbl.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8cnv.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8slin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8lin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8tsmap.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8ply.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8sply.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8rect.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8gfl8.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8tl8.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8p24.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8g24.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8ctp.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8mscl.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8lop.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8ntrp2.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8sub.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8tpl.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8nl.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8fltr2.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8mono.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8fl8.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Flat8/fl8chfl8.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Clip/clpply.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Clip/clplin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Clip/clpclin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Clip/clpltab.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Clip/clpf24.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Clip/clplin2.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Clip/clppoly.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Clip/clpslin.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Clip/clprect.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/Clip/clpmono.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/RSD/rsdcvt.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/RSD/RSDUnpack.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/string/chrsiz.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/string/genchr.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/string/genstr.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/string/genuchr.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/string/genustr.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/string/strscl.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/string/strsiz.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/string/struscl.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/2D/Source/string/strwrap.c"
)

set(SHOCKOLATE_PSP_3D_SOURCES
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source/alloc.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source/Bitmap.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source/clip.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source/detail.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source/fov.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source/GlobalV.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source/instance.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source/interp.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source/light.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source/matrix.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source/points.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source/polygon.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source/slew.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source/tmap.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/3D/Source/vector.c"
)

set(SHOCKOLATE_PSP_FR_SOURCES
    "${SHOCKOLATE_ROOT}/src/GameSrc/archiveformat.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/cone.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/frcamera.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/frclip.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/frcompil.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/frmain.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/frobj.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/frpipe.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/frpts.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/frsetup.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/frtables.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/frterr.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/frutil.c"
)

set(SHOCKOLATE_PSP_SIM_SOURCES
    "${SHOCKOLATE_ROOT}/src/Libraries/DSTRUCT/Source/pqueue.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/gametime.c"
)

set(SHOCKOLATE_PSP_FIXPP_SOURCES
    "${SHOCKOLATE_ROOT}/src/Libraries/FIXPP/Source/fixpp.cpp"
)

set(SHOCKOLATE_PSP_EDMS_SOURCES
    "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/interfac.cc"
    "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/collide.cc"
    "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/intrsect.cc"
    "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/globals.cc"
    "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/phy_tool.cc"
    "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/soliton.cc"
    "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/MODELS/pelface.cc"
    "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/MODELS/ftl.cc"
    "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/MODELS/pelvis.cc"
    "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/MODELS/d_frame.cc"
    "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/MODELS/ftlface.cc"
    "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/MODELS/d_f_2.cc"
)

set(SHOCKOLATE_PSP_ACTORS_C_SOURCES
    "${SHOCKOLATE_ROOT}/src/GameSrc/pathfind.c"
    "${SHOCKOLATE_ROOT}/src/GameSrc/tfutil.c"
)

set(SHOCKOLATE_PSP_PLAY_SOURCES
    "${SHOCKOLATE_ROOT}/src/GameSrc/mainloop.c"
)

set(SHOCKOLATE_PSP_ADLMIDI_SOURCES
    "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/adlmidi_sequencer.cpp"
    "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/chips/dosbox/dbopl.cpp"
    "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/chips/dosbox_opl3.cpp"
    "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/chips/nuked_opl3_v174.cpp"
    "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/chips/nuked/nukedopl3_174.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/chips/nuked/nukedopl3.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/chips/nuked_opl3.cpp"
    "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/wopl/wopl_file.c"
    "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/adlmidi_opl3.cpp"
    "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/adlmidi_private.cpp"
    "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/adlmidi_midiplay.cpp"
    "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/adlmidi.cpp"
    "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/adlmidi_load.cpp"
    "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/adldata.cpp"
)

set(SHOCKOLATE_PSP_HARNESS_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/abi.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/lifecycle.c"
    "${CMAKE_CURRENT_LIST_DIR}/paths.c"
    "${SHOCKOLATE_ROOT}/port/pad.c"
    "${SHOCKOLATE_ROOT}/port/pointer.c"
    "${CMAKE_CURRENT_LIST_DIR}/controller.c"
    "${CMAKE_CURRENT_LIST_DIR}/ge.c"
    "${CMAKE_CURRENT_LIST_DIR}/present.c"
    "${CMAKE_CURRENT_LIST_DIR}/canvas.c"
    "${CMAKE_CURRENT_LIST_DIR}/resources.c"
    "${CMAKE_CURRENT_LIST_DIR}/scene.c"
    "${CMAKE_CURRENT_LIST_DIR}/simulation.c"
    "${CMAKE_CURRENT_LIST_DIR}/actors.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/play.c"
    "${CMAKE_CURRENT_LIST_DIR}/menu.c"
    "${CMAKE_CURRENT_LIST_DIR}/minigame.c"
    "${CMAKE_CURRENT_LIST_DIR}/text.c"
    "${CMAKE_CURRENT_LIST_DIR}/audio.c"
    "${CMAKE_CURRENT_LIST_DIR}/ge_metrics.c"
    "${CMAKE_CURRENT_LIST_DIR}/stream.c"
    "${CMAKE_CURRENT_LIST_DIR}/music.c"
    "${CMAKE_CURRENT_LIST_DIR}/storage.c"
    "${CMAKE_CURRENT_LIST_DIR}/metrics.c"
    "${CMAKE_CURRENT_LIST_DIR}/world.c"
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

    add_library(shockolate_psp_gr STATIC ${SHOCKOLATE_PSP_GR_SOURCES})
    target_include_directories(shockolate_psp_gr PUBLIC ${SHOCKOLATE_PSP_INCLUDE_DIRS})
    shockolate_psp_apply_common_flags(shockolate_psp_gr)

    add_library(shockolate_psp_2d STATIC ${SHOCKOLATE_PSP_2D_SOURCES})
    target_include_directories(shockolate_psp_2d PUBLIC ${SHOCKOLATE_PSP_INCLUDE_DIRS})
    target_link_libraries(shockolate_psp_2d PUBLIC shockolate_psp_gr shockolate_psp_lg shockolate_psp_fix)
    shockolate_psp_apply_common_flags(shockolate_psp_2d)

    set(_psp_shims_dir "${CMAKE_CURRENT_BINARY_DIR}/psp_shims")
    file(MAKE_DIRECTORY "${_psp_shims_dir}")
    file(WRITE "${_psp_shims_dir}/OpenGL.h"
        "#ifndef SHOCKOLATE_PSP_NO_OPENGL_H\n"
        "#define SHOCKOLATE_PSP_NO_OPENGL_H\n"
        "#include <stdbool.h>\n"
        "#include \"3d.h\"\n"
        "static inline bool use_opengl(void) { return false; }\n"
        "static inline bool should_opengl_swap(void) { return false; }\n"
        "static inline void opengl_start_frame(void) {}\n"
        "static inline void opengl_end_frame(void) {}\n"
        "static inline void opengl_set_viewport(int x, int y, int width, int height) { (void)x; (void)y; (void)width; (void)height; }\n"
        "static inline int opengl_draw_tmap(int n, g3s_phandle *vp, grs_bitmap *bm) { (void)n; (void)vp; (void)bm; return 0; }\n"
        "static inline int opengl_light_tmap(int n, g3s_phandle *vp, grs_bitmap *bm) { (void)n; (void)vp; (void)bm; return 0; }\n"
        "static inline int opengl_bitmap(grs_bitmap *bm, int n, grs_vertex **vpl, grs_tmap_info *ti) { (void)bm; (void)n; (void)vpl; (void)ti; return 0; }\n"
        "static inline int opengl_draw_poly(long c, int n_verts, g3s_phandle *p, char gour_flag) { (void)c; (void)n_verts; (void)p; (void)gour_flag; return 0; }\n"
        "#endif\n"
    )

    add_library(shockolate_psp_3d STATIC ${SHOCKOLATE_PSP_3D_SOURCES})
    target_include_directories(shockolate_psp_3d PUBLIC "${_psp_shims_dir}" ${SHOCKOLATE_PSP_INCLUDE_DIRS})
    target_link_libraries(shockolate_psp_3d PUBLIC shockolate_psp_2d shockolate_psp_fix shockolate_psp_lg m)
    shockolate_psp_apply_common_flags(shockolate_psp_3d)

    file(WRITE "${_psp_shims_dir}/fr_precomp.h"
        "#ifndef SHOCKOLATE_PSP_FR_PRECOMP_H\n"
        "#define SHOCKOLATE_PSP_FR_PRECOMP_H\n"
        "#include <stdbool.h>\n"
        "#include <stdio.h>\n"
        "#include \"lg_types.h\"\n"
        "#include \"lg.h\"\n"
        "#include \"fix.h\"\n"
        "#include \"2d.h\"\n"
        "#include \"3d.h\"\n"
        "#include \"3dinterp.h\"\n"
        "#include \"array.h\"\n"
        "#include \"hash.h\"\n"
        "#include \"pqueue.h\"\n"
        "#include \"rect.h\"\n"
        "#include \"slist.h\"\n"
        "#include \"edms.h\"\n"
        "#include \"edms_chk.h\"\n"
        "#include \"palette.h\"\n"
        "#include \"rnd.h\"\n"
        "#include \"res.h\"\n"
        "#include \"event.h\"\n"
        "#include \"hotkey.h\"\n"
        "#include \"region.h\"\n"
        "#include \"slab.h\"\n"
        "#include \"vmouse.h\"\n"
        "#include \"memall.h\"\n"
        "#include \"tmpalloc.h\"\n"
        "#include \"error.h\"\n"
        "#endif\n"
    )

    add_library(shockolate_psp_fr STATIC ${SHOCKOLATE_PSP_FR_SOURCES})
    target_include_directories(shockolate_psp_fr PUBLIC "${_psp_shims_dir}" ${SHOCKOLATE_PSP_INCLUDE_DIRS})
    target_compile_options(shockolate_psp_fr PRIVATE -include "${_psp_shims_dir}/fr_precomp.h")
    target_link_libraries(shockolate_psp_fr PUBLIC shockolate_psp_3d shockolate_psp_2d shockolate_psp_fix shockolate_psp_lg m)
    shockolate_psp_apply_common_flags(shockolate_psp_fr)

    add_library(shockolate_psp_sim STATIC ${SHOCKOLATE_PSP_SIM_SOURCES})
    target_include_directories(shockolate_psp_sim PUBLIC "${_psp_shims_dir}" ${SHOCKOLATE_PSP_INCLUDE_DIRS})
    target_compile_options(shockolate_psp_sim PRIVATE -include "${_psp_shims_dir}/fr_precomp.h")
    target_link_libraries(shockolate_psp_sim PUBLIC shockolate_psp_lg m)
    shockolate_psp_apply_common_flags(shockolate_psp_sim)

    file(READ "${SHOCKOLATE_ROOT}/src/Libraries/FIXPP/Source/fixpp.h" _raw_fixpp_h)
    string(REPLACE
        "    Fixpoint(int32_t i);\n\n    Fixpoint(uint32_t i);"
        "    Fixpoint(int32_t i);\n\n    Fixpoint(uint32_t i);\n\n#if defined(__psp__) || defined(__mips__)\n    Fixpoint(int i);\n\n    Fixpoint(unsigned int i);\n#endif"
        _patched_fixpp_h "${_raw_fixpp_h}")
    string(REPLACE
        "inline Fixpoint::Fixpoint(uint32_t i) {\n    CLICK(constructor_uint);\n    val = i << SHIFTUP;\n}"
        "inline Fixpoint::Fixpoint(uint32_t i) {\n    CLICK(constructor_uint);\n    val = i << SHIFTUP;\n}\n\n#if defined(__psp__) || defined(__mips__)\ninline Fixpoint::Fixpoint(int i) {\n    CLICK(constructor_int);\n    val = ((int32_t)i) << SHIFTUP;\n}\n\ninline Fixpoint::Fixpoint(unsigned int i) {\n    CLICK(constructor_uint);\n    val = ((uint32_t)i) << SHIFTUP;\n}\n#endif"
        _patched_fixpp_h "${_patched_fixpp_h}")
    string(REPLACE
        "inline Fixpoint operator/(double d, Fixpoint const &fp) { return Fixpoint(d) / fp; }"
        "inline Fixpoint operator/(double d, Fixpoint const &fp) { return Fixpoint(d) / fp; }\n\n#if defined(__psp__) || defined(__mips__)\ninline Fixpoint operator*(int i, Fixpoint const &fp) { return Fixpoint(i) * fp; }\ninline Fixpoint operator*(unsigned int i, Fixpoint const &fp) { return Fixpoint(i) * fp; }\ninline Fixpoint operator-(int i, Fixpoint const &fp) { return Fixpoint(i) - fp; }\ninline Fixpoint operator-(unsigned int i, Fixpoint const &fp) { return Fixpoint(i) - fp; }\ninline Fixpoint operator+(int i, Fixpoint const &fp) { return Fixpoint(i) + fp; }\ninline Fixpoint operator+(unsigned int i, Fixpoint const &fp) { return Fixpoint(i) + fp; }\ninline Fixpoint operator/(int i, Fixpoint const &fp) { return Fixpoint(i) / fp; }\ninline Fixpoint operator/(unsigned int i, Fixpoint const &fp) { return Fixpoint(i) / fp; }\n#endif"
        _patched_fixpp_h "${_patched_fixpp_h}")
    file(WRITE "${_psp_shims_dir}/fixpp.h" "${_patched_fixpp_h}")

    add_library(shockolate_psp_fixpp STATIC ${SHOCKOLATE_PSP_FIXPP_SOURCES})
    target_include_directories(shockolate_psp_fixpp PUBLIC "${_psp_shims_dir}" ${SHOCKOLATE_PSP_INCLUDE_DIRS})
    target_compile_options(shockolate_psp_fixpp PRIVATE -include "${_psp_shims_dir}/fixpp.h")
    target_link_libraries(shockolate_psp_fixpp PUBLIC shockolate_psp_fix shockolate_psp_lg m)
    shockolate_psp_apply_common_flags(shockolate_psp_fixpp)

    file(READ "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/externs.h" _raw_edms_externs_h)
    string(REPLACE
        "int are_you_there(int32_t object);"
        "int32_t are_you_there(int32_t object);"
        _patched_edms_externs_h "${_raw_edms_externs_h}")
    string(REPLACE
        "int32_t sanity_check();"
        "int sanity_check();"
        _patched_edms_externs_h "${_patched_edms_externs_h}")
    file(WRITE "${_psp_shims_dir}/externs.h" "${_patched_edms_externs_h}")
    configure_file(
        "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/edms_int.h"
        "${_psp_shims_dir}/edms_int.h"
        COPYONLY
    )

    file(READ "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/MODELS/d_f_face.cc" _raw_edms_df_face)
    string(REPLACE
        "void render_localize(Q & X, Q & Y, Q & Z, int);"
        "void render_localize(Q & X, Q & Y, Q & Z, int32_t);"
        _patched_edms_df_face "${_raw_edms_df_face}")
    file(WRITE "${_psp_shims_dir}/d_f_face_psp.cc" "${_patched_edms_df_face}")

    file(READ "${SHOCKOLATE_ROOT}/src/Libraries/EDMS/Source/MODELS/robot.cc" _raw_edms_robot)
    string(REPLACE
        "extern void shall_we_dance(int object, Q &result0, Q &result1, Q &result2);"
        "extern void shall_we_dance(int32_t object, Q &result0, Q &result1, Q &result2);"
        _patched_edms_robot "${_raw_edms_robot}")
    file(WRITE "${_psp_shims_dir}/robot_psp.cc" "${_patched_edms_robot}")

    add_library(shockolate_psp_edms STATIC
        ${SHOCKOLATE_PSP_EDMS_SOURCES}
        "${_psp_shims_dir}/d_f_face_psp.cc"
        "${_psp_shims_dir}/robot_psp.cc"
    )
    target_include_directories(shockolate_psp_edms PUBLIC "${_psp_shims_dir}" ${SHOCKOLATE_PSP_INCLUDE_DIRS})
    target_compile_options(shockolate_psp_edms PRIVATE -include "${_psp_shims_dir}/edms_int.h" -fpermissive)
    target_link_libraries(shockolate_psp_edms PUBLIC shockolate_psp_fixpp shockolate_psp_fix shockolate_psp_lg m)
    shockolate_psp_apply_common_flags(shockolate_psp_edms)

    file(WRITE "${_psp_shims_dir}/actors_precomp.h"
        "#ifndef SHOCKOLATE_PSP_ACTORS_PRECOMP_H\n"
        "#define SHOCKOLATE_PSP_ACTORS_PRECOMP_H\n"
        "#include \"fr_precomp.h\"\n"
        "#include \"lzw.h\"\n"
        "#endif\n"
    )
    file(READ "${SHOCKOLATE_ROOT}/src/GameSrc/tfdirect.c" _raw_tfdirect_c)
    string(REPLACE
        "TerrainHit tf_direct(fix fix_x, fix fix_y, fix fix_z, fix rad, int ph, TFType tf_type);"
        "TerrainHit tf_direct(fix fix_x, fix fix_y, fix fix_z, fix rad, int32_t ph, TFType tf_type);"
        _patched_tfdirect_c "${_raw_tfdirect_c}")
    string(REPLACE
        "int ss_edms_bcd_flags;\nint ss_edms_bcd_param;"
        "int32_t ss_edms_bcd_flags;\nint32_t ss_edms_bcd_param;"
        _patched_tfdirect_c "${_patched_tfdirect_c}")
    file(WRITE "${_psp_shims_dir}/tfdirect_psp.c" "${_patched_tfdirect_c}")

    add_library(shockolate_psp_actors_c STATIC
        ${SHOCKOLATE_PSP_ACTORS_C_SOURCES}
        "${_psp_shims_dir}/tfdirect_psp.c"
    )
    target_include_directories(shockolate_psp_actors_c PUBLIC "${_psp_shims_dir}" ${SHOCKOLATE_PSP_INCLUDE_DIRS})
    target_compile_options(shockolate_psp_actors_c PRIVATE -include "${_psp_shims_dir}/actors_precomp.h")
    target_link_libraries(shockolate_psp_actors_c PUBLIC shockolate_psp_3d shockolate_psp_fix shockolate_psp_lg m)
    shockolate_psp_apply_common_flags(shockolate_psp_actors_c)

    add_library(shockolate_psp_play STATIC ${SHOCKOLATE_PSP_PLAY_SOURCES})
    target_include_directories(shockolate_psp_play PUBLIC
        "${_psp_shims_dir}"
        "${SHOCKOLATE_ROOT}/src/MacSrc"
        ${SHOCKOLATE_PSP_INCLUDE_DIRS}
        ${PSP_SDL2_INCLUDE_DIRS}
    )
    target_compile_definitions(shockolate_psp_play PRIVATE SHOCKOLATE_PSP_MAINLOOP=1)
    target_compile_options(shockolate_psp_play PRIVATE -include "${_psp_shims_dir}/fr_precomp.h")
    target_link_libraries(shockolate_psp_play PUBLIC shockolate_psp_lg m)
    shockolate_psp_apply_common_flags(shockolate_psp_play)

    add_library(shockolate_psp_adlmidi STATIC ${SHOCKOLATE_PSP_ADLMIDI_SOURCES})
    target_include_directories(shockolate_psp_adlmidi PUBLIC
        "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi/include"
        "${SHOCKOLATE_ROOT}/src/Libraries/adlmidi"
    )
    target_compile_options(shockolate_psp_adlmidi PRIVATE -O2)
    shockolate_psp_apply_common_flags(shockolate_psp_adlmidi)
endfunction()
