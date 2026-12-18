//! MarsChat receive for ShackBox.
//!
//! MarsChat (M0NKA's mcHF) is a slow text chat that goes out as an ordinary
//! WSPR transmission: same tones, timing, convolutional code and sync. Only
//! the 50 message bits mean something else: a marker bit, a frame type, a
//! sequence number, the sequence number last received from the other side,
//! three flags, five 6-bit characters (or a signal report, or a control
//! word) and an 8-bit CRC over the rest. So a WSPR receiver that hands over
//! the raw 50 bits ([`wspr::rx::Receiver::finish_raw`]) is all the radio
//! side needs; this crate reads the bits and puts the text back together.
//!
//! - [`frame`]: the 50 bits to a [`frame::Frame`], the CRC, and telling a
//!   MarsChat frame from a WSPR message ([`frame::classify`]).
//! - [`text`]: the 6-bit characters to text.
//! - [`monitor`]: frames from many slots to messages, per station.
//!
//! Written from "MarsChat On-Air Protocol Specification" v1.0 (30 August
//! 2026, m0nka/mcHF `doc/MarsChat_Protocol_Specification_v1.md`, GPLv3; see
//! docs/PROVENANCE.md and docs/MARSCHAT.md). Only the document was read, no
//! mcHF code. MarsChat frames carry no callsign (the sender keys its call
//! in CW after the data), so a station is known here only by its audio
//! frequency and the slots it sends in.
//!
//! - [`tx`]: beacons (text to anyone) to frames and WSPR symbols, for a
//!   transmitter; it keys nothing itself, and the chat's acknowledged
//!   two-way exchange is not built.
//!
//! Not decoded, on purpose: the punctuation characters (codes 38 to 59),
//! the phrase table and the four extra Cyrillic letters are lists in the
//! document that cannot be worked out from any rule it gives; they are
//! shown as `{nn}` / `{Pn}` placeholders until they are written from a
//! source we may copy (see [`text`]).
//!
//! `no_std`, no allocation, no floats.
#![cfg_attr(not(test), no_std)]

pub mod frame;
pub mod monitor;
pub mod text;
pub mod tx;

pub use frame::{classify, Class, Frame, Kind};
pub use monitor::Monitor;

#[cfg(test)]
mod tests;
