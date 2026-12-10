# PostQuantumCryptogenesis

Cryptogenesis is a post-quantum cryptography and mathematics app for the Sega Genesis. I created it because I wanted to see if the console's Motorola 68000 processor could generate an ML-KEM-512 key pair and draw the polynomial vectors behind it. The console now runs the full key exchange, and you can try it from your browser.

Sega released the console in Japan as the Mega Drive in 1988. It has a Motorola 68000 and an 8-bit Zilog Z80. What I like about the Genesis as an embedded development platform is that I can run the math on the 68000, step through it with a controller, and see the result on my CRT.

The milestones below follow the order I built the project. I started by setting up the toolchain and booting a ROM that let me check every button on my three-button controller. Then I wrote a tile-based plotter and tested what happened when I drew more lines than the console could upload in one frame. Once that worked, I used the plotter to explore square and triangular lattices, rotate a tesseract, and project a six-dimensional cube onto the screen.

The cryptography started with a single polynomial. You can pick one of its 256 coefficients and find the same value on both a plot and a heatmap. From there I added SHA-3 hashing, noise sampling, and an inspector that lets you step through the number-theoretic transform. With those pieces in place, the Genesis could generate a key pair, encapsulate a shared secret, and recover it through decapsulation. I checked the results against independent test vectors. In the key geometry view, you can select a plotted point and see the eight coefficients that put it there.

Profiling showed that the Genesis spent much of the exchange in Keccak, the permutation used by SHA-3 and SHAKE. I replaced repeated index calculations with fixed indices and split the work into smaller C functions. On my Model 1, that change cut the median time for a full exchange from 2,313 to 642 VBlanks, a **3.60× speedup**. I ran the same test three times before and after the change. All six runs passed.

I added networking because I wanted people to be able to try this on my Genesis from their own phones. I started with a small HTTP server on the 68000 that returned a page showing the ROM’s build ID and uptime. As the project grew, I moved browser connections and job scheduling to a Debian 13 server and used ngrok to make the site public. When you rotate a shape or run a key exchange, the server sends the request over USB and the Genesis does the math. One person can control the console while everyone else follows along in their browser.

