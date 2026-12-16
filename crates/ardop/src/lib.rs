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
//! among others) is under other licences and was not read; the
//! Reed-Solomon conventions were measured by running ardopcf's encoder as a
//! black box (see [`rs`]).
//!
//! `no_std`, no allocation; tested on a PC with `cargo test`, and against
//! ardopcf 1.0.4.1.3 on a PC (below). Never tried against ARDOP_Win,
//! Winlink or a station on the air.
//!
//! # Status
//!
//! Built: every ARDOP v1 frame type except the 600 baud FM ones; the ARQ
//! session (connect with bandwidth negotiation, data with ACK/NAK and gear
//! shifting, IDLE, BREAK, DISC/END, timeout). Our own modulator,
//! demodulator and ARQ against each other: all frame types round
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
//! # Against ardopcf (2026-12-16, PC only, no radio)
//!
//! ardopcf 1.0.4.1.3 (commit e27af04) built locally and run as a tool:
//!
//! - Encoding: every frame type we build is byte for byte what ardopcf's
//!   own encoders produce (`tests/ardopcf_encode.rs`).
//! - ardopcf to ShackBox: ardopcf's transmit audio (its `--writetxwav`
//!   files) for all 16 data modes, full and part filled, ID and Ping, all
//!   decoded by our demodulator with the same bytes. With white noise our
//!   demodulator needs the same S/N for 90% of ardopcf's frames as for our
//!   own (within 1 dB, all 16 modes).
//! - ShackBox to ardopcf: our audio decoded by ardopcf (`--decodewav`): all
//!   16 data modes even and odd, ConReq at all eight bandwidth settings,
//!   Ping, ID, ConAck, PingAck, DataACK, DataNAK, BREAK, IDLE, DISC, END,
//!   ConRejBusy and ConRejBW, with the right fields. With noise ardopcf
//!   decodes our frames about as often as its own.
//! - ARQ: our [`arq`] station and a live ardopcf (its audio through pipes
//!   in real time) connected, exchanged data both ways and disconnected,
//!   each side calling, at 200, 500, 1000 and 2000 Hz, clean and with
//!   white noise heavy enough for DataNAKs both ways and gear shifts down
//!   and up; ping and PingAck and ConRejBW both ways.
//!
//! Known differences: ardopcf rates clean PSK and QAM frames lower than we
//! do (its own clean 4PSK, 8PSK and 16QAM come out about 85, 70 and 55-70;
//! ours 95 to 99), so the quality we send back in DataACKs is higher than
//! ardopcf's would be and an ardopcf sender shifts up sooner with us.
//!
//! Not checked: ARDOP_Win, Winlink, real radio audio, fading channels,
//! sound card clock differences beyond the simulated ones. Not built: 600
//! baud FM frames, FEC (unconnected) mode, the ten-minute ID frame,
//! sending ConRejBusy, the host command protocol.
#![cfg_attr(not(test), no_std)]

pub mod arq;
pub mod encode;
pub mod frames;
pub mod rs;
pub mod rx;
pub mod station;
pub mod tx;
