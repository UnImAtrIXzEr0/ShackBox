# Satellites: the card file

ShackBox's satellite tracking (`crates/sat`, C interface
`shackbox_sat.h`) reads orbital elements from a plain text file on the SD
card. Receive side only: it predicts passes, points (azimuth/elevation),
and gives the Doppler-corrected frequency to listen on. Nothing in it keys
or tunes the radio.

## Format

The file is the "3LE" text CelesTrak serves: for each satellite an
optional name line, then the two 69-character element lines.

```
# my satellites (lines starting with # are skipped, so are blank lines)
ISS (ZARYA)
1 25544U 98067A   08264.51782528 -.00002182  00000-0 -11606-4 0  2927
2 25544  51.6416 247.4627 0006703 130.5360 325.0288 15.72125391563537
```

- ASCII, LF or CR LF line ends.
- A name line may start with `0 ` (CelesTrak's "3LE" form); names are cut
  to 24 characters.
- Both lines' column-69 check digits are checked; a set that fails, or is
  cut short, or has a field out of range, is skipped and reported with its
  line number (`sbx_sat_load_error`); the rest of the file still loads.
- Catalog numbers may use the Alpha-5 form (`A0000` = 100000).
- At most 32 satellites are kept (`SBX_SAT_MAX`, 25 KB of RAM); more are
  counted as "no room".

Where it lives on the card (for example `\SHACKBOX\SAT\SATS.TXT`) is for
the firmware's path module to decide; this library only takes the text.

## Keep it fresh

Element sets age. For satellites in low orbit the prediction typically
drifts by a kilometre or more a day as the set gets older (more when the
Sun is active and drag changes), mostly along the track, which shows up as
pass times running early or late. Timing errors go straight into the
Doppler: on an overhead ISS pass the shift at 435 MHz changes by up to
about 200 Hz each second near the highest point (v^2/r: 7.5 km/s at 420
km). Get a new file every week or so (CelesTrak's "Amateur Radio" group, or
Space-Track); `sbx_sat_info` gives each set's epoch so the screen can show
its age.

## What is computed

- Orbits: SGP4, with SDP4's deep-space terms for periods of 225 minutes or
  more, WGS-72; checked against the 33 published verification cases of
  Vallado et al. 2006 (see `docs/cloud/sat.md`).
- Station: latitude, longitude and height above the WGS-84 ellipsoid (the
  GPS gives all three).
- Look angles: azimuth from true north, elevation, range and range rate;
  the point under the satellite.
- Doppler: received frequency = downlink x (1 - range rate / c). Higher
  while the satellite approaches.
- Passes: rise (AOS), highest point (TCA) and set (LOS) above a minimum
  elevation, to about 0.1 s, over up to 14 days; passes too short to catch
  at the 30 s search step are still found.
- Sky plot: track points and a polar plot position (north up, east right,
  zenith in the middle).
