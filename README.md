# PostQuantumCryptogenesis

I’m building a post-quantum cryptography and mathematics lab for the Sega Genesis using C99 and SGDK. The goal is to generate ML-KEM-512 keys on the console and visualize the polynomial vectors behind them.

## Milestone 0 - Controller input

![Cryptogenesis showing live controller input in BlastEm](docs/media/m00/controller-readout.gif)

## Milestone 1 - Plotter and display tests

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

## Milestone 2 - Lattices and wireframes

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

## Milestone 3 - Polynomial arithmetic and coefficient inspector

You can select a coefficient and read its residue, centered value and hex on the plot captured in BlastEm.

![Selecting polynomial coefficients and ending on index 255 in BlastEm](docs/media/m03/coefficient-selection.gif)

The heatmap shows the same fixture and selection, with index 255 in the bottom-right cell.

![Polynomial heatmap with coefficient 255 selected in BlastEm](docs/media/m03/coefficient-heatmap.png)

## Milestone 4 - Hashing, sampling and NTT

The BlastEm histogram compares sampled noise with the theoretical counts on the same scale.

![Noise histogram for a deterministic eta-2 fixture in BlastEm](docs/media/m04/noise-histogram.png)

You can step through NTT stages and inspect the selected butterfly's indices, twiddle and values in BlastEm.

![Stepping through NTT stages and selecting a butterfly in BlastEm](docs/media/m04/ntt-stages.gif)

## Milestone 5 - ML-KEM-512 key generation

The Genesis generates both keys and compares every byte with independent answers.

![Both ML-KEM-512 keys passing full comparisons in BlastEm](docs/media/m05/key-comparisons.png)

You can switch matrix entries at the same coefficient index and inspect their different values.

![Switching asymmetric ML-KEM matrix entries in BlastEm](docs/media/m05/matrix-entries.gif)

## Milestone 6 - Key geometry

The overlay shows secret, error and public coefficients on the same absolute scale, captured in BlastEm.

![ML-KEM key vectors overlaid with a shared-scale legend in BlastEm](docs/media/m06/key-overlay.png)

You can select point 32 and open the eight coefficients that produced it on the same fixture.

![Selecting point 32 and inspecting its source coefficients in BlastEm](docs/media/m06/point-source.gif)

## Milestone 7 - Encapsulation and decapsulation

You can generate keys, encapsulate and decapsulate, then compare all 32 shared-secret bytes before viewing the two fingerprints in BlastEm.

![ML-KEM stages and two independently rendered fingerprints in BlastEm](docs/media/m07/kem-stages.gif)

The modified fixture has its own screen comparing the returned bytes with an independent known answer.

![Modified-ciphertext fixture matching its known answer in BlastEm](docs/media/m07/modified-fixture.png)

## Milestone 8 - Coxeter projections and lattice patterns

Step through the projection and follow one vertex of the 6D cube through its 12-step orbit in BlastEm.

![B6 cube projection and highlighted vertex in BlastEm](docs/media/m08/b6-cube-gallery.gif)

### B6 lattice patch

This patch has 61 points, and you can press C to hide the edges.

![B6 strip-projection patch in BlastEm](docs/media/m08/b6-strip-gallery.png)

## Build and run

From the project root on Debian 13 (x86-64):

```sh
sudo apt update
sudo apt install python3 build-essential curl default-jre-headless libgl1 libx11-6
make setup
make host-test
make OUT=build/m08-release
python3 tools/play.py --rom build/m08-release/Cryptogenesis.bin
```

Setup downloads the toolchain and BlastEm. Each build needs a fresh output directory. If you’ve already built the ROM, just run the launch command above.

In BlastEm, the arrow keys act as the D-pad. A, S, and D map to the Genesis A, B, and C buttons. Enter is Start.

I test each milestone on my NTSC Sega Genesis Model 1.

Startup, controller polling, display routines and the built-in font come from SGDK.

[SGDK license](docs/third-party/SGDK-license.txt) · [GCC runtime exception](docs/third-party/SGDK-COPYING.RUNTIME)
