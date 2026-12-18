# cloud/winlink: Winlink mail over B2F

Branch `cloud/winlink` (cloud session, 2026-12-18). Library only: no
firmware, site or CLAUDE.md changes. Not merged into master.

## What was built

`crates/winlink` (`no_std`, no allocation) and its C interface
(`crates/shackbox-ffi/src/winlink_if.rs`, `include/shackbox_winlink.h`,
`sbx_wl_*`):

- **B2F session** (`session.rs`): a byte-in, byte-out state machine for one
  session on a connected reliable link (ARDOP ARQ or AX.25, owned by the
  caller). Client role: reads the gateway's SID (must offer `B2` and `F`),
  `;PQ:` challenge and prompt; sends `;FW:`, our SID
  `[ShackBox-0.1.0-B2FHM$]`, `;PR:` (when challenged), `; GATEWAY DE CALL
  (grid)`, then up to five `FC EM` proposals with the `F>` checksum or `FF`;
  parses `FS` answers (`+ - =`, `Y N L H R`, `!n`/`An` resume offsets);
  sends the SOH/STX/EOT framed compressed data with its checksum; takes the
  gateway's proposals, checks their checksum, answers `FS`, receives and
  checks each message (block checksum, length, and the CRC inside the data,
  resumed messages included); `FF`/`FQ` turnover and end. Gateway role (also
  the called side of a peer-to-peer session): SID, optional challenge,
  checks the caller's `;PR:`, receives first. Timeout counted only while the
  link has nothing left to send (default 300 s); `***` lines from the other
  side end the session with their text kept; our own errors are sent as
  `*** ...` lines. Deferred messages are not proposed again in the same
  session; sent messages are confirmed only when the other side takes its
  turn (as wl2k-go does). About 3 KB of state.
- **Store** (`store.rs`): the outbox/inbox as a trait (C: a struct of
  callbacks) for files on the SD card. Messages stay compressed in the
  store; a message cut off by a lost link keeps its bytes, and the next
  session answers `!offset` to get the rest. The account password is lent
  through a callback only when a gateway challenges, used at once and
  cleared; it is never stored or logged by the crate.
- **Message format** (`message.rs`): writer (Mid, Date, From, Subject, Mbo,
  Type, Content-Type, Content-Transfer-Encoding, To/Cc, File, Body, the
  body, the attachments; order checked, printable ASCII only in fields,
  attachment sizes checked) and reader (headers in any case, repeated
  To/Cc, body, attachments, a missing last CRLF accepted); message IDs
  (base32 of MD5, as wl2k-go).
- **LZHUF** (`lzhuf.rs`): compress and decompress in the B2 format (CRC-16
  and length header), work area (20 KB) supplied by the caller (a `static` in
  the C interface). Codes longer than 16 bits are written whole (the 1988
  original would have cut them; decoders are not affected).
- **Secure login** (`secure.rs`) and **MD5** (`md5.rs`).

## Tests that ran (all pass)

Run on 2026-12-18 in this cloud container:

- `cargo test -p winlink --release`: 14 unit tests, 8 LZHUF, 17 session,
  5 link tests (44).
  - LZHUF: decodes wl2k-go's vectors (Gettysburg, 1548 bytes; 100 003
    digits of e) and our encoder's output is **byte for byte identical** to
    wl2k-go's (861 and 50 942 bytes); round trips (empty = 6 bytes, 1..10 000
    random bytes, 70 000 zeros, skewed data); every single-bit flip in both
    bit positions of every byte and every truncation of the Gettysburg
    vector refused; 3000 random inputs with a valid CRC never panic; small
    output buffers give errors.
  - Secure login: wl2k-go's two published vectors (`23753528` with
    `FOOBAR` and `FooBar`). MD5: the RFC 1321 test suite.
  - Session against a hand-written gateway script (bytes written in the
    test from the protocol description, not by our gateway code): exact
    handshake lines and `F>` checksum, framing and checksum of the sent
    data, a received message with an attachment fed in 7-byte pieces, `FF`,
    `FQ`; client with nothing to send; a bad proposal checksum; a gateway
    without B2F; challenged with no password; the gateway's "Secure login
    failed" line; the password never appears on the link.
  - Client against our gateway role through a pipe (random chunk sizes):
    7 messages up (two proposal blocks) and 3 down with secure login;
    nothing either way; reject/defer/accept in one block (deferred kept and
    proposed once); a flipped data byte at three positions (caught, thrown
    away, sender keeps the message); link cut half way then a new session
    resumes with `FS !<kept>` and only the rest is sent; damaged kept bytes
    fail the CRC on resume and the next try starts over; wrong password
    refused by our gateway; timeout only while the link is idle; store write
    failure; 300 rounds of random bytes into both roles without a panic;
    starting again after a failed session forgets it; a message whose
    inner length disagrees with its proposal is refused.
  - Four hand-made mutants (no CRC check, proposal checksum not negated,
    no confirmation of sent messages, no length check) each make tests
    fail; the last one survived until the length test above was added.
  - Over the real link code (no radio, nothing transmitted): ARDOP ARQ
    through our modulator and demodulator on a simulated audio channel,
    2000 Hz, 30 dB clean (session over in 77 s of channel time) and 12 dB
    with 15% of transmissions lost (124 s); AX.25 connected mode through a
    frame channel losing 0%, 10% and (paclen 32) 5% of frames. Each: two
    messages up, one down, secure login, then the link disconnected.
