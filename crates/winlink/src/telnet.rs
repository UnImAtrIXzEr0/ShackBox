//! Winlink over the internet ("telnet" to the CMS), the first of Bruce's
//! routes: a plain TCP connection to the CMS, a two-line login, then the
//! ordinary B2F session ([`crate::session`]) over the same connection.
//!
//! ```text
//! CMS:  Callsign :          (line ends in CR)
//! us:   N0CALL<CR>
//! CMS:  Password :
//! us:   CMSTelnet<CR>       the public telnet access code, not the account password
//! CMS:  [WL2K-5.0-B2FWIHJM$]   from here on: B2F, as over a radio link
//!       ;PQ: 23753528          the account's secure-login challenge
//!       CMS>
//! ```
//!
//! The access code is the same for everyone (Winlink's FAQ: "The password
//! is CMSTELNET"; wl2k-go sends `CMSTelnet`); the operator's own account
//! password is asked for later, by the B2F session's `;PQ:` challenge,
//! through [`Store::password`], and never crosses the connection.
//!
//! Sans-IO, like the session: the firmware's TCP client connects to
//! [`CMS_HOST`]:[`CMS_PORT`], then moves bytes between the socket and
//! [`Login::rx`] / [`Login::tx`], calls [`Login::tick`], and closes the
//! socket when [`Login::state`] says the session is over. [`Login`] holds
//! only the login; the B2F [`Session`] is the caller's, configured as a
//! client with target [`CMS_TARGET`], and is started here once the login
//! is sent (bytes that arrive in the same piece as the password prompt go
//! straight to it).
//!
//! The login follows wl2k-go's `transport/telnet/dial.go` (MIT): read
//! lines ended by CR, answer a line starting `callsign` (any case) with
//! the call and one starting `password` with the access code, then hand
//! over. Two additions here: a line feed also ends a line, and a prompt
//! with no line end yet (`Callsign :` waiting for input) is answered as
//! soon as its colon arrives. A `***` line before the hand-over ends the
//! login as a refusal, with its text kept.

use crate::session::{Role, Session, State};
use crate::store::Store;

/// The CMS's telnet host name (Winlink FAQ, 2023; wl2k-go dials
/// `server.winlink.org`, which the firmware may use as a second choice).
pub const CMS_HOST: &str = "cms.winlink.org";
/// The CMS's telnet port.
pub const CMS_PORT: u16 = 8772;
/// The public telnet access code (not a secret; the same for everyone).
pub const CMS_ACCESS_CODE: &[u8] = b"CMSTelnet";
/// The B2F target call for a CMS session (wl2k-go: `wl2k`).
pub const CMS_TARGET: &[u8] = b"WL2K";

