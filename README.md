# PostQuantumCryptogenesis

I’m building a post-quantum cryptography and mathematics lab for the Sega Genesis using C99 and SGDK. The goal is to generate ML-KEM-512 keys on the console and visualize the polynomial vectors behind them.

![Cryptogenesis showing live controller input in BlastEm](docs/media/m00/controller-readout.gif)

## Plotter

Cryptogenesis has a 256 × 128 viewport with clipped lines, a movable cursor and five display tests. The captures below show the menu, drawing and finished results in BlastEm.

![Plotter walkthrough through all five display tests in BlastEm](docs/media/m01/menu-plot-cursor.gif)


## Build and run

From the project root on Debian 13 (x86-64):

```sh
sudo apt update
sudo apt install python3 build-essential curl default-jre-headless libgl1 libx11-6
make setup
make host-test
make OUT=build/m01-plotter-review
python3 tools/play.py --rom build/m01-plotter-review/Cryptogenesis.bin
```

Use a fresh build output directory. To launch an existing build, run the last command again. Setup downloads the pinned toolchain and BlastEm. The verified M0 ROM remains in `build/release`.

Use arrows for the D-pad, **A / S / D** for Genesis **A / B / C**, and **Enter** for Start. Select with Up/Down, execute with A, return with B, and switch views with C. Start opens the menu or resumes the plot. Move the cursor after READY. Wait for READY, Q 0 and FAIL 0 before inspecting a finished test. Results stay visible until you leave or rerun it.

For hardware, copy this ROM to the Mega EverDrive Core microSD, safely unmount and cold-boot the console. I tested the controller ROM on my NTSC Model 1. All eight controls worked on both cold boots. The Plotter build passes the host and BlastEm tests. I still need to try it on the console.

Startup, controller polling, display routines and the built-in font come from SGDK.

[SGDK license](docs/third-party/SGDK-license.txt) · [GCC runtime exception](docs/third-party/SGDK-COPYING.RUNTIME)
