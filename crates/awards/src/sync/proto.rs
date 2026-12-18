//! Frames of the PC companion sync protocol (draft 1; the full description
//! is `docs/LOGSYNC.md`).
//!
//! A frame on the byte stream (TCP on the home network):
//!
//! ```text
//! "SBXS" | version 1 | kind | flags | seq (u32 BE) | length (u16 BE) | payload | tag (16)
//! ```
//!
//! `flags` bit 0 set: the tag is HMAC-SHA-256 under the session key of
//! everything before it, first 16 bytes. Clear: the tag is SHA-256 of
//! everything before it (a check, not a proof), used only before a
//! session exists (HELLO, PAIR, PAIRED, AUTH). After AUTH every frame must
//! be authenticated and its `seq` higher than the last one received in
//! that direction ([`Receiver`]).
//!
//! Pairing: the radio shows a one-time code; the operator types it on
//! the PC. PAIR proves the PC knows it ([`pair_proof`]); both then derive
//! the pairing key ([`pair_key`]) that later sessions use ([`auth_proof`],
//! [`session_key`]). The code is short, so someone who records the
//! pairing exchange can find it offline: pair at home, and treat a
//! password-authenticated key exchange as the planned upgrade.

use super::sha256::{hmac, same, sha256};

pub const MAGIC: [u8; 4] = *b"SBXS";
pub const VERSION: u8 = 1;
/// Bytes before the payload.
pub const HEAD: usize = 13;
/// Tag bytes after the payload.
pub const TAG: usize = 16;
/// Largest payload.
pub const MAX_PAYLOAD: usize = 4096;

/// Frame kinds.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
#[repr(u8)]
pub enum Kind {
    /// Radio to PC: radio id (8), nonce (16), paired with this PC before (1).
    Hello = 1,
    /// PC to radio: PC id (8), nonce (16), proof of the code (16).
    Pair = 2,
    /// Radio to PC: proof the radio holds the same key (16).
    Paired = 3,
    /// PC to radio, later sessions: PC id (8), nonce (16), proof (16).
    Auth = 4,
    /// Radio to PC, authenticated: the session is open (no payload).
    AuthOk = 5,
    /// Radio to PC: first and last contact number held, how many above
    /// the PC's marker (3 x u32).
    Offer = 6,
    /// PC to radio: send what is above this number (u32), at most this
    /// many bytes of ADIF a frame (u16).
    Request = 7,
    /// Radio to PC: first and last number in this frame (2 x u32), ADIF.
    Records = 8,
    /// PC to radio: everything up to this number is stored (u32).
    Ack = 9,
    /// PC to radio: confirmations, count (u8) then count x (number u32,
    /// QSL bits u8).
    Confirm = 10,
    /// Either way: nothing more (no payload).
    Done = 11,
    /// Either way: an error code (u8).
    Error = 12,
}

impl Kind {
    pub fn from_u8(b: u8) -> Option<Kind> {
        Some(match b {
            1 => Kind::Hello,
            2 => Kind::Pair,
            3 => Kind::Paired,
            4 => Kind::Auth,
            5 => Kind::AuthOk,
            6 => Kind::Offer,
            7 => Kind::Request,
            8 => Kind::Records,
            9 => Kind::Ack,
            10 => Kind::Confirm,
            11 => Kind::Done,
            12 => Kind::Error,
            _ => return None,
        })
    }

    /// May this kind travel without a session key?
    pub fn before_session(self) -> bool {
        matches!(self, Kind::Hello | Kind::Pair | Kind::Paired | Kind::Auth)
    }
}

/// A decoded frame; the payload borrows the input.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Frame<'a> {
    pub kind: Kind,
    pub seq: u32,
    pub authenticated: bool,
    pub payload: &'a [u8],
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum FrameError {
    /// Not enough bytes yet: read more and try again.
    NeedMore,
    /// Not a frame of this protocol (magic, version, kind, length): drop
    /// the connection.
    Bad,
    /// The tag does not match: drop the connection.
    BadTag,
    /// Authenticated frame but no key, or a kind that needs a session sent
    /// without one.
    NoSession,
    /// `seq` not above the last one received: a replay.
    Replay,
    /// The output buffer is too small, or the payload too long.
    TooBig,
}

