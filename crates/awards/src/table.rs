//! The prefix table: callsign to DXCC entity, CQ zone, ITU zone and
//! continent, read at run time from a text file the operator supplies
//! (ShackBox ships no third-party table; the format is in
//! `docs/LOGSYNC.md`).
//!
//! ```text
//! # comment
//! E <dxcc> <cont> <cq> <itu> <name ...>
//! P <prefix>[@cq[,itu]] ...      prefixes of the entity above
//! C <call>[@cq[,itu]] ...        whole calls of the entity above
//! ```
//!
//! An `E` line starts an entity (ADIF DXCC code, 0 for a place that is
//! not a DXCC entity). `P` and `C` lines belong to the last `E`. A prefix
//! matches a call that starts with it, the longest winning; a `C` entry
//! matches only that exact call and beats every prefix. `@cq,itu` gives a
//! zone different from the entity's (0 or missing keeps the entity's).
//! When the same prefix or call appears twice, the first in the file wins.
//!
//! The table borrows the text and two caller-lent arrays (`entities`,
//! `keys`) sized by [`PrefixTable::count`]; it allocates nothing.

use crate::call::{Call, CallError};

/// One entity of the table.
#[derive(Clone, Copy, PartialEq, Eq, Debug, Default)]
pub struct Entity {
    /// ADIF DXCC entity code; 0 = not a DXCC entity.
    pub dxcc: u16,
    pub cq: u8,
    pub itu: u8,
    /// Continent, two upper-case letters.
    pub cont: [u8; 2],
    name_off: u32,
    name_len: u8,
}

/// One prefix or whole call of the table.
#[derive(Clone, Copy, PartialEq, Eq, Debug, Default)]
pub struct Key {
    off: u32,
    len: u8,
    exact: bool,
    cq: u8,
    itu: u8,
    ent: u16,
}

/// What a call resolves to.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Resolved {
    pub dxcc: u16,
    pub cq: u8,
    pub itu: u8,
    pub cont: [u8; 2],
    /// Index of the entity in the table (for its name).
    pub entity: u16,
}

/// Why a table was refused, and on which line (from 1).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct TableError {
    pub line: u32,
    pub kind: TableErrorKind,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum TableErrorKind {
    /// A line that is not `E`, `P`, `C`, `#` or blank.
    UnknownLine,
    /// A bad number, continent or zone on an `E` line.
    BadEntity,
    /// A `P` or `C` line before any `E`.
    NoEntity,
    /// A prefix or call with other than letters, digits and `/`, longer
    /// than 20, or a bad `@` zone.
    BadKey,
    /// More entities or keys than the arrays lent.
    TooMany,
    /// The text is larger than 4 GB.
    TooBig,
}

/// Why a lookup failed.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum LookupError {
    /// Not a call.
    Invalid(CallError),
    /// Maritime or aeronautical mobile: no entity.
    Maritime,
    /// No prefix of the table matches.
    NotFound,
}

const CONTINENTS: [&[u8; 2]; 7] = [b"NA", b"SA", b"EU", b"AF", b"OC", b"AS", b"AN"];

fn num(s: &[u8], max: u32) -> Option<u32> {
    if s.is_empty() || s.len() > 5 || !s.iter().all(u8::is_ascii_digit) {
        return None;
    }
    let n = s.iter().fold(0u32, |n, b| n * 10 + (b - b'0') as u32);
    (n <= max).then_some(n)
}

fn words(line: &[u8]) -> impl Iterator<Item = &[u8]> {
    line.split(|b| *b == b' ' || *b == b'\t')
        .filter(|w| !w.is_empty())
}

fn lines(text: &[u8]) -> impl Iterator<Item = &[u8]> {
    text.split(|b| *b == b'\n')
        .map(|l| l.strip_suffix(b"\r").unwrap_or(l))
}

