# ShackBox DMM bridge (ESP32-C3)

A small ESP32-C3 board connects to a Bluetooth LE multimeter and serves its
reading over Wi-Fi as one text line. The IC-705 running ShackBox polls it
over TCP and shows the value. The radio's own Bluetooth module cannot act as
a BLE central, so the bridge is needed.

## Status: read this first

| Part | State |
|---|---|
| Meter decoders, DMM1 line, request parser (`components/dmm_core`, portable C) | **Host-tested** with gcc (plain and with ASan/UBSan). The test frames are **hand-built from the protocol documents**; none was captured from a real meter. |
| PC stand-in (`pc/fake_meter_bridge.py`) | **Tested** over real TCP sockets on Linux. |
| ESP32-C3 firmware (`main/`) | **Not compiled, flashed or run.** No ESP-IDF was installed when it was written. It was only syntax-checked with gcc against stand-in headers written from memory of the ESP-IDF API, which cannot find API mismatches. Expect to fix small build errors the first time. |
| Any real meter | **Never tested.** Every protocol fact comes from documentation (see `docs/PROVENANCE.md` at the repo root). |

## Parts

- **ESP32-C3 SuperMini** (about US$3-5): USB-C straight to the chip, 4 MB
  flash, tiny. The serial console runs on the chip's built-in USB (this is
  the default in `sdkconfig.defaults`). Buy one with a ceramic antenna or a
  u.FL socket if the meter will be a few metres away; the tiny PCB antennas
  on some SuperMini boards are weak.
- **or Espressif ESP32-C3-DevKitM-1** (about US$8-10): the reference board.
  Its USB socket goes through a USB-UART chip to UART0, so change the
  console first: `idf.py menuconfig` > Component config > ESP System
  Settings > Channel for console output > Default: UART0.
- A USB-C cable and USB power (the shack supply or a power bank).
- A supported meter (below). A meter takes **one** BLE client at a time:
  close the phone app while the bridge is connected.

## Building and flashing (once ESP-IDF is installed)

ESP-IDF v5.1 or newer v5.x (Apache-2.0) is needed; v5.3 or v5.4 is a good
choice. On Ubuntu or WSL, roughly 3-4 GB of disk:

```sh
sudo apt-get install git wget flex bison gperf python3 python3-pip \
    python3-venv cmake ninja-build ccache libffi-dev libssl-dev \
    dfu-util libusb-1.0-0
mkdir -p ~/esp && cd ~/esp
git clone -b v5.3.2 --recursive --depth 1 --shallow-submodules \
    https://github.com/espressif/esp-idf.git
cd esp-idf && ./install.sh esp32c3      # toolchain for the C3 only
. ~/esp/esp-idf/export.sh               # in every new shell

cd <repo>/bridge/dmm-esp32c3
idf.py set-target esp32c3
idf.py build
idf.py -p /dev/ttyACM0 flash monitor    # DevKitM-1: usually /dev/ttyUSB0
```

Under WSL the board's USB port must be passed through with usbipd-win, or
use Espressif's Windows installer and run the same `idf.py` commands in its
shell. To put a SuperMini into download mode by hand, hold BOOT, tap RESET,
release BOOT.

## Settings

Defaults are in `sdkconfig.defaults` (also in `idf.py menuconfig` >
ShackBox DMM bridge). Change them later on the serial console; they are
saved in NVS and used after `restart`:

```
dmm> config                       show the settings (passwords hidden)
dmm> set sta_ssid "Shack WiFi"    join this network
dmm> set sta_pass secretpass      its password (8-63 characters, or empty)
dmm> set ap_pass newpassword      our own AP password (8-63 characters)
dmm> set meter_mac aa:bb:cc:dd:ee:ff   only this meter (else any known one)
dmm> unset sta_ssid               back to the default
dmm> restart
```

- **STA:** if `sta_ssid` is set, the bridge joins that network and logs
  its address. Once joined it keeps reconnecting if the network drops.
- **AP fallback:** if `sta_ssid` is empty, or joining fails within about
  20 s, the bridge starts its own access point **ShackBox-DMM** (WPA2,
  password `ap_pass`, default `shackbox705`: change it) at **192.168.4.1**.
  The radio joins that AP (SET > WLAN) and polls 192.168.4.1:7060. It stays
  an AP until restarted. If `ap_pass` is not 8-63 characters no AP is
  started (never an open one); fix it on the console.

## Protocol (DMM1, fixed)

TCP port 7060. The client sends `R\n` (or `R\r\n`); the bridge answers one
ASCII line of at most 120 bytes ending in `\n`. The connection stays open
for the next `R\n`.

```
DMM1 seq=<u32> ok=1 meter=<name> fn=<fn> val=<decimal or OL> unit=<unit> flags=<list or ->
DMM1 seq=<u32> ok=0 why=<no-meter|stale|error>
```