[Try Cryptogenesis on my Sega Genesis](https://www.postquantumcryptogenesis.com)

## Networking

When you tap Compute, the Motorola 68000 runs the geometry or cryptographic operation. A Debian 13 server schedules access to the console and passes results over USB. Chromium displays the returned data.

One visitor controls the console at a time. Other visitors can browse confirmed results or use Follow CRT to see the controller's output. [Open the live gallery](https://www.postquantumcryptogenesis.com/tesseract).

These recordings show Chromium's 390 × 720 mobile viewport at 100% zoom, using touch controls and results from my physical Genesis Model 1.

### Shared control

You can follow the same confirmed job from a second Chromium session without taking control.

![A spectator using Follow CRT receives the controller's Tesseract step as job 314](docs/media/networking-gallery/shared-control.gif)

*One step in the controller session arrives as job 314 in this spectator view.*

### Tesseract

You can run the rotation, pause at a pose, switch planes and step once.

![Tesseract rotating in X–W, pausing, switching to X–Y and stepping once](docs/media/networking-gallery/tesseract.gif)

*I pause at 56/256 turn, switch from X–W to X–Y, then step to 64/256.*

### B6 Pattern Lab

You can change the window or choose a seed to see different projected point sets.

#### Window

![Reset B6 window shifting from 61 to 63 and 68 points, then resizing to 82 points](docs/media/networking-gallery/b6-window.gif)

*Reset starts at 61 points. Two shifts give 63 and 68; enlarging the window gives 82. Restoring its size returns to 68.*

#### Seeds

![Four B6 seed patterns with 12, 60, 160 and 64 vertices, followed by two edge overlays](docs/media/networking-gallery/b6-seeds.gif)

*The four seeds show 12, 60, 160 and 64 vertices. I add edges to the 64-vertex pattern, then hold on the 160-vertex pattern with 1,440 edges.*

### 3D Cubic Grid

Rotation makes the depth of the grid easier to see.

![Cubic grid rotating from a flat 32/256 pose to a deep 64/256 pose and pausing](docs/media/networking-gallery/cubic-grid.gif)

*I start at 32/256 turn, run to 64/256 and pause with the receding edges visible.*

### 6D Cube

You can rotate the same 64-vertex cube in different coordinate planes.

![The same 6D cube rotating first in plane 1–2 and then in plane 1–6](docs/media/networking-gallery/cube-6d.gif)

*The plane label stays visible as I rotate in 1–2, switch to 1–6 and rotate again.*

### B6 Lattice Patch

You can hide the edges while keeping the same point set.

![The same 61-point B6 patch with its 108 edges visible, hidden and restored](docs/media/networking-gallery/lattice-patch.gif)

*The 61 points stay in place as I hide and restore the 108 edges.*

### Key Exchange

The console runs Generate, Encapsulate and Decapsulate on the named disposable KEM-ACVP-1-1 fixture.

![ML-KEM-512 stages passing, followed by a 32-byte match and equal ENC and DEC fingerprints](docs/media/networking-gallery/key-exchange.gif)

*Waiting between stages is shortened. The final hold shows 32/32 matches and both fingerprints, 75B26BF0D3606259. The performance table below gives measured timings.*

### Key Geometry

Point 32 lets you inspect coefficients 0–7 of the second polynomial while switching layers.

![Point 32 remains selected while eight source coefficients change between the s, e and t layers](docs/media/networking-gallery/key-geometry.gif)

*I keep point 32 selected through s, e and t, then return to s. The coefficients and shared scale remain visible.*

## Milestone 0 - Controller input

<img src="docs/media/m00/controller-readout.gif" alt="Cryptogenesis showing live controller input" width="640" height="448">

## Milestone 1 - Plotter and display tests

### Clipped lines

The lines stop at the viewport edges.

<img src="docs/media/m01/clipped-lines.gif" alt="Lines clipping at the viewport edges" width="640" height="448">

### Scattered points

Cyan and amber points spread across the screen.

<img src="docs/media/m01/scattered-points.gif" alt="Scattered cyan and amber points" width="640" height="448">

### Dense lines

Closely spaced lines build up into a grid over several frames.

<img src="docs/media/m01/dense-lines.gif" alt="Dense lines progressively forming a grid" width="640" height="448">

### Queue saturation

The amber block stays visible as the queued tiles finish drawing.

<img src="docs/media/m01/queue-saturation.gif" alt="Amber block surviving queued tile updates" width="640" height="448">

### Pending view switches

The earlier bands disappear, leaving a cyan border and an amber X.

<img src="docs/media/m01/pending-view-switches.gif" alt="Pending view switches settling to a cyan border and amber X" width="640" height="448">

## Milestone 2 - Lattices and wireframes

### Square and triangular lattices

Switching presets shows how the rows line up in each lattice.

<img src="docs/media/m02/lattice-presets.gif" alt="Square and triangular lattice presets" width="640" height="448">

### Editing the basis

Changing B1 and B2 reshapes the fundamental cell, and zooming makes it easier to inspect.

<img src="docs/media/m02/editing-basis.gif" alt="Editing both lattice basis vectors and zooming" width="640" height="448">

### Same lattice, different basis

The coordinates change from (1,1) to (0,1), but the cross stays in the same place.

<img src="docs/media/m02/same-lattice.gif" alt="Changing basis and restoring it while the selected lattice point stays put" width="640" height="448">

### Wireframes

#### 3D cubic grid

Stepping through a few rotation angles makes the grid's depth visible.

<img src="docs/media/m02/cubic-grid.gif" alt="3D cubic grid at several rotation angles" width="640" height="448">

#### Tesseract

The rotating wireframe shows a projection of the tesseract's 16 vertices and 32 edges.

<img src="docs/media/m02/tesseract.gif" alt="Tesseract rotating through several poses and pausing" width="640" height="448">

#### 6D cube

You can rotate the 6D cube in different planes. This view shows all 64 vertices and 192 edges.

<img src="docs/media/m02/hypercube-rotation.gif" alt="6D cube rotating in coordinate plane 1 and 2" width="640" height="448">

## Milestone 3 - Polynomial arithmetic and coefficient inspector

You can select a coefficient and read its residue, centered value and hex on the plot.

<img src="docs/media/m03/coefficient-selection.gif" alt="Selecting polynomial coefficients and ending on index 255" width="640" height="448">

The heatmap shows the same fixture and selection, with index 255 in the bottom-right cell.

<img src="docs/media/m03/coefficient-heatmap.png" alt="Polynomial heatmap with coefficient 255 selected" width="640" height="448">

## Milestone 4 - Hashing, sampling and NTT

The histogram compares sampled noise with the theoretical counts on the same scale.

<img src="docs/media/m04/noise-histogram.png" alt="Noise histogram for a deterministic eta-2 fixture" width="640" height="448">

You can step through NTT stages and inspect the selected butterfly's indices, twiddle and values.

<img src="docs/media/m04/ntt-stages.gif" alt="Stepping through NTT stages and selecting a butterfly" width="640" height="448">

## Milestone 5 - ML-KEM-512 key generation

The Genesis generates both keys and compares every byte with independent answers.

<img src="docs/media/m05/key-comparisons.png" alt="Both ML-KEM-512 keys passing full comparisons" width="640" height="448">

You can switch matrix entries at the same coefficient index and inspect their different values.

<img src="docs/media/m05/matrix-entries.gif" alt="Switching asymmetric ML-KEM matrix entries" width="640" height="448">

## Milestone 6 - Key geometry

The overlay shows secret, error and public coefficients on the same absolute scale.

<img src="docs/media/m06/key-overlay.png" alt="ML-KEM key vectors overlaid with a shared-scale legend" width="640" height="448">

You can select point 32 and open the eight coefficients that produced it on the same fixture.

<img src="docs/media/m06/point-source.gif" alt="Selecting point 32 and inspecting its source coefficients" width="640" height="448">

## Milestone 7 - Encapsulation and decapsulation

You can generate keys, encapsulate and decapsulate, then compare all 32 shared-secret bytes before viewing the two fingerprints.

<img src="docs/media/m07/kem-stages.gif" alt="ML-KEM stages and two independently rendered fingerprints" width="640" height="448">

The modified fixture has its own screen comparing the returned bytes with an independent known answer.

<img src="docs/media/m07/modified-fixture.png" alt="Modified-ciphertext fixture matching its known answer" width="640" height="448">

## Milestone 8 - Coxeter projections and lattice patterns

Step through the projection and follow one vertex of the 6D cube through its 12-step orbit.

<img src="docs/media/m08/b6-cube-gallery.gif" alt="B6 cube projection and highlighted vertex" width="640" height="448">

### B6 lattice patch

This patch has 61 points, and you can press C to hide the edges.

<img src="docs/media/m08/b6-strip-gallery.png" alt="B6 strip-projection patch" width="640" height="448">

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

BlastEm maps the arrow keys to the D-pad. A, S, and D map to the Genesis A, B, and C buttons. Enter is Start.

I test each milestone on my NTSC Sega Genesis Model 1.

Startup, controller polling, display routines and the built-in font come from SGDK.

[SGDK license](docs/third-party/SGDK-license.txt) · [GCC runtime exception](docs/third-party/SGDK-COPYING.RUNTIME)

## Performance

Performance profiling pointed to Keccak as the main cost. The Keccak implementation uses fixed lane indices and rotation amounts. I split the permutation into smaller C functions to limit stack use. The full exchange still runs on the Motorola 68000.

I timed three exchanges on my NTSC Model 1 before the Keccak change (`7c1ac8f12de2`) and three after it (`ea014278361f`). The table shows the median for each operation in VBlanks.

| Operation | Before | After |
| --- | ---: | ---: |
| Generate | 686 | 167 |
| Encapsulate | 700 | 201 |
| Decapsulate, compare, and fingerprint | 927 | 274 |
| Complete exchange | 2,313 | 642 |

All six exchanges passed the full fixture checks, including keys, ciphertext, all 32 secret bytes and both expected fingerprints. The complete exchange used **72.2% fewer VBlanks**, a **3.60× speedup**.

The host measured median totals of **40.586 s versus 12.700 s** across the three operation intervals, including transfers and decoding. Those host intervals include work outside the console's native VBlank timing.

Both builds showed **3,606 bytes of free heap**. With the optimized Keccak code, peak stack use during these exchanges was **1,894 of 2,560 bytes**, leaving **666 bytes**. Other workloads still need worst-case stack testing.

For graphics, an earlier Tesseract comparison removed the extra Python launcher and invoked the same vendor USB tool through Mono directly. The median **browser update interval** went from **383.32 ms to 333.32 ms**, over 30 intervals per run. The public HTTPS measurements followed confirmed SVG updates. They do not measure CRT frame rate.

For shared access, the 500-visitor trials used simulated HTTP sessions on loopback with a physical Genesis backend. The p95 HTTP response was about **313 ms for spectators** and **291 ms under control contention**. Each trial executed three hardware actions. Serving the confirmed result to many viewers avoids repeating the calculation on the console.