/// Encode one frame into `out`. With `key`, the frame is authenticated.
pub fn encode(
    kind: Kind,
    seq: u32,
    payload: &[u8],
    key: Option<&[u8; 32]>,
    out: &mut [u8],
) -> Result<usize, FrameError> {
    if payload.len() > MAX_PAYLOAD {
        return Err(FrameError::TooBig);
    }
    let total = HEAD + payload.len() + TAG;
    let buf = out.get_mut(..total).ok_or(FrameError::TooBig)?;
    let (head, rest) = buf.split_at_mut(HEAD);
    let (body, tag) = rest.split_at_mut(payload.len());
    head[..4].copy_from_slice(&MAGIC);
    head[4] = VERSION;
    head[5] = kind as u8;
    head[6] = key.is_some() as u8;
    head[7..11].copy_from_slice(&seq.to_be_bytes());
    head[11..13].copy_from_slice(&(payload.len() as u16).to_be_bytes());
    body.copy_from_slice(payload);
    let t = tag_of(head, body, key);
    tag.copy_from_slice(&t[..TAG]);
    Ok(total)
}

fn tag_of(head: &[u8], body: &[u8], key: Option<&[u8; 32]>) -> [u8; 32] {
    match key {
        Some(k) => hmac(k, &[head, body]),
        None => {
            let mut s = super::sha256::Sha256::new();
            s.update(head);
            s.update(body);
            s.finish()
        }
    }
}

/// Decode the frame at the start of `buf`; also the bytes it used. `key`
/// is the session key, once there is one.
pub fn decode<'a>(buf: &'a [u8], key: Option<&[u8; 32]>) -> Result<(Frame<'a>, usize), FrameError> {
    let head = buf.get(..HEAD).ok_or(FrameError::NeedMore)?;
    if head.get(..4) != Some(&MAGIC[..]) || head.get(4) != Some(&VERSION) {
        return Err(FrameError::Bad);
    }
    let kind = head
        .get(5)
        .copied()
        .and_then(Kind::from_u8)
        .ok_or(FrameError::Bad)?;
    let flags = head.get(6).copied().unwrap_or(0xff);
    if flags > 1 {
        return Err(FrameError::Bad);
    }
    let seq = u32::from_be_bytes([head[7], head[8], head[9], head[10]]);
    let len = u16::from_be_bytes([head[11], head[12]]) as usize;
    if len > MAX_PAYLOAD {
        return Err(FrameError::Bad);
    }
    let total = HEAD + len + TAG;
    let all = buf.get(..total).ok_or(FrameError::NeedMore)?;
    let body = all.get(HEAD..HEAD + len).unwrap_or(&[]);
    let tag = all.get(HEAD + len..).unwrap_or(&[]);
    let authenticated = flags == 1;
    let want = if authenticated {
        let k = key.ok_or(FrameError::NoSession)?;
        tag_of(head, body, Some(k))
    } else {
        if key.is_some() || !kind.before_session() {
            return Err(FrameError::NoSession);
        }
        tag_of(head, body, None)
    };
    if !same(&want[..TAG], tag) {
        return Err(FrameError::BadTag);
    }
    Ok((
        Frame {
            kind,
            seq,
            authenticated,
            payload: body,
        },
        total,
    ))
}

/// One direction's receive state: the session key and the last `seq`.
#[derive(Clone, Copy, Debug, Default)]
pub struct Receiver {
    key: Option<[u8; 32]>,
    last: Option<u32>,
}

impl Receiver {
    pub fn new() -> Self {
        Receiver::default()
    }

    /// The session is open from here on (key from [`session_key`]).
    pub fn open(&mut self, key: [u8; 32]) {
        self.key = Some(key);
        self.last = None;
    }

