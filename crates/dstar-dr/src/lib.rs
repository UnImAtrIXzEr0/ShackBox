//! D-STAR DR mode logic: the repeater list, the nearest repeaters by GPS,
//! and the UR / RPT1 / RPT2 routes the radio puts in its header for local,
//! gateway (another repeater) and callsign routing, plus the radio header
//! itself. No allocation; the list is read one line at a time.
//!
//! Sources:
//! - Radio header (flags 1-3, RPT2, RPT1, YOUR, MY1 of 8 characters, MY2
//!   of 4, P_FCS = CRC-16 X.25 low byte first; flag 1 bit 6 set when sent
//!   through a repeater, "DIRECT" for simplex): the JARL D-STAR system
//!   specification's header description; checked against header bytes
//!   made by running Open705's `dstar_header_make` once as a tool (its
//!   output only is kept in the tests; that file has a non-commercial
//!   clause, so none of its code is used here).
//! - Routes: RPT1 is the repeater's call with its module letter in the 8th
//!   place (`W1ABC  B`), RPT2 the same call with `G` (its gateway); UR is
//!   `CQCQCQ` for a local call, a station's call for callsign routing, and
//!   `/` + the far repeater's call in 6 places + its module for gateway
//!   (zone) routing. These are the conventions Icom's D-STAR radios and
//!   their manuals use (and the JARL gateway rules), written from those
//!   public descriptions; no gateway software was read (ircDDBGateway and
//!   others are GPL).
//! - Reflector commands in UR (`REF001CL` link, `       U` unlink,
//!   `       E` echo, `       I` info) are a gateway-software convention,
//!   not part of the JARL specification; they are offered as such.
//!
//! Building a header or a route transmits nothing. Keying is the
//! firmware's, behind its transmit switch, power cap, SWR trip and
//! watchdog.
#![cfg_attr(not(test), no_std)]

/// A D-STAR call field: 8 characters, space padded.
pub type Call = [u8; 8];

/// Bytes in the radio header.
pub const HEADER_LEN: usize = 41;

pub const CQCQCQ: Call = *b"CQCQCQ  ";
pub const DIRECT: Call = *b"DIRECT  ";

/// A call as an 8-character field: upper case, A-Z 0-9 `/` and space
/// only, at most 8 characters (shorter ones padded with spaces). Empty or
/// anything else: `None`.
pub fn call8(s: &[u8]) -> Option<Call> {
    let s = trim(s);
    if s.is_empty() || s.len() > 8 {
        return None;
    }
    let mut out = [b' '; 8];
    for (o, &c) in out.iter_mut().zip(s) {
        let c = c.to_ascii_uppercase();
        if !(c.is_ascii_uppercase() || c.is_ascii_digit() || c == b'/' || c == b' ') {
            return None;
        }
        *o = c;
    }
    Some(out)
}

fn trim(s: &[u8]) -> &[u8] {
    let a = s
        .iter()
        .position(|c| !c.is_ascii_whitespace())
        .unwrap_or(s.len());
    let b = s
        .iter()
        .rposition(|c| !c.is_ascii_whitespace())
        .map_or(a, |b| b + 1);
    s.get(a..b).unwrap_or(&[])
}

/// A repeater (or gateway) field: the base call (at most 7 characters, no
/// spaces inside) padded to 7, then the module letter A-Z.
pub fn module_call(base: &[u8], module: u8) -> Option<Call> {
    let base = trim(base);
    let m = module.to_ascii_uppercase();
    if base.is_empty() || base.len() > 7 || base.contains(&b' ') || !m.is_ascii_uppercase() {
        return None;
    }
    let mut c = call8(base)?;
    if let Some(last) = c.get_mut(7) {
        *last = m;
    }
    Some(c)
}

/// The base call of a module field (`W1ABC  B` -> `W1ABC`).
pub fn base_of(c: &Call) -> &[u8] {
    trim(c.get(..7).unwrap_or(&[]))
}

/// UR, RPT1 and RPT2 of a transmission.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Route {
    pub ur: Call,
    pub rpt1: Call,
    pub rpt2: Call,
}

/// The repeater a DR route goes through: its call and module.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Access {
    pub rpt1: Call,
    pub rpt2: Call,
}

