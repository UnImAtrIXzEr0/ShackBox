//! Upload payloads for Club Log, QRZ Logbook and eQSL, as pure functions:
//! the caller passes the record and its secrets, gets the request body in
//! its buffer, and sends it with its own network code. Nothing is stored.
//!
//! Each service's facts are in `docs/LOGSYNC.md` with where they came from;
//! read each service's terms before automating it:
//! - Club Log real-time upload: POST `https://clublog.org/realtime.php`,
//!   form fields `email`, `password` (an application password), `callsign`,
//!   `adif` (one record), `api` (the program's API key, which Club Log
//!   issues to the developer and asks not to be published). Only for
//!   contacts as they are made; a backlog goes another way (`putlogs.php`).
//! - QRZ Logbook: POST `https://logbook.qrz.com/api`, fields `KEY`,
//!   `ACTION=INSERT`, `ADIF`, optional `OPTION=REPLACE`; the reply is
//!   `RESULT=OK|FAIL|REPLACE&LOGID=...&COUNT=...&REASON=...`. Inserting
//!   needs a QRZ subscription; every request needs an identifying
//!   User-Agent ([`USER_AGENT`]).
//! - eQSL: **unverified**, from how logging programs are known to do it,
//!   not from eQSL's own documentation (none was found in this session):
//!   `ADIFData` holding an ADIF header with `EQSL_USER` and `EQSL_PSWD`,
//!   then the record, sent to `https://www.eqsl.cc/qslcard/ImportADIF.cfm`.
//!   Check against eQSL before any network code uses it.

use crate::adif::{self, Out};
use crate::AwardQso;

/// User-Agent for every request (QRZ requires one that names the program
/// and its version).
pub const USER_AGENT: &str = concat!("ShackBox/", env!("CARGO_PKG_VERSION"));

/// An `application/x-www-form-urlencoded` body under construction.
pub struct Form<'a> {
    out: Out<'a>,
    any: bool,
}

impl<'a> Form<'a> {
    pub fn new(buf: &'a mut [u8]) -> Self {
        Form {
            out: Out::new(buf),
            any: false,
        }
    }

    pub fn done(self) -> Option<usize> {
        self.out.done()
    }
}

const HEX: &[u8; 16] = b"0123456789ABCDEF";

/// URL-encode `s` for a form: letters, digits and `-_.~` stay, space is
/// `+`, every other byte `%XX`.
pub(crate) fn encode_into(o: &mut Out<'_>, s: &[u8]) {
    for &b in s {
        if b.is_ascii_alphanumeric() || b"-_.~".contains(&b) {
            o.byte(b);
        } else if b == b' ' {
            o.byte(b'+');
        } else {
            o.byte(b'%');
            o.byte(HEX[(b >> 4) as usize]);
            o.byte(HEX[(b & 15) as usize]);
        }
    }
}

/// URL-encode `s` into `out`. Bytes written, or `None` if it does not fit.
pub fn url_encode(s: &[u8], out: &mut [u8]) -> Option<usize> {
    let mut o = Out::new(out);
    encode_into(&mut o, s);
    o.done()
}

/// Decode a form value (`+` and `%XX`). Bytes written, or `None` (bad
/// escape, or no room).
pub fn url_decode(s: &[u8], out: &mut [u8]) -> Option<usize> {
    let mut o = Out::new(out);
    let mut i = 0;
    while let Some(&b) = s.get(i) {
        match b {
            b'+' => o.byte(b' '),
            b'%' => {
                let h = |c: u8| (c as char).to_digit(16);
                let hi = h(*s.get(i + 1)?)?;
                let lo = h(*s.get(i + 2)?)?;
                o.byte((hi * 16 + lo) as u8);
                i += 2;
            }
            _ => o.byte(b),
        }
        i += 1;
    }
    o.done()
}

/// Add `name=value` (value encoded) to a form.
pub fn form_pair(f: &mut Form<'_>, name: &[u8], value: &[u8]) {
    if f.any {
        f.out.byte(b'&');
    }
    f.any = true;
    encode_into(&mut f.out, name);
    f.out.byte(b'=');
    encode_into(&mut f.out, value);
}

/// One ADIF record for an upload (no header), into `buf`.
fn record<'b>(q: &AwardQso, my_call: &[u8], buf: &'b mut [u8]) -> Option<&'b [u8]> {
    let n = adif::write_record(q, my_call, buf)?;
    buf.get(..n)
}

/// Club Log real-time upload body for one contact.
pub fn clublog_realtime(
    email: &[u8],
    app_password: &[u8],
    callsign: &[u8],
    api_key: &[u8],
    q: &AwardQso,
    out: &mut [u8],
) -> Option<usize> {
    let mut rec = [0u8; 1024];
    let rec = record(q, callsign, &mut rec)?;
    let mut f = Form::new(out);
    form_pair(&mut f, b"email", email);
    form_pair(&mut f, b"password", app_password);
    form_pair(&mut f, b"callsign", callsign);
    form_pair(&mut f, b"adif", rec);
    form_pair(&mut f, b"api", api_key);
    f.done()
}

/// What Club Log's real-time reply means for the caller.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum ClubLogReply {
    /// Stored (200, "QSO OK").
    Ok,
    /// Already there (200, "QSO Duplicate"): a success.
    Duplicate,
    /// Stored with changes (200, "QSO Modified"): show the body.
    Modified,
    /// Refused by the ADIF check (400): fix the record, do not resend.
    Rejected,
    /// Login or key refused (403): stop all uploads and ask the operator
    /// for new details (repeats get the address blocked).
    Forbidden,
    /// Server trouble (500): try again later.
    Retry,
    /// Anything else: stop and show it.
    Unknown,
}

