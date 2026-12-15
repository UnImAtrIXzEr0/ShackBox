//! AX.25 connected mode (version 2.0, modulo 8) for one link at a time:
//! the layer under a packet terminal or a BBS.
//!
//! Written from the AX.25 link access protocol description, not from any
//! existing implementation. The caller owns the radio and the clock:
//!
//! - [`Link::rx_frame`]: a received frame (FCS removed);
//! - [`Link::tick`]: time passing, for the T1 (retry) and T3 (keep-alive)
//!   timers;
//! - [`Link::poll_tx`]: the next frame to send, when the channel is free;
//! - [`Link::connect`], [`Link::disconnect`], [`Link::send`],
//!   [`Link::read`], [`Link::poll_event`]: the user side.
//!
//! What is done: SABM/UA/DISC/DM, I frames with a window of up to 7, RR, RNR
//! and REJ, flow control both ways (RNR when the receive buffer is full),
//! go-back-N retransmission, T1 retries up to N2, T3 keep-alive, digipeater
//! paths (reversed on an incoming connect), and FRMR. A frame the link
//! cannot accept (N(R) outside the window, an undefined control field, an
//! information field that is too long or not allowed) is answered with FRMR
//! and the link is held in the frame-reject condition: further I and S
//! frames are answered with FRMR again and not taken in, until the other
//! side resets the link with SABM or disconnects. A received FRMR resets the
//! link from our side (SABM), which loses any data not yet acknowledged.
//! Modulo 128 (SABME, falling back to SABM) is done when `Config::extended`
//! is on. What is not done: the rest of version 2.2 (XID parameter
//! negotiation, SREJ); the modulo-128 FRMR layout is from memory of the
//! standard and has not been checked against it or another station. One [`Link`] is
//! one connection; [`switch::Switch`] runs several at once (a second caller
//! gets a free link, and DM only when all are busy).
//!
//! `no_std`, no allocation: about 4.5 kB of buffers in each [`Link`].
#![cfg_attr(not(test), no_std)]

pub mod switch;

use aprs::ax25::{encode_frame, Addr, CmdResp, Fields, Frame, MAX_DIGIS};

/// Largest information field in one I frame.
pub const MAX_PACLEN: usize = 256;
const TXQ: usize = 1024;
const RXQ: usize = 1024;
const CTLQ: usize = 8;
const EVQ: usize = 4;
const PID_NONE: u8 = 0xF0;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Config {
    /// Window: I frames sent before an acknowledgement is needed (1..=7).
    pub window: u8,
    /// Bytes in each I frame (1..=[`MAX_PACLEN`]).
    pub paclen: u16,
    /// Retries before giving up.
    pub n2: u8,
    /// Wait for an answer before retrying, ms (1200 baud: 4000 or more).
    pub t1_ms: u32,
    /// Idle time before a keep-alive poll, ms.
    pub t3_ms: u32,
    /// Modulo-128 sequence numbers (version 2.2): ask for them when calling
    /// (SABME, falling back to SABM if the peer will not) and accept them
    /// when called. Off, the link is version 2.0 and refuses SABME.
    pub extended: bool,
}