impl Access {
    /// Through `base`'s module `module`, its gateway as RPT2.
    pub fn new(base: &[u8], module: u8) -> Option<Self> {
        Some(Self {
            rpt1: module_call(base, module)?,
            rpt2: module_call(base, b'G')?,
        })
    }
}

impl Route {
    /// Simplex (DV, no repeater).
    pub const fn simplex() -> Self {
        Self {
            ur: CQCQCQ,
            rpt1: DIRECT,
            rpt2: DIRECT,
        }
    }

    /// A CQ heard only on the repeater's own module.
    pub fn local_cq(a: Access) -> Self {
        Self {
            ur: CQCQCQ,
            rpt1: a.rpt1,
            rpt2: a.rpt2,
        }
    }

    /// A CQ sent through the gateway to another repeater's module: UR is
    /// `/` + the far call in 6 places + its module. Far calls of 7
    /// characters do not fit: `None`.
    pub fn gateway_cq(a: Access, far_base: &[u8], far_module: u8) -> Option<Self> {
        let far = trim(far_base);
        let m = far_module.to_ascii_uppercase();
        if far.is_empty() || far.len() > 6 || far.contains(&b' ') || !m.is_ascii_uppercase() {
            return None;
        }
        let mut ur = [b' '; 8];
        ur[0] = b'/';
        let c = call8(far)?;
        ur.get_mut(1..7)?.copy_from_slice(c.get(..6)?);
        ur[7] = m;
        Some(Self {
            ur,
            rpt1: a.rpt1,
            rpt2: a.rpt2,
        })
    }

    /// A call to one station wherever it was last heard (callsign
    /// routing).
    pub fn callsign(a: Access, station: &[u8]) -> Option<Self> {
        let ur = call8(station)?;
        if ur == CQCQCQ || ur.first() == Some(&b'/') {
            return None;
        }
        Some(Self {
            ur,
            rpt1: a.rpt1,
            rpt2: a.rpt2,
        })
    }

    /// Gateway-software command: link the repeater module to reflector
    /// `refl` (e.g. `REF001`, at most 6 characters) module `m`.
    pub fn link(a: Access, refl: &[u8], m: u8) -> Option<Self> {
        let r = trim(refl);
        let m = m.to_ascii_uppercase();
        if r.is_empty() || r.len() > 6 || r.contains(&b' ') || !m.is_ascii_uppercase() {
            return None;
        }
        let mut ur = call8(r)?;
        ur[6] = m;
        ur[7] = b'L';
        Some(Self {
            ur,
            rpt1: a.rpt1,
            rpt2: a.rpt2,
        })
    }

    /// Gateway-software commands with UR `       U` (unlink), `E` (echo
    /// test) or `I` (info).
    pub fn command(a: Access, letter: u8) -> Option<Self> {
        let l = letter.to_ascii_uppercase();
        if !matches!(l, b'U' | b'E' | b'I') {
            return None;
        }
        let mut ur = [b' '; 8];
        ur[7] = l;
        Some(Self {
            ur,
            rpt1: a.rpt1,
            rpt2: a.rpt2,
        })
    }

    /// What kind of route this is (for the screen).
    pub fn kind(&self) -> RouteKind {
        if self.rpt1 == DIRECT {
            RouteKind::Simplex
        } else if self.ur == CQCQCQ {
            RouteKind::LocalCq
        } else if self.ur.first() == Some(&b'/') {
            RouteKind::GatewayCq
        } else if self.ur.get(..7) == Some(b"       ") {
            RouteKind::Command
        } else if self.ur.get(7) == Some(&b'L')
            && self.ur.get(6).is_some_and(u8::is_ascii_uppercase)
        {
            RouteKind::Link
        } else {
            RouteKind::Callsign
        }
    }
}

/// See [`Route::kind`].
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum RouteKind {
    Simplex = 0,
    LocalCq = 1,
    GatewayCq = 2,
    Callsign = 3,
    Link = 4,
    Command = 5,
}

