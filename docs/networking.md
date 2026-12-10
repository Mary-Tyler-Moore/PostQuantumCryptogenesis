# Genesis networking laboratory

The `n11-lab` profile runs the geometry and disposable ML-KEM-512 laboratory on
the Genesis. The Python relay schedules one console controller and serves
confirmed results to spectators. Browser polling does not repeat a console job.
The standalone profile preserves the offline three-button controller interface.

## Build and check

Use the Debian prerequisites and pinned setup command in the root README.
SGDK 2.11, m68k-elf GCC 13.1.0 and BlastEm are pinned in
[`tools/sgdk-lock.json`](../tools/sgdk-lock.json). Each ROM build needs a fresh
output directory.

```sh
make setup
make host-test
make network-test
make OUT=build/m08-release
make PROFILE=n11-lab OUT=build/n11-release
python3 tools/check_rom.py build/n11-release/Cryptogenesis.bin
```

The host tests use the system C compiler and Python standard library. They use
checked-in independent fixtures and simulated devices, without opening USB.
The optional `tools/build_n05_reference.py` accepts an explicitly supplied,
pinned mlkem-native checkout; it is not required by these commands or the ROM.

Both ROM profiles link the paired 32-bit Keccak implementation in
`src/portable/sponge.c` and `src/portable/sponge_phases.c`. The fixed lane and
rotation expressions are split across C functions to bound compiler stack use.
The readable 64-bit backend remains available to the primitive comparison tests.
The physical performance measurements in the README apply to the recorded
before and after builds. A new build identity does not constitute another
physical measurement. Stack margins observed in those exchanges do not establish
worst-case stack safety for every workload.

## Local relay

The runtime needs Linux, Python 3.12 or newer, Mono, a Mega EverDrive Core USB
connection and the separately installed Krikzz edlink runtime (`edlink.py` and
`edlink.exe`). Supply its directory explicitly. No vendor executable, private
artwork, tunnel account or machine-specific service file is bundled.
On Debian, install `mono-runtime` in addition to the README prerequisites.
The USB user needs permission to open the selected device, normally through
the `dialout` group. Reidentify the device path on each machine.

The Genesis must be ON for upload and relay operation. Uploading starts a new
application boot; preserve that boot while the relay owns USB. Do not run the
uploader or another USB client alongside the relay. A reset or power cycle
invalidates the current device session. Stop the relay and wait for
`LAB_STOPPED_USB_RELEASED` before using another USB tool. The console can be
turned off after the relay has stopped and public access has closed.

Upload the exact freshly built ROM with your verified local deployment tool.
Use its `build_id` from `build/n11-release/rom.json` below. The relay verifies
that identity before accepting console results. Choose local paths for `vendor`,
`runtime` and the visitor database outside the source checkout.

```sh
python3 host/lab_server.py \
  --vendor /absolute/path/to/edlink-runtime \
  --device /dev/ttyACM0 \
  --build BUILD_ID_FROM_ROM_JSON \
  --output /absolute/path/to/runtime \
  --visits /absolute/path/to/visits.db \
  --web host/geometry-web \
  --port 8090
```

Open `http://127.0.0.1:8090` locally. The relay binds to loopback. Public TLS and
tunnel setup are separate machine-local configuration. Keep visitor databases,
transport records, credentials and service configuration outside the public
source tree. Source excerpts in `host/geometry-web/code.json` retain the build
identity from which those unchanged excerpts were captured.

The EverDrive register adapter records its upstream revision and attribution in
[`src/platform/everdrive_link.c`](../src/platform/everdrive_link.c); its MIT notice
is in [`third_party/krikzz-LICENSE.txt`](../third_party/krikzz-LICENSE.txt).
Fixture provenance and the NIST notice remain in `tests/fixtures/`.