    /// Decode and check the next frame, refusing replays.
    pub fn take<'a>(&mut self, buf: &'a [u8]) -> Result<(Frame<'a>, usize), FrameError> {
        let (f, n) = decode(buf, self.key.as_ref())?;
        if f.authenticated {
            if self.last.is_some_and(|l| f.seq <= l) {
                return Err(FrameError::Replay);
            }
            self.last = Some(f.seq);
        }
        Ok((f, n))
    }
}

/// The PC's proof that it knows the code the radio shows.
pub fn pair_proof(code: &[u8], radio_nonce: &[u8; 16], pc_nonce: &[u8; 16]) -> [u8; 16] {
    first16(&hmac(code, &[b"SBX-PAIR", radio_nonce, pc_nonce]))
}

/// The pairing key both sides keep (the radio in its settings, masked
/// like a password; the PC in its own store).
pub fn pair_key(
    code: &[u8],
    radio_id: &[u8; 8],
    pc_id: &[u8; 8],
    radio_nonce: &[u8; 16],
    pc_nonce: &[u8; 16],
) -> [u8; 32] {
    hmac(code, &[b"SBX-KEY", radio_id, pc_id, radio_nonce, pc_nonce])
}

/// The radio's answer to a good PAIR: proves it derived the same key.
pub fn paired_proof(key: &[u8; 32], pc_nonce: &[u8; 16]) -> [u8; 16] {
    first16(&hmac(key, &[b"SBX-PAIRED", pc_nonce]))
}

/// The PC's proof, in a later session, that it holds the pairing key.
pub fn auth_proof(key: &[u8; 32], radio_nonce: &[u8; 16], pc_nonce: &[u8; 16]) -> [u8; 16] {
    first16(&hmac(key, &[b"SBX-AUTH", radio_nonce, pc_nonce]))
}

/// The key of one session, from the pairing key and both nonces.
pub fn session_key(key: &[u8; 32], radio_nonce: &[u8; 16], pc_nonce: &[u8; 16]) -> [u8; 32] {
    hmac(key, &[b"SBX-SESSION", radio_nonce, pc_nonce])
}

/// Check a 16-byte proof.
pub fn check_proof(a: &[u8; 16], b: &[u8]) -> bool {
    same(a, b)
}

fn first16(h: &[u8; 32]) -> [u8; 16] {
    let mut o = [0u8; 16];
    o.copy_from_slice(&h[..16]);
    o
}

/// A short fingerprint of a pairing key, for both screens to show (so the
/// operator can see the same PC is paired).
pub fn fingerprint(key: &[u8; 32]) -> u32 {
    let h = sha256(key);
    u32::from_be_bytes([h[0], h[1], h[2], h[3]])
}

// ------------------------------------------------------------ payloads

fn u32_at(p: &[u8], i: usize) -> Option<u32> {
    let b = p.get(i..i + 4)?;
    Some(u32::from_be_bytes([b[0], b[1], b[2], b[3]]))
}

fn arr<const N: usize>(p: &[u8], i: usize) -> Option<[u8; N]> {
    let mut a = [0u8; N];
    a.copy_from_slice(p.get(i..i + N)?);
    Some(a)
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Hello {
    pub radio_id: [u8; 8],
    pub nonce: [u8; 16],
    pub paired: bool,
}

impl Hello {
    pub fn to_bytes(&self) -> [u8; 25] {
        let mut b = [0u8; 25];
        b[..8].copy_from_slice(&self.radio_id);
        b[8..24].copy_from_slice(&self.nonce);
        b[24] = self.paired as u8;
        b
    }
    pub fn parse(p: &[u8]) -> Option<Hello> {
        (p.len() == 25).then_some(())?;
        Some(Hello {
            radio_id: arr(p, 0)?,
            nonce: arr(p, 8)?,
            paired: *p.get(24)? == 1,
        })
    }
}

/// PAIR and AUTH share a shape: PC id, nonce, proof.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Claim {
    pub pc_id: [u8; 8],
    pub nonce: [u8; 16],
    pub proof: [u8; 16],
}

