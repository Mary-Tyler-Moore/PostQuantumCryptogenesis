# PostQuantumCryptogenesis

I’m building a post-quantum cryptography and mathematics lab for the Sega Genesis using C99 and SGDK. The goal is to generate ML-KEM-512 keys on the console and visualize the polynomial vectors behind them.

![Cryptogenesis showing live controller input in BlastEm](docs/media/m00/controller-readout.gif)

## Build and run

From the project root on Debian 13 (x86-64), install the dependencies, then build and run:

```sh
sudo apt update
sudo apt install python3 build-essential curl default-jre-headless libgl1 libx11-6

make setup
make OUT=build/release
python3 tools/play.py
```

Setup downloads the pinned toolchain and BlastEm, then rebuilds SGDK. The build writes `build/release/Cryptogenesis.bin` and expects a fresh output directory. If you’ve already built the ROM, run `python3 tools/play.py` to launch it again.

In BlastEm, use the arrow keys for the D-pad, **A / S / D** for the Genesis **A / B / C** buttons, and **Enter** for Start. The boot screen should show `M0-PACK-1: PASS`. The launcher uses US NTSC settings and silent audio.

To run it on a Genesis, copy `build/release/Cryptogenesis.bin` to the Mega EverDrive Core microSD, safely unmount it, then cold-boot the console and select the ROM from the cartridge menu. The host tests and BlastEm checks have passed. Testing on my NTSC Model 1 is still pending.

Startup, controller polling, display routines and the built-in font come from SGDK.

[Boot screenshot](docs/media/m00/boot-diagnostic.png) · [Build and memory notes](docs/m00.md) · [SGDK license](docs/third-party/SGDK-license.txt) · [GCC runtime exception](docs/third-party/SGDK-COPYING.RUNTIME)
