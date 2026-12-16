# Screen survey: 3D/spectrum scopes and FT8 screens

Research date 2026-12-15. Goal: find ideas from other radios and software for
two Open705 screens: the 3D perspective band scope on the main screen and the
FT8 receive page.

**Method and rules followed.** Only public product pages, manuals, reviews,
README/feature text and forum posts were read. No firmware binaries or source
code from any project were downloaded or read, including BI1BIF, WSJT-X, JTDX,
FT8CN and x6100_gui. No images were copied. Everything below is described in
our own words.

**Verification marks.**
- (V) means the source linked in the row confirms it.
- (K) means it comes from general knowledge of the product and was not
  confirmed this session. Check it before relying on it.
- (?) means it is unverified or the sources disagree.

**Where we start.**
- 3D scope (`card-menus/ram_main.png`). The scope area is about 480 x 50 px,
  between the "SPECTRUM SCOPE" header bar and the kHz scale. It is drawn as
  blue/cyan lines receding into the distance. There is no passband or VFO
  marker in the 3D area, and the green diagonal line looks like a tuning or
  marker trace. The header reads PEAK / FIX / 50k/5dB REF-10, and the bottom
  key reads EXPD/SET 3D.
- FT8 page (`card-menus/z_ft8.png`).
  - Top: a waterfall strip of about 480 x 35 px over a 0 to 3 kHz scale, with
    one red marker near 1.5 kHz.
  - Middle: a decode list of about 7 rows.
  - Right: keys CQ / REPLY / STOP / TUNE / back.
  - Status line: "Waiting for a slot" / "TX locked (bench check first)".

---

## (a) 3D and spectrum views on other radios and software

