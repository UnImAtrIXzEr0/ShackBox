//! XARA's link layer, ported to `no_std` for ShackBox: sans-IO ARQ
//! session state machines (HF and FM), compression and broadcast codecs of
//! a VARA-compatible modem.
//!
//! Ported from XARA's `xara-arq` crate, <https://github.com/VA7DBI/fork-xara>
//! at commit 09a9201381b00499ada9d9c816bd05bb8f175705 (v0.1.3), MIT,
//! "Copyright (c) 2026 x0rro"; the notice is in this crate's `LICENSE`.
//! See `docs/PROVENANCE.md` and `docs/XARA_PORT.md`. Changes: `std`
//! became `core` + `alloc`; `HashMap` became `BTreeMap`; `miniz_oxide`
//! runs without `std`; float functions go through `xara_phy::fx`.
//!
//! **Paid speeds are not ported.** XARA's `registered` setting (its
//! `registered` cargo feature unlocked VARA's paid speed levels and
//! compression) is gone: a session never claims to be registered, never
//! climbs above the unregistered top level and ignores the other
//! station's registered flag when choosing levels. See [`host`].
//!
//! Nothing here keys a transmitter: sessions hand out frames to send and
//! the caller decides.
#![no_std]

extern crate alloc;
#[cfg(test)]
extern crate std;

pub(crate) mod prelude;

pub mod ax25;
pub mod b2f;
pub mod bits;
pub mod compression;
pub mod cq;
pub mod fm;
pub mod hf;
pub mod host;
pub mod kiss;
mod link;
mod num;
pub mod rng;
pub mod session;
pub mod station;
pub mod textcomp;
pub mod time;
