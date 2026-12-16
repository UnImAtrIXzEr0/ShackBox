# Shackbox modes

Shackbox is an open replacement firmware stack for the Icom IC-705. It is
built on [Open705](https://github.com/va3bpf/Open705), va3bpf's open-source
IC-705 firmware (MIT): the Shackbox firmware is a fork of Open705, and this
repository is the other half, the digital-modes library it links.

The library is Rust. Each mode is a portable `no_std` crate with no heap,
tested with `cargo test` on a PC. One crate, `shackbox-ffi`, puts a C
interface over all of them and builds a static library,
`libshackbox_modes.a`, for the radio's Cortex-A9.

**Nothing here transmits until it has been bench-checked.** The firmware keeps every transmit
feature locked until it has been tried at low power into a dummy load
with deviation and spectrum measured. Most of the code below has only been
tested on a PC, much of it on synthetic signals only.

## Modes and status

"PC, synthetic" means tested on a PC against signals our own code or test
generators made; "PC, real audio" means also run against real off-air
recordings; "radio" means it has run on an IC-705.

### Receive

| Mode | Crate | Status |
| --- | --- | --- |
| FT8 | `ft8` | Decodes real signals on the radio in a development firmware build (not released). On the PC, ft8_lib's real recordings: 85% of what WSJT-X decoded (299 of 353), plus 21 more that pass the CRC. Decode time on the ARM about 7 s a slot. |
| FT4 | `ft8` (`ft4`) | PC, synthetic only; never tried on a real FT4 signal. Decode time on the ARM not measured. |
| WSPR | `wspr` | PC, synthetic (10 of 10 at -27 dB in 2500 Hz); one real band recording read 4 stations. Not tried on the radio. WSPR has no CRC: show a spot only once it repeats. |
| CW decoder | `cw` | PC, synthetic (0.4% of characters wrong at 11 dB in 250 Hz, 4% at 9 dB); one real recording decoded. Not tried on the radio. |
| RTTY | `rtty` | PC, synthetic (45.45 to 100 baud); one real 45-baud recording decoded. Not tried on the radio. |
| APRS / AFSK 1200 | `aprs` | PC, synthetic modem tests; parsing (plain, compressed, Mic-E, objects, messages, status) matches aprslib. Not tried on the radio. |
| AX.25 connected mode, packet BBS | `ax25link`, `bbs` | PC only, over simulated lossy channels and through our own AFSK modem; never against another vendor's station. |
| Feld Hell, FM Hell | `hell` | PC, synthetic. A real Feld Hell recording showed shapes but was not read as text. |
| SSTV Martin M1/M2 | `sstv` | PC, synthetic only. The format is from memory of the published descriptions and has not been checked against a real station or program. |
| ARDOP (ARQ, 200 to 2000 Hz) | `ardop` | PC: against itself and against ardopcf 1.0.4.1.3 on a PC (every frame type both ways through audio files, encoding byte for byte, live ARQ sessions through pipes at 200 to 2000 Hz). Never tried against ARDOP_Win, Winlink or a station on the air. No 600 baud FM frames. |
| Mode detector | `detect` | PC, synthetic; a short survey on real samples. It only guesses: the screen may offer a mode, never switch or transmit on it. |

Receiving SSB modes (FT8, FT4, WSPR, CW, RTTY, Hell, SSTV, ARDOP, the detector)
needs receive audio on the ARM; `audio` fans one audio feed out to several
decoders at their own rates. FT8, FT4 and WSPR receive share one work area
(`shackbox_rxmode.h`), claimed by one mode at a time.

### Transmit (all locked until bench-checked)

| Mode | Crate | Status |
| --- | --- | --- |
| FT8 (CQ, replies, contact sequencer) | `ft8` | Built; output decoded by our own receiver. Locked. |
| WSPR | `wspr` | Built; encoder matches a published known answer. Locked. |
| APRS beacons and messages, digipeater | `aprs` | Built; PC loopback only. Digipeater off by default and band-locked. Locked. |
| RTTY | `rtty` | Built; PC loopback only. Locked. |
| FM Hell | `hell` | Built; PC loopback only. Locked. |
| CW keyer | `cw` | Timing done; the key-line driver is not. Locked. |
| Packet BBS, AX.25 | `bbs`, `ax25link` | Built; band-locked (default 6 m and up; HF off until the operator adds ranges), sends station ID. Locked. |
| Feld Hell, SSTV | `hell`, `sstv` | Make audio, but the firmware has no audio transmit path yet. |
| ARDOP ARQ | `ardop` | Makes 12 kHz audio frames and says when to key; needs the SSB audio transmit path and PTT control the firmware does not have. Locked. |
| Antenna SWR sweep | `antenna` | Logic only (plan limits, state machine, analysis); refuses everything until bands are added. |

### Other

| What | Crate | Status |
| --- | --- | --- |
| Logbook | `logbook` | ADIF 3 export and import, dupe check, POTA activation count. PC only. |
| APRS radar and map geometry, SmartBeaconing | `aprs` | PC only; no drawing yet. |
| Baked street maps | `mapfile`, `tools/mapbake` | Streaming reader for the SD card and a PC tool that bakes OpenStreetMap extracts (format in `docs/MAP_FORMAT.md`). PC only, tested with made-up extracts. |
| Wi-Fi map page | `web/` | Plain JS page (radar and baked map) reading the station list from `sbx_webmap_stations_json`. Tested in a headless browser with mock data only. |

`docs/FEATURES.md` lists features asked for and their state.

## Build

The toolchain is pinned in `rust-toolchain.toml` (Rust 1.97.0 with the
`armv7a-none-eabihf` target).

```sh
cargo test --workspace --release                                   # all Rust tests
cargo clippy --workspace --all-targets --release -- -D warnings    # lints
cargo build --release -p shackbox-ffi --target armv7a-none-eabihf  # the radio library
# -> target/armv7a-none-eabihf/release/libshackbox_modes.a
```

Optional checks:

```sh
# C interface through Open705's real modes.h (any Open705 or Shackbox firmware checkout)
make -C crates/shackbox-ffi/c test OPEN705=/path/to/firmware
node web/test/o7map.test.js                                        # map file reader
cargo run -p aprs --release --example bench                        # APRS receive speed
```

Some slower or data-dependent tests are `#[ignore]`d (noise sweeps, real
recordings used in place); the crate docs and `CLAUDE.md` give the commands.

## How the firmware links it

Full notes are in `docs/INTEGRATION.md`. In short:

- Build `libshackbox_modes.a` as above and link it into the firmware's ARM
  program (`APP.BIN`) with `-Wl,--gc-sections` and `-Wl,--no-warn-mismatch`.
- Include the headers in `crates/shackbox-ffi/include/` (`shackbox_*.h`).
  Every C symbol starts with `sbx_`; constants start with `SBX_`.
- The `c/*_mode.c` files fill Open705's `struct dv_mode` for the modes that
  use the FM discriminator and frequency paths (APRS, WSPR, FT8, RTTY,
  FM Hell).
- The firmware's C code uses the soft-float calling convention and the
  library is built hard-float, so no function takes or returns a float or
  double by value; a test (`abi_guard`) enforces it. Call the library from
  one task that uses the FPU (Open705's `voc` task does).

`docs/RENAME.md` maps the old `o705_` names and paths to the new ones.

## Licence and credits

MIT; see `LICENSE`.

Shackbox is built on [Open705](https://github.com/va3bpf/Open705) by va3bpf
(MIT). FT8 LDPC tables are generated from kgoba's ft8_lib (MIT). No GPL code
is used or copied: the modes are written from published specifications, not
from Dire Wolf, fldigi, WSJT-X, JS8Call, slowrx or other GPL programs.
Every outside fixture, constant and data source is listed with its licence
in `docs/PROVENANCE.md`. Maps baked from OpenStreetMap data are ODbL and
must show "(c) OpenStreetMap contributors".
