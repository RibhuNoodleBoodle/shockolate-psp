# Shockolate PSP port — desktop oracle initial cache (M01)
# Configures an offline desktop build with sound enabled via pinned
# root-local SDL2_mixer 2.8.2, system SDL2, and optional synth/GL disabled.

set(ENABLE_OPENGL OFF CACHE BOOL "Disable OpenGL support" FORCE)
set(ENABLE_SDL2 "ON" CACHE STRING "Use host SDL2" FORCE)
set(ENABLE_SOUND "BUNDLED" CACHE STRING "Use pinned root-local SDL2_mixer 2.8.2" FORCE)
set(ENABLE_FLUIDSYNTH "OFF" CACHE STRING "Disable FluidSynth MIDI support" FORCE)

get_filename_component(_port_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(FETCHCONTENT_SOURCE_DIR_SDL2_MIXER "${_port_root}/.port/deps/SDL_mixer" CACHE PATH "Pinned local SDL2_mixer 2.8.2 source directory" FORCE)
unset(_port_root)

set(SDL2MIXER_SAMPLES OFF CACHE BOOL "Disable SDL2_mixer sample programs" FORCE)
set(SDL2MIXER_VENDORED OFF CACHE BOOL "Disable vendored third-party libraries" FORCE)
