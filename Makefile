# Shortcuts for macOS and Linux over the CMake presets (README.md, "The
# player"). Windows uses the cmake commands directly.
#
#   make dev | make release   configure the preset with the SDL3 player,
#                             build it and open it with no ROM
#   make dev ROM=game.gb      the same, opening game.gb
#   make test                 build the dev preset and run the tests
#   make rom-report           run the ROM reports (tests/roms/reports/) on
#                             the release preset and write them to reports/
#   make rom-report REPORT=blargg   one report only
#
# GB_SDL3=ON stays in the build folder's cache, so after make dev the dev
# preset, make test included, builds the player too.

.PHONY: dev release test rom-report

# The ROM's path as the player gets it: a leading ~/ expanded, which zsh,
# macOS's shell, leaves as it is after ROM=, and a relative path made
# absolute, so the recent ROMs list still finds it from elsewhere. Done
# in the shell, so a path with spaces stays whole.
ROM_PATH = rom='$(ROM)'; \
	case "$$rom" in "~/"*) rom="$$HOME/$${rom\#\~/}";; esac; \
	case "$$rom" in /*) ;; *) rom="$$PWD/$$rom";; esac

dev release:
	cmake --preset $@ -DGB_SDL3=ON
	@grep -qx 'GB_SDL3_STATUS:INTERNAL=OK' build/$@/CMakeCache.txt || { \
	  echo 'The SDL3 player could not be configured: see the SDL3' \
	       'warning above (on Linux, the packages in' \
	       '.github/scripts/install-sdl3-deps.sh).' >&2; exit 1; }
ifeq ($(ROM),)
	cmake --build build/$@ --target play
else
	cmake --build build/$@ --target gb_sdl3
	@$(ROM_PATH); echo "Opening $$rom"; \
	  build/$@/src/frontends/sdl3/gb-c "$$rom"
endif

test:
	cmake --preset dev
	cmake --build build/dev
	ctest --test-dir build/dev --parallel 8

# Only gb-romtest is built: every test of a report's row runs it. The
# script needs Python 3.11 or newer.
rom-report:
	cmake --preset release
	cmake --build build/release --target gb-romtest --parallel
	python3 tools/rom-report/rom_report.py --build build/release \
	  $(if $(REPORT),--report $(REPORT))
