//! ARDOP (Amateur Radio Digital Open Protocol) for Shackbox.
//!
//! - [`frames`]: frame type codes and parameters, the frame-type header,
//!   CRC-16 and CRC-8, session IDs, bandwidth negotiation.
//! - [`rs`]: Reed-Solomon over GF(256).
//! - [`station`]: call signs and grid squares packed into six bytes.
//! - [`encode`]: frames as bytes (header, count, data, CRC, RS).
//! - [`tx`]: the modulator, frame bytes to 12 kHz audio.
//! - [`rx`]: the demodulator, 12 kHz audio to frames.
//! - [`arq`]: the ARQ session state machine.
//!
//! Sources: the ARDOP specification (rev 2.0, 2017, public domain) and
//! ardopcf (<https://github.com/pflarue/ardop>, MIT, "Copyright (c)
//! 2014-2024 Rick Muething, John Wiseman, Peter LaRue"); see
//! `docs/PROVENANCE.md`. ardopcf's `lib/` directory (its Reed-Solomon code
//! among others) is under other licences and was not read, so the
//! Reed-Solomon conventions here are assumed, not checked (see [`rs`]).
//!
//! `no_std`, no allocation; tested on a PC with `cargo test`. Nothing here
//! has been tried against another ARDOP station or program.
//!
//! # Status
//!
//! Built: every ARDOP v1 frame type except the 600 baud FM ones; the ARQ
//! session (connect with bandwidth negotiation, data with ACK/NAK and gear
//! shifting, IDLE, BREAK, DISC/END, timeout). Tested only with our own
//! modulator, demodulator and ARQ against each other: all frame types round
//! trip with tuning off by up to 200 Hz, any start time and a sample clock
//! 100 ppm off; two stations exchange data both ways over simulated noisy,
//! lossy audio. White noise, S/N in 3 kHz at which 90% of frames decode
//! (20 frames a step, 30 Hz off tune): 4FSK.200.50S -5 dB, 4FSK.500.100
//! -4, 4PSK.200 -4, 8PSK.200 1, 16QAM.200 2, 4PSK.500 -1, 8PSK.500 4,
//! 16QAM.500 5, 4PSK.1000 2, 8PSK.1000 8, 16QAM.1000 9, 4PSK.2000 5,
//! 8PSK.2000 11, 16QAM.2000 12; DataACK half the time at -9 dB.
//! `cargo test -p ardop --release --test modem noise_sweep -- --ignored --nocapture`
//! prints that table; `... timing ...` the CPU time per frame.
//!
//! Not checked: interoperation with ardopcf, ARDOP_Win, Winlink or any real
//! station (the Reed-Solomon conventions are assumed), real radio audio,
//! fading channels. Not built: 600 baud FM frames, FEC (unconnected) mode,
//! the ten-minute ID frame, ConRejBusy, the host command protocol.
#![cfg_attr(not(test), no_std)]

pub mod arq;
pub mod encode;
pub mod frames;
pub mod rs;
pub mod rx;
pub mod station;
pub mod tx;
