# cloud/winlink-gw: gateway list and the CMS telnet route

Branch `cloud/winlink-gw` (cloud session, 2026-12-18). Library only: no
firmware, site or CLAUDE.md changes. Not merged into master. Research and
formats: docs/WINLINK_GATEWAYS.md.

## What was built

- **`crates/wlgw`** (new, `no_std`, no allocation):
  - `json`: a streaming JSON reader (any piece size, about 600 bytes of
    state, depth 8, values cut at 64 bytes and flagged).
  - `status`: Winlink's GatewayStatus answer (the web API call Pat uses)
    read as a stream into one `Channel` per gateway channel: call,
    position (or the grid square's centre, flagged), frequency, numeric
    mode, family and parameter from the `SupportedModes` text (packet,
    Pactor, ARDOP, VARA HF, VARA FM, Robust Packet, WINMOR), operating
    hours, service code, last report time. Keys in any order; a gateway's
    channels held (48 at most) until its object closes. The API's own
    error (`ResponseStatus`) is reported.
  - `file`: the card file (32-byte header with the fetch time and two
    CRC-32s, 44-byte records), written and read as streams.
  - `query`: the N nearest that pass the filters (bands 160 m to 70 cm,
    families, distance, age, PUBLIC only), with distance, bearing and the
    dial frequency (1500 Hz below the listed centre for HF sound-card
    modes and Pactor, as Pat does).
  - `grid`: Maidenhead locator to the square's centre (2 to 8 characters).
  - `catalog`: the over-the-air catalog request body (To `INQUIRY`,
    Subject `REQUEST`, `PUB_PACTOR`).
- **`crates/winlink/src/telnet.rs`**: the CMS telnet login (cms.winlink.org
  port 8772): answers the `Callsign` and `Password` prompts with the call
  and the public access code `CMSTelnet`, then starts the existing B2F
  client session on the same connection (bytes that came with the prompt
  go to it). Byte-in, byte-out; the account password is still only lent
  by the store when the CMS's `;PQ:` challenge asks, never stored, logged
  or sent. A `***` line refuses the login (text kept); 30 s login timeout.
- **C interface**: `sbx_wlcms_*` in `shackbox_winlink.h` (same session
  and store as `sbx_wl_*`; host, port and target as defines);
  `shackbox_wlgw.h` / `src/wlgw_if.rs`: `sbx_wlgw_import_*` (download in
  pieces, records out through a callback, header last),
  `sbx_wlgw_query_*` and `sbx_wlgw_get` (16 nearest), `sbx_wlgw_api_error`,
  `sbx_wlgw_catalog_body`. Both in the `abi_guard` list (no floats).

## Tests that ran

All run 2026-12-18 on the laptop in WSL Ubuntu, Rust 1.97.0, `-j 2`:

- `cargo test --workspace --release`: 1231 passed, 0 failed, 26 ignored
  (the ignored ones are the existing real-recording tests). Includes
  `wlgw` (json, status, grid, file, query, catalog, tests/list.rs) and
  `winlink` tests/telnet.rs (12 tests against a scripted fake CMS).
- `cargo clippy --workspace --release --all-targets`: no warnings or
  errors (after marking `sbx_wlgw_import_feed` and
  `sbx_wlgw_catalog_body` unsafe).
- `cargo build --release -p shackbox-ffi --target armv7a-none-eabihf`:
  builds.
- The C tests (`make -C crates/shackbox-ffi/c test`, gcc, against
  Open705's real headers): every test passed, including the new
  `test_wlcms` and `test_wlgw`, and `test_winlink`. The abi_guard test
  (in the workspace run) covers wlgw_if.rs, shackbox_wlgw.h and the CMS
  part of shackbox_winlink.h.

Not run: anything against the real Winlink API or CMS (no key, and no
network use from tests by design); anything on the radio.

## Not done, not tested

- **Nothing was connected to Winlink**: no API call, no telnet session
  with the real CMS. The login follows wl2k-go and Winlink's FAQ; the
  JSON follows Pat's client and its 2026 snapshot's field names. First
  real test: Bruce's own account over telnet from the PC (a small harness
  around the library), then the radio.
- **No reply parser for the catalog route**: the reply's format and the
  item codes for packet, ARDOP and VARA lists are not published. Needs a
  real `LIST` and `PUB_PACTOR` reply from Bruce's account.
- The API's other gateway calls (GatewayListing, GatewayProximity,
  ChannelList) were not read (their metadata pages refused automated
  reading); GatewayProximity might give a smaller nearby list.
- No TLS (port 8772 is plain TCP); no telnet IAC handling (wl2k-go has
  none either).
- Firmware: no TCP/HTTPS client, no card files, no page, no TUNE. The C
  interface is ready for them. RAM not measured on the ARM (the import
  holds 48 channels, about 2.1 KB, plus the JSON state; the query 16
  results; both in `.bss`).

## Open questions for Bruce

1. **API key**: ask a Winlink administrator for an access key for
   ShackBox (free, per application and author). Pat's key must not be
   used. Ask also whether a key built into public firmware is acceptable,
   or whether each operator should request one (then it lives in
   `\SHACKBOX\CONFIG`, masked, never logged), and what request rate they
   expect (the page says only "limit requests to actual need").
2. **Redistribution**: may a gateway list fetched once be shared (for
   example on the site, for operators with no internet)? Until Winlink
   says yes, each radio fetches its own.
3. **Catalog route**: send a catalog `LIST` request and a `PUB_PACTOR`
   request from your account (Winlink Express or Pat) and keep the
   replies, so the reply format can be learned and parsed.
4. **Telnet**: is it acceptable that message contents cross the internet
   unencrypted (the password does not)? Winlink offers no TLS on 8772.
5. **Automatic refresh**: only when the operator asks (proposed), or
   also when the list is older than N days and Wi-Fi is up?