const LINE_MAX: usize = 128;
const CODE_MAX: usize = 32;
const TXQ: usize = 128;
const ERR_TEXT: usize = 80;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum LoginError {
    /// No `Password` prompt within the login timeout.
    Timeout,
    /// The connection closed during the login.
    LinkLost,
    /// The CMS sent a `***` line (see [`Login::error_text`]).
    Remote,
    /// The session is not a client with a call sign.
    BadConfig,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum LoginState {
    /// Not started.
    Idle,
    /// Waiting for the prompts.
    Login,
    /// Login sent; the B2F session runs (its own state says how it went).
    Session(State),
    /// The login failed; the session was never started.
    Failed(LoginError),
}

pub struct Login {
    code: [u8; CODE_MAX],
    code_len: usize,
    phase: Phase,
    line: [u8; LINE_MAX],
    line_len: usize,
    txq: [u8; TXQ],
    tx_head: usize,
    tx_len: usize,
    start_ms: u64,
    now_ms: u64,
    /// Give up on the login after this long (ms).
    pub timeout_ms: u32,
    err: [u8; ERR_TEXT],
    err_len: usize,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Phase {
    Idle,
    Login,
    Session,
    Failed(LoginError),
}

impl Default for Login {
    fn default() -> Self {
        Login::new(CMS_ACCESS_CODE)
    }
}

impl Login {
    /// `access_code`: [`CMS_ACCESS_CODE`] for the CMS (another telnet
    /// server, such as a local RMS Relay, may have its own; cut to 32).
    pub const fn new(access_code: &[u8]) -> Login {
        let mut code = [0u8; CODE_MAX];
        let mut n = 0;
        while n < access_code.len() && n < CODE_MAX {
            code[n] = access_code[n];
            n += 1;
        }
        Login {
            code,
            code_len: n,
            phase: Phase::Idle,
            line: [0; LINE_MAX],
            line_len: 0,
            txq: [0; TXQ],
            tx_head: 0,
            tx_len: 0,
            start_ms: 0,
            now_ms: 0,
            timeout_ms: 30_000,
            err: [0; ERR_TEXT],
            err_len: 0,
        }
    }

    /// Start, with the TCP connection open. `sess` must be configured as
    /// a client (its call sign is sent at the prompt).
    pub fn start(&mut self, sess: &Session, now_ms: u64) {
        self.line_len = 0;
        self.tx_head = 0;
        self.tx_len = 0;
        self.err_len = 0;
        self.start_ms = now_ms;
        self.now_ms = now_ms;
        let c = sess.config();
        if c.role != Role::Client || c.mycall_len == 0 {
            self.phase = Phase::Failed(LoginError::BadConfig);
        } else {
            self.phase = Phase::Login;
        }
    }

    pub fn state(&self, sess: &Session) -> LoginState {
        match self.phase {
            Phase::Idle => LoginState::Idle,
            Phase::Login => LoginState::Login,
            Phase::Session => LoginState::Session(sess.state()),
            Phase::Failed(e) => LoginState::Failed(e),
        }
    }

    /// Over, well or badly: close the connection once [`Login::tx`] has
    /// nothing left.
    pub fn finished(&self, sess: &Session) -> bool {
        match self.phase {
            Phase::Failed(_) => true,
            Phase::Session => sess.finished(),
            _ => false,
        }
    }

    /// The CMS's `***` line during the login (the session keeps its own).
    pub fn error_text(&self) -> &[u8] {
        self.err.get(..self.err_len).unwrap_or(&[])
    }

    /// Bytes from the connection.
    pub fn rx<S: Store>(&mut self, sess: &mut Session, data: &[u8], store: &mut S) {
        match self.phase {
            Phase::Session => sess.on_rx(data, store),
            Phase::Login => {
                let used = self.login_rx(sess, data);
                if self.phase == Phase::Session {
                    sess.start(self.now_ms, store);
                    if let Some(rest) = data.get(used..) {
                        if !rest.is_empty() {
                            sess.on_rx(rest, store);
                        }
                    }
                }
            }
            Phase::Idle | Phase::Failed(_) => {}
        }
    }

    /// Up to `out.len()` bytes for the connection; the count (0: none now).
    pub fn tx<S: Store>(&mut self, sess: &mut Session, out: &mut [u8], store: &mut S) -> usize {
        let mut n = 0;
        while self.tx_len > 0 && n < out.len() {
            if let (Some(o), Some(&b)) = (out.get_mut(n), self.txq.get(self.tx_head)) {
                *o = b;
            }
            self.tx_head = (self.tx_head + 1) % TXQ;
            self.tx_len -= 1;
            n += 1;
        }
        if self.tx_len == 0 && self.phase == Phase::Session {
            if let Some(rest) = out.get_mut(n..) {
                n += sess.poll_tx(rest, store);
            }
        }
        n
    }

    /// Call often. `link_idle`: everything sent has left the socket.
    pub fn tick(&mut self, sess: &mut Session, now_ms: u64, link_idle: bool) {
        self.now_ms = now_ms;
        match self.phase {
            Phase::Login => {
                if now_ms.saturating_sub(self.start_ms) >= u64::from(self.timeout_ms) {
                    self.phase = Phase::Failed(LoginError::Timeout);
                }
            }
            Phase::Session => sess.tick(now_ms, link_idle),
            _ => {}
        }
    }

    /// The connection closed.
    pub fn link_lost(&mut self, sess: &mut Session) {
        match self.phase {
            Phase::Login => self.phase = Phase::Failed(LoginError::LinkLost),
            Phase::Session => sess.link_lost(),
            _ => {}
        }
    }

    /// Login bytes; returns how many were used (the rest is the session's).
    fn login_rx(&mut self, sess: &Session, data: &[u8]) -> usize {
        for (i, &b) in data.iter().enumerate() {
            if b == b'\r' || b == b'\n' {
                self.end_line(sess);
            } else {
                if let Some(slot) = self.line.get_mut(self.line_len) {
                    *slot = b;
                    self.line_len += 1;
                }
                if b == b':' && self.is_prompt() {
                    self.end_line(sess);
                }
            }
            if self.phase != Phase::Login {
                return i + 1;
            }
        }
        data.len()
    }

    fn current(&self) -> &[u8] {
        trim(self.line.get(..self.line_len).unwrap_or(&[]))
    }

    fn is_prompt(&self) -> bool {
        let l = self.current();
        starts_ci(l, b"callsign") || starts_ci(l, b"password")
    }

    fn end_line(&mut self, sess: &Session) {
        let mut line = [0u8; LINE_MAX];
        let n = self.line_len.min(LINE_MAX);
        if let (Some(d), Some(s)) = (line.get_mut(..n), self.line.get(..n)) {
            d.copy_from_slice(s);
        }
        self.line_len = 0;
        let l = trim(line.get(..n).unwrap_or(&[]));
        if l.starts_with(b"***") {
            let m = l.len().min(ERR_TEXT);
            if let (Some(d), Some(s)) = (self.err.get_mut(..m), l.get(..m)) {
                d.copy_from_slice(s);
            }
            self.err_len = m;
            self.phase = Phase::Failed(LoginError::Remote);
        } else if starts_ci(l, b"callsign") {
            let c = sess.config();
            let call = c.mycall;
            let len = (c.mycall_len as usize).min(call.len());
            self.queue(call.get(..len).unwrap_or(&[]));
            self.queue(b"\r");
        } else if starts_ci(l, b"password") {
            let code = self.code;
            self.queue(code.get(..self.code_len).unwrap_or(&[]));
            self.queue(b"\r");
            self.phase = Phase::Session;
        }
        // anything else (a banner) is ignored
    }

    fn queue(&mut self, b: &[u8]) {
        for &c in b {
            if self.tx_len < TXQ {
                if let Some(slot) = self.txq.get_mut((self.tx_head + self.tx_len) % TXQ) {
                    *slot = c;
                }
                self.tx_len += 1;
            }
        }
    }
}

fn trim(mut s: &[u8]) -> &[u8] {
    while let Some((&c, r)) = s.split_first() {
        if c == b' ' || c == b'\t' {
            s = r;
        } else {
            break;
        }
    }
    while let Some((&c, r)) = s.split_last() {
        if c == b' ' || c == b'\t' {
            s = r;
        } else {
            break;
        }
    }
    s
}

fn starts_ci(s: &[u8], p: &[u8]) -> bool {
    s.get(..p.len()).is_some_and(|h| h.eq_ignore_ascii_case(p))
}
