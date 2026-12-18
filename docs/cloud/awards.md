# cloud/awards: award tracking and log-sync formats

Cloud session, 2026-12-18. No radio; everything below ran on a PC.
Not merged: Bruce's local session reviews and merges. Nothing here keys a
radio or touches the network. Details of formats, rules and the companion
protocol: `docs/LOGSYNC.md`; sources: `docs/PROVENANCE.md`.

## What was built

- New crate `crates/awards` (no_std, no allocation, no floats; uses
  `logbook`'s `Qso` and fields):
  - `AwardQso`: a contact plus the award fields (contact number, DXCC,
    zones, continent, state, IOTA, POTA and SOTA refs both ways, VUCC grids,
    propagation mode, card / LoTW / eQSL confirmations). `adif`: a tag
    tokenizer, a reader and a writer for all of them (`APP_SHACKBOX_ID`
    carries the contact number; `SIG`/`SIG_INFO` read as POTA when
    `POTA_REF` is absent).
  - `call`: callsign checking and portable forms (`/P` and other "how"
    suffixes, `VE3/W1XYZ`, `W1XYZ/KH6`, `W1XYZ/6`, `/MM` and `/AM`).
  - `table`: a prefix table read at run time from the operator's text file
    (format of our own, documented) into caller-lent arrays; longest
    prefix, whole-call entries, zone overrides, line-numbered errors.
    **No third-party table ships**: no redistribution terms could be found
    for the community country files, so only a small test table is in the
    tests.
  - `tracker::Awards`: DXCC, WAS, WAZ, VUCC, IOTA, POTA hunter and
    activator, SOTA chaser and activator; worked and confirmed by mixed /
    CW / phone / data / each band (satellite its own slot); accepted
    confirmations per award (default card or LoTW); relayed contacts
    (RPT, INTERNET, ECH, IRL) count for nothing; "still needed" for DXCC
    (from the table), WAS and WAZ; VUCC grid lists and goals; activation
    progress; a "new one?" check for a decode or spot (new entity, on the
    band, on the mode, zone, state, grid, IOTA, park, summit) that counts
    nothing. Fixed sizes; anything that does not fit is reported
    (`overflow`). About 34 kB on the ARM as `RadioAwards`; all-zero bytes
    are a valid empty tracker.
  - `sync::export`: ADIF of the contacts above a sync marker, in number
    order, whole records, resumable (from contacts in memory in any order,
    or straight from the log file's text).
  - `sync::lotw`: reading a LoTW QSL report (refusing a login error page),
    matching (call, band, kind of mode, 30 minutes, nearest) and marking
    contacts LoTW-confirmed, filling their empty details; the report query
    string.
  - `sync::upload`: Club Log real-time, QRZ Logbook insert and eQSL
    (unverified format) request bodies, their replies, URL encoding, a
    redactor that masks every secret, the User-Agent.
  - `sync::sha256` (SHA-256, HMAC-SHA-256) and `sync::proto`: the PC
    companion frames (kinds, authenticated frames, replay check), pairing
    with a one-time code, session keys, and the payloads.
- C interface: `shackbox_awards.h` (`sbx_awards_*`, everything in
  caller-lent memory, no static state) and `shackbox_logsync.h`
  (`sbx_logsync_*`, pure functions, receive state in a caller struct).
  Integers and pointers only; both are in `abi_guard`.
- `docs/LOGSYNC.md`: table format, the award rules as applied, what each
  service takes, the export and the companion protocol draft.

## Tests that ran (all pass)

- `cargo test --workspace --release`: 1117 passed, 0 failed, 26 ignored
  (the existing real-audio surveys). `cargo clippy --workspace
  --all-targets`: no warnings. `cargo build -p shackbox-ffi --release
  --target armv7a-none-eabihf`: builds. `make -C crates/shackbox-ffi/c
  test` (with Open705 develop cloned for `modes.h`): all 41 C host tests
  pass, including the new `test_awards`.
- `crates/awards` (51 tests):
  - `tests/lookup.rs` (9): longest prefix, whole calls, zone overrides,
    every portable form above, maritime, not-an-entity, invalid calls by
    kind, call parts, table names and counts, every table error with its
    line, first-of-a-repeat wins, 3000 random tables and calls without a
    panic.
  - `tests/tracker.rs` (14): DXCC by band and mode with card / LoTW /
    eQSL and the DXCC field over the table; accept settings and clear;
    DXCC needed list; WAS (US entities only, DC/provinces/bad codes not
    counted, field without table); WAZ (field over table, overrides);
    VUCC (4-character grids, HF and 2-character grids ignored, corner
    stations, satellite slot, goals); grid numbers round-trip; relayed and
    bad contacts; IOTA (including an over-long value refused); POTA hunter
    lists and activator (dupe rule by kind of mode, other band counts, the
    10th contact, next UTC day, two-fers); SOTA chaser and activator (a
    portable form is the same station); the "new one?" bits without
    counting; overflow; a zeroed tracker behaves as an empty one.
  - `tests/adif.rs` (7): full round trip, all-or-nothing records, other
    programs' spellings, POTA_REF over SIG_INFO, every truncation, lengths
    counting bytes, 5000 corrupted records without a panic.
  - `tests/sync.rs` (21): export across many calls (each once, in order,
    from shuffled memory), resend after a dropped link, errors, export from
    file text byte-for-byte; LoTW matching (FT4/FT8 same kind, across
    midnight, 31 minutes too far, wrong band, unconfirmed records),
    idempotent re-apply, nearest of two, login page refused, query string;
    URL encoding of every byte; Club Log / QRZ / eQSL bodies and replies;
    the redactor never leaves the secret (plain or encoded) in four kinds
    of body; SHA-256 against FIPS 180-4 vectors (including a million "a"
    and odd feed sizes), HMAC against RFC 4231 cases 1, 2, 6; frames
    round-trip, every flipped bit and every cut caught, wrong or missing
    key refused, unauthenticated kinds limited to the handshake; a full
    pairing, later session and sync of 20 contacts in pieces with
    acknowledgements and a CONFIRM; replay refused; payload parsers refuse
    wrong lengths; 20000 random frames without a panic; day numbers
    against Python's datetime.
- `shackbox-ffi`: a Rust test of the C functions in unaligned memory, and
  `c/test_awards.c` (the header's structs from C: tracker and table at odd
  offsets, lookups, adds from structs and ADIF, counts, needed lists, new
  one, export resumed, LoTW report through the callback and match, Club
  Log / QRZ / eQSL bodies redacted, pairing keys and a frame each way with
  a replay refused, a bad `work` refused after `done`).

## Not done

- Anything in the firmware: the award pages and maps, the operator-type
  view, the settings page for sync and pairing, loading the table and log
  from the card, the "new one" flag on decode/spot/scanner screens.
- Any network code: uploads, the LoTW download, discovery of the PC.
- LoTW signing (TQSL with the operator's certificate; planned on the PC
  companion, never on the radio). The PC companion program itself.
- A prefix table to ship (licence not cleared) and a converter from other
  formats; the operator supplies the file.
- eQSL's format checked against eQSL; reply parsing for eQSL; Club Log's
  API key (must be requested by the developer and kept out of this public
  repo); HRDLog, HamQTH, POTA and SOTA services.
- Encryption of companion frames, and a password-authenticated key
  exchange for pairing (the 6-digit code can be brute-forced from a
  recorded pairing exchange: see `docs/LOGSYNC.md`).
- Award rules not modelled: DXCC deleted entities and challenge, WAS
  endorsements by specific digital mode, WAZ's own confirmation policy,
  IOTA's credit system, SOTA points (need summit values), POTA hunter
  awards by band.
- Nothing on a radio.