impl Config {
    pub const DEFAULT: Config = Config {
        window: 4,
        paclen: 128,
        n2: 10,
        t1_ms: 4000,
        t3_ms: 180_000,
        extended: false,
    };
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum State {
    Disconnected,
    /// SABM sent, waiting for UA.
    Connecting,
    Connected,
    /// DISC sent, waiting for UA.
    Disconnecting,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Reason {
    /// We asked for it.
    Local,
    /// The other side disconnected.
    Remote,
    /// The other side answered DM to our connect.
    Refused,
    /// No answer after N2 tries.
    Timeout,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Event {
    Connected { incoming: bool },
    Disconnected(Reason),
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum Kind {
    Rr,
    Rnr,
    Rej,
    Sabm,
    Sabme,
    Disc,
    Ua,
    Frmr,
}

#[derive(Clone, Copy)]
struct Ctl {
    kind: Kind,
    cmd: bool,
    pf: bool,
}

/// FRMR flag bits (third information byte).
const REJ_W: u8 = 1; // control field undefined or not implemented
const REJ_X: u8 = 2; // information field not permitted
const REJ_Y: u8 = 4; // information field too long
const REJ_Z: u8 = 8; // N(R) invalid

/// An empty address, for const initialisation.
pub const BLANK: Addr = Addr {
    call: [b' '; 6],
    ssid: 0,
    flag: false,
};

const NO_CTL: Ctl = Ctl {
    kind: Kind::Rr,
    cmd: false,
    pf: false,
};

fn sub(a: u8, b: u8, mask: u8) -> u8 {
    a.wrapping_sub(b) & mask
}

pub struct Link {
    cfg: Config,
    local: Addr,
    listening: bool,
    state: State,
    peer: Addr,
    digis: [Addr; MAX_DIGIS],
    n_digis: usize,
    // Sequence variables.
    vs: u8,
    va: u8,
    vr: u8,
    nxt: u8,
    rc: u8,
    recovery: bool,
    peer_busy: bool,
    own_busy: bool,
    reject_sent: bool,
    ack_pending: bool,
    /// In the frame-reject condition; `frmr` is what we told the peer.
    in_reject: bool,
    frmr: [u8; 5],
    frmr_len: usize,
    /// Modulo 128 in force on this link (else 8).
    ext: bool,
    /// We sent SABME and have not been answered yet.
    trying_ext: bool,
    t1: Option<u32>,
    t3: Option<u32>,
    // Buffers.
    win: [[u8; MAX_PACLEN]; 8],
    win_len: [u16; 8],
    txq: [u8; TXQ],
    tx_head: usize,
    tx_len: usize,
    rxq: [u8; RXQ],
    rx_head: usize,
    rx_len: usize,
    ctl: [Ctl; CTLQ],
    ctl_n: usize,
    /// A DM for a station that is not our peer, kept apart from the link.
    refusal: [u8; 96],
    refusal_len: usize,
    ev: [Option<Event>; EVQ],
}

impl Link {
    /// A link for station `local`, not listening.
    pub const fn new(local: Addr, cfg: Config) -> Link {
        Link {
            cfg,
            local,
            listening: false,
            state: State::Disconnected,
            peer: BLANK,
            digis: [BLANK; MAX_DIGIS],
            n_digis: 0,
            vs: 0,
            va: 0,
            vr: 0,
            nxt: 0,
            rc: 0,
            recovery: false,
            peer_busy: false,
            own_busy: false,
            reject_sent: false,
            ack_pending: false,
            in_reject: false,
            frmr: [0; 5],
            frmr_len: 3,
            ext: false,
            trying_ext: false,
            t1: None,
            t3: None,
            win: [[0; MAX_PACLEN]; 8],
            win_len: [0; 8],
            txq: [0; TXQ],
            tx_head: 0,
            tx_len: 0,
            rxq: [0; RXQ],
            rx_head: 0,
            rx_len: 0,
            ctl: [NO_CTL; CTLQ],
            ctl_n: 0,
            refusal: [0; 96],
            refusal_len: 0,
            ev: [None; EVQ],
        }
    }

    /// Change our callsign (only while disconnected). False otherwise.
    pub fn set_call(&mut self, local: Addr) -> bool {
        if self.state != State::Disconnected {
            return false;
        }
        self.local = local;
        true
    }

    /// Change the parameters (only while disconnected). False otherwise.
    pub fn set_config(&mut self, cfg: Config) -> bool {
        if self.state != State::Disconnected {
            return false;
        }
        self.cfg = cfg;
        true
    }

    /// Accept incoming connections to our call (a BBS does).
    pub fn listen(&mut self, on: bool) {
        self.listening = on;
    }

    pub fn state(&self) -> State {
        self.state
    }

    /// Our own address.
    pub fn local(&self) -> &Addr {
        &self.local
    }

    /// The station on the other end (meaningful unless disconnected).
    pub fn peer(&self) -> &Addr {
        &self.peer
    }

    // ---- user side -------------------------------------------------------

    /// Start a connection to `peer` through `digis` (none for direct).
    /// False if a link exists or the path is too long.
    pub fn connect(&mut self, peer: Addr, digis: &[Addr]) -> bool {
        if self.state != State::Disconnected || digis.len() > MAX_DIGIS {
            return false;
        }
        self.reset();
        self.peer = peer;
        self.n_digis = digis.len();
        for (d, s) in self.digis.iter_mut().zip(digis) {
            *d = *s;
            d.flag = false; // not yet repeated
        }
        self.state = State::Connecting;
        self.rc = 0;
        self.trying_ext = self.cfg.extended;
        self.ext = false;
        self.queue(if self.trying_ext { Kind::Sabme } else { Kind::Sabm }, true, true);
        self.t1 = Some(self.cfg.t1_ms);
        true
    }

    /// True while the link runs with modulo-128 sequence numbers.
    pub fn is_extended(&self) -> bool {
        self.ext
    }

    /// End the link. A connected link says DISC and waits for the answer.
    pub fn disconnect(&mut self) {
        match self.state {
            State::Connected => {
                self.state = State::Disconnecting;
                self.rc = 0;
                self.t3 = None;
                self.queue(Kind::Disc, true, true);
                self.t1 = Some(self.cfg.t1_ms);
            }
            State::Connecting => {
                self.finish(Reason::Local);
            }
            _ => {}
        }
    }

    /// Queue bytes to send. Returns how many were accepted (room is
    /// limited); 0 if not connected.
    pub fn send(&mut self, data: &[u8]) -> usize {
        if self.state != State::Connected {
            return 0;
        }
        let n = data.len().min(TXQ - self.tx_len);
        for &b in &data[..n] {
            self.txq[(self.tx_head + self.tx_len) % TXQ] = b;
            self.tx_len += 1;
        }
        n
    }

    /// Room for more bytes in [`send`](Self::send).
    pub fn send_room(&self) -> usize {
        TXQ - self.tx_len
    }

    /// Bytes received, in order. Reading frees room and ends our "busy".
    pub fn read(&mut self, out: &mut [u8]) -> usize {
        let n = out.len().min(self.rx_len);
        for o in out[..n].iter_mut() {
            *o = self.rxq[self.rx_head];
            self.rx_head = (self.rx_head + 1) % RXQ;
        }
        self.rx_len -= n;
        if self.own_busy && RXQ - self.rx_len >= MAX_PACLEN {
            self.own_busy = false;
            if self.state == State::Connected {
                self.queue(Kind::Rr, false, false); // tell the sender to go on
            }
        }
        n
    }

    /// Bytes waiting to be read.
    pub fn available(&self) -> usize {
        self.rx_len
    }

    /// Everything sent has been acknowledged.
    pub fn idle(&self) -> bool {
        self.tx_len == 0 && self.va == self.vs
    }

    pub fn poll_event(&mut self) -> Option<Event> {
        let e = self.ev[0]?;
        self.ev.copy_within(1.., 0);
        self.ev[EVQ - 1] = None;
        Some(e)
    }

    // ---- internals -------------------------------------------------------

    fn event(&mut self, e: Event) {
        if let Some(slot) = self.ev.iter_mut().find(|s| s.is_none()) {
            *slot = Some(e);
        }
    }

    fn reset(&mut self) {
        self.vs = 0;
        self.va = 0;
        self.vr = 0;
        self.nxt = 0;
        self.rc = 0;
        self.recovery = false;
        self.peer_busy = false;
        self.own_busy = false;
        self.reject_sent = false;
        self.ack_pending = false;
        self.in_reject = false;
        self.t1 = None;
        self.t3 = None;
        self.tx_head = 0;
        self.tx_len = 0;
        self.ctl_n = 0;
    }

    fn finish(&mut self, why: Reason) {
        self.state = State::Disconnected;
        self.reset();
        self.event(Event::Disconnected(why));
    }

    fn queue(&mut self, kind: Kind, cmd: bool, pf: bool) {
        if self.ctl_n < CTLQ {
            self.ctl[self.ctl_n] = Ctl { kind, cmd, pf };
            self.ctl_n += 1;
        }
    }

    fn outstanding(&self) -> u8 {
        sub(self.vs, self.va, self.mask())
    }

    /// Sequence number mask: 7 or 127.
    fn mask(&self) -> u8 {
        if self.ext {
            127
        } else {
            7
        }
    }

    /// Acknowledge up to `nr`. False if it is outside the window.
    fn ack(&mut self, nr: u8) -> bool {
        let acked = sub(nr, self.va, self.mask());
        if acked > self.outstanding() {
            return false;
        }
        let sent = sub(self.nxt, self.va, self.mask());
        self.va = nr;
        if sent < acked {
            self.nxt = nr;
        }
        if acked > 0 {
            self.rc = 0;
        }
        if self.va == self.vs {
            if !self.recovery {
                self.t1 = None;
                if !self.peer_busy {
                    self.t3 = Some(self.cfg.t3_ms);
                }
            }
        } else if acked > 0 {
            self.t1 = Some(self.cfg.t1_ms);
        }
        true
    }

    fn matches_us(&self, f: &Frame) -> bool {
        f.dst.call == self.local.call
            && f.dst.ssid == self.local.ssid
            // Every digipeater in the path has repeated it.
            && f.digis[..f.n_digis].iter().all(|d| d.flag)
    }

    // ---- frames in -------------------------------------------------------

    /// A received frame (FCS removed). Frames not for us are ignored.
    pub fn rx_frame(&mut self, bytes: &[u8]) {
        let Some(f) = Frame::decode(bytes) else { return };
        if !self.matches_us(&f) {
            return;
        }
        let is_cmd = f.cmd_resp() != Some(CmdResp::Response);
        let u_pf = f.control & 0x10 != 0;
        let from_peer = f.src.call == self.peer.call && f.src.ssid == self.peer.ssid;

        // Connection management (U frames) first.
        match f.control & !0x10 {
            0x2F => return self.on_sabm(&f, u_pf, false), // SABM
            0x6F => return self.on_sabm(&f, u_pf, true),  // SABME
            0x43 => return self.on_disc(&f, u_pf, from_peer), // DISC
            0x63 | 0x0F => return self.on_ua_dm(f.control & !0x10 == 0x63, u_pf, from_peer), // UA, DM
            0x87 => return self.on_frmr(from_peer), // FRMR
            _ => {}
        }
        if !from_peer || self.state == State::Disconnected {
            // A poll from a station we are not linked to: say DM.
            if is_cmd && u_pf && f.control & 0xEF != 0x03 {
                self.refuse(&f, true);
            }
            return;
        }
        if self.state != State::Connected {
            return;
        }
        // I and S frames: with modulo 128 the control field is two bytes, of
        // which the decoder gave us the second as the PID (I frames) or as
        // the first information byte (S frames).
        let u_frame = f.control & 3 == 3;
        let (pf, nr, info): (bool, u8, &[u8]) = if u_frame {
            (u_pf, 0, f.info)
        } else if self.ext {
            if f.control & 1 == 0 {
                // I: control, control 2 (in `pid`), PID (first info byte).
                let (Some(c2), Some((_, data))) = (f.pid, f.info.split_first()) else { return };
                (c2 & 1 != 0, c2 >> 1, data)
            } else {
                let Some((&c2, rest)) = f.info.split_first() else { return };
                (c2 & 1 != 0, c2 >> 1, rest)
            }
        } else {
            (u_pf, (f.control >> 5) & 7, f.info)
        };
        if self.in_reject {
            // Frame-reject condition: say so again, take nothing in.
            if !u_frame {
                self.queue(Kind::Frmr, false, pf);
            }
            return;
        }
        if f.control & 1 == 0 {
            if info.len() > MAX_PACLEN {
                self.reject(&f, pf, REJ_Y);
            } else {
                let ns = if self.ext { (f.control >> 1) & 0x7F } else { (f.control >> 1) & 7 };
                self.on_i(&f, ns, nr, pf, info);
            }
        } else if f.control & 3 == 1 {
            if !info.is_empty() {
                self.reject(&f, pf, REJ_X);
            } else if (f.control >> 2) & 3 == 3 {
                self.reject(&f, pf, REJ_W); // SREJ: not supported
            } else {
                self.on_s(&f, is_cmd, pf, nr);
            }
        } else {
            // U frames. UI, XID and TEST are not for this layer; the
            // connection ones were handled above; anything else is undefined.
            match f.control & !0x10 {
                0x03 | 0xAF | 0xE3 => {}
                _ => self.reject(&f, pf, REJ_W),
            }
        }
    }

    /// Answer a frame we cannot accept with FRMR and enter the frame-reject
    /// condition. `why` is the W, X, Y, Z flag bits.
    fn reject(&mut self, f: &Frame, pf: bool, why: u8) {
        let cmd = f.cmd_resp() != Some(CmdResp::Response);
        if self.ext {
            // Modulo 128: the rejected control field is two bytes (the second
            // as the decoder gave it: the PID of an I frame, the first
            // information byte of an S frame), then V(S) and C/R, V(R), flags.
            let c2 = if f.control & 1 == 0 { f.pid.unwrap_or(0) } else if f.control & 3 == 1 { f.info.first().copied().unwrap_or(0) } else { 0 };
            self.frmr = [f.control, c2, (self.vs << 1) | cmd as u8, self.vr << 1, why];
            self.frmr_len = 5;
        } else {
            self.frmr = [f.control, (self.vr << 5) | if cmd { 0x10 } else { 0 } | (self.vs << 1), why, 0, 0];
            self.frmr_len = 3;
        }
        self.in_reject = true;
        self.queue(Kind::Frmr, false, pf);
    }

    /// The peer rejected a frame of ours: reset the link by connecting again.
    fn on_frmr(&mut self, from_peer: bool) {
        if !from_peer {
            return;
        }
        if self.state == State::Connecting && self.trying_ext {
            // A version 2.0 station does not know SABME: ask the old way.
            self.fall_back();
            return;
        }
        if self.state != State::Connected {
            return;
        }
        self.reset();
        self.state = State::Connecting;
        self.rc = 0;
        self.trying_ext = self.ext; // a reset keeps what was agreed
        let kind = if self.trying_ext { Kind::Sabme } else { Kind::Sabm };
        self.queue(kind, true, true);
        self.t1 = Some(self.cfg.t1_ms);
    }

    /// SABME was not understood: call again with SABM.
    fn fall_back(&mut self) {
        self.trying_ext = false;
        self.ext = false;
        self.ctl_n = 0;
        self.rc = 0;
        self.queue(Kind::Sabm, true, true);
        self.t1 = Some(self.cfg.t1_ms);
    }

    /// Point replies at the sender of `f` (before it is our peer).
    fn reply_to(&mut self, f: &Frame) {
        self.peer = f.src;
        self.peer.flag = false;
        self.n_digis = f.n_digis;
        for i in 0..f.n_digis {
            // Reverse the path; the replies have not yet been repeated.
            self.digis[i] = f.digis[f.n_digis - 1 - i];
            self.digis[i].flag = false;
        }
    }

    fn on_sabm(&mut self, f: &Frame, pf: bool, ext: bool) {
        // SABME is only for a link that has modulo 128 switched on.
        if ext && !self.cfg.extended {
            self.refuse(f, pf);
            return;
        }
        match self.state {
            State::Disconnected if self.listening => {
                self.reset();
                self.reply_to(f);
                self.ext = ext;
                self.trying_ext = false;
                self.state = State::Connected;
                self.t3 = Some(self.cfg.t3_ms);
                self.queue(Kind::Ua, false, pf);
                self.event(Event::Connected { incoming: true });
            }
            State::Connected if f.src.call == self.peer.call && f.src.ssid == self.peer.ssid => {
                // The other side restarts the link: begin again.
                self.reset();
                self.ext = ext;
                self.state = State::Connected;
                self.t3 = Some(self.cfg.t3_ms);
                self.queue(Kind::Ua, false, pf);
                self.event(Event::Connected { incoming: true });
            }
            _ => {
                // Not listening, or busy with someone else: refuse. The
                // reply goes straight back, so build it without touching
                // the current link.
                self.refuse(f, pf);
            }
        }
    }

    /// Answer `f`'s sender with DM, leaving the current link alone.
    fn refuse(&mut self, f: &Frame, pf: bool) {
        let mut buf = [0u8; 96];
        let mut path = [Addr::default(); MAX_DIGIS];
        for (i, p) in path.iter_mut().take(f.n_digis).enumerate() {
            *p = f.digis[f.n_digis - 1 - i];
            p.flag = false;
        }
        let mut src = self.local;
        src.flag = false;
        let mut dst = f.src;
        dst.flag = false;
        let fields = Fields {
            dst: &dst,
            src: &src,
            digis: &path[..f.n_digis],
            cr: CmdResp::Response,
            control: 0x0F | if pf { 0x10 } else { 0 },
            pid: None,
            info: &[],
        };
        if let Some(n) = encode_frame(&fields, &mut buf) {
            self.stash_refusal(&buf[..n]);
        }
    }

    fn on_disc(&mut self, f: &Frame, pf: bool, from_peer: bool) {
        if self.state != State::Disconnected && from_peer {
            let reason = if self.state == State::Disconnecting {
                Reason::Local
            } else {
                Reason::Remote
            };
            self.finish(reason); // clears the queue, keeps the peer
            self.queue(Kind::Ua, false, pf);
        } else {
            self.refuse(f, pf);
        }
    }

    fn on_ua_dm(&mut self, is_ua: bool, pf: bool, from_peer: bool) {
        if !from_peer {
            return;
        }
        match (self.state, is_ua) {
            (State::Connecting, true) if pf => {
                self.ext = self.trying_ext;
                self.trying_ext = false;
                self.state = State::Connected;
                self.rc = 0;
                self.t1 = None;
                self.t3 = Some(self.cfg.t3_ms);
                self.event(Event::Connected { incoming: false });
            }
            (State::Connecting, false) if self.trying_ext => self.fall_back(),
            (State::Connecting, false) => self.finish(Reason::Refused),
            (State::Disconnecting, _) => self.finish(Reason::Local),
            (State::Connected, false) => self.finish(Reason::Remote), // DM: it is gone
            _ => {}
        }
    }

    fn stash_refusal(&mut self, b: &[u8]) {
        self.refusal[..b.len()].copy_from_slice(b);
        self.refusal_len = b.len();
    }

    fn rx_space(&self) -> usize {
        RXQ - self.rx_len
    }

    fn on_i(&mut self, f: &Frame, ns: u8, nr: u8, pf: bool, info: &[u8]) {
        if !self.ack(nr) {
            self.reject(f, pf, REJ_Z);
            return;
        }
        self.peer_busy = false; // it is sending, so it can hear us
        if ns == self.vr {
            if self.own_busy || info.len() > self.rx_space() {
                // No room: refuse it, the sender will try again.
                self.own_busy = true;
                self.queue(Kind::Rnr, false, pf);
                return;
            }
            for &b in info {
                self.rxq[(self.rx_head + self.rx_len) % RXQ] = b;
                self.rx_len += 1;
            }
            self.vr = (self.vr + 1) & self.mask();
            self.reject_sent = false;
            if pf {
                self.queue(Kind::Rr, false, true);
                self.ack_pending = false;
            } else {
                self.ack_pending = true;
            }
        } else if !self.reject_sent {
            self.reject_sent = true;
            self.queue(Kind::Rej, false, pf);
        } else if pf {
            self.queue(Kind::Rr, false, true);
        }
    }

    fn on_s(&mut self, f: &Frame, is_cmd: bool, pf: bool, nr: u8) {
        let kind = (f.control >> 2) & 3;
        if !self.ack(nr) {
            self.reject(f, pf, REJ_Z);
            return;
        }
        match kind {
            0 => self.peer_busy = false,
            1 => {
                self.peer_busy = true;
                self.t3 = None;
                if self.t1.is_none() {
                    self.t1 = Some(self.cfg.t1_ms); // keep asking until it is ready
                }
            }
            _ => {
                self.peer_busy = false;
                self.nxt = self.va; // REJ: go back and send them again
            }
        }
        if is_cmd && pf {
            self.queue(Kind::Rr, false, true);
        } else if !is_cmd && pf && self.recovery {
            self.recovery = false;
            self.rc = 0;
            if self.outstanding() > 0 {
                self.nxt = self.va; // whatever is still unacknowledged goes again
                self.t1 = Some(self.cfg.t1_ms);
            } else if self.peer_busy {
                self.t1 = Some(self.cfg.t1_ms);
            } else {
                self.t1 = None;
                self.t3 = Some(self.cfg.t3_ms);
            }
        }
    }

    // ---- time ------------------------------------------------------------

    /// `dt_ms` of time has passed.
    pub fn tick(&mut self, dt_ms: u32) {
        if let Some(t) = self.t3 {
            if t <= dt_ms {
                self.t3 = None;
                if self.state == State::Connected && self.t1.is_none() {
                    self.poll();
                }
            } else {
                self.t3 = Some(t - dt_ms);
            }
        }
        if let Some(t) = self.t1 {
            if t <= dt_ms {
                self.t1 = None;
                self.t1_expired();
            } else {
                self.t1 = Some(t - dt_ms);
            }
        }
    }

    fn poll(&mut self) {
        self.recovery = true;
        self.queue(Kind::Rr, true, true);
        self.t1 = Some(self.cfg.t1_ms);
    }

    fn t1_expired(&mut self) {
        self.rc += 1;
        if self.rc > self.cfg.n2 {
            self.finish(Reason::Timeout);
            return;
        }
        match self.state {
            State::Connecting => {
                self.queue(if self.trying_ext { Kind::Sabme } else { Kind::Sabm }, true, true);
                self.t1 = Some(self.cfg.t1_ms);
            }
            State::Disconnecting => {
                self.queue(Kind::Disc, true, true);
                self.t1 = Some(self.cfg.t1_ms);
            }
            State::Connected => self.poll(),
            State::Disconnected => {}
        }
    }

    // ---- frames out ------------------------------------------------------

    /// True if [`poll_tx`](Self::poll_tx) has a frame.
    pub fn has_tx(&self) -> bool {
        self.refusal_len > 0 || self.ctl_n > 0 || self.ack_pending || self.next_i().is_some()
    }

    /// The next I frame to send: its sequence number, if there is one.
    fn next_i(&self) -> Option<u8> {
        if self.state != State::Connected || self.peer_busy || self.recovery {
            return None;
        }
        if self.nxt != self.vs {
            return Some(self.nxt);
        }
        if self.outstanding() < self.cfg.window.clamp(1, 7) && self.tx_len > 0 {
            return Some(self.vs);
        }
        None
    }

    /// The next frame to send, built into `out`; its length. None when
    /// there is nothing to send (call again after each transmission).
    pub fn poll_tx(&mut self, out: &mut [u8]) -> Option<usize> {
        if self.refusal_len > 0 {
            let n = self.refusal_len;
            if n > out.len() {
                return None;
            }
            out[..n].copy_from_slice(&self.refusal[..n]);
            self.refusal_len = 0;
            return Some(n);
        }
        if self.ctl_n > 0 {
            let c = self.ctl[0];
            self.ctl.copy_within(1.., 0);
            self.ctl_n -= 1;
            return self.build_ctl(c, out);
        }
        if let Some(seq) = self.next_i() {
            return self.build_i(seq, out);
        }
        if self.ack_pending {
            self.ack_pending = false;
            return self.build_ctl(
                Ctl {
                    kind: Kind::Rr,
                    cmd: false,
                    pf: false,
                },
                out,
            );
        }
        None
    }

    fn path(&self) -> &[Addr] {
        &self.digis[..self.n_digis]
    }

    fn build_ctl(&mut self, c: Ctl, out: &mut [u8]) -> Option<usize> {
        let pf = if c.pf { 0x10 } else { 0 };
        let busy = self.own_busy;
        let frmr = self.frmr;
        let frmr_len = self.frmr_len;
        // Modulo 128: an S frame's second control byte rides as information.
        let c2 = [(self.vr << 1) | c.pf as u8];
        let kind_bits = match c.kind {
            Kind::Rr if busy => Some(0x05),
            Kind::Rr => Some(0x01),
            Kind::Rnr => Some(0x05),
            Kind::Rej => Some(0x09),
            _ => None,
        };
        let control = match (kind_bits, c.kind) {
            (Some(b), _) if self.ext => b,
            (Some(b), _) => b | pf | (self.vr << 5),
            (None, Kind::Sabm) => 0x2F | pf,
            (None, Kind::Sabme) => 0x6F | pf,
            (None, Kind::Disc) => 0x43 | pf,
            (None, Kind::Ua) => 0x63 | pf,
            (None, _) => 0x87 | pf, // FRMR
        };
        if kind_bits.is_some() {
            self.ack_pending = false; // this carries N(R)
        }
        let mut src = self.local;
        src.flag = false;
        let mut dst = self.peer;
        dst.flag = false;
        let info: &[u8] = if c.kind == Kind::Frmr {
            &frmr[..frmr_len]
        } else if kind_bits.is_some() && self.ext {
            &c2
        } else {
            &[]
        };
        let fields = Fields {
            dst: &dst,
            src: &src,
            digis: self.path(),
            cr: if c.cmd {
                CmdResp::Command
            } else {
                CmdResp::Response
            },
            control,
            pid: None,
            info,
        };
        encode_frame(&fields, out)
    }

    fn build_i(&mut self, seq: u8, out: &mut [u8]) -> Option<usize> {
        let mask = self.mask();
        let slot = (seq & 7) as usize; // at most 7 are ever outstanding
        if seq == self.vs {
            // A new frame: take its bytes from the queue.
            let n = self.tx_len.min(self.cfg.paclen.clamp(1, MAX_PACLEN as u16) as usize);
            for i in 0..n {
                self.win[slot][i] = self.txq[(self.tx_head + i) % TXQ];
            }
            self.tx_head = (self.tx_head + n) % TXQ;
            self.tx_len -= n;
            self.win_len[slot] = n as u16;
            self.vs = (self.vs + 1) & mask;
        }
        let len = self.win_len[slot] as usize;
        let mut src = self.local;
        src.flag = false;
        let mut dst = self.peer;
        dst.flag = false;
        let n = if self.ext {
            // Control byte 1 is N(S); byte 2 (N(R), P) rides where the PID
            // goes, and the PID leads the information.
            let mut body = [0u8; MAX_PACLEN + 1];
            body[0] = PID_NONE;
            body[1..=len].copy_from_slice(&self.win[slot][..len]);
            let fields = Fields {
                dst: &dst,
                src: &src,
                digis: self.path(),
                cr: CmdResp::Command,
                control: (seq & 0x7F) << 1,
                pid: Some(self.vr << 1),
                info: &body[..=len],
            };
            encode_frame(&fields, out)?
        } else {
            let fields = Fields {
                dst: &dst,
                src: &src,
                digis: self.path(),
                cr: CmdResp::Command,
                control: ((seq & 7) << 1) | (self.vr << 5),
                pid: Some(PID_NONE),
                info: &self.win[slot][..len],
            };
            encode_frame(&fields, out)?
        };
        self.nxt = (seq + 1) & mask;
        self.ack_pending = false; // N(R) went with it
        self.t3 = None;
        if self.t1.is_none() {
            self.t1 = Some(self.cfg.t1_ms);
        }
        Some(n)
    }
}
