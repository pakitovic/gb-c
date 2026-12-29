# The SDL3 frontend (docs/research/phase-9.md, D12, D15). Two parts:
#
#   loop/       the loop with no SDL: pacing, rewind, the picture tables,
#               the rumble average and the menu's moves; C17 under the
#               core's rules, built and tested on every CI target
#   headless.c  the loop with no window and no audio device, printing the
#               frame and audio hashes gb-romtest --hashes prints (D20);
#               bench code links it: the input script and the hashes
#
#   sdl/        the SDL3 layer, the player gb-c (D12, D14); built only
#               with GB_SDL3=ON, against SDL 3.4.22 fetched by its commit
#               into the asset cache, or an installed SDL3 with
#               GB_SDL3_SYSTEM=ON (cmake/GbSdl3.cmake)
add_library(gb_frontend_loop STATIC
  loop/battery.c loop/border.c loop/colour.c loop/grid.c loop/hub.c
  loop/hub_file.c loop/loop.c loop/menu.c loop/model.c loop/pair.c loop/paper.c
  loop/picture.c loop/printer.c loop/rewind.c loop/settings.c)
target_include_directories(gb_frontend_loop PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gb_frontend_loop
  PUBLIC gb::core gb::audio gb::persist gb::sgb gb::link gb::dmg07 gb::printer
  PRIVATE gb_compile_options)
if(MSVC)
  # snprintf() is standard C; MSVC's C4996 would turn it into an error
  # under /WX (settings.c).
  target_compile_definitions(gb_frontend_loop PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
if(NOT MSVC)
  target_link_libraries(gb_frontend_loop PUBLIC m) # colour.c, picture.c: pow()
endif()

add_executable(gb-headless headless.c)
target_link_libraries(gb-headless PRIVATE
  gb_frontend_loop bench_common gb::persist gb_compile_options)
if(MSVC)
  target_compile_definitions(gb-headless PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# --- The SDL3 player ----------------------------------------------------------
option(GB_SDL3 "Build the SDL3 player (fetches and builds SDL3)" OFF)
option(GB_SDL3_SYSTEM "Use an installed SDL3 instead of the pinned one" OFF)
# GB_SDL3_STATUS says whether the player is built: OFF, OK or MISSING. A
# failed fetch or build of SDL only warns, so CI, which asks for the player,
# reads it and fails instead of passing without it (.github/workflows/ci.yml).
set(GB_SDL3_STATUS OFF CACHE INTERNAL "")
if(GB_SDL3)
  include(GbSdl3)
  gb_provide_sdl3(gb_sdl3_result)
  set(GB_SDL3_STATUS ${gb_sdl3_result} CACHE INTERNAL "")
  if(gb_sdl3_result STREQUAL "OK")
    add_executable(gb_sdl3
      sdl/audio.c sdl/config.c sdl/four.c sdl/input.c sdl/link.c sdl/main.c
      sdl/menu.c sdl/printer.c sdl/slots.c sdl/video.c)
    set_target_properties(gb_sdl3 PROPERTIES OUTPUT_NAME gb-c)
    target_link_libraries(gb_sdl3 PRIVATE
      gb_frontend_loop SDL3::SDL3 gb_compile_options)
    if(MSVC)
      target_compile_definitions(gb_sdl3 PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    # cmake --build build/<preset> --target play builds the player and opens
    # it with no ROM, to pick one from its menu; the root Makefile wraps it
    # as make dev and make release (maintainer's request, 2026-12-11).
    add_custom_target(play
      COMMAND $<TARGET_FILE:gb_sdl3>
      DEPENDS gb_sdl3
      USES_TERMINAL
      COMMENT "Opening the gb-c player")
  endif()
endif()