pub fn clublog_reply(status: u16, body: &[u8]) -> ClubLogReply {
    let has = |s: &[u8]| body.windows(s.len()).any(|w| w.eq_ignore_ascii_case(s));
    match status {
        200 if has(b"Duplicate") => ClubLogReply::Duplicate,
        200 if has(b"Modified") => ClubLogReply::Modified,
        200 => ClubLogReply::Ok,
        400 => ClubLogReply::Rejected,
        403 => ClubLogReply::Forbidden,
        500 => ClubLogReply::Retry,
        _ => ClubLogReply::Unknown,
    }
}

/// QRZ Logbook insert body for one contact; `replace` overwrites a
/// duplicate (which can replace a confirmed record: leave it off unless
/// the operator asked).
pub fn qrz_insert(
    key: &[u8],
    my_call: &[u8],
    q: &AwardQso,
    replace: bool,
    out: &mut [u8],
) -> Option<usize> {
    let mut rec = [0u8; 1024];
    let rec = record(q, my_call, &mut rec)?;
    let mut f = Form::new(out);
    form_pair(&mut f, b"KEY", key);
    form_pair(&mut f, b"ACTION", b"INSERT");
    form_pair(&mut f, b"ADIF", rec);
    if replace {
        form_pair(&mut f, b"OPTION", b"REPLACE");
    }
    f.done()
}

/// QRZ's reply.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum QrzReply<'a> {
    Inserted {
        logid: u64,
    },
    Replaced {
        logid: u64,
    },
    /// Refused; the reason as QRZ gave it (still URL-encoded).
    Failed {
        reason: &'a [u8],
    },
    Unknown,
}

/// The value of `name` in a `a=1&b=2` reply.
pub fn reply_value<'a>(body: &'a [u8], name: &[u8]) -> Option<&'a [u8]> {
    body.split(|&b| b == b'&').find_map(|kv| {
        let i = kv.iter().position(|&b| b == b'=')?;
        let (k, v) = (kv.get(..i)?, kv.get(i + 1..)?);
        k.eq_ignore_ascii_case(name).then_some(v)
    })
}

pub fn qrz_reply(body: &[u8]) -> QrzReply<'_> {
    let body = body.strip_suffix(b"\n").unwrap_or(body);
    let num = |v: Option<&[u8]>| {
        v.and_then(|v| {
            // LOGIDS may list several; take the first.
            let v = v.split(|&b| b == b',').next()?;
            if v.is_empty() || v.len() > 19 || !v.iter().all(u8::is_ascii_digit) {
                return None;
            }
            Some(v.iter().fold(0u64, |n, b| n * 10 + (b - b'0') as u64))
        })
        .unwrap_or(0)
    };
    let logid = num(reply_value(body, b"LOGID").or_else(|| reply_value(body, b"LOGIDS")));
    match reply_value(body, b"RESULT") {
        Some(r) if r.eq_ignore_ascii_case(b"OK") => QrzReply::Inserted { logid },
        Some(r) if r.eq_ignore_ascii_case(b"REPLACE") => QrzReply::Replaced { logid },
        Some(r) if r.eq_ignore_ascii_case(b"FAIL") => QrzReply::Failed {
            reason: reply_value(body, b"REASON").unwrap_or(&[]),
        },
        _ => QrzReply::Unknown,
    }
}

/// eQSL upload body (UNVERIFIED format, see the module notes).
pub fn eqsl_import(user: &[u8], password: &[u8], q: &AwardQso, out: &mut [u8]) -> Option<usize> {
    let mut rec = [0u8; 1024];
    let rec = record(q, user, &mut rec)?;
    let mut data = [0u8; 1280];
    let mut d = Out::new(&mut data);
    d.bytes(b"ShackBox upload\n");
    d.field(b"ADIF_VER", b"3.1.4");
    d.field(b"EQSL_USER", user);
    d.field(b"EQSL_PSWD", password);
    d.bytes(b"<EOH>\n");
    d.bytes(rec);
    let n = d.done()?;
    let mut f = Form::new(out);
    form_pair(&mut f, b"ADIFData", data.get(..n)?);
    f.done()
}

/// Form fields whose values are secret (any case).
const SECRET: [&[u8]; 5] = [b"password", b"api", b"key", b"adifdata", b"eqsl_pswd"];

/// A copy of a form body with every secret value replaced by `***`, safe
/// to show or log. (`ADIFData` is masked whole: it holds the eQSL
/// password.) Bytes written, or `None` if `out` is too small.
pub fn redact(body: &[u8], out: &mut [u8]) -> Option<usize> {
    let mut o = Out::new(out);
    for (i, kv) in body.split(|&b| b == b'&').enumerate() {
        if i > 0 {
            o.byte(b'&');
        }
        match kv.iter().position(|&b| b == b'=') {
            Some(p) => {
                let k = kv.get(..p).unwrap_or(&[]);
                o.bytes(k);
                o.byte(b'=');
                if SECRET.iter().any(|s| k.eq_ignore_ascii_case(s)) {
                    o.bytes(b"***");
                } else {
                    o.bytes(kv.get(p + 1..).unwrap_or(&[]));
                }
            }
            None => o.bytes(kv),
        }
    }
    o.done()
}
