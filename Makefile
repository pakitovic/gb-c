# Shortcuts for macOS and Linux over the CMake presets (README.md, "The
# player"). Windows uses the cmake commands directly.
#
#   make dev | make release   configure the preset with the SDL3 player,
#                             build it and open it with no ROM
#   make dev ROM=game.gb      the same, opening game.gb
#   make test                 build the dev preset and run the tests

.PHONY: dev release test

dev release:
	cmake --preset $@ -DGB_SDL3=ON
ifeq ($(ROM),)
	cmake --build build/$@ --target play
else
	cmake --build build/$@ --target gb_sdl3
	build/$@/src/frontends/sdl3/gb-c "$(ROM)"
endif

test:
	cmake --preset dev
	cmake --build build/dev
	ctest --test-dir build/dev --parallel 8