impl Claim {
    pub fn to_bytes(&self) -> [u8; 40] {
        let mut b = [0u8; 40];
        b[..8].copy_from_slice(&self.pc_id);
        b[8..24].copy_from_slice(&self.nonce);
        b[24..].copy_from_slice(&self.proof);
        b
    }
    pub fn parse(p: &[u8]) -> Option<Claim> {
        (p.len() == 40).then_some(())?;
        Some(Claim {
            pc_id: arr(p, 0)?,
            nonce: arr(p, 8)?,
            proof: arr(p, 24)?,
        })
    }
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Offer {
    pub first: u32,
    pub last: u32,
    pub pending: u32,
}

impl Offer {
    pub fn to_bytes(&self) -> [u8; 12] {
        let mut b = [0u8; 12];
        b[..4].copy_from_slice(&self.first.to_be_bytes());
        b[4..8].copy_from_slice(&self.last.to_be_bytes());
        b[8..].copy_from_slice(&self.pending.to_be_bytes());
        b
    }
    pub fn parse(p: &[u8]) -> Option<Offer> {
        (p.len() == 12).then_some(())?;
        Some(Offer {
            first: u32_at(p, 0)?,
            last: u32_at(p, 4)?,
            pending: u32_at(p, 8)?,
        })
    }
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Request {
    pub after: u32,
    pub max_bytes: u16,
}

impl Request {
    pub fn to_bytes(&self) -> [u8; 6] {
        let mut b = [0u8; 6];
        b[..4].copy_from_slice(&self.after.to_be_bytes());
        b[4..].copy_from_slice(&self.max_bytes.to_be_bytes());
        b
    }
    pub fn parse(p: &[u8]) -> Option<Request> {
        (p.len() == 6).then_some(())?;
        let m = p.get(4..6)?;
        Some(Request {
            after: u32_at(p, 0)?,
            max_bytes: u16::from_be_bytes([m[0], m[1]]),
        })
    }
}

/// RECORDS: write the header into `out`, then the ADIF after it. Bytes of
/// the whole payload, or `None`.
pub fn records_payload(first: u32, last: u32, adif: &[u8], out: &mut [u8]) -> Option<usize> {
    let n = 8 + adif.len();
    if n > MAX_PAYLOAD {
        return None;
    }
    let b = out.get_mut(..n)?;
    b[..4].copy_from_slice(&first.to_be_bytes());
    b[4..8].copy_from_slice(&last.to_be_bytes());
    b[8..].copy_from_slice(adif);
    Some(n)
}

/// RECORDS: first and last numbers and the ADIF.
pub fn parse_records(p: &[u8]) -> Option<(u32, u32, &[u8])> {
    let first = u32_at(p, 0)?;
    let last = u32_at(p, 4)?;
    (first <= last).then_some((first, last, p.get(8..)?))
}

pub fn ack_payload(through: u32) -> [u8; 4] {
    through.to_be_bytes()
}

pub fn parse_ack(p: &[u8]) -> Option<u32> {
    (p.len() == 4).then_some(())?;
    u32_at(p, 0)
}

/// CONFIRM: up to 255 (number, QSL bits) pairs. Bytes, or `None`.
pub fn confirm_payload(items: &[(u32, u8)], out: &mut [u8]) -> Option<usize> {
    let n = u8::try_from(items.len()).ok()?;
    let total = 1 + items.len() * 5;
    let b = out.get_mut(..total)?;
    b[0] = n;
    for (c, (id, q)) in b[1..].chunks_exact_mut(5).zip(items) {
        c[..4].copy_from_slice(&id.to_be_bytes());
        c[4] = *q;
    }
    Some(total)
}

/// CONFIRM: the pairs, or `None` if the length does not match the count.
pub fn parse_confirm(p: &[u8]) -> Option<impl Iterator<Item = (u32, u8)> + '_> {
    let n = *p.first()? as usize;
    let rest = p.get(1..)?;
    (rest.len() == n * 5).then_some(())?;
    Some(
        rest.chunks_exact(5)
            .map(|c| (u32::from_be_bytes([c[0], c[1], c[2], c[3]]), c[4])),
    )
}