/// A key token: the text and its zone overrides.
fn key_token(w: &[u8]) -> Option<(&[u8], u8, u8)> {
    let (k, z) = match w.iter().position(|&b| b == b'@') {
        Some(i) => (w.get(..i)?, w.get(i + 1..)),
        None => (w, None),
    };
    if k.is_empty()
        || k.len() > crate::call::MAX
        || !k.iter().all(|b| b.is_ascii_alphanumeric() || *b == b'/')
    {
        return None;
    }
    let (mut cq, mut itu) = (0, 0);
    if let Some(z) = z {
        let mut it = z.split(|&b| b == b',');
        let a = it.next().unwrap_or(&[]);
        if !a.is_empty() {
            cq = num(a, 40)? as u8;
        }
        if let Some(b) = it.next() {
            if !b.is_empty() {
                itu = num(b, 90)? as u8;
            }
        }
        if it.next().is_some() {
            return None;
        }
    }
    Some((k, cq, itu))
}

fn cmp_key<'t>(text: &'t [u8], k: &Key) -> &'t [u8] {
    text.get(k.off as usize..k.off as usize + k.len as usize)
        .unwrap_or(&[])
}

/// Compare two key texts ignoring case.
fn cmp_ci(a: &[u8], b: &[u8]) -> core::cmp::Ordering {
    let la = a.iter().map(u8::to_ascii_uppercase);
    let lb = b.iter().map(u8::to_ascii_uppercase);
    la.cmp(lb)
}

/// A loaded prefix table.
pub struct PrefixTable<'a> {
    text: &'a [u8],
    entities: &'a [Entity],
    keys: &'a [Key],
    longest: usize,
}

impl<'a> PrefixTable<'a> {
    /// How many entities and keys `text` holds (the array sizes `load`
    /// needs). Lines are not checked here.
    pub fn count(text: &[u8]) -> (usize, usize) {
        let mut e = 0;
        let mut k = 0;
        for l in lines(text) {
            let mut w = words(l);
            match w.next() {
                Some(b"E") => e += 1,
                Some(b"P" | b"C") => k += w.count(),
                _ => {}
            }
        }
        (e, k)
    }