/// CRC-16 X.25 (reflected 0x8408, start and final XOR 0xFFFF).
pub fn crc_x25(data: &[u8]) -> u16 {
    let mut c: u16 = 0xFFFF;
    for &b in data {
        c ^= u16::from(b);
        for _ in 0..8 {
            c = if c & 1 != 0 {
                (c >> 1) ^ 0x8408
            } else {
                c >> 1
            };
        }
    }
    !c
}

/// The radio header for `route` from `my` (8) and `suffix` (4, may be
/// empty). Flag 1 bit 6 is set unless RPT1 is `DIRECT`.
pub fn header(my: &[u8], suffix: &[u8], route: &Route) -> Option<[u8; HEADER_LEN]> {
    let my = call8(my)?;
    let mut sfx = [b' '; 4];
    let s = trim(suffix);
    if s.len() > 4 {
        return None;
    }
    for (o, &c) in sfx.iter_mut().zip(s) {
        let c = c.to_ascii_uppercase();
        if !(c.is_ascii_uppercase() || c.is_ascii_digit() || c == b' ') {
            return None;
        }
        *o = c;
    }
    let mut h = [0u8; HEADER_LEN];
    if route.rpt1 != DIRECT {
        h[0] = 0x40;
    }
    h.get_mut(3..11)?.copy_from_slice(&route.rpt2);
    h.get_mut(11..19)?.copy_from_slice(&route.rpt1);
    h.get_mut(19..27)?.copy_from_slice(&route.ur);
    h.get_mut(27..35)?.copy_from_slice(&my);
    h.get_mut(35..39)?.copy_from_slice(&sfx);
    let c = crc_x25(h.get(..39)?);
    h[39] = (c & 0xFF) as u8;
    h[40] = (c >> 8) as u8;
    Some(h)
}

/// A received header's route and calls, if its P_FCS is right.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Heard {
    pub flags: [u8; 3],
    pub route: Route,
    pub my: Call,
    pub suffix: [u8; 4],
}

pub fn parse_header(h: &[u8]) -> Option<Heard> {
    let h: &[u8; HEADER_LEN] = h.get(..HEADER_LEN)?.try_into().ok()?;
    let c = crc_x25(h.get(..39)?);
    if u16::from(h[39]) | (u16::from(h[40]) << 8) != c {
        return None;
    }
    let f = |a: usize| -> Option<Call> { h.get(a..a + 8)?.try_into().ok() };
    Some(Heard {
        flags: [h[0], h[1], h[2]],
        route: Route {
            rpt2: f(3)?,
            rpt1: f(11)?,
            ur: f(19)?,
        },
        my: f(27)?,
        suffix: h.get(35..39)?.try_into().ok()?,
    })
}

/// A reply route to a station heard through a repeater: callsign routing
/// back to it through the same repeater module ("reply" in DR mode).
pub fn reply_route(heard: &Heard) -> Option<Route> {
    let r = heard.route;
    if r.rpt1 == DIRECT || r.rpt2 == DIRECT {
        return Some(Route::simplex());
    }
    // Heard from a repeater, the RPT fields arrive swapped: RPT2 is the
    // module we listen to. Use that module and its gateway.
    let base = base_of(&r.rpt2);
    let module = *r.rpt2.get(7)?;
    let a = Access::new(
        base,
        if module == b'G' {
            *r.rpt1.get(7)?
        } else {
            module
        },
    )?;
    Route::callsign(a, base_of_station(&heard.my))
}

fn base_of_station(c: &Call) -> &[u8] {
    trim(c)
}

/// One repeater from the list.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Repeater {
    /// Name, NUL padded.
    pub name: [u8; 16],
    /// Call with the module (`W1ABC  B`).
    pub rpt1: Call,
    /// Its gateway (`W1ABC  G`).
    pub gateway: Call,
    /// Output (receive) frequency, Hz.
    pub freq_hz: u32,
    /// Input minus output, Hz.
    pub offset_hz: i32,
    pub lat_e7: i32,
    pub lon_e7: i32,
}

impl Repeater {
    pub fn access(&self) -> Access {
        Access {
            rpt1: self.rpt1,
            rpt2: self.gateway,
        }
    }
}