- fn: VDC VAC ADC AAC OHM CAP HZ DUTY TEMPC TEMPF DIODE CONT NCV OTHER
- unit: V mV A mA uA ohm kohm Mohm nF uF mF Hz kHz MHz % C F
- flags: comma list of AUTO HOLD REL MIN MAX LOWBAT, or `-`

How the bridge fills it in:

- `seq` counts readings decoded since power-up, so the radio can tell a new
  reading from a repeated one. `ok=0` lines carry the current count.
- `val` is the digits the meter shows, as exact decimal text (no floating
  point). A value in a prefix the line has no unit for is rescaled, keeping
  the value: 123.4 pF is sent as `val=0.1234 unit=nF`, 1.050 kV as
  `val=1050 unit=V`.
- `meter` is the advertised name, cut to 12 characters of
  `A-Z a-z 0-9 . _ + -` (others become `_`); `meter` if there is none.
- `why=no-meter`: no meter subscribed. `why=stale`: subscribed, but no
  notification for 3 s (or none yet). `why=error`: the last notification
  did not decode, **or decoded to something the line has no unit for**
  (hFE, NCV, UNI-T "Live"): those modes read as `error`, not `ok=1`.
- Up to 4 clients at once; a client silent for 60 s is closed. Lines other
  than `R` are ignored; a request line over 31 bytes is dropped.

## Supported meters

All decoded from documentation only; none tested with a real meter.

| Meter | BLE | Frame | Notes |
|---|---|---|---|
| OWON B35T+, B41T+, OW18E, CM2100B | service 0xFFF0, notify 0xFFF4 | 6 bytes, three LE words | Simplest and best documented (several permissive sources agree). **Suggested.** |
| OWON B35/B35T before mid-2017 | 0xFFF0 / 0xFFF4 | 14-byte text | Overload and low-battery bits unconfirmed even in the source. |
| Aneng AN9002, ZOYI ZT-300AB, BSIDE, other "BDM" | 0xFFF0 / 0xFFF4 | 11 bytes, XOR-scrambled LCD segment map | Only the 11-byte "AB_300" layout (descrambled byte 2 = 3). The sources disagree on two capacitance prefix bits (65/66: we read uF/mF); check a capacitor before trusting CAP. Displays with letters (e.g. a dash or "AUTO") read as `error`. |
| UNI-T UT60BT, UT161A-E | ISSC UART 49535343-fe7d-... | `AB CD` frames, 19-byte data | Needs the GET-NAME/GET-DATA handshake, which the bridge sends. The source verified only the UT60BT; function codes 22-30 and the MOhm/CAP/Hz prefix steps are unverified there. GET-NAME retries (3) and re-sending GET-DATA after 3 s of silence are our own choices. |

The bridge connects to the first device whose advertised name starts with
BDM, OWON, B35T, B41T, OW18, CM2100, UT60BT or UT161 (or only to
`meter_mac` if set), uses the ISSC service if present (UNI-T), else 0xFFF0,
and picks the frame type by length (6 OWON plus, 11 BDM, 14 old OWON).

Not supported: UNI-T UT171/UT181A/UT117C (same service, other protocols),
Voltcraft, AICARE, 10-byte BDM types.

## Tests and the PC stand-in

```sh
make -C bridge/dmm-esp32c3/test      # C tests (plain + sanitizers), then the PC stand-in over TCP
python3 bridge/dmm-esp32c3/test/make_vectors.py   # the hand-built frames, for review
```

To try the radio side without hardware, run the stand-in on a PC on the
same network as the radio and point the radio at the PC's address:

```sh
make -C bridge/dmm-esp32c3/test lib
python3 bridge/dmm-esp32c3/pc/fake_meter_bridge.py            # port 7060
python3 bridge/dmm-esp32c3/pc/fake_meter_bridge.py --stop-after 10   # goes stale
python3 bridge/dmm-esp32c3/pc/fake_meter_bridge.py --no-meter
printf 'R\n' | nc -q1 127.0.0.1 7060
```

It decodes the frames in `pc/frames/demo.txt` (or `--frames FILE`, lines of
`<owon+|owon-old|bdm|unit> <hex>`) through the same C core the firmware
uses, one every 0.5 s. A frame log captured from a real meter could be
replayed the same way.

## Layout

```
components/dmm_core/   portable C: decoders, UNI-T framing and handshake, DMM1 line, hub, request parser
main/                  ESP-IDF app: BLE central (NimBLE), Wi-Fi, TCP server, settings console
test/                  host tests (Makefile, test_dmm.c, make_vectors.py)
pc/                    PC stand-in and its end-to-end test
```

## Licence

MIT, like the rest of the repository. The firmware is built with ESP-IDF
and its NimBLE host (Apache-2.0), which are not part of this repository.
No Arduino-ESP32 (LGPL), ESPHome (GPL) or other GPL-family code was used.
Protocol sources and their licences: `docs/PROVENANCE.md`.