    /// Read `text` into the lent arrays. On error nothing usable is left.
    pub fn load(
        text: &'a [u8],
        entities: &'a mut [Entity],
        keys: &'a mut [Key],
    ) -> Result<PrefixTable<'a>, TableError> {
        let err = |line: usize, kind| TableError {
            line: u32::try_from(line + 1).unwrap_or(u32::MAX),
            kind,
        };
        if u32::try_from(text.len()).is_err() {
            return Err(err(0, TableErrorKind::TooBig));
        }
        let base = text.as_ptr() as usize;
        let mut ne = 0usize;
        let mut nk = 0usize;
        let mut longest = 0usize;
        for (ln, l) in lines(text).enumerate() {
            let mut w = words(l);
            let Some(first) = w.next() else { continue };
            if first.first() == Some(&b'#') {
                continue;
            }
            match first {
                b"E" => {
                    let dxcc = w.next().and_then(|s| num(s, 9999));
                    let cont = w.next();
                    let cq = w.next().and_then(|s| num(s, 40));
                    let itu = w.next().and_then(|s| num(s, 90));
                    let (Some(dxcc), Some(cont), Some(cq), Some(itu)) = (dxcc, cont, cq, itu)
                    else {
                        return Err(err(ln, TableErrorKind::BadEntity));
                    };
                    let mut c = [0u8; 2];
                    if cont.len() != 2 {
                        return Err(err(ln, TableErrorKind::BadEntity));
                    }
                    c.copy_from_slice(cont);
                    c.make_ascii_uppercase();
                    if !CONTINENTS.contains(&&c) {
                        return Err(err(ln, TableErrorKind::BadEntity));
                    }
                    // The name: the rest of the line after the fourth number.
                    let name = w.next().map_or(&[][..], |first| {
                        let start = first.as_ptr() as usize - l.as_ptr() as usize;
                        let rest = l.get(start..).unwrap_or(&[]);
                        let end = rest
                            .iter()
                            .rposition(|b| !b.is_ascii_whitespace())
                            .map_or(0, |i| i + 1);
                        rest.get(..end.min(255)).unwrap_or(&[])
                    });
                    let slot = entities
                        .get_mut(ne)
                        .ok_or(err(ln, TableErrorKind::TooMany))?;
                    *slot = Entity {
                        dxcc: dxcc as u16,
                        cq: cq as u8,
                        itu: itu as u8,
                        cont: c,
                        name_off: (name.as_ptr() as usize).wrapping_sub(base) as u32,
                        name_len: name.len() as u8,
                    };
                    ne += 1;
                }
                b"P" | b"C" => {
                    if ne == 0 {
                        return Err(err(ln, TableErrorKind::NoEntity));
                    }
                    for tok in w {
                        let (k, cq, itu) = key_token(tok).ok_or(err(ln, TableErrorKind::BadKey))?;
                        let slot = keys.get_mut(nk).ok_or(err(ln, TableErrorKind::TooMany))?;
                        *slot = Key {
                            off: (k.as_ptr() as usize - base) as u32,
                            len: k.len() as u8,
                            exact: first == b"C",
                            cq,
                            itu,
                            ent: u16::try_from(ne - 1)
                                .map_err(|_| err(ln, TableErrorKind::TooMany))?,
                        };
                        longest = longest.max(k.len());
                        nk += 1;
                    }
                }
                _ => return Err(err(ln, TableErrorKind::UnknownLine)),
            }
        }
        let keys = keys.get_mut(..nk).unwrap_or(&mut []);
        // Sorted by (text, kind, place in the file): the first of equal
        // keys is the one earliest in the file.
        keys.sort_unstable_by(|a, b| {
            cmp_ci(cmp_key(text, a), cmp_key(text, b))
                .then(a.exact.cmp(&b.exact))
                .then(a.off.cmp(&b.off))
        });
        Ok(PrefixTable {
            text,
            entities: entities.get(..ne).unwrap_or(&[]),
            keys,
            longest,
        })
    }

    /// Number of entities.
    pub fn entities(&self) -> usize {
        self.entities.len()
    }

    /// Number of prefixes and whole calls.
    pub fn keys(&self) -> usize {
        self.keys.len()
    }

    /// Entity `i`.
    pub fn entity(&self, i: usize) -> Option<&Entity> {
        self.entities.get(i)
    }

    /// The name of entity `i`.
    pub fn name(&self, i: usize) -> &[u8] {
        self.entities
            .get(i)
            .and_then(|e| {
                self.text
                    .get(e.name_off as usize..e.name_off as usize + e.name_len as usize)
            })
            .unwrap_or(&[])
    }

    /// The entity with this DXCC code (the first, if listed twice).
    pub fn by_dxcc(&self, dxcc: u16) -> Option<usize> {
        if dxcc == 0 {
            return None;
        }
        self.entities.iter().position(|e| e.dxcc == dxcc)
    }

    fn find(&self, s: &[u8], exact: bool) -> Option<&Key> {
        let i = self.keys.partition_point(|k| {
            cmp_ci(cmp_key(self.text, k), s)
                .then(k.exact.cmp(&exact))
                .is_lt()
        });
        self.keys
            .get(i)
            .filter(|k| k.exact == exact && cmp_ci(cmp_key(self.text, k), s).is_eq())
    }

    fn resolve(&self, k: &Key) -> Option<Resolved> {
        let e = self.entities.get(k.ent as usize)?;
        Some(Resolved {
            dxcc: e.dxcc,
            cq: if k.cq != 0 { k.cq } else { e.cq },
            itu: if k.itu != 0 { k.itu } else { e.itu },
            cont: e.cont,
            entity: k.ent,
        })
    }

    /// The entity and zones of a call.
    pub fn lookup(&self, call: &[u8]) -> Result<Resolved, LookupError> {
        let c = Call::parse(call).map_err(LookupError::Invalid)?;
        // A whole-call entry wins: the call as given, then the home call
        // when it is used from home (only "how" suffixes such as /P).
        let home = !c.maritime && c.place() == c.base();
        for (i, s) in [c.full(), c.base()].into_iter().enumerate() {
            if i == 1 && !home {
                continue;
            }
            if let Some(k) = self.find(s, true) {
                if let Some(r) = self.resolve(k) {
                    return Ok(r);
                }
            }
        }
        if c.maritime {
            return Err(LookupError::Maritime);
        }
        let place = c.place();
        for l in (1..=place.len().min(self.longest)).rev() {
            let Some(p) = place.get(..l) else { continue };
            if let Some(k) = self.find(p, false) {
                return self.resolve(k).ok_or(LookupError::NotFound);
            }
        }
        Err(LookupError::NotFound)
    }
}
