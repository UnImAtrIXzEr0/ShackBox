# VARA-compatible and Winlink-capable modems: options for Open705

Research note, 2026-12-15. Research only: no code was read from GPL or
unlicensed projects, nothing was downloaded and run. Pages were read through a
fetch tool; a few pages (Reddit, mega.nz, groups.io) could not be reached and
are marked as not checked. Statements by projects about themselves are
reported as claims. Nothing here is legal advice.

## Short answer

- "xvara" is almost certainly **XARA** (lower-case `xara`; DigiPi called the
  two halves XaraHF and XaraFM). It is a Rust modem by an anonymous developer,
  **x0rro**, released October 2026 under the **MIT licence**, that claims
  on-air compatibility with VARA HF 4.9.0 and VARA FM 4.4.0. The author
  discontinued it on 8 November 2026 and removed the source; forks keep it
  alive (MIT, same copyright line). There is **no written protocol
  description**: only code.
- Under our rules, the MIT/Apache options are XARA and its forks,
  vara-by-ear (decoder only), ardopcf (ARDOP, not VARA), VardeFM, Aether HF,
  Ion HF and Pat (Winlink client). Mercury and FreeDATA are GPL-3.0: no
  code. Data2G is Artistic-2.0, which is not on our list.
- XARA's licence is permissive, but how it was made is unclear. VARA's
  licence forbids reverse engineering, and its author added a date-triggered
  break that was later withdrawn. Those are open questions for the owner, not
  something the MIT licence settles.
- VARA FM could in principle use Open705's existing FM path (audio in as
  frequency, discriminator out). VARA HF needs SSB transmit, HF transmit,
  power control and ALC first. None of these modems fits in about 690 kB as
  they stand: each would need a `no_std`, allocation-free port.

## 1. What XARA is

