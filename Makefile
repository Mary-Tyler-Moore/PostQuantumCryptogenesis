TOOLCHAIN_ROOT ?= $(CURDIR)/.tools/genesis
OUT ?= build/m08-release
PROFILE ?= standalone
.PHONY: release host-test setup
release:
	python3 tools/build_rom.py --toolchain-root "$(TOOLCHAIN_ROOT)" --out "$(OUT)" --profile "$(PROFILE)"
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

	$(CC) -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Isrc/portable src/portable/encoding.c src/portable/polynomial.c src/portable/inspector.c src/portable/geometry.c src/portable/plot.c tests/polynomial.c -o build/host/polynomial
	build/host/polynomial build/host/scenes

	$(CC) -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Isrc/portable src/portable/sponge.c src/portable/sponge_phases.c src/portable/sampling.c src/portable/ntt.c src/portable/encoding.c src/portable/polynomial.c src/portable/m04.c tests/m04.c -o build/host/m04
	build/host/m04
	$(CC) -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Isrc/portable src/portable/m04_display.c src/portable/encoding.c src/portable/polynomial.c src/portable/ntt.c src/portable/plot.c tests/m04_display.c -o build/host/m04-display
	build/host/m04-display build/host/scenes

	python3 tests/keygen.py

	python3 tests/key_geometry.py

	python3 tests/kem.py

	python3 tests/coxeter.py

.PHONY: network-test
network-test:
	python3 tests/n02_client.py
	python3 tests/n03_link.py
	python3 tests/n04_keys.py
	python3 tests/n05_interop.py
	python3 tests/n06_localhost.py
	python3 tests/n09_http.py
	python3 tests/n10_geometry.py
	python3 tests/n10_gallery.py
	python3 tests/n10_pattern.py
	python3 tests/n10_wireframes.py
	python3 tests/n10_relay.py
	python3 tests/web_scheduler.py
	mkdir -p build/host
	$(CC) -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Isrc/portable src/portable/web_lab.c src/portable/keygen.c src/portable/kem.c src/portable/key_geometry.c src/portable/ntt.c src/portable/sampling.c src/portable/sponge.c src/portable/sponge_phases.c src/portable/polynomial.c src/portable/encoding.c src/portable/geometry.c src/portable/plot.c tests/web_lab.c -o build/host/web-lab
	build/host/web-lab