/// Scaled decimal reader (as in the other readers: digits, one point,
/// optional sign, rounded at the last kept digit).
fn dec(s: &[u8], k: u32) -> Option<i64> {
    let s = trim(s);
    let (neg, s) = match s.split_first() {
        Some((b'-', r)) => (true, r),
        Some((b'+', r)) => (false, r),
        _ => (false, s),
    };
    let mut v: i64 = 0;
    let mut frac: Option<u32> = None;
    let mut round = false;
    let mut digits = 0;
    for &c in s {
        match c {
            b'.' if frac.is_none() => frac = Some(0),
            b'0'..=b'9' => {
                digits += 1;
                let d = i64::from(c - b'0');
                match frac {
                    Some(f) if f >= k => {
                        if f == k {
                            round = d >= 5;
                        }
                        frac = Some(f.saturating_add(1));
                    }
                    Some(f) => {
                        v = v.checked_mul(10)?.checked_add(d)?;
                        frac = Some(f + 1);
                    }
                    None => v = v.checked_mul(10)?.checked_add(d)?,
                }
            }
            _ => return None,
        }
    }
    if digits == 0 {
        return None;
    }
    v = v.checked_mul(10i64.checked_pow(k - frac.unwrap_or(0).min(k))?)?;
    if round {
        v = v.checked_add(1)?;
    }
    Some(if neg { -v } else { v })
}

/// The columns a list file may have, found by header name (any order,
/// any case; unknown columns ignored).
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
struct Columns {
    name: Option<u8>,
    call: Option<u8>,
    module: Option<u8>,
    rpt_call: Option<u8>,
    gw_call: Option<u8>,
    freq: Option<u8>,
    offset: Option<u8>,
    dup: Option<u8>,
    lat: Option<u8>,
    lon: Option<u8>,
}

/// Up to this many columns are looked at.
const MAX_COLS: usize = 32;
/// Longest field kept.
const MAX_FIELD: usize = 40;

/// Split a CSV line into up to [`MAX_COLS`] fields (double quotes
/// allowed, `""` inside quotes is a quote). Returns the count, or `None`
/// for an unclosed quote or a field that is too long.
fn split(
    line: &[u8],
    out: &mut [[u8; MAX_FIELD]; MAX_COLS],
    lens: &mut [u8; MAX_COLS],
) -> Option<usize> {
    let mut n = 0;
    let mut len = 0usize;
    let mut quoted = false;
    let mut i = 0;
    let mut put = |n: usize, len: &mut usize, c: u8| -> Option<()> {
        let f = out.get_mut(n)?;
        *f.get_mut(*len)? = c;
        *len += 1;
        Some(())
    };
    while let Some(&c) = line.get(i) {
        match (quoted, c) {
            (true, b'"') if line.get(i + 1) == Some(&b'"') => {
                put(n, &mut len, b'"')?;
                i += 1;
            }
            (true, b'"') => quoted = false,
            (false, b'"') if len == 0 => quoted = true,
            (false, b',') => {
                *lens.get_mut(n)? = len as u8;
                n += 1;
                len = 0;
                if n >= MAX_COLS {
                    return Some(n);
                }
            }
            (false, b'\r' | b'\n') => break,
            _ => put(n, &mut len, c)?,
        }
        i += 1;
    }
    if quoted {
        return None;
    }
    *lens.get_mut(n)? = len as u8;
    Some(n + 1)
}

fn lower_eq(a: &[u8], b: &[u8]) -> bool {
    a.eq_ignore_ascii_case(b)
}

/// Reads a repeater list line by line.
///
/// Two layouts, by the header line's names:
/// - ours (documented in `docs/DSTAR_DR.md`): `Name,Call,Module,Frequency,
///   Offset,Latitude,Longitude` (frequency and offset in MHz, offset
///   signed, positions in decimal degrees, south and west negative);
/// - the Icom style, recognised by the names `Repeater Call Sign`,
///   `Gateway Call Sign`, `Frequency`, `Dup`, `Offset`, `Latitude`,
///   `Longitude`, `Name`. **Those column names are from memory of Icom's
///   published repeater-list files and were not checked against one**;
///   test with a file exported from the radio or CS-705.
pub struct ListReader {
    cols: Option<Columns>,
    pub lines: u32,
    pub bad: u32,
}

impl Default for ListReader {
    fn default() -> Self {
        Self::new()
    }
}

