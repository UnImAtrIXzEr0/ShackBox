//! Antenna SWR sweep for Shackbox, using the radio's own reflection bridge.
//!
//! The radio transmits a short, low-power carrier at each step of a sweep
//! and the SWR meter (`radio_tx_swr_x10()` in Open705) is read at each one.
//! That gives SWR against frequency: no R+jX and no phase. Because a sweep
//! puts a carrier on the air, this crate keeps it short and contained:
//!
//! - [`sweep::Plan::new`] only accepts a sweep inside the frequency ranges
//!   the operator allows (their band plan), at most [`sweep::MAX_POINTS`]
//!   points, and at most [`sweep::MAX_ON_AIR_MS`] of carrier in all;
//! - [`sweep::Sweep`] unkeys at the end and, if three readings in a row
//!   are at or above a trip level (an antenna that is missing or shorted),
//!   stops at once;
//! - [`analysis::summarize`] finds the lowest SWR and the 2:1 and 1.5:1
//!   bandwidths from the readings.
//!
//! The crate sets no power and keys nothing itself: it tells the radio code
//! what to do next. Setting the power low and checking into a dummy load
//! first is the caller's job. SWR values are integers, tenths (1.5:1 is
//! 15), as the radio gives them; frequencies are Hz.
//!
//! `no_std`, no allocation, no floats.
#![cfg_attr(not(test), no_std)]

pub mod analysis;
pub mod sweep;
