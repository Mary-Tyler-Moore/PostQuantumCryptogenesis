TOOLCHAIN_ROOT ?= $(CURDIR)/.tools/genesis
OUT ?= build/release
.PHONY: release host-test setup
release:
	python3 tools/build_rom.py --toolchain-root "$(TOOLCHAIN_ROOT)" --out "$(OUT)"
setup:
	python3 tools/setup.py --root "$(TOOLCHAIN_ROOT)"
host-test:
	mkdir -p build/host
	$(CC) -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Isrc/portable src/portable/probe.c src/portable/packing.c tests/probe.c -o build/host/probe
	build/host/probe