impl ListReader {
    pub const fn new() -> Self {
        Self {
            cols: None,
            lines: 0,
            bad: 0,
        }
    }

    /// True once a header line with a call and a frequency was read.
    pub fn has_header(&self) -> bool {
        self.cols.is_some()
    }

    /// One line of the file (without or with its line end). Returns a
    /// repeater for a good data line; the header, blank lines and `#`
    /// comments give `None` (bad lines are counted).
    pub fn line(&mut self, line: &[u8]) -> Option<Repeater> {
        let t = trim(line);
        if t.is_empty() || t.first() == Some(&b'#') {
            return None;
        }
        self.lines += 1;
        let mut f = [[0u8; MAX_FIELD]; MAX_COLS];
        let mut lens = [0u8; MAX_COLS];
        let Some(n) = split(t, &mut f, &mut lens) else {
            self.bad += 1;
            return None;
        };
        let field = |i: Option<u8>| -> Option<&[u8]> {
            let i = usize::from(i?);
            if i >= n {
                return None;
            }
            f.get(i)?.get(..usize::from(*lens.get(i)?))
        };
        let Some(c) = self.cols else {
            let mut c = Columns::default();
            for i in 0..n.min(MAX_COLS) {
                let name = trim(f[i].get(..usize::from(lens[i])).unwrap_or(&[]));
                let slot = match () {
                    _ if lower_eq(name, b"name") => &mut c.name,
                    _ if lower_eq(name, b"call") => &mut c.call,
                    _ if lower_eq(name, b"module") => &mut c.module,
                    _ if lower_eq(name, b"repeater call sign") => &mut c.rpt_call,
                    _ if lower_eq(name, b"gateway call sign") => &mut c.gw_call,
                    _ if lower_eq(name, b"frequency") => &mut c.freq,
                    _ if lower_eq(name, b"offset") => &mut c.offset,
                    _ if lower_eq(name, b"dup") => &mut c.dup,
                    _ if lower_eq(name, b"latitude") => &mut c.lat,
                    _ if lower_eq(name, b"longitude") => &mut c.lon,
                    _ => continue,
                };
                *slot = u8::try_from(i).ok();
            }
            let ours = c.call.is_some() && c.module.is_some();
            let icom = c.rpt_call.is_some();
            if c.freq.is_some() && (ours || icom) {
                self.cols = Some(c);
            } else {
                self.bad += 1;
            }
            return None;
        };
        let r = self.entry(&c, &field);
        if r.is_none() {
            self.bad += 1;
        }
        r
    }

    fn entry<'a>(
        &self,
        c: &Columns,
        field: &dyn Fn(Option<u8>) -> Option<&'a [u8]>,
    ) -> Option<Repeater> {
        let (rpt1, gateway) = if let Some(rc) = field(c.rpt_call) {
            // Icom style: "W1ABC  B" (module in the 8th place, or after a
            // space when shorter).
            let rc = trim(rc);
            let (base, m) = rc.split_last().map(|(m, b)| (trim(b), *m))?;
            let rpt1 = module_call(base, m)?;
            let gw = match field(c.gw_call).map(trim) {
                Some(g) if !g.is_empty() => {
                    let (gb, gm) = g.split_last().map(|(m, b)| (trim(b), *m))?;
                    module_call(gb, gm)?
                }
                _ => module_call(base, b'G')?,
            };
            (rpt1, gw)
        } else {
            let m = *trim(field(c.module)?).first()?;
            let a = Access::new(field(c.call)?, m)?;
            (a.rpt1, a.rpt2)
        };
        let freq_hz = u32::try_from(dec(field(c.freq)?, 6)?).ok()?;
        if freq_hz == 0 {
            return None;
        }
        let mut offset_hz = match field(c.offset).map(trim) {
            Some(o) if !o.is_empty() => i32::try_from(dec(o, 6)?).ok()?,
            _ => 0,
        };
        if let Some(d) = field(c.dup).map(trim) {
            // Icom style: the offset is unsigned and DUP- / DUP+ gives the
            // sign; anything else (OFF, empty) is simplex.
            offset_hz = if lower_eq(d, b"DUP-") {
                -offset_hz.abs()
            } else if lower_eq(d, b"DUP+") {
                offset_hz.abs()
            } else {
                0
            };
        }
        let pos = |v: Option<&[u8]>, max: i64| -> Option<i32> {
            let x = dec(v?, 7)?;
            (x.abs() <= max * 10_000_000)
                .then(|| i32::try_from(x).ok())
                .flatten()
        };
        let (lat_e7, lon_e7) = match (pos(field(c.lat), 90), pos(field(c.lon), 180)) {
            (Some(a), Some(b)) => (a, b),
            // No position: kept, but never "nearest" (see Nearest).
            _ => (i32::MIN, i32::MIN),
        };
        let mut name = [0u8; 16];
        if let Some(n) = field(c.name) {
            for (o, &ch) in name.iter_mut().zip(trim(n)) {
                *o = if (0x20..0x7f).contains(&ch) { ch } else { b'_' };
            }
        }
        Some(Repeater {
            name,
            rpt1,
            gateway,
            freq_hz,
            offset_hz,
            lat_e7,
            lon_e7,
        })
    }
}