| Item | Finding | Source |
|---|---|---|
| Name | `xara`; DigiPi listed "XaraFM, XaraHF - Fully VARA-compatible modems" in its 2.3 beta changelog, then removed "all direct and indirect support for VARA" in 2.3-Beta3 (11 Nov 2026) | [DigiPi 2.3-Beta3 thread](https://groups.google.com/g/digipi/c/w-mddvlwEJ4) |
| Author | x0rro, anonymous, no callsign given | [OH8STN blog](https://oh8stn.org/blog/2026/11/10/vara-or-open-source-xara-what-do-you-think/), [x0rro/xara](https://github.com/x0rro/xara) |
| Original repo | [github.com/x0rro/xara](https://github.com/x0rro/xara): now marked "discontinued"; the README only says development and distribution are discontinued and points to Mercury and openmodem | fetched 2026-12-15 |
| Forks | [anelson/xara](https://github.com/anelson/xara) (keeps v0.1.3 plus small changes, 7 commits); [NR5P/xara](https://github.com/NR5P/xara) (fork of 9M2PJU/xara; 60 commits; Windows, macOS, iOS, Android, (tr)uSDX); a Windows build by [K3JSJ](https://k3jsj.net/xara-modem-Windows/); [OpenX6X00](https://github.com/Guru-RF/OpenX6X00/blob/main/tools/xara/UPSTREAM.md) (Xiegu X6100/X6200 firmware) ships the NR5P fork. "XaraNext" and "xara-streisand" are mentioned by OH8STN but no page for them was found | linked pages |
| Licence | MIT. LICENSE in anelson/xara, read verbatim: "MIT License / Copyright (c) 2026 x0rro / Permission is hereby granted, free of charge, ..." (the standard MIT text, unchanged). anelson's README adds "minor modifications made since xara version 0.1.3 are copyright (c) 2026 anelson". NR5P's README states the same MIT notice (its LICENSE file was not opened) | [LICENSE](https://raw.githubusercontent.com/anelson/xara/main/LICENSE) |
| Language | Rust (Cargo workspace; `xara` and `xara-monitor` binaries; `registered` feature). Uses PulseAudio/ALSA, threads, a web UI, KISS and TCP ports (VARA's 8300/8301 host interface). `std` Rust, not embedded | [anelson README](https://raw.githubusercontent.com/anelson/xara/main/README.md), [OpenX6X00 UPSTREAM.md](https://github.com/Guru-RF/OpenX6X00/blob/main/tools/xara/UPSTREAM.md) |
| Maturity | v0.1.x; about three weeks of public life before it was withdrawn (released about 21 Oct 2026 per [K3JSJ](https://k3jsj.net/vara-breaks-compatibility-2027/), discontinued 8 Nov). Forks are small and young | as above |
| Compatibility claims | anelson README: "In testing with VARA HF and VARA FM, xara has been found to be compatible with" HF 4.9.0 / FM 4.4.0 and HF 4.9.2 / FM 4.4.2, and "is not (and will not be) compatible with" HF 4.9.1 / FM 4.4.1. NR5P README: "tested against VARA HF 4.9.0 and FM 4.4.0", describes looping "xara and VARA in a VM" | READMEs |
| Interop evidence | **Claims and testimonials only.** Zero Retries reports testimonials that it "is indeed interoperable with VARA (both VARA FM and VARA HF)" and that x0rro "claims to have used over-the-air transmissions"; OH8STN says it "interoperated with real VARA stations" but reports no public on-air confirmation against 4.9.3. The one first-hand on-air report found (DigiPi list, 2 Nov 2026) is a **failure** to connect to a VARA FM RMS that VARA itself could reach; no resolution posted. No published test log, recording or connection count was found | [Zero Retries 0268](https://www.zeroretries.org/p/zero-retries-0268), [0269](https://www.zeroretries.org/p/zero-retries-0269), [OH8STN](https://oh8stn.org/blog/2026/11/10/vara-or-open-source-xara-what-do-you-think/), [DigiPi thread](https://groups.google.com/g/digipi/c/4bXyd0ycW-w) |
| How it was made | Not disclosed by the author. Zero Retries: the creator "has not revealed, definitively, how xara was created", AI-assisted development was used. OH8STN describes it as "black-box observation" that "did not copy source code or ship proprietary tables" (the blog's description, not a quote from x0rro). OpenX6X00 says XARA's tables are its own (`xara-phy`) | as above |
| Written protocol description | **None found** in either fork's README or file list; the protocol exists only as code | READMEs |
| "Registered" mode | VARA's full speeds need a paid licence; XARA has a `registered` build feature. anelson: now on by default. NR5P: "off unless you turn it on". OpenX6X00: enabled only when a user ticks a box saying they hold a VARA licence; "nothing on the radio checks that statement". x0rro reportedly left it out of his releases "out of respect for the VARA author" | READMEs, UPSTREAM.md |

Timeline of the VARA side (secondary sources; no first-hand statement from
VARA's author about XARA was found):

- 4 Nov 2026: VARA HF 4.9.1 / FM 4.4.1, which reportedly stop working with
  older versions (and XARA) from 1 Jan 2027, by the computer's clock.
  ([Ed N2EC newsletter](https://mvarc.substack.com/p/amateur-radio-news-and-notes-11202026),
  [Zero Retries 0269](https://www.zeroretries.org/p/zero-retries-0269))
- 8 Nov: XARA discontinued; no public reason. DigiPi's maintainer says he
  removed VARA support because of "litigation and standards corruption" and
  reads the "NDA-style wording" on Xara's page as a sign VARA "chose to
  litigate"; that is his opinion, no lawsuit was found. Another rumour (of an
  agreement with VARA's author) was denied by x0rro: "i have not had any
  contact with EA5HVK to date."
  ([DigiPi thread](https://groups.google.com/g/digipi/c/w-mddvlwEJ4), [Zero Retries 0268](https://www.zeroretries.org/p/zero-retries-0268))
- 19-20 Nov: 4.9.2/4.4.2, then 4.9.3/4.4.3; the official page now says "A new
  versions just released, compatible with the older versions." The same page
  says a native macOS/Linux VARA is in the works.
  ([rosmodem.wordpress.com](https://rosmodem.wordpress.com/))

## 2. VARA's terms and what its author has published

- VARA is closed source, Windows only, by José Alberto Nieto Ros (EA5HVK).
  Unregistered use is slower; a licence (about US$75) unlocks full speed.
  ([newsletter](https://mvarc.substack.com/p/amateur-radio-news-and-notes-11202026))
- Licence text: quoted by a third party as "You agree that you will not
  attempt to reverse compile, modify, translate, or disassemble the SOFTWARE
  in whole or in part"
  ([themodernham.com, archived as PDF on qsl.net](https://www.qsl.net/kb9mwr/files/ham/Reverse%20Engineering%20VARA%20FM%20Part%201%20%E2%80%93%20Connection%20Request.pdf)).
  The official "Terms of use" are a mega.nz file linked from
  [rosmodem.wordpress.com](https://rosmodem.wordpress.com/); **not read**
  (mega.nz could not be fetched). Read it before deciding.
- Published by the author (mega.nz links on his page, not read here): "VARA
  TNC Commands 11-01-2026 (for developers)", "VARA KISS Interface", "VARA
  Documentation" (modulation and speed levels), "VARA Huffman compression".
  The third party above says these do **not** describe the frame format,
  FEC, interleavers or scrambling well enough to build a compatible modem.
- No statement by VARA's author about compatible implementations or XARA was
  found. His only public actions are the 4.9.1 break and its reversal.
- Two published views (opinions, not rulings): Zero Retries argues VARA meets
  Part 97's "publicly documented" test because its command set is published;
  the themodernham author argues the opposite (the on-air format is not
  documented) and cites EU Directive 2009/24/EC Art. 6 and US 17 USC
  1201(f) as allowing reverse engineering for interoperability. Our
  [PART97.md](PART97.md) reading of 97.309(a)(4) applies when we transmit any
  of these.

### The one written description of VARA's on-air format

"Reverse Engineering VARA FM Part 1 - Connection Request", themodernham.com,
9 April 2026 (archived copy:
[PDF on qsl.net](https://www.qsl.net/kb9mwr/files/ham/Reverse%20Engineering%20VARA%20FM%20Part%201%20%E2%80%93%20Connection%20Request.pdf)).
It describes the VARA FM connection-request frame (39 bytes, CRC-16-CCITT,
scrambling, a turbo code with interleaver, differential QPSK on 14 OFDM
carriers at 48 kHz). Facts that matter for us:

- It is only part 1 (connect request); no later parts were found.
- The author says the interleaver table was "captured from VARA FM's running
  memory", the scrambling phases come from Visual Basic 6's RNG "recreated
  from decompiling MSVBVM60.DLL", and some tables were left out. So it is a
  written description, but derived partly from memory dumps and
  decompilation, which is what the quoted VARA licence forbids.
- No licence is stated for the article; it includes code snippets.
- The author says he has a working modem and planned to publish it; nothing
  was found.

This is the only thing found that resembles "a written protocol
description", and its origin is exactly the kind the owner must decide on.

## 3. The other options

| Project | What | Licence (as read) | VARA on air? | Spec? | May we use it? |
|---|---|---|---|---|---|
| [XARA forks](https://github.com/anelson/xara) | VARA HF and FM modem, Rust (`std`) | MIT, (c) 2026 x0rro | Claimed (4.9.0/4.4.0, 4.9.2/4.4.2); unproven in public | No, code only | **Licence allows it** (MIT, with attribution). Open questions: section 2 and below |
| [vara-by-ear](https://github.com/whatthebaud/vara-by-ear) (whatthebaud) | VARA HF **decoder** only, Python 3, recording or live audio; GNU Radio, OpenWebRX+ hooks | MIT (README: "MIT. See `LICENSE`"; file present, text not opened) | Receive only. README: "No tables, seeds, codewords or phrase lists inside. It works them out from the signal" (searches all 65,536 seed states; learns the 515-entry phrase list from an included recording). Includes a 42 s off-air 40 m sample; some runs need `--seeds` | Prose "How it works" sections in README; no spec | **Licence allows it.** Most defensible origin of the VARA material (signal only), but decode only, Python, 6 commits. [rtl-sdr.com article](https://www.rtl-sdr.com/vara-by-ear-an-open-source-vara-hf-decoder-that-works-out-its-own-seeds-and-tables-from-the-signal/) |
| [Mercury](https://github.com/Rhizomatica/mercury) (Rhizomatica, HERMES) | HF OFDM + MFSK ARQ modem, C engine, Go GUI; VARA-style TCP interface; 2,452 commits | GPL-3.0-or-later (bundles LGPL-2.1 codec2 subset and Hamlib) | No | Yes: `docs/CAROUSEL-SPEC.md`, `CAROUSEL-ARQ.md`, `TNC.md`, `MODES.md` | **No code.** Its docs sit in a GPL repo; whether we may implement from them needs the owner's ruling (the specs' own licence was not checked) |
| [ardopcf](https://github.com/pflarue/ardop) | ARDOP (Winlink HF mode, 200-2000 Hz), C | MIT, "Copyright (c) 2014-2024 Rick Muething, John Wiseman, Peter LaRue"; `/lib` excluded, each library has its own licence | No (ARDOP, not VARA); on air with ARDOP_WIN and Winlink RMS | Yes: `docs/refs/ARDOP_Specification_20171127.pdf` and TNC command docs, "written by others", licence not stated; also [winlink.org ARDOP overview](https://winlink.org/content/ardop_overview) | **Licence allows it** (not `/lib`). Note: README says the author has "decided to discontinue development" |
| [FreeDATA](https://github.com/DJ2LS/FreeDATA) | HF data/chat app on codec2 HF data modes, Python | GPL-3.0 (codec2 itself is LGPL-2.1) | No | Wiki; not checked | **No code** |
| [VardeFM](https://github.com/notepid/vardeFM) (LB1DK) | FM OFDM modem, Rust, LDPC, C ABI crate; VARA TCP host interface | MIT OR Apache-2.0 now; "Releases up to and including 0.3.2 were published under GPL-3.0-or-later" | No: "both stations need VardeFM" | Yes: `docs/PROTOCOL.md` | **Yes, from a release after 0.3.2 only** |
| [Aether HF](https://github.com/KK4ODA/aether-hf) (KK4ODA) | HF OFDM + 16-FSK, LDPC (3GPP), HARQ; Rust core, Python model; 2300/500 Hz | MIT OR Apache-2.0 | No: "does not reverse engineer VARA" | Yes: `docs/spec/air-interface.md` ("a public specification") | **Yes**. Beta, on air since 2026-09 |
| [Ion HF](https://github.com/jesseforkum/ion-hf) (N0JLF) | HF MFSK + OFDM to 64QAM, LDPC, Rust; VARA-style host interface | Apache-2.0; releases up to 0.1.0-alpha.4 stay GPL-3.0-or-later | Not claimed | `docs/phy.md`, `fec.md`, `link.md` ... | **Yes, from a release after 0.1.0-alpha.4 only.** Asks for credit "Ion HF by Jesse Forkum, N0JLF" |
| [Data2G](https://github.com/arodland/Data2G) (KC2G) | HF OFDM to 256-QAM, Python reference + C++ | Artistic-2.0 (plus Apache-2.0 parts from Ion) | No ("not on-air-compatible with VARA") | Yes: `docs/README.md` "indexes the protocol specs" | **Not on our list** (Artistic-2.0); its open spec might be usable: owner to decide |
| [Pat](https://github.com/la5nta/pat) | Winlink client, Go; ARDOP, AX.25, PACTOR, VARA transports | MIT, (c) 2020 Martin Hebnes Pedersen (LA5NTA) | n/a (client) | n/a | **Yes**: a reference for Winlink's B2F side |

Not checked: Modem73, Hush, openmodem (named in Zero Retries, no repository
read), NinoTNC.

### What our rules allow, in one place

- **May use code with attribution** (MIT/Apache): XARA forks, vara-by-ear,
  ardopcf (not `/lib`), VardeFM (post-0.3.2), Aether HF, Ion HF
  (post-alpha.4), Pat.
- **May not read code**: Mercury, FreeDATA, codec2 (LGPL), early VardeFM and
  Ion HF releases, and x0rro's original repo if anything without a licence
  file turns up there (it currently has none).
- **Needs the owner's ruling**: Data2G (Artistic-2.0); specs inside GPL
  repos (Mercury); the themodernham write-up (no licence, partly from memory
  dumps); and for anything VARA-compatible, the provenance questions below.

### Open questions for anything that talks to real VARA

Facts only; the owner decides:

1. VARA's licence (as quoted) forbids reverse compiling and disassembling.
   XARA's author has not said how it was made; the only written
   description says its tables came from memory and decompilation. If
   XARA's tables or constants came the same way, an MIT licence on XARA does
   not change where they came from.
2. Compatibility depends on one closed vendor who has already shipped (then
   withdrawn) a deliberate break. A firmware feature could stop working with
   one VARA release.
3. "Registered" speeds: XARA can run VARA's paid levels with no key check.
   Gateways that limit unregistered stations exist (for example, ITU/FMRE
   gateways at 25 minutes per connection, reported on
   [winlink.org](https://winlink.org/tags/vara)).
4. Open705's own rules (CONTRIBUTING.md) and its maintainer may not accept a
   VARA-compatible feature at all; ask in the issue first.
5. Part 97.309(a)(4) "publicly documented" (see section 2).

Not VARA-compatible but free of these questions: ARDOP (works with Winlink
RMS today), Aether HF and Ion HF (HF), VardeFM (FM). They need the same
equipment at both ends, except ARDOP.

## 4. Feasibility on the IC-705 with Open705

From CLAUDE.md and Open705's develop branch as recorded there; nothing below
was measured.

### VARA FM (or VardeFM)

- **The radio path mostly exists.** VARA FM is an audio-band OFDM signal fed
  to an FM transmitter's audio input. Open705's transmit path takes
  instantaneous frequency (Q15 of 4000 Hz at 24 kHz), which *is* the
  modulating audio scaled to deviation; the receive path gives the
  discriminator at 24 kHz. So a modem can run as a `dv_mode` with no new
  Open705 radio work, as our AFSK and FM Hell already do. The write-up above
  says VARA FM runs at 48 kHz internally, so a 2:1 resampler is needed.
- Unknowns: pre-emphasis and de-emphasis (a station using a mic input sends a
  tilted spectrum; VARA FM "wide" uses a flat 9600 port); setting the
  deviation level on the bench; how quickly Open705 switches between receive
  and transmit (ARQ waits for answers with deadlines); squelch must stay
  open.
- **CPU**: unknown. Turbo or LDPC decoding at several kbit/s on a 400 MHz
  Cortex-A9 with NEON might fit; nothing has been timed. XARA's stated
  minimum is a Raspberry Pi 3B+ (four 1.4 GHz cores), and NR5P says its
  monitor tool "probably won't run on a pi".
- **RAM**: every candidate is `std` Rust or C/Python with heap, threads,
  audio libraries and often a web UI. A port to a `no_std`, allocation-free
  crate in our style is needed, with ARQ buffers sized to fit about 690 kB
  next to everything else (FT8 alone takes about 750 kB; they cannot all be
  resident at once).

### VARA HF (or Aether HF / Ion HF / ARDOP)

What must exist first, in order:

1. **HF transmit at all** (Open705 has none yet), with **power control and
   ALC** and the SWR cutoff, bench-tested.
2. **An SSB audio transmit path**: today the only transmit input is
   frequency, which cannot carry an OFDM signal on SSB. The SHARC already
   produces SSB through Icom's stock FPGA (Open705's `src/dsp/tx.c` Weaver
   modulator, microphone only; see docs/SSB_TX_PATH.md): what is missing is
   a way for the ARM to feed it audio, and a limiter. OFDM has a high peak-to-average ratio (Data2G cites 9 dB for
   VARA HF), so the chain must be linear and the drive backed off.
3. **Receive audio**: the existing 16 kHz feed (`scope_audio_sample`) covers
   the about 2.4 kHz channel, but it is squelched, has one consumer pointer
   (our `crates/audio` fan-out is the plan), and its level and AGC behaviour
   on real signals are unmeasured.
4. Fast T/R switching and a sample clock locked closely enough to keep OFDM
   carriers aligned (tolerances unknown).
5. The same CPU and RAM port as for FM.

### For any of them, above the modem

- An ARQ session layer (connect, acknowledge, speed changes) and the host
  side: either Winlink's B2F protocol, its compression and a message store on
  the SD card, with a keyboard screen (on-radio Winlink, no laptop), or VARA's
  published TCP command interface on ports 8300/8301 over Open705's Wi-Fi so
  that Pat or Winlink Express on a phone or PC can drive it.
- An Open705 issue agreed by its maintainer first (their rules), and the
  bench checks we apply to every mode (low power, dummy load, deviation,
  spectrum).

## Sources

- [DigiPi 2.3-Beta3 thread](https://groups.google.com/g/digipi/c/w-mddvlwEJ4), [DigiPi: XARA connecting to RMS](https://groups.google.com/g/digipi/c/4bXyd0ycW-w)
- [x0rro/xara](https://github.com/x0rro/xara), [anelson/xara](https://github.com/anelson/xara) ([LICENSE](https://raw.githubusercontent.com/anelson/xara/main/LICENSE), [README](https://raw.githubusercontent.com/anelson/xara/main/README.md)), [NR5P/xara](https://github.com/NR5P/xara), [OpenX6X00 tools/xara/UPSTREAM.md](https://github.com/Guru-RF/OpenX6X00/blob/main/tools/xara/UPSTREAM.md), [K3JSJ](https://k3jsj.net/vara-breaks-compatibility-2027/)
- [OH8STN: VARA or open-source XARA](https://oh8stn.org/blog/2026/11/10/vara-or-open-source-xara-what-do-you-think/), [Zero Retries 0268](https://www.zeroretries.org/p/zero-retries-0268), [Zero Retries 0269](https://www.zeroretries.org/p/zero-retries-0269), [Ed N2EC, News and Notes 11/20/2026](https://mvarc.substack.com/p/amateur-radio-news-and-notes-11202026)
- [rosmodem.wordpress.com](https://rosmodem.wordpress.com/) (VARA's official page)
- [Reverse Engineering VARA FM Part 1 (archived PDF)](https://www.qsl.net/kb9mwr/files/ham/Reverse%20Engineering%20VARA%20FM%20Part%201%20%E2%80%93%20Connection%20Request.pdf)
- [vara-by-ear](https://github.com/whatthebaud/vara-by-ear), [rtl-sdr.com article](https://www.rtl-sdr.com/vara-by-ear-an-open-source-vara-hf-decoder-that-works-out-its-own-seeds-and-tables-from-the-signal/)
- [Mercury](https://github.com/Rhizomatica/mercury), [ARNewsline on Mercury](https://www.arnewsline.org/news-text/2026/5/14/open-source-software-modem-called-a-vara-replacement)
- [ardopcf](https://github.com/pflarue/ardop) ([LICENSE](https://raw.githubusercontent.com/pflarue/ardop/master/LICENSE)), [FreeDATA](https://github.com/DJ2LS/FreeDATA), [VardeFM](https://github.com/notepid/vardeFM), [Aether HF](https://github.com/KK4ODA/aether-hf), [Ion HF](https://github.com/jesseforkum/ion-hf), [Data2G](https://github.com/arodland/Data2G), [Pat](https://github.com/la5nta/pat) ([LICENSE](https://raw.githubusercontent.com/la5nta/pat/master/LICENSE))

Not reached: the x0rro Reddit announcement, VARA's mega.nz documents and terms
of use, the groups.io Zero Retries message 675.