| Radio / software | What it shows, and the ideas worth noting | Sources |
|---|---|---|
| **Yaesu FTDX101D/MP, FTDX10, FT-710: 3DSS** ("3-Dimensional Spectrum Stream") | <ul><li>Frequency runs across. History marches "out the back of the screen" in place of the waterfall, so you see what happened before as well as now (V).</li><li>A touch key toggles 3DSS and waterfall. The 3DSS can be mono (MAIN only) or dual (MAIN and SUB) (V).</li><li>3DSS LEVEL can be set on the MULTI knob or MPVD ring. There are scope SPEED settings, and LEVEL is set by touching it and turning MULTI (V).</li><li>Next to the frequency is a separate small "filter function display" that shows the passband with the received signal inside it (V). This is a second, zoomed view of just the passband.</li><li>In the ARRL lab tables, the 3DSS minimum visible signal is several dB worse than the 2D panadapter (V). 3D costs some weak-signal visibility.</li><li>User opinion is split. Some call it a novelty, others say it helps find signals fast (V).</li></ul> | [QST review, Nov 2019](https://www.arrl.org/files/file/ProductReviewsForDeb/2020/1119.pdf); [Yaesu FTDX101 page](https://www.yaesu.co.uk/ftdx101mp-d/); [FTDX10 manual (manualslib)](https://www.manualslib.com/manual/2150765/Yaesu-Ftdx10.html); [FlexRadio forum thread](https://community.flexradio.com/discussion/comment/20102675) |
| **Icom IC-7300 / IC-7610 / IC-705 / IC-9700 / IC-R8600** (2D scope and waterfall) | <ul><li>Modes are CENTER and FIXED, plus Scroll-C and Scroll-F on later firmware (V for CENTER/FIX; scroll modes (K)).</li><li>HOLD freezes the trace. Touch-and-hold clears the peak. Max hold can be OFF, 10 s or continuous (V).</li><li>Markers for MAIN and SUB, a separate TX marker, and waterfall marker auto-hide 2 s after it stops (V).</li><li>Touching the scope or waterfall zooms that area, then you touch the signal to tune (V).</li><li>The waterfall colour ramp runs, from high to low, red / yellow / green / light blue / blue / black, and the peak colour level is adjustable (V).</li><li>Settings include REF, span, VBW and averaging (K).</li><li>The IC-7610 can show MAIN and SUB as dual scopes (V).</li></ul> | [IC-7610 basic manual p.44](https://www.manualslib.com/manual/1313711/Icom-Ic-7610.html?page=44); [IC-7610 advanced manual, scope set](https://www.manualslib.com/manual/1351420/Icom-Ic-7610.html?page=45); [IC-R8600 marker page](https://www.manualslib.com/manual/1254902/Icom-Ic-R8600.html?page=25). IC-905 not found (?) |
| **Kenwood TS-890S / TS-990S** | <ul><li>The filter passband is drawn as a **translucent band** on the bandscope (V).</li><li>A separate "filter scope" (zoomed, around the passband) came from the TS-990S sub-scope (V).</li><li>TX and RX markers, and the TX marker moves in split (V).</li><li>Up to 50 stored frequency markers, shown as white dotted lines (V).</li><li>Auto-scroll mode: the band edges stay fixed, and the range jumps when the marker leaves it (V).</li><li>REF is set on the MULTI/CH knob "while watching the waterfall colour", and the waterfall gradation is a menu setting (V).</li><li>Holding SCP switches between bandscope and audio scope. The audio scope can share the screen with a reduced bandscope (V).</li></ul> | [Kenwood TS-890S display page](https://origin.kenwood.com/ca/com/amateur/ts-890s/transmit/); [TS-890S manual p.97+](https://www.manualowl.com/m/Kenwood/TS-890S/Manual/611258?page=97); [gradation settings](https://Manualslib.com/manual/1767539/Kenwood-Ts-890s.html?page=55) |
| **Elecraft K4** (and P3/PX3 before it) | <ul><li>**Mini-pan**: touch a signal or tap the S-meter and a high-resolution zoomed pan opens for fine tuning (V).</li><li>Dual panadapters with independent SPAN, REF LEVEL, waterfall height, averaging and scale (V).</li><li>P3/PX3: multi-pass averaging pulls out weak signals, and peak detection shows total band activity (V).</li><li>The P3's own screen was **480 x 272**, the same as ours. The N6TV talk notes it shows far fewer signals than an external monitor (V).</li></ul> | [Elecraft K4 dual-pan blog](https://elecraft.com/blogs/elecraft-news/k4-dual-panadapter-mode); [K4 intro manual rev C5](https://ftp.elecraft.com/K4/Manuals%20Downloads/Intro%20to%20the%20Elecraft%20K4,%20rev%20C5.pdf); [PX3 page](https://elecraft.com/products/px3-k-panadapter) |
| **N6TV, "Optimizing waterfall displays"** (contest talk, Dayton 2024; covers IC-7300/7610, TS-890, FTDX101, Flex, K4) | <ul><li>Use **FIXED, not CENTER/TRACK**. Centre or track mode **smears the history** when you tune, and shows wasted out-of-band space (V).</li><li>Set REF (the bottom edge) just above the noise. Too high hides weak signals, too low fills the screen with noise (V).</li><li>Use about 80 dB of vertical scale. 30 dB is too little (V).</li><li>Waterfall height should be neither too tall nor too short (V).</li><li>Spans: 5 to 20 kHz for CW, 40 to 100 kHz for phone (V).</li><li>Averaging or peak "helps, but it also hides things" (V).</li><li>Cluster/skimmer spots labelled on the waterfall (N1MM+ spectrum window) were praised (V).</li></ul> | [N6TV Dayton 2024 PDF](https://contestuniversity.com/wp-content/uploads/2024/05/Pg-28.-N6TV_Dayton_2024_Optimizing_Waterfall_Displays.pdf) |
| **FlexRadio SmartSDR** | <ul><li>Panadapter with waterfall underneath, and slices drawn as translucent passband rectangles with a letter flag (K).</li><li>**Spots**: callsign labels drawn on the panadapter from a cluster or skimmer. Click one to tune to it. Settings control how many label rows (levels) and where they sit (V).</li><li>Waterfall "auto black" level, gradient choice and line duration (K).</li></ul> | [DXLab wiki: callsigns on SmartSDR panadapter](https://dxlabsuite.com/dxlabwiki/FlexSignatureDisplayCallsigns); [Flex forum: skimmer spots](https://community.flexradio.com/discussion/8024398/cw-skimmer-and-spots) |
| **Apache Labs Thetis** (PowerSDR lineage) | <ul><li>"Panafall" (panadapter over waterfall), gradient-filled spectrum, and waterfall levels that follow the noise floor (K).</li><li>"Peak blobs" mark the strongest peaks with their level, and there is an "active peak hold" trace (V for the forum mention of peak blobs; the details are (K)).</li></ul> | [Apache community thread](https://community.apache-labs.com/viewtopic.php?p=15477) |
| **SDRangel** (desktop SDR; its *documentation* was read) | <ul><li>A full **3D spectrogram**. Render styles: points, lines, solid, outline and shaded (V).</li><li>The camera can be rotated, panned and zoomed, the power (Z) axis can be scaled, and there are **reset** and **flat top-down** presets (V).</li><li>The same colour map is used for the gradient fill, the 2D waterfall and the 3D view (V).</li><li>Max-hold trace (red), "phosphor" persistence with adjustable decay, and averaging modes None / Moving / Fixed / Max / Min (V).</li><li>Two markers: the first shows absolute level, the second shows the difference (V).</li><li>The scroll wheel over the power scale changes REF and range (V).</li></ul> | [SDRangel spectrum.md](https://github.com/f4exb/sdrangel/blob/master/sdrgui/gui/spectrum.md) |
| **SDR-Radio (SDR Console)** | <ul><li>Spectrum smoothing defaults to "Hang & Decay". There is a peak indicator over the last 1000 ms plus a max display, a custom colour-map editor, and a signal-history option (V).</li><li>A 3D view in SDR Console (?): not found in its docs this session.</li></ul> | [SDR-Radio Spectrum & Waterfall](https://sdr-radio.com/SpectrumAndWaterfall); [signal history](https://sdr-radio.com/signal-history) |
| **SDR++** | <ul><li>Frequency Manager bookmarks drawn on the FFT/waterfall (V).</li><li>SNR meter for the VFO (V).</li><li>FFT hold line is only in a fork (?).</li><li>No 3D view.</li></ul> | [SDR++ manual](https://www.sdrpp.org/manual.pdf); [rtl-sdr.com 1.0 notes](https://www.rtl-sdr.com/?p=53146) |
| **SDRuno** | <ul><li>Spectrum window with a combo spectrum/waterfall, peak hold, averaging and colour mapping (K).</li><li>No 3D view found (?).</li></ul> | [SDRuno manual (scribd copy)](https://www.scribd.com/document/555027054/SDRplay-SDRuno-User-Manual) (not opened) |
| **mcHF / UHSDR** (QRP SDR, small 320x240 screen) | <ul><li>Scope, waterfall or **dual** (both stacked) (V).</li><li>Magnify, or zoom FFT, from x2 up, using "<" and ">" bars on the scope edges (V).</li><li>A left-side bar toggles waterfall, scope and dual. A band-key combination toggles too (V).</li><li>The waterfall has no dB scale. Level is implied by colour (V).</li></ul> | [UHSDR operating manual](https://github-wiki-see.page/m/df8oe/UHSDR/wiki/Operating-Manual); [Magnify = Zoom FFT](https://github-wiki-see.page/m/df8oe/UHSDR/wiki/Spectrum-display-Magnify-mode-=-Zoom-FFT); [mcHF specs](https://github-wiki-see.page/m/df8oe/UHSDR/wiki/Technical-Specifications-of-mcHF) |
| **Malahit DSP / DSP2** (pocket SDR receiver, touch) | <ul><li>Panadapter and waterfall. **Touching the waterfall cycles the span** (160/80/40 kHz, later 192 kHz) (V).</li><li>Brightness, colour and the waterfall's share of the screen are adjustable (V).</li><li>3D mode: none found (?).</li></ul> | [N9EWO review](https://www.qsl.net/n9ewo/malahit.html); [Radioddity DSP2 review](https://radioddity.com/blogs/all/raddy-malahit-dsp2-review) |
| **Xiegu X6100** (stock and x6100_gui) | <ul><li>The stock radio has a small spectrum and waterfall (K).</li><li>The community LVGL GUI (x6100_gui) replaces the whole UI and adds FT8/FT4 (see table b). Its scope options (peak, auto min/max) are (?): not in its README.</li></ul> | [x6100_gui README](https://github.com/gdyuldin/x6100_gui) |
| **Lab599 TX-500** | Small monochrome-style screen with a narrow panorama (K). No review in this session described its scope (?). | [SWLing TX-500 tag](https://swling.com/blog/tag/tx-500) |
| **Spectrum analysers in general** (Anritsu SpectraVision 3D spectrogram) | The 3D spectrogram fills from one edge, with the **oldest line at the far edge**, and has **time markers** along the depth axis (V). | [Anritsu SpectraVision help](https://dl.cdn-anritsu.com/en-us/test-measurement/ohs/10450-00060C/SpectraVision_Help_System/3-spectrogram_measuremnt.05.2.html) |

**Themes from (a).**
1. The 3D view is liked for "what just happened". It is weaker than 2D for weak
   signals, so the best designs make 2D and 3D one tap apart (Yaesu).
2. The passband or filter is almost always drawn on the scope, either as a
   translucent band (Kenwood, Flex) or as a second zoomed view (Yaesu filter
   display, Kenwood filter scope, K4 mini-pan).
3. Readability depends mostly on REF, auto-floor and range, not on the colour
   map.
4. Centre/track mode smears history. This hurts a 3D view even more than a
   waterfall.
5. Labels on the scope (spots, bookmarks, peak blobs) are popular.

---

## (b) FT8 screens

| Radio / software | Ideas worth noting | Sources |
|---|---|---|
| **BI1BIF IC-705 firmware** (unofficial, based on Icom 1.40; *README and feature text only*) | <ul><li>**Layout**: a 10-row receive list and the QSO status share one screen. Above them, **slot indicators A/B, a progress bar and a countdown** (V).</li><li>**Columns**: Callsign, QTH (country name, or a 3-letter abbreviation when narrow), dB, Hz, km (V).</li><li>**Colours**: unworked CQ is pale yellow. Worked stations get a **white check mark**. A CQ from a station in "cooldown" is white. With the DX marker on, distances of 3000 km or more are light purple (V). The README does not mention highlighting for stations calling you.</li><li>Queued, on-air and awaiting-confirmation messages are styled differently (V).</li><li>**Slots**: once your TX slot is chosen, only the opposite slot is shown live, and listening shows both. The receive list and log can be browsed while transmitting (V).</li><li>**Modes**: manual, semi-auto and full auto.<ul><li>Tap to pick among several repliers, or call a chosen callsign.</li><li>Full auto listens for a slot, answers a target or calls CQ, and replies take priority over CQ.</li><li>Retry limit from 1 to 15.</li><li>Optional 5-minute receive-only rest after 45 minutes.</li><li>Prefix filter, sorting by time, SNR or distance, and skip-unanswered for the day or for 10/30/60 minutes.</li><li>If RR73 arrives during a report retry, 73 goes in the next slot (V).</li></ul></li><li>**Logging**: ADIF on the SD card (FT8 and FT4 in one file). Full 6/8-character grid stored, 4 characters sent. Cancelled QSOs are not logged (V).</li><li>**Settings**: callsign, grid, and audio offset from 200 to 2800 Hz in 50 Hz steps using -/+ (V).</li><li>Mic PTT overrides FT TX, and it uses the radio's clock (V).</li><li>A waterfall on the FT8 screen is not described in the README (?). A video shows the screen; it was not watched here.</li><li>Licence: free to use with credit; resale needs permission; no OSS licence named (V). Not to be used as a code source for us.</li></ul> | [README](https://github.com/BI1BIF/IC-705-Firmware/blob/main/README.md); [project page](https://bi1bif.github.io/IC-705-Firmware/); [cq.sk article](https://cq.sk/en/bi1bif-ic-705-firmware/); [YouTube overview](https://www.youtube.com/watch?v=q7VRW2X0_AE) (not watched) |
| **WSJT-X** (reference design; behaviour from its user guide, GPL; no code looked at) | <ul><li>Two panes: **Band Activity** (everything) and **Rx Frequency** (only your offset or QSO partner) (K).</li><li>The Wide Graph waterfall has **green "goal posts" for RX and red for TX**. Click sets RX, shift-click sets TX, double-click on a decode starts a QSO (K).</li><li>Colours are configurable: CQ, My Call, Transmitted, New DXCC / grid / call (K). The guide confirms highlighting for DX call/grid and for RR73/73 messages (V).</li><li>Tx1 to Tx6 standard messages, Auto Seq, Hold Tx Freq, and "Tx even/1st" for the slot choice (K).</li><li>A dashed separator line between periods (K).</li><li>The Log QSO dialog appears after RR73/73 (K).</li></ul> | [WSJT-X 2.6.1 guide](https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.6.1.html); [2.7.0 guide](https://wsjt.sourceforge.io/wsjtx-doc/wsjtx-main-2.7.0.html) |
| **JTDX** (GPL; docs only) | User-chosen colours per message category, documented as "highlight decoded messages of particular interest" (V). Many more categories than WSJT-X: new call per band, worked status and so on (K). | [JTDX settings-colors doc](https://sources.debian.org/src/jtdx/2.2.159%2Bimproved-3/doc/user_guide/en/settings-colors.adoc) |
| **FT8CN** (Android; GitHub shows **MIT** licence (V), not GPL) | <ul><li>Native FT8 decode and TX. Works with the IC-705 over WLAN or USB (CI-V address A4) and with the X6100 and X6200 (V).</li><li>Newest decodes at the top (V).</li><li>"Auto track CQ" pushes CQ decodes into a **"Calling" list**, and tracked calls are re-added when they transmit again (V).</li><li>SWL mode records decodes with no TX (V).</li><li>A quick tap shows a live map (V, from an older version).</li><li>Waterfall on the decode screen with tap to set offset; highlighting of messages to me and of worked stations (?): not confirmed this session.</li></ul> | [FT8CN repo](https://github.com/N0BOY/FT8CN); [FT8CN docs index](https://docsearch.algolia.com/mcp/docs/repo/n0boy/ft8cn); [Radioddity X6200 + FT8CN](https://www.radioddity.com/blogs/all/xiegu-x6200-usage-notes-connecting-with-ft8cn-via-bluetooth?page=3); [PD5DJ blog](https://pd5dj.nl/?p=3209) |
| **x6100_gui** (Xiegu X6100 replacement GUI, LVGL; LGPL GUI with a GPL JS8 engine; README only) | <ul><li>FT8/FT4 app built in. It **marks already-worked callsigns** and logs to `ft_log.adi` on the SD card (V).</li><li>An existing ADIF log can be imported (as `incoming_log.adi`) so the worked-before marks cover past QSOs (V).</li><li>A "Force QSO save" button on the 2nd page (V, from a blog that is not fully reliable).</li><li>Same toolkit as ours (LVGL), so its layout is worth watching on video (?).</li></ul> | [x6100_gui README](https://github.com/gdyuldin/x6100_gui); [hamradio.my article](https://hamradio.my/x6100-lvgl-gui-breathing-new-life-into-the-xiegu-x6100/) (403 when fetched) |
| **DX FT8** (W5BAA/WB2CBA; STM32F746 Discovery, **4.3" 480x272 touch**, the same size as ours) | <ul><li>Six editable fields on a Tune page (CALL, GRID, FREQ, F1, F2, COM), saved to an INI file on SD (V).</li><li>Band-/Band+ keys (V).</li><li>Tap the middle-right of the screen to page through the session's worked QSOs (V).</li><li>In QSO/beacon mode, **tap several received messages to queue them**. The firmware sorts the queue and answers the best (V).</li><li>Replies to your CQ are queued automatically (V).</li><li>ADIF log with a comment field (V).</li><li>Waterfall and colours: not in the README (?).</li></ul> | [DX FT8 repo README](https://github.com/WB2CBA/DX-FT8-FT8-MULTIBAND-TABLET-TRANSCEIVER) |
| **Mini-FT8** (N6RFM; keyboard device, small screen) | <ul><li>Decodes on numbered lines 1 to 6. **Number keys pick a row to reply to** (V).</li><li>CQs sorted by strength (V).</li><li>Cyan first or last line means more pages (V).</li><li>TX offset source can be Random (500 to 2500 Hz), the RX offset, or Fixed (V).</li><li>TX queue "rotate to next same-parity entry" (V).</li><li>RxTx text log per day plus ADIF (V).</li></ul> | [Mini-FT8 README](https://github.com/N6RFM/Mini-FT8) |
| **sBitx** (7" touch SDR, built-in FT8; now jeSDR) | <ul><li>Decodes go to a console pane, with large-font option (V).</li><li>CALL/SENT/LOG fields on the main screen (V).</li><li>Auto mode tracks calls already worked in the session, and calling CQ clears old QSO data (V).</li><li>Click-to-reply in the console (?): not confirmed.</li></ul> | [sBitx release notes](https://gh.r-mj.com/drexjj/sbitx/blob/main/release_notes.md) |
| **FT Ham (iOS), qFT8 (Android)** | <ul><li>**Decoded callsigns drawn as labels on the live waterfall**, at their audio offset (V, from store descriptions).</li><li>Custom frequency picker (V).</li></ul> | [FT Ham](https://apps.apple.com/us/app/id6755367558); [qFT8](https://play.google.com/store/apps/details?id=com.ft8.app) |
| **QMX / QDX / uSDX / truSDX** | <ul><li>No screen FT8 UI. QDX/QMX are sound-card plus CAT devices.</li><li>uSDX/truSDX FT8 is run from a PC or phone app (K). Nothing to learn for screen layout.</li></ul> | (K) |
| **Xiegu G90 / X6100 stock** | No built-in FT8 on stock firmware. FT8 is run through phone apps such as FT8CN (V for the X6100 with FT8CN). | [Radioddity notes](https://www.radioddity.com/blogs/all/xiegu-x6200-usage-notes-connecting-with-ft8cn-via-bluetooth?page=3) |
| **Lab599 TX-500, Malahit** | No built-in FT8 found (?). | - |

**Themes from (b).**
1. Embedded FT8 screens (BI1BIF, DX FT8, Mini-FT8) drop the two-pane WSJT-X
   layout. They use **one list** plus a **status/progress strip**, and use
   **colour and marks** to tell CQ, worked and DX apart.
2. A slot indicator with a countdown or progress bar is standard.
3. Distance (km) and country beat the raw message text on a small screen.
4. **Worked-before needs a log**, and the embedded projects keep an ADIF file
   on SD.
5. Picking a station is a tap, or a number key on keyboard devices. The best
   embedded designs queue several candidates.

---

## (c) Recommendations for Open705

The constraints we designed for:
- 480x272 screen.
- The 3D area is about 480 x 50 px. The FT8 waterfall is about 480 x 35 px.
- Inputs: MULTI, MAIN dial and touch.
- No TX yet. TX is locked.
- About 700 kB free RAM.
- Scope input is 0..255 lines from the FPGA.
- LVGL 9.2, 16-bit colour.

Ranked by **value / effort**. Effort: S = a day or less, M = a few days,
L = a week or more.

### C.1 3D scope (main screen)

**1. Passband "lane" and VFO line drawn in perspective (value high, effort S)**
- Draw the RX filter passband as a translucent band. Use about 25 % white, or
  the mode colour. It runs from the front edge to the vanishing point and
  narrows with the perspective, as the Kenwood translucent passband and the
  Flex slice do.
- Draw a 1 px bright VFO line inside it, plus a small flag at the front with
  the filter name.
- When TX exists, draw the TX marker in red. It only differs from RX in split
  or XIT.
- It costs nothing in RAM. Draw it after the mesh, so the mesh rows behind it
  show through.

```
 PEAK  SPECTRUM SCOPE              FIX 50k/5dB REF-10
            .  .  .  .  .  . /:::\ .  .  .  .  .       <- back rows (fogged)
        .  _ .  . _/\_ .  .  /:::::\  .  ._  .  .
     _/\_/  \__/\/    \__/\_/::|::::\_/\/  \_/\__
  _/\/       FIL2 ->      /:::::|:::::\       \/\_/\_  <- front row, brightest
 7.05  7.10  7.15  7.20  7.25 |7.30  7.35  7.40  7.45
                              VFO
```

**2. Auto noise floor ("auto black") and a front-row peak trace (value high, effort S)**
- Measure the per-frame noise floor from the 0..255 line. A cheap 20th
  percentile works: a histogram of 256 bins, with no sort.
- Low-pass the floor over about 1 s. Map height and colour as
  `(v - floor) * gain`, and clip.
- Below floor plus a few counts, draw nothing or dark blue. This removes the
  "blue carpet" in `ram_main.png` and makes weak signals stand out.
- This is the main N6TV point: REF placement matters more than anything else.
- Keep manual REF as an offset on top of auto.
- Add a **peak-hold trace on the front row only**. Use a thin yellow line that
  decays, with a hang of about 1 s and then about 10 units a second (like the
  SDR-Radio "hang & decay"). The PEAK label already exists.
- RAM: 480 bytes for the peak line.

```
  before:  ~~~~~~~~~~~~~~~~ (whole floor lit blue) ~~~~~~~~~~~~~~
  after:   ___________/\_________/^^\_______________/\_______   <- floor dark
           ...........'..........'  '...............'.......    <- peak dots (yellow)
```

**3. Keep history aligned when tuning, and default to FIX (value high, effort M)**
- In CENTER mode every tune step smears the 3D history. N6TV makes this point
  for waterfalls, and in 3D it is worse because every row is visible at once.
- When the VFO moves by `d` Hz, shift each stored row by `d / Hz_per_bin` bins
  and blank the new edge. Rows are 480 bytes, so this is one `memmove` per row.
- If the shift is more than half the span, clear the history.
- Make FIX (or Scroll-F) the default for 3D, and show where the VFO sits.
- RAM: none extra. Time: 64 rows x 480 bytes is about 30 kB of memmove per
  tune event, which is fine.

```
 CENTER, no realign:   rows slant -> signals look like diagonal streaks
      \  \  \  \
       \  \  \  \
 realigned/FIX:        signals stay vertical lanes going back in time
      |  |  |  |
      |  |  |  |
```

**4. One-tap 2D / 3D / flat-waterfall cycle on EXPD/SET (value med-high, effort S)**
- 3DSS is liked as an extra, but it is weaker for weak signals (ARRL lab
  figures), so keep 2D one tap away, as Yaesu does.
- Long-press gives settings: tilt, depth (rows) and speed.
- Use the same history buffer for all three views.

**5. Touch: tap to tune on the front row, and long-press for a "mini-pan" (value med, effort M)**
- Tap snaps to the nearest peak within ±3 bins, as in the Icom touch-zoom and
  K4 mini-pan.
- Long-press opens a ±5 kHz 2D zoom over the 3D area for about 5 s. MAIN
  fine-tunes in it, and MULTI changes its span.
- Horizontal drag tunes in FIX mode. Vertical drag changes tilt or depth.
  Keep the gestures few: tap, long-press and drag.

**6. Depth cues: fog the back rows and draw a time tick every N seconds (value med, effort S)**
- Fade colour with depth, and darken back rows to about 40 %. Then the eye
  reads time without labels.
- Put a faint tick or label every 5 or 10 s along the left edge, like the
  Anritsu time markers. Because of perspective, a few labels are enough.
- Draw back to front (painter's order), so front peaks hide what is behind
  them.

**7. Colour by height, with a choice of 2 or 3 maps (value med, effort S)**
- The current mesh is mostly one hue.
- Use the Icom ramp: black → blue → light blue → green → yellow → red.
- Offer a "mono" map for sunlight, a single bright hue on black, which reads
  best outdoors.
- Use the same map on the FT8 waterfall, as SDRangel does.
- Store each map as a 256-entry RGB565 lookup table of 512 bytes.

**8. Band marks on the scale and the scope (value med, effort S-M)**
- Mark band edges and the FT8/FT4/CW sub-band markers on the kHz scale, for
  example a small "FT8" tag at 7.074.
- Later, add labels from our own decoders (FT8 calls, CW calls, APRS) at
  their RF frequency, like SmartSDR spots and SDR++ bookmarks.
- Keep the text to 1 row at most, so the 50 px area stays readable.

**9. Optional averaging (value low-med, effort S)**
- An exponential average per bin, with 1 to 4 steps.
- It helps 3D look calm, but N6TV warns that it hides short signals.
- Default it off, and leave peak-hold to show the bursts.

**Not recommended for now.**
- Free camera rotation like SDRangel. It is fun on a PC but fiddly on a 50 px
  strip with one knob.
- Dual MAIN/SUB 3DSS. Our receiver has no sub.

### C.2 FT8 page

**1. Colour-coded decode rows, a "to me" highlight and worked-before marks (value high, effort S-M)**

Row styles:

| Row type | Style |
|---|---|
| Message containing **my call** | Red background, white text (the strongest cue) |
| **CQ** | Green call |
| CQ from an **unworked** station | Bold, or pale-yellow call (BI1BIF) |
| Worked before | Dim text and a ✓ check |
| DX of 3000 km or more | Purple km (BI1BIF idea) |
| My own TX echo, once TX is allowed | Yellow |

- Show the time **once per slot as a separator line** (WSJT-X style), not in
  every row. That frees about 40 px for **km** or country.
- Worked-before needs an ADIF log on SD. On boot, read the callsigns into a
  sorted array or hash set. 2000 calls x 8 bytes is about 16 kB.
- The log crate already exists (`crates/logbook`).
- This is worth doing **before TX**, because it also makes SWL mode useful.

```
 7.074.00 USB      FT8             E 12s [=====>    ]  ← slot/progress (see 3)
 |~~~~~~waterfall~~~~~~~~~~~~~|                       | CQ   |
 0     1k    [R]   2k     3k                          |REPLY |
 ---- 12:34:15 -----------------------------          | STOP |
  -12  1250  CQ  K1ABC FN42            820km  (green) | TUNE |
   -3   980  W9XYZ K1ABC R-05                (dim ✓)  |      |
  +02  1510  MYCALL DL1AA JO31 ◄          6100km (red)|  ⮌   |
 ---- 12:34:30 -----------------------------
```

**2. Waterfall strip: RX/TX offset markers, tap to set offset, decode labels (value high, effort M)**
- Show the RX offset as a green bracket of 50 Hz width and the TX offset as a
  red bracket. We already show one red tick. Make it a bracket the width of an
  FT8 signal, and keep it visible while TX is locked, as the offset we would
  use.
- Tap the waterfall to set RX. Long-press sets TX.
- MULTI moves TX in 50 Hz steps when the list is not focused (BI1BIF steps).
- **Draw the decoded callsign above its trace** in the waterfall, in small
  text at the decode's offset, as FT Ham and qFT8 do. Draw it for the last
  slot only, so 35 px is enough.
- This tells you at a glance who is where, and where a clear TX spot is.
- RAM: about 35 rows x 480 bytes, about 17 kB, as now.

```
  K1ABC     DL1AA          W9XYZ                  <- last-slot labels
 |::  |||  ::|||:   [===]   ::|||    :   [===]  | <- waterfall
 0     1k        RX 1500     2k    TX 2400    3k
                 (green)              (red)
```

**3. Slot bar: even/odd, countdown and decode/TX state (value high, effort S)**
- Replace "Waiting for a slot" with a strip:
  - E or O (or 1st/2nd) for the current period.
  - A 15 s progress bar that is green while receiving, grey while decoding,
    and red while transmitting.
  - "dec 7" after decoding.
  - The time-sync state, for example "GPS ✓" or "clock ?".
- BI1BIF uses A/B, a bar and a countdown. Everyone needs to see time sync, and
  the IC-705 has GPS.

```
 [E]▕█████████▒▒▒▒▕ 9s  RX   dec 12   GPS✓        TX locked
```

**4. Tap a row to pick a target; QSO status line (value high, effort M)**
- Tapping a decode makes it the **target**. A one-line status shows the call,
  grid, km and bearing, and the sequence steps
  `CALL → RPT → R-RPT → RR73 → 73`, with the current step lit.
- With TX locked, it **follows that station's QSO on receive** ("shadow mode").
  This shows the sequence logic working before TX is unlocked, which suits the
  bench-check approach.
- MULTI scrolls the list, and pressing MULTI selects the row. MAIN still
  tunes the radio.
- REPLY then uses the selected target.
- Later: queue several targets, as DX FT8 and BI1BIF do.

```
 ► DL1AA  JO31  6100km 047°   CALL ▸[RPT]▸ R-RPT ▸ RR73 ▸ 73    (rx only)
```

**5. List filter chip ALL / CQ / ME (value med, effort S)**
- A small replacement for WSJT-X's two panes on 480 px.
- One chip in the list header cycles the filter.
- "ME" shows messages to or from me and the target, like WSJT-X's Rx Frequency
  pane.
- No second pane is needed.

**6. Sort and prefix filter (value med, effort S-M)**
- Sort by time, SNR or km. Filter by call prefix or "unworked only".
- Both are BI1BIF features, and both help on busy 20 m.

**7. ADIF logging on SD and an SWL decode log (value med-high, effort M)**
- Log the QSO when RR73/73 completes.
- Store the full grid, and send 4 characters (BI1BIF).
- Keep an optional daily text log of all decodes (Mini-FT8 "RxTx log"). It is
  useful now, while RX only.
- This also feeds worked-before (rec 1).

**8. Auto-sequence UI parts, deferred until TX (value high later, effort L)**
- Retry limit, "reply has priority over CQ", skip unanswered for a time, and
  a rest timer (BI1BIF).
- Build the state machine now, and show it in shadow mode (rec 4).

**Not recommended.**
- A map view inside the FT8 page. FT8CN has one, but we have an APRS map
  already. Reuse it later as a separate page.
- More than 3 columns of message text. Keep "call left / message right", as
  we have it now.

### Summary ranking

| # | Item | Screen | Value | Effort |
|---|---|---|---|---|
| 1 | Passband lane and VFO line in 3D | 3D | High | S |
| 2 | Auto floor and front-row peak-hold | 3D | High | S |
| 3 | Colour-coded rows, "to me" red, worked ✓, km | FT8 | High | S-M |
| 4 | Slot bar E/O with countdown and sync | FT8 | High | S |
| 5 | Waterfall RX/TX brackets, tap-to-set, call labels | FT8 | High | M |
| 6 | History realign on tune, FIX default | 3D | High | M |
| 7 | Tap-to-target and QSO status line (shadow mode) | FT8 | High | M |
| 8 | 2D/3D/flat cycle on EXPD/SET | 3D | Med-High | S |
| 9 | ADIF and SWL log | FT8 | Med-High | M |
| 10 | Fog and time ticks; colour maps | 3D | Med | S |
| 11 | ALL/CQ/ME chip; sort and filter | FT8 | Med | S-M |
| 12 | Tap-to-tune and mini-pan | 3D | Med | M |
| 13 | Band and sub-band marks, decoder spots | 3D | Med | S-M |

## Open points and unverified items
- IC-905 scope specifics, the SDR Console 3D view, any Malahit 3D mode, Lab599
  TX-500 scope details, x6100_gui scope and FT8 colours, and the FT8CN
  waterfall and highlight behaviour were **not verified**. Watching public
  demo videos would settle them. Watch only; do not take images.
- The WSJT-X colour categories and goal-post colours are from general
  knowledge (K). The WSJT-X user guide sections 4.7, 7.3 and 11.6 would
  confirm them.
- The BI1BIF FT8 screen layout is taken from its README text only. Whether it
  shows a waterfall on the FT8 screen is unknown.
- The licence of FT8CN on GitHub is MIT, not GPL as assumed in the brief. We
  still follow "look, don't take".
