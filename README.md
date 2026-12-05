# PostQuantumCryptogenesis

I’m building a post-quantum cryptography and mathematics lab for the Sega Genesis using C99 and SGDK. The goal is to generate ML-KEM-512 keys on the console and visualize the polynomial vectors behind them.

![Cryptogenesis showing live controller input in BlastEm](docs/media/m00/controller-readout.gif)

## Plotter and display tests

### Clipped lines

The lines stop at the viewport edges.

![Lines clipping at the viewport edges in BlastEm](docs/media/m01/clipped-lines.gif)

### Scattered points

Cyan and amber points spread across the screen.

![Scattered cyan and amber points in BlastEm](docs/media/m01/scattered-points.gif)

### Dense lines

Closely spaced lines build up into a grid over several frames.

![Dense lines progressively forming a grid in BlastEm](docs/media/m01/dense-lines.gif)

### Queue saturation

The amber block stays visible as the queued tiles finish drawing.

![Amber block surviving queued tile updates in BlastEm](docs/media/m01/queue-saturation.gif)

### Pending view switches

The earlier bands disappear, leaving a cyan border and an amber X.

![Pending view switches settling to a cyan border and amber X in BlastEm](docs/media/m01/pending-view-switches.gif)

## Geometry

These clips show Cryptogenesis running in BlastEm.

### Square and triangular lattices

Switching presets shows how the rows line up in each lattice.

![Square and triangular lattice presets in BlastEm](docs/media/m02/lattice-presets.gif)

### Editing the basis

Changing B1 and B2 reshapes the fundamental cell, and zooming makes it easier to inspect.

![Editing both lattice basis vectors and zooming in BlastEm](docs/media/m02/editing-basis.gif)

### Same lattice, different basis

The coordinates change from (1,1) to (0,1), but the cross stays in the same place.

![Changing basis and restoring it while the selected lattice point stays put in BlastEm](docs/media/m02/same-lattice.gif)

### Wireframes

#### 3D cubic grid

Stepping through a few rotation angles makes the grid's depth visible.

![3D cubic grid at several rotation angles in BlastEm](docs/media/m02/cubic-grid.gif)

#### Tesseract

The rotating wireframe shows a projection of the tesseract's 16 vertices and 32 edges.

![Tesseract rotating through several poses and pausing in BlastEm](docs/media/m02/tesseract.gif)

#### 6D cube

You can rotate the 6D cube in different planes. This view shows all 64 vertices and 192 edges.

![6D cube rotating in coordinate plane 1 and 2, captured in BlastEm](docs/media/m02/hypercube-rotation.gif)

## Build and run

From the project root on Debian 13 (x86-64):

```sh
sudo apt update
sudo apt install python3 build-essential curl default-jre-headless libgl1 libx11-6
make setup
make host-test
make OUT=build/m02-release-final
python3 tools/play.py --rom build/m02-release-final/Cryptogenesis.bin
```

Setup downloads the toolchain and BlastEm. Each build needs a fresh output directory. If you’ve already built the ROM, just run the launch command above.

In BlastEm, the arrow keys act as the D-pad. A, S, and D map to the Genesis A, B, and C buttons. Enter is Start.

I tested the controller ROM on my NTSC Model 1. All eight controls worked on both cold boots. I tested the Plotter on my Genesis. I tested the M2 geometry views on my Genesis.

Startup, controller polling, display routines and the built-in font come from SGDK.

[SGDK license](docs/third-party/SGDK-license.txt) · [GCC runtime exception](docs/third-party/SGDK-COPYING.RUNTIME)
