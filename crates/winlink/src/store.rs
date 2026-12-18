//! Where the session finds outgoing mail and puts incoming mail: the
//! firmware backs this with files on the SD card (one compressed file per
//! message, as the session sends and receives them compressed), the tests
//! with memory.
//!
//! Messages are handled in their B2 compressed form ([`crate::lzhuf`]):
//! the outbox holds what [`crate::lzhuf::compress`] made from a message
//! written with [`crate::message::Writer`], and the inbox gets the
//! compressed bytes, checked (block checksum, length and CRC) before
//! [`Store::inbox_done`] says they are complete.

use crate::message::MID_LEN;

/// Longest title sent in the data header (the FBB limit).
pub const TITLE_MAX: usize = 80;

/// One outgoing message, as the store describes it.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct OutInfo {
    pub mid: [u8; MID_LEN],
    pub mid_len: u8,
    /// Uncompressed length.
    pub size: u32,
    /// Compressed length (what is sent).
    pub csize: u32,
    /// Usually the subject; sent in the clear with the data.
    pub title: [u8; TITLE_MAX],
    pub title_len: u8,
}

impl OutInfo {
    /// Build from slices (MID cut to 12, title to 80 characters).
    pub fn new(mid: &[u8], size: u32, csize: u32, title: &[u8]) -> OutInfo {
        let mut o = OutInfo {
            mid: [0; MID_LEN],
            mid_len: 0,
            size,
            csize,
            title: [0; TITLE_MAX],
            title_len: 0,
        };
        let m = mid.len().min(MID_LEN);
        o.mid[..m].copy_from_slice(&mid[..m]);
        o.mid_len = m as u8;
        let t = title.len().min(TITLE_MAX);
        o.title[..t].copy_from_slice(&title[..t]);
        o.title_len = t as u8;
        o
    }

    pub fn mid(&self) -> &[u8] {
        self.mid.get(..self.mid_len as usize).unwrap_or(&[])
    }

    pub fn title(&self) -> &[u8] {
        self.title.get(..self.title_len as usize).unwrap_or(&[])
    }
}

/// Our answer to one incoming proposal.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Answer {
    /// Send it (`+`).
    Accept,
    /// Already have it (`-`); the sender drops it.
    Reject,
    /// Not now (`=`); offered again next time.
    Defer,
    /// Send it from this byte of the compressed data (`!n`): the first
    /// `n` bytes are already in the inbox from a session that was cut off.
    Resume(u32),
}

/// What became of an outgoing message.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Delivery {
    /// The other side took it and acknowledged the block: remove it.
    Sent,
    /// The other side already has it: remove it.
    AlreadyHad,
    /// The other side asked for it later: keep it.
    Deferred,
}

/// The mail store. Every method is called from the session's task only.
pub trait Store {
    /// Messages waiting to go.
    fn outbox_len(&mut self) -> usize;
    /// The `index`th waiting message (0-based; the order is the store's).
    fn outbox_info(&mut self, index: usize) -> Option<OutInfo>;
    /// Compressed bytes of an outgoing message from `offset`; returns the
    /// count copied (short only at the end).
    fn outbox_read(&mut self, mid: &[u8], offset: u32, buf: &mut [u8]) -> usize;
    /// The outcome of an outgoing message.
    fn outbox_result(&mut self, mid: &[u8], result: Delivery);

    /// Should we take this message? `size` uncompressed, `csize`
    /// compressed. Answer [`Answer::Resume`] only for bytes kept from an
    /// earlier attempt at the same MID.
    fn inbox_offer(&mut self, mid: &[u8], size: u32, csize: u32) -> Answer;
    /// Store compressed bytes at `offset`; false if the store failed.
    fn inbox_write(&mut self, mid: &[u8], offset: u32, data: &[u8]) -> bool;
    /// Read back compressed bytes kept earlier (to check the CRC of a
    /// resumed message); returns the count copied.
    fn inbox_read(&mut self, mid: &[u8], offset: u32, buf: &mut [u8]) -> usize;
    /// The message is complete and checked (`ok`), or it failed its
    /// checks and its bytes should be thrown away (`!ok`). A message cut
    /// off by a lost link gets no call: keep its bytes for a resume.
    fn inbox_done(&mut self, mid: &[u8], ok: bool);

    /// Lend the account password for `call` (for the secure login): copy
    /// it into `out` and return its length (0: none). The session uses it
    /// at once and clears its copy; it is never stored or logged.
    fn password(&mut self, call: &[u8], out: &mut [u8]) -> usize;
}
