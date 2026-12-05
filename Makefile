TOOLCHAIN_ROOT ?= $(CURDIR)/.tools/genesis
OUT ?= build/m03-release
.PHONY: release host-test setup
release:
	python3 tools/build_rom.py --toolchain-root "$(TOOLCHAIN_ROOT)" --out "$(OUT)"
setup:
	python3 tools/setup.py --root "$(TOOLCHAIN_ROOT)"
host-test:
	mkdir -p build/host
	$(CC) -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Isrc/portable src/portable/probe.c src/portable/packing.c tests/probe.c -o build/host/probe
	build/host/probe

	mkdir -p build/host/scenes
	$(CC) -std=c99 -pedantic -Wall -Wextra -Werror -O2 src/portable/plot.c src/portable/upload.c src/portable/scenes.c tests/display.c -o build/host/display
	build/host/display build/host/scenes

	$(CC) -std=c99 -pedantic -Wall -Wextra -Werror -O2 src/portable/plot.c src/portable/geometry.c src/portable/geometry_draw.c tests/geometry.c -lm -o build/host/geometry
	build/host/geometry build/host/scenes

	$(CC) -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Isrc/portable src/portable/polynomial.c src/portable/inspector.c src/portable/geometry.c src/portable/plot.c tests/polynomial.c -o build/host/polynomial
	build/host/polynomial build/host/scenes