/// Great-circle distance in metres (haversine, mean Earth radius).
pub fn distance_m(lat1_e7: i32, lon1_e7: i32, lat2_e7: i32, lon2_e7: i32) -> f64 {
    let r = |v: i32| f64::from(v) * 1e-7 * core::f64::consts::PI / 180.0;
    let (p1, p2) = (r(lat1_e7), r(lat2_e7));
    let dp = p2 - p1;
    let dl = r(lon2_e7) - r(lon1_e7);
    let a = libm::sin(dp / 2.0) * libm::sin(dp / 2.0)
        + libm::cos(p1) * libm::cos(p2) * libm::sin(dl / 2.0) * libm::sin(dl / 2.0);
    2.0 * 6_371_000.0 * libm::asin(libm::sqrt(a.clamp(0.0, 1.0)))
}

/// Keeps the `N` nearest repeaters with a position, nearest first.
pub struct Nearest<const N: usize> {
    lat_e7: i32,
    lon_e7: i32,
    max_m: u32,
    list: [Option<(u32, Repeater)>; N],
}

impl<const N: usize> Nearest<N> {
    /// Around this position, none further than `max_m` (0: no limit).
    pub const fn new(lat_e7: i32, lon_e7: i32, max_m: u32) -> Self {
        Self {
            lat_e7,
            lon_e7,
            max_m,
            list: [None; N],
        }
    }

    /// Offer one repeater; kept if it is among the nearest so far.
    pub fn offer(&mut self, r: &Repeater) {
        if r.lat_e7 == i32::MIN || r.lon_e7 == i32::MIN {
            return;
        }
        let d = distance_m(self.lat_e7, self.lon_e7, r.lat_e7, r.lon_e7);
        if !d.is_finite() || (self.max_m > 0 && d > f64::from(self.max_m)) {
            return;
        }
        let d = d.min(f64::from(u32::MAX)) as u32;
        let at = self
            .list
            .iter()
            .position(|e| e.is_none_or(|(ed, _)| d < ed));
        let Some(at) = at else { return };
        // Shift the rest down one, dropping the last.
        let mut carry = Some((d, *r));
        for e in self.list.iter_mut().skip(at) {
            core::mem::swap(e, &mut carry);
            if carry.is_none() {
                break;
            }
        }
    }

    /// The kept ones, nearest first: (metres, repeater).
    pub fn iter(&self) -> impl Iterator<Item = &(u32, Repeater)> {
        self.list.iter().map_while(Option::as_ref)
    }

    pub fn get(&self, i: usize) -> Option<&(u32, Repeater)> {
        self.list.get(i)?.as_ref()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn crc_check_value() {
        // CRC-16/X-25's check value over "123456789".
        assert_eq!(crc_x25(b"123456789"), 0x906E);
    }

    #[test]
    fn decimals() {
        assert_eq!(dec(b"145.150", 6), Some(145_150_000));
        assert_eq!(dec(b" -0.600 ", 6), Some(-600_000));
        assert_eq!(dec(b"+5", 6), Some(5_000_000));
        assert_eq!(dec(b"x", 6), None);
        assert_eq!(dec(b"", 6), None);
    }
}