- `make -C crates/shackbox-ffi/c test`: all host C tests including the new
  `test_winlink` (write a message with an attachment through `sbx_wl_msg_*`,
  compress, a client session against a scripted gateway through the C store
  callbacks, receive a message back, read its header, body and attachment,
  CRC refusal).
- `abi_guard`: passes with the new module and header (no float or double).
- Whole workspace (`cargo test --workspace --release`): 1109 passed,
  0 failed, 26 ignored (run before the last added session test, which
  then passed on its own); `cargo clippy --workspace --release
  --all-targets`: no warnings; ARM build (`armv7a-none-eabihf`) of
  shackbox-ffi: clean.

## Not done, not tested

- **No real gateway, no real Winlink software**: nothing was ever connected
  to a Winlink RMS, the CMS, Winlink Express or Pat. The format is checked
  only against wl2k-go's test vectors (compression, login) and the
  published descriptions. A first try should be peer-to-peer against Pat or
  Winlink Express on Bruce's PC (over ARDOP with ardopcf, into a dummy
  load), then a telnet-style test account if one exists, before any RMS.
- **Resume offset**: we send and expect the compressed data from the offset
  (the 6-byte CRC/length header not repeated), as wl2k-go does; the old FBB
  description says the 6 header bytes are always sent first. Unconfirmed
  against an RMS.
- No `;PM:` pending-message display, no aux addresses with passwords on
  `;FW:`, no gzip (`FD`) proposals (deferred), no `FA`/`FB` (deferred), no
  MIME word encoding of non-ASCII subjects (refused when writing, passed
  through when reading), no message precedence ordering (the store decides
  the order).
- No radio, no firmware glue, no screen, no SD-card store (the firmware
  supplies the callbacks), no timing measured on the ARM. RAM, from `nm`
  on the ARM library: 20 572 bytes `.bss` for the LZHUF work area and
  2952 bytes `.bss` for the session and message writer (nothing in
  `.data`). The first `sbx_wl_config` builds the session on the stack
  once (about 3 KB); later ones reset it in place.
- The event queue holds 16: the caller must read it each pass.

## Rules before anything goes on the air

- Transmitting is the link's job (ARDOP or AX.25 through the firmware's
  transmit switch, power cap, SWR trip and watchdog). This crate never
  keys anything.
- **Winlink terms** (winlink.org Terms, Conditions and Privacy Policy, read
  2026-12-18): a secure account login is required for radio users; no
  business use ("directly or indirectly enhancing one's pecuniary interest
  ... is universally prohibited"); plain language in a published format. The
  page does not mention third-party clients or automatic client
  connections; ask Winlink before any automated connecting.
- **Part 97** (a programmer's reading, not legal advice; read 97.109 and
  97.221 before use): the RMS gateway is the automatically controlled
  station; our client should be operated under local control, the operator
  starting each connection. An unattended scheduled poll would make the
  radio an automatically controlled station: on HF that is limited to the
  97.221(b) segments (or answering a locally or remotely controlled
  station, 500 Hz at most), and 97.109(d) requires messages retransmitted
  under automatic control to originate at a locally or remotely controlled
  station. So: no automatic connect feature until Bruce decides.
- Bruce's own Winlink account and password are needed for a gateway; they
  belong only in the radio's settings/card, never in the repo or logs.
- LZHUF's original licence is the authors' "use, distribute and modify
  freely" (see docs/PROVENANCE.md); the B2 settings, salt and test vectors
  come from wl2k-go (MIT, notice in `crates/winlink/LICENSE-wl2k-go`).
