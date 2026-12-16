//! Feld Hell (Hellschreiber).
//!
//! Text is sent as a picture: each character is 7 columns of 7 pixels (5
//! columns of the glyph and 2 blank), sent one column after another, each
//! column from the bottom pixel to the top, as on/off keying of one audio
//! tone at 122.5 pixels a second (2.5 characters a second). There is no
//! text decoding: the receiver gives the columns of pixels as grey levels
//! for a screen to draw, and the operator reads them.
//!
//! The font is our own (`font.rs`), drawn for this project; no existing
//! Hell font was read or copied.
#![cfg_attr(not(test), no_std)]

pub mod decoder;
pub mod fm;
pub mod font;
pub mod modulator;
pub mod picture;
pub mod slicer;
pub mod tall;

/// Pixels a second.
pub const PIXEL_RATE: f32 = 122.5;
/// Pixels in a column (rows in the picture).
pub const ROWS: usize = 7;
/// Columns in a character cell: five of glyph and two blank.
pub const CELL_COLS: usize = 7;
