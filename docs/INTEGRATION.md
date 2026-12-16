# Putting the modes into Open705

Not done yet: everything here is planned against Open705's `develop` branch
(read 2026-12-14) and still has to be built and tried on a radio. Agree it in
an issue first (docs/OPEN705_ISSUE.md); Open705 closes untested pull
requests.

## 1. Build the library

```sh
cargo build --release -p shackbox-ffi --target armv7a-none-eabihf
# -> target/armv7a-none-eabihf/release/libshackbox_modes.a
```

`.cargo/config.toml` sets `-C target-cpu=cortex-a9`.

### The float ABI (read this)

Open705 builds C with `-mcpu=cortex-a9` and the soft-float calling
convention (`-mfloat-abi=softfp`, `src/Makefile`). Its digital modes and
vocoders use the VFP/NEON unit inside their own code (`FPU_CFLAGS`), in the
`voc` task, which calls `portTASK_USES_FLOATING_POINT()`.

Stable Rust has no softfp target: `armv7a-none-eabi` never emits FPU
instructions (every float op becomes a library call), and forcing
`+neon,+vfp3` on it crashes rustc 1.97. So the library is built hard-float
(`armv7a-none-eabihf`), and its C interface passes **no float or double by
value**. With only integers and pointers in arguments and returns, the two
conventions are the same. A test (`abi_guard`) fails if a float sneaks into
a signature or the header.

GNU ld refuses to mix objects with different `Tag_ABI_VFP_args` unless told:
add `-Wl,--no-warn-mismatch` to the link of `APP.BIN`. Check with
`arm-none-eabi-readelf -A` on the final ELF that nothing else changed.

The library uses D0 to D31 like Open705's NEON mode code, so it must run in
a task that called `portTASK_USES_FLOATING_POINT()` (the `voc` task does).

### memcpy and friends

The archive carries Rust's `compiler_builtins`, which defines `memcpy`,
`memset` and others as **weak** symbols, so Open705's own definitions win.
Link with `--gc-sections` (Open705 already does) to drop unused code; the
`.a` is large because it holds all of `core` and debug info, not because the
mode is.

## 2. Add the mode

1. Copy `crates/shackbox-ffi/c/aprs_mode.c` to `src/modes/` and
   `crates/shackbox-ffi/include/open705_aprs.h` to `src/include/` (or add
   the include path).
2. In `src/modes/modes.h`: `extern const struct dv_mode dv_aprs;`.
3. In `src/dsp/rx.h`: `#define RX_APRS 0x27`, and make the SHARC run
   `rx_link` for it like `RX_DSTAR .. RX_NXDN96` (check `src/dsp/main.c`
   where the receive machine is picked, and the channel filter: 12.5 kHz is
   right for 1200 baud AFSK).
4. In the ARM mode table (`app/voc_cmd.c`, `drivers/radio.c`): add APRS
   with the same rate word as the other modes (`LINK_WORD`, 24 kHz
   discriminator, 8 kHz audio).
5. In the Makefile: compile `aprs_mode.c` with the mode flags, link
   `libshackbox_modes.a`, add `-Wl,--no-warn-mismatch`.

## 3. Transmit

APRS sends whole frames on its own schedule, unlike voice, which follows
PTT. The UI queues a frame (`o705_aprs_send_position`, `_send_message`),
then keys the transmitter while `o705_aprs_tx_pending()` is 1. The
transmitter calls `dv_aprs.tx_start()`, then `tx_sample()` until it returns
0 (preamble, frame, tail flags all sent), then drops.

Defaults: 3000 Hz peak tone deviation (`o705_aprs_set_deviation`), 30-flag
TXDELAY = 200 ms (`o705_aprs_set_txdelay`). The tones go out flat (no
pre-emphasis); receivers de-emphasize, which costs the 2200 Hz tone about
5 dB. Most decoders handle that; measure on the bench and add pre-emphasis
if needed.

**Bench first:** low power into a dummy load, deviation on the service
monitor, spectrum on the SDR, and decode by a known-good TNC or Dire Wolf
before any on-air test.

## 4. Screens

- List: `o705_aprs_station_count()` / `o705_aprs_station_get()`, sorted by
  distance from the GPS fix (`aprs::stations::distance_bearing` has the
  math, or do it in C).
- Raw traffic and the log: `o705_aprs_on_frame()` gives TNC2 text per frame.
- Map: see the roadmap doc's APRS maps section.

## 5. What to measure on the radio

- CPU: the PC does 120 s of discriminator in 0.066 s (about 1800x real
  time, 23 ns a sample). A 400 MHz Cortex-A9 should still be tens of times
  faster than real time; measure it with Open705's `voc_bench` approach.
