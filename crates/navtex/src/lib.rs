//! NAVTEX receive for ShackBox: SITOR-B (CCIR 476 Mode B, FEC) at 100 baud,
//! 170 Hz FSK, as sent on 518 kHz (international), 490 kHz (national) and
//! 4209.5 kHz (HF NAVTEX).
//!
//! Written from the standards, no other decoder's code read:
//! - ITU-R M.476-5 (1995), "Direct-printing telegraph equipment in the
//!   maritime mobile service", Annex 1: the 7-unit code (Tables 1 and 2),
//!   100 Bd FSK with a 170 Hz shift, B the higher frequency (§§ 1.2, 1.4),
//!   Mode B time diversity, phasing and end of emission (§ 3.2).
//! - ITU-R M.540-2 (1990), "Operational and technical characteristics for
//!   an automated direct-printing telegraph system for promulgation of
//!   navigational and meteorological warnings and urgent information to
//!   ships": the ZCZC B1B2B3B4 ... NNNN format, serial 00, which kinds
//!   cannot be refused, no repeats of messages received well.
//! - The IMO NAVTEX Manual: the subject indicator (B2) letters and that L
//!   cannot be refused either.
//!
//! Layers:
//! - [`ccir476`]: the code table.
//! - [`demod`]: audio to bits (two matched filters, clock loop, AFC).
//! - [`fec`]: bits to characters (phasing, DX/RX repair, end of emission).
//! - [`message`]: ZCZC/NNNN framing, the station/kind filter, repeats.
//! - [`rx`]: all of it together.
//!
//! Receive only. `no_std`, no allocation; tested on a PC with `cargo test`
//! on synthetic audio made by a test-only encoder from the same standards.
#![cfg_attr(not(test), no_std)]

pub mod ccir476;
pub mod demod;
pub mod fec;
pub mod message;
pub mod rx;
