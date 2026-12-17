//! ACARS receive for ShackBox: the plain-old VHF ACARS sent on the airband
//! (131.550 MHz worldwide, 131.725 Europe, 130.025 / 129.125 / 130.450 /
//! 131.125 US and others), 2400 bit/s MSK on an AM carrier. The radio's AM
//! receive audio is the input.
//!
//! Written from public descriptions of the format (ARINC 618 itself is a
//! paid document and was not read; no other decoder's code was read):
//! - Wavecom's decoder help page for ACARS: 2400 bit/s MSK, 1200 and
//!   2400 Hz, pre-key, bit sync `+` `*`, SYN SYN, SOH, the block layout,
//!   7-bit characters with odd parity, the BCS and its DEL suffix.
//! - Stanford EE179 lab 8: one bit is half a cycle of 1200 Hz or one cycle
//!   of 2400 Hz; NRZI (2400 Hz: the same bit as before, 1200 Hz: the other
//!   one); odd parity.
//! - The BCS as CRC-16 with the reflected polynomial 0x8408, start 0, over
//!   Mode..ETX/ETB with the parity bits, low byte first (the CRC-16/KERMIT
//!   parameters), from a third-party project's pull-request text. **Checked
//!   here on a real recording** (Wikimedia Commons `Acars_sample.ogg`): the
//!   frame leaves a zero remainder with this CRC, and not with the CRC over
//!   the 7-bit characters.
//! - airframes.io's acars-message-documentation: labels H1 and 20 carry a
//!   position after `POS`.
//!
//! Layers:
//! - [`demod`]: audio to tone decisions (mix to 1800 Hz, low-pass, one-bit
//!   differential detector, clock loop).
//! - [`block`]: tone decisions to blocks (NRZI, sync search either way up,
//!   characters, the block fields, the BCS check).
//! - [`crc`]: the BCS.
//! - [`message`]: blocks to messages (ETB reassembly, repeats), flight and
//!   message number, position text.
//! - [`rx`]: all of it together.
//!
//! Receive only: nothing here transmits (airband transmit is not for
//! amateurs). `no_std`, no allocation; tested on a PC with `cargo test`.
#![cfg_attr(not(test), no_std)]

pub mod block;
pub mod crc;
pub mod demod;
pub mod message;
pub mod rx;