- Receive: frames decoded from a live 144.390 channel versus a reference
  TNC or Dire Wolf on the same signal; the WA8LMF TNC test CD (track 2)
  resampled to 24 kHz is the standard comparison.
- Transmit: deviation, TXDELAY needed by your local digipeaters, decode by
  aprs.fi through an iGate.

## 6. The other modes

Same library, same float-ABI rule, same link flags. Each has a header in
`crates/shackbox-ffi/include/` and was tested on a PC only.

| Mode | Header | How it is used |
| --- | --- | --- |
| CW keyer and decoder | `open705_cw.h` | Call `o705_cw_tick()` every 1 ms and drive the key line with its result (the key-line driver and the KEY jack pins are bench work, not done). Feed 8 kHz audio from the remote-audio feed (`7F 00 00 kk`, k=6 for 8 kHz) to `o705_cw_rx_samples()`. |
| WSPR transmit | `open705_wspr.h`, `c/wspr_mode.c` | A `dv_mode` (transmit only; receive does nothing). Start on the second `o705_wspr_seconds_to_start()` gives, set the radio to the dial frequency (144.489 MHz on 2 m), then run `tx_sample()` until it returns 0. 3 samples per call, 162 symbols, 110.6 s. |
| AX.25 connected mode | `open705_ax25.h` | Shares the APRS modem: no extra radio setup. Poll `o705_aprs_tx_pending()` as for APRS; call `o705_ax25_tick(100)` every 100 ms; `o705_ax25_set_extended(1)` turns on modulo-128 sequence numbers (tried with our own stations only); set `o705_ax25_set_channel_busy()` from the squelch if you can (the modem does no carrier sense). |
| AX.25 switch (several links) | `open705_axsw.h` | Four connected-mode links at once on the same APRS modem (frames routed by the caller's address, transmit in turn, a fifth caller gets "busy"). Same setup as the single link (`o705_axsw_set_call/listen/set_channel_busy`, `o705_axsw_tick(100)`, poll `o705_aprs_tx_pending()`); `o705_axsw_connect()` returns the link number and every call takes it. Use it OR `open705_ax25.h`, not both. 17 kB of `.bss`. The BBS can use it (`o705_bbs_use_switch`). PC-tested through the real modem with two callers and one call out. |
| Packet BBS | `open705_bbs.h` | Runs on the AX.25 link: set its call with `o705_ax25_set_call()`, `o705_bbs_enable("OWNER")`, tell it the dial frequency with `o705_bbs_set_frequency()` whenever it changes, call `o705_bbs_poll(100)` every 100 ms. With `o705_bbs_use_switch(1)` (before `o705_bbs_enable`; set the call and tick with `open705_axsw.h`) it serves up to four callers at once, one session each; otherwise one caller on the single link. Messages are in RAM (16, lost at power-off) until you give it an SD-card store (`o705_bbs_set_store`). It will not answer on a frequency outside its allowed list (default 6 m and up) and sends IDs. |
| APRS digipeater | `open705_digi.h` | Off until `o705_digi_enable("CALL-3", mode, max_n)`. Tell it the dial frequency with `o705_digi_set_frequency()`; it only runs inside its allowed ranges (default 6 m and up; unknown frequency = off) and only repeats when the channel is not marked busy (`o705_ax25_set_channel_busy`). It is fed from the APRS receive path and sends through the same modem; no extra call needed. Fill-in mode repeats WIDE1-1 only; wide mode counts WIDEn-N down up to `max_n`. Dedupe 30 s. |
| SmartBeaconing | `open705_smartbeacon.h` | Feed it speed and heading; it says when to beacon. |
| Logbook | `open705_log.h` | `o705_log_add()` a contact; `o705_log_is_dupe()` first to warn; write `o705_log_header()` once and each `o705_log_record()` to a file on the card as contacts are made; `o705_log_load()` the file at start. `o705_log_unique()` is the POTA count (10 for a valid activation). Time must be UTC from the radio's clock. |
| APRS map | `open705_map.h` | Geometry only, no drawing. `o705_map_set_view()` for the window, `o705_map_to_screen()` per position, `o705_map_stations()` to get every heard station that is in view with a draw/skip flag so crowded areas stay readable; `o705_map_pan/zoom_*` for touch. LVGL draws the tiles and symbols. |
| APRS radar | `open705_radar.h` | Radar view, no base map. `o705_radar_set()` (own position, scale, window, fade and expiry ages), `o705_radar_set_own()` on each GPS fix, `o705_radar_items(now, min_dist, ...)` gives every heard, unexpired station in the window with x/y, bearing, distance, age, brightness (255 down to 64), symbol codes and a draw flag; `o705_radar_rings()` the 1-2-5 range rings; `o705_radar_hit()` for a tap; `o705_radar_format_distance()` for labels. Great-circle based, so it is right at any range, over the date line and near the poles. The station table keeps each station's comment (40 bytes, printable ASCII: `o705_aprs_station_comment()`), so a details panel can show it with speed, course, distance and last heard. LVGL drawing and the symbol glyphs are not done. 28 bytes of `.bss`. |
| Street map file | `open705_mapfile.h` | Baked map from the SD card (format `docs/MAP_FORMAT.md`; made with `tools/mapbake` from OpenStreetMap data, so the screen must say "(c) OpenStreetMap contributors"). Give it size and read callbacks over the file (FAT): `o705_mapfile_open()` checks it (CRC over all of it; negative codes for a bad or cut file, never a crash), `o705_mapfile_pick()` chooses the smallest file covering the GPS position, `o705_mapfile_draw()` calls back with each visible line piece already clipped and in pixels, through the window of `o705_map_set_view()`. 1288 bytes of `.bss`. The FAT callbacks, the LVGL drawing and the choice of colours are not done. Tested on the PC with hand-made and baked files only. |
| Wi-Fi map page | `open705_webmap.h`, `web/aprsmap.html`, `web/o7map.js` | `o705_webmap_stations_json()` writes the heard stations as JSON (always complete and valid; newest first; fields in the header) for a new endpoint beside Open705's existing web handlers (`src/wifi/web.c`), e.g. `/aprs/stations.json`; serve `web/aprsmap.html` and `web/o7map.js` as they are, and the map file from the card as raw bytes at `/aprs/map.o7m` for the offline street map (the page hides the Map button if there is none). The page is plain JS on a canvas: a radar view with range rings and a map view of the baked file, glyphs of our own for car, house, digi, weather, person, bicycle and a dot for the rest, tap for details, fading by age, refresh every 5 s, no library and no outside request, so it works with the phone offline. It shows "(c) OpenStreetMap contributors" with the map. **Not done:** online map tiles (they need the phone's internet and a bundled library such as Leaflet, BSD-2-Clause), the Open705 web.c changes, which need the issue agreed first. Tested: the JSON by a parser in the tests (escapes, every buffer size), the JS reader with `node web/test/o7map.test.js` against the hand-made file and a baked one, and the page rendered in headless Chromium with mock data (radar and map, no console errors); not on a radio or a real phone. |
| WSPR receive | `open705_wsprrx.h` | Needs 12 kHz audio from the SSB path (Open705's remote-audio feed, not yet shared with decoders; see CLAUDE.md). Claim the receivers' shared work area first, `o705_rxmode_claim(O705_RXMODE_WSPR)` (`open705_rxmode.h`), and release it when done. At the start of every even UTC minute call `o705_wsprrx_start()`, push audio with `o705_wsprrx_push()`, and at the end of the slot call `o705_wsprrx_finish()` from a low-priority task (a second or two of CPU), then read spots with `o705_wsprrx_spot()`. The receiver is 911 kB, in the shared work area (the area is the size of this, the largest receiver). WSPR has no CRC: show a spot only after the same message repeats, or mark it unconfirmed. |
| FT8 receive | `open705_ft8.h` | Needs 12 kHz audio from the SSB path (Open705's remote-audio feed, not yet shared with decoders; see CLAUDE.md). Claim the receivers' shared work area first, `o705_rxmode_claim(O705_RXMODE_FT8)` (`open705_rxmode.h`); while FT8 holds it WSPR and FT4 cannot, and the other way round. At the start of every 15 s UTC slot call `o705_ft8_start()`, push audio with `o705_ft8_push()`, and a moment after the slot call `o705_ft8_finish()` from a low-priority task, then read `o705_ft8_spot()`. The receiver (750 kB: the slot's audio and its spectrogram) is in the shared work area. Decoding takes about 0.3 s a slot on a PC and was not measured on the ARM; if the reply must be ready soon after the slot ends use `o705_ft8_finish_fast()` (one round, about a third of the work, about 70% of the decodes) and not both. Messages pass a 14-bit CRC plus LDPC, so a decode is very unlikely to be false; it finds fewer weak signals than WSJT-X. `o705_ft8_encode()` gives the 79 symbols for transmit; `c/ft8_mode.c` is the `dv_ft8` struct (transmit only: its receive entries do nothing, because FT8 receive needs SSB audio, not the discriminator) and `c/test_ft8.c` checks a whole transmission against Open705's real `modes.h`; `o705_ft8_set_message` / `o705_ft8_tx_start` / `o705_ft8_tx_sample` / `o705_ft8_tx_stop` have the shape of `struct dv_mode`'s transmit side (3 frequency samples per call, Q15 of 4000 Hz, Gaussian-shaped). Start 0.5 s into a slot. Not bench-tested: check deviation and spectrum at low power on a dummy load first. |
| FT4 receive | `open705_ft4.h` | As FT8 receive with 7.5 s cycles (UTC seconds 0, 7.5, 15, ...): `o705_rxmode_claim(O705_RXMODE_FT4)`, then each cycle `o705_ft4_start()`, `o705_ft4_push()`, `o705_ft4_finish()` (or `_fast`, one round) and `o705_ft4_spot()`, which fills FT8's `struct o705_ft8_spot`. 370 kB, in the shared work area. Receive only. Written from the QEX 2020 description; tested on synthesised signals only (about -13 dB in 2500 Hz for 3 decodes in 4), never on a real FT4 signal. A cycle's decode cost about 0.4-0.5 of an FT8 slot's on a PC; not measured on the ARM. |
| FT8 contacts | `open705_ft8q.h` | Once per slot: `o705_ft8q_hear()` for each decoded message, then `o705_ft8q_next_tx()` and hand the text to `o705_ft8_set_message()`. `o705_ft8q_log_done()` logs a finished contact (date, time, frequency from the radio) as FT8 through `open705_log.h`. Choosing whom to answer and the even/odd transmit slot is up to the screen code. |
| RTTY | `open705_rtty.h` | Receive needs SSB audio (8, 12, 24 or 48 kHz) from the audio tap (Open705's remote-audio feed, not yet shared with decoders; see CLAUDE.md): `o705_rtty_rx_init()`, then `o705_rtty_rx_push()` and `o705_rtty_rx_read()` for ASCII. Transmit: `o705_rtty_tx_config()`, `o705_rtty_tx_send()`, then `o705_rtty_tx_start/sample/stop` have the shape of `struct dv_mode`'s transmit side (3 frequency samples per call, Q15 of 4000 Hz; ends when the queue is sent unless `o705_rtty_tx_keep_open(1)`). `c/rtty_mode.c` is `dv_rtty` (transmit only) and `c/test_rtty.c` runs text through it and back. About 0.7 kB of static data (`.data`, because the decoder holder starts non-zero). Not bench-tested: check tone frequencies, deviation and spectrum at low power on a dummy load first. |
| Hell | `open705_hell.h` | Receive needs SSB audio (8, 12, 24 or 48 kHz) from the audio tap (Open705's remote-audio feed, not yet shared with decoders; see CLAUDE.md): `o705_hell_rx_init()`, `o705_hell_rx_push()`, then `o705_hell_rx_read()` gives columns of 7 grey pixels (top first) for a scrolling picture; the screen must offer `o705_hell_rx_slip()` because the signal does not say where a column starts. Transmit makes 24 kHz audio (`o705_hell_tx_send/start/audio`): Open705's transmit path takes frequency, so there is no `dv_mode`; it needs an SSB audio transmit path. About 0.4 kB of static data. Not bench-tested. |
| Hell, full resolution | `open705_hellt.h` | Receive only, SSB audio from the audio tap: `o705_hellt_rx_init()`, `o705_hellt_rx_push()`, `o705_hellt_rx_read()` gives columns of 14 slots (the real-signal format, 245 slots a second); the screen must offer `o705_hellt_rx_slip()` (14 slips). Tested on a synthesiser only; a real recording showed shapes but was not read as text. |
| FM Hell | `open705_fmhell.h` | A real two-way `dv_mode` (`dv_fmhell` in `c/fmhell_mode.c`): `rx_samples` takes the FM discriminator, `tx_sample` gives 3 frequency samples. `o705_fmhell_rx_read()` gives columns of 7 grey pixels; the screen must offer `o705_fmhell_rx_slip()`; pass the radio's squelch to `o705_fmhell_rx_allow()`. The default shift (245 Hz) is that of IZ8BLY's FSK-Hell, ink low there (`o705_fmhell_tx_polarity`, receiver `reverse`); it is not the MSK "FM-Hell". Both ends must agree. About 0.3 kB of static data. PC-tested only; deviation and spectrum need the bench. |
| Audio feed | `open705_audio.h` | Receive audio fan-out. Point Open705's `scope_audio_sample` hook (today `web_audio_sample`) at `o705_audio_feed()`, or call it from there, and keep the web page as one consumer. `o705_audio_set_rate()` says what the feed is (8, 9.6, 12, 16, 24 or 48 kHz; it drops consumers), `o705_audio_add(out_hz, cb)` registers a decoder (up to 4) that gets blocks of 64 samples at its own rate (windowed-sinc conversion, 64 taps, aliases more than 40 dB down in the tests). The callback is `void cb(const int16_t *, int)`: `o705_detect_push` returns int and `o705_ft8_push` takes `uint32_t`, so those need a one-line wrapper. About 9.9 kB of `.bss`. PC-tested with the detector reading CW through a 16 kHz feed; the feed's own level, squelch and AGC behaviour on a radio are unknown. |
| SSTV (Martin M1/M2) | `open705_sstv.h` | Receive: register `o705_sstv_rx_set(start, line, end)` and feed 12 kHz audio from the audio feed (`o705_audio_add(12000, ...)` with a one-line wrapper for `o705_sstv_rx_push`); a callback per line gives 320 RGB pixels, so the screen or SD writer can draw it as it comes. Needs about 50 ms of audio after the last line to finish it. Reads clean in tests, tuning off by up to 60 Hz and a sample clock 0.4% off; lines stay in step down to about 20 dB signal-to-noise in 3 kHz, below that the VIS is missed. Transmit (`o705_sstv_tx_start/read`, the picture pulled by a callback) is an AUDIO mode: it needs the audio transmit path Open705 does not have. 13 kB `.bss`. The format is from memory of the published descriptions and not checked against another SSTV program or a real recording; Scottie and the other modes are not done. |
| Mode detector | `open705_detect.h` | Needs 12 kHz SSB audio (Open705's remote-audio feed, not yet shared with decoders; see CLAUDE.md). `o705_detect_push()` returns 1 every six seconds; `o705_detect_result()` gives the mode code (noise, carrier, CW, RTTY, AFSK 1200, Hell, FT8, unknown, PSK31, WSPR), a confidence, the frequency and, for RTTY and AFSK, the tone spacing. For the screen to OFFER a switch: it must never change mode or transmit on its own. 262 kB of RAM (`.bss`); it can share the receivers' buffers if they are never used together (not done). Not tested on real audio. |
| Antenna SWR sweep | `open705_antenna.h` | Logic only: the transmit hook, the power setting and the scope plot are Open705-side work that needs the maintainers' agreement (docs/OPEN705_ISSUE.md, second draft). |

### Rules the code enforces, and ones it cannot

Enforced: nothing is sent by the WSPR modulator until `tx_start()`; the BBS
refuses outside its band list and with an unknown frequency; the antenna sweep
refuses outside the bands you give it, limits carrier time and stops on a
missing antenna.

Not enforced, and your job before anything goes on the air: the
dummy-load bench check (power, deviation, spectrum), the rules for your
licence and country (the BBS band list was **not** checked against the rule
text; read Part 97 or your national equivalent before adding HF), and a
check that the radio is on the right frequency and mode for what you are
about to send.

## Memory

Measured on 2026-12-15 from `libshackbox_modes.a` built for `armv7a-none-eabihf`
(release), with `llvm-size` and `llvm-nm`. These are the sizes of the whole
archive before the linker drops what is never called, so a real image is
smaller in code. Statics only; stack use was not measured.

| What | Size | Where |
|---|---|---|
| Code, all crates | about 680 kB | flash |
| Initialised statics (`.data`) | about 41 kB | flash and RAM |
| Zero-initialised statics (`.bss`) | about 1.96 MB | RAM only |
| of which WSPR receiver | 911 kB | RAM only |
| of which FT8 receiver (audio and spectrogram) | 750 kB | RAM only |
| of which mode detector (six seconds of audio and transforms) | 262 kB | RAM only |
| of which logbook (256 contacts) | 35 kB | RAM only |

The two receivers are by far the biggest. They are only needed while a slot
is being received; if RAM is tight they can share one buffer (not done:
the WSPR and FT8 front ends have different spectrogram layouts).

Keep large state all-zero at start. A static that has any non-zero initial
byte goes to `.data` and adds its whole size to the firmware image; the FT8
receiver was once 398 kB of flash because the transmit modulator (which
starts "finished") shared its static. They are separate statics now
(`RX` and `TX` in `ft8_if.rs`). After changing a static, re-run:

    cargo build --release -p shackbox-ffi --target armv7a-none-eabihf
    llvm-size target/armv7a-none-eabihf/release/libshackbox_modes.a
    llvm-nm --size-sort --print-size -S target/armv7a-none-eabihf/release/libshackbox_modes.a | grep -E " [dD] "
