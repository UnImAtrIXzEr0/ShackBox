# cloud/ft8-pick: FT8 caller selection, slot parity and a clear frequency

Built by a cloud session on 2026-12-17 with no radio. PC-tested only.
Not merged into master; Bruce's local session reviews and merges. Fills
the "Not done: choosing whom to answer, even/odd slot choice" of the FT8
crate (and "FT8 caller selection" from the radio survey).

## What was built

- `crates/ft8/src/pick.rs` (no_std, no allocation):
  - `choose(heard, prefs, worked)`: picks one decoded message to act on.
    Stations calling us (`ME HIM grid`, `ME HIM -07`, `ME HIM R-07`, or
    just `ME HIM`) come first, the strongest; sign-offs (`RR73`, `RRR`,
    `73`) are not calls ("RR73" is not taken for a grid). Otherwise a CQ
    (`CQ HIM grid`, `CQ HIM`, `CQ xx HIM grid`): not ourselves, not a
    hashed `<...>` call, not a call that cannot be packed, not below the
    SNR floor, not a dupe on this band and mode (the caller's logbook
    answers through a closure); `CQ DX` and other directed CQs only when
    allowed. Score = SNR + 10 for a call never worked + 20 for a grid not
    worked on this band. The choice says which slot parity to answer in
    (opposite to his).
  - `clear_freq(heard, lo, hi, guard)`: a transmit audio frequency in the
    middle of the widest gap between the signals heard.
- `crates/shackbox-ffi`: `src/ft8pick_if.rs`, `include/shackbox_ft8pick.h`
  (`sbx_ft8pick_clear/add/choose/clear_freq`, up to 64 decodes a slot, a
  worked callback), `c/test_ft8pick.c`. Integers and pointers only;
  `abi_guard` covers both files.
- It only suggests. Keying stays with the firmware's transmit switch,
  power cap and watchdog; the sequencer (`ft8::qso`) is unchanged.

## Tests that ran (all pass)

- `cargo test --workspace --release`: 104 test binaries, 580 tests, 0
  failed (7 in `crates/ft8/tests/pick.rs`).
- `cargo clippy --workspace --all-targets`: no warnings.
- `cargo build --release -p shackbox-ffi --target armv7a-none-eabihf`: ok.
- `make -C crates/shackbox-ffi/c test` (with a clone of Open705): all C
  tests pass, `test_ft8pick` included (scoring through the worked
  callback, a caller winning over CQs, CQs off, clear frequency, the
  64-decode limit, too-long text).
- `crates/ft8/tests/pick.rs`: a caller beats stronger CQs and the parity
  flips; sign-offs ignored; the score order (new grid, new call, SNR);
  dupes, weak, hashed, own, bad and malformed calls skipped; directed CQs
  (DX, POTA, numeric) only when allowed, CQ without a grid; the choice
  driving the real `Sequencer` both ways (answering a CQ gives
  `K1ABC W9XYZ JJ00`; a picked caller to our CQ gives `K3GHI W9XYZ -02`);
  clear frequency in a known layout, empty and full bands, and 2000
  random layouts never overlapping a signal's guard.

## Not done / not tested

- Never run on the air or against real decodes in sequence.
- No DXCC/prefix knowledge (no "new country" bonus); no "CQ NA/EU"
  matching to our own continent (the caller decides with
  `directed_ok`); compound and non-standard calls are skipped.
- Not wired into the firmware's FT8 screen or auto-sequence.
