mod common;

use awards::call::{prefix_of, Call, CallError};
use awards::table::{Entity, Key, LookupError, PrefixTable, TableErrorKind};
use common::*;

fn dxcc(t: &PrefixTable<'_>, call: &str) -> Result<(u16, u8, u8), LookupError> {
    t.lookup(call.as_bytes()).map(|r| (r.dxcc, r.cq, r.itu))
}

#[test]
fn plain_calls_resolve_by_the_longest_prefix() {
    let t = table();
    assert_eq!(dxcc(&t, "K1ABC"), Ok((291, 5, 8)));
    assert_eq!(dxcc(&t, "w1xyz"), Ok((291, 5, 8)), "case does not matter");
    assert_eq!(dxcc(&t, "AA1AA"), Ok((291, 5, 8)));
    // KL beats K, KH6 beats K, VY0 beats VY.
    assert_eq!(dxcc(&t, "KL7AB"), Ok((6, 1, 1)));
    assert_eq!(dxcc(&t, "KH6XY"), Ok((110, 31, 61)));
    assert_eq!(dxcc(&t, "VY0AB").map(|r| r.0), Ok(1));
    assert_eq!(
        dxcc(&t, "VY0AB"),
        Ok((1, 2, 4)),
        "zone override on the prefix"
    );
    assert_eq!(dxcc(&t, "VY1AB"), Ok((1, 5, 9)));
    assert_eq!(dxcc(&t, "W6ABC"), Ok((291, 3, 6)));
    assert_eq!(dxcc(&t, "G4ABC"), Ok((223, 14, 27)));
    assert_eq!(dxcc(&t, "2E0ABC"), Ok((223, 14, 27)));
    assert_eq!(dxcc(&t, "DL1ABC"), Ok((230, 14, 28)));
}

#[test]
fn whole_call_entries_beat_prefixes() {
    let t = table();
    assert_eq!(dxcc(&t, "9Z1AB"), Ok((900, 35, 47)));
    assert_eq!(dxcc(&t, "9Z9ZZ"), Ok((900, 36, 48)));
    // N0CALL has its own CQ zone 4 (ITU from the entity).
    assert_eq!(dxcc(&t, "N0CALL"), Ok((291, 4, 8)));
    // Used from home with a "how" suffix, the home call's entry still holds.
    assert_eq!(dxcc(&t, "N0CALL/P"), Ok((291, 4, 8)));
    // Used from abroad, it does not.
    assert_eq!(dxcc(&t, "VE3/N0CALL"), Ok((1, 5, 9)));
    // A longer call starting with an exact entry is only a prefix match.
    assert_eq!(dxcc(&t, "9Z9ZZA"), Ok((900, 35, 47)));
}

#[test]
fn portable_forms() {
    let t = table();
    assert_eq!(dxcc(&t, "W1XYZ/P"), Ok((291, 5, 8)));
    assert_eq!(dxcc(&t, "W1XYZ/M"), Ok((291, 5, 8)));
    assert_eq!(dxcc(&t, "W1XYZ/QRP"), Ok((291, 5, 8)));
    assert_eq!(dxcc(&t, "VE3/W1XYZ"), Ok((1, 5, 9)));
    assert_eq!(dxcc(&t, "VE3/W1XYZ/P"), Ok((1, 5, 9)));
    assert_eq!(dxcc(&t, "W1XYZ/KH6"), Ok((110, 31, 61)));
    assert_eq!(dxcc(&t, "KH6/W1XYZ"), Ok((110, 31, 61)));
    assert_eq!(dxcc(&t, "W1XYZ/KL7"), Ok((6, 1, 1)));
    assert_eq!(dxcc(&t, "DL/G4ABC"), Ok((230, 14, 28)));
    assert_eq!(dxcc(&t, "G4ABC/DL"), Ok((230, 14, 28)));
    // A new call-area digit: W6 is in another zone here.
    assert_eq!(dxcc(&t, "W1XYZ/6"), Ok((291, 3, 6)));
    assert_eq!(dxcc(&t, "W6ABC/1"), Ok((291, 5, 8)));
    assert_eq!(dxcc(&t, "W1XYZ/MM"), Err(LookupError::Maritime));
    assert_eq!(dxcc(&t, "W1XYZ/AM"), Err(LookupError::Maritime));
    assert_eq!(
        dxcc(&t, "4U1UN").map(|r| r.0),
        Ok(0),
        "listed but not an entity"
    );
    assert_eq!(dxcc(&t, "ZZ9ZZ"), Err(LookupError::NotFound));
}

#[test]
fn invalid_calls_are_refused() {
    let t = table();
    for (c, e) in [
        ("", CallError::Length),
        ("W1", CallError::Length),
        ("W1XYZW1XYZW1XYZW1XYZW", CallError::Length),
        ("W1 XYZ", CallError::Chars),
        ("W1-XYZ", CallError::Chars),
        ("/W1XYZ", CallError::Chars),
        ("W1XYZ/", CallError::Chars),
        ("W1//XYZ", CallError::Chars),
        ("WXYZ", CallError::Shape),
        ("12345", CallError::Shape),
        ("VE3/W1XYZ/KH6", CallError::Shape),
        ("VE3/W1XYZ/DL/P", CallError::Shape),
    ] {
        if c.is_empty() {
            assert_eq!(Call::parse(c.as_bytes()).err(), Some(e), "{c:?}");
        } else {
            assert_eq!(
                t.lookup(c.as_bytes()),
                Err(LookupError::Invalid(e)),
                "{c:?}"
            );
        }
    }
    // Only modifiers left after the home call: fine.
    assert!(Call::parse(b"W1XYZ/P/QRP").is_ok());
}

#[test]
fn call_parts() {
    let c = Call::parse(b"ve3/w1xyz/p").unwrap();
    assert_eq!(c.full(), b"VE3/W1XYZ/P");
    assert_eq!(c.base(), b"W1XYZ");
    assert_eq!(c.place(), b"VE3");
    assert!(!c.maritime);
    let c = Call::parse(b"W1XYZ/6").unwrap();
    assert_eq!(c.place(), b"W6");
    let c = Call::parse(b"3DA0XY").unwrap();
    assert_eq!(c.place(), b"3DA0XY");
    assert_eq!(prefix_of(b"3DA0XY"), b"3DA0");
    assert_eq!(prefix_of(b"W1XYZ"), b"W1");
    assert_eq!(prefix_of(b"KH6ABC"), b"KH6");
}

#[test]
fn table_names_and_counts() {
    let t = table();
    assert_eq!(t.entities(), 8);
    let (e, k) = PrefixTable::count(TABLE.as_bytes());
    assert_eq!((e, k), (t.entities(), t.keys()));
    let i = t.by_dxcc(1).unwrap();
    assert_eq!(t.name(i), b"Canada");
    assert_eq!(t.entity(i).unwrap().cont, *b"NA");
    let r = t.lookup(b"KH6XY").unwrap();
    assert_eq!(t.name(r.entity as usize), b"Hawaii");
    assert_eq!(r.cont, *b"OC");
    assert_eq!(t.by_dxcc(0), None);
    assert_eq!(t.by_dxcc(999), None);
}

fn load_err(text: &'static str) -> (u32, TableErrorKind) {
    let mut e = [Entity::default(); 8];
    let mut k = [Key::default(); 8];
    let err = PrefixTable::load(text.as_bytes(), &mut e, &mut k)
        .err()
        .unwrap();
    (err.line, err.kind)
}

#[test]
fn bad_tables_say_which_line() {
    assert_eq!(load_err("P K\n"), (1, TableErrorKind::NoEntity));
    assert_eq!(
        load_err("# x\nE 291 NA 5 8 X\nQ K\n"),
        (3, TableErrorKind::UnknownLine)
    );
    assert_eq!(load_err("E 291 XX 5 8 X\n"), (1, TableErrorKind::BadEntity));
    assert_eq!(
        load_err("E 291 NA 41 8 X\n"),
        (1, TableErrorKind::BadEntity)
    );
    assert_eq!(
        load_err("E 291 NA 5 91 X\n"),
        (1, TableErrorKind::BadEntity)
    );
    assert_eq!(load_err("E abc NA 5 8 X\n"), (1, TableErrorKind::BadEntity));
    assert_eq!(load_err("E 291 NA 5\n"), (1, TableErrorKind::BadEntity));
    assert_eq!(
        load_err("E 291 NA 5 8 X\nP K-1\n"),
        (2, TableErrorKind::BadKey)
    );
    assert_eq!(
        load_err("E 291 NA 5 8 X\nP K@41\n"),
        (2, TableErrorKind::BadKey)
    );
    assert_eq!(
        load_err("E 291 NA 5 8 X\nP K@1,2,3\n"),
        (2, TableErrorKind::BadKey)
    );
    assert_eq!(
        load_err("E 291 NA 5 8 X\nP A B C D E F G H I\n"),
        (2, TableErrorKind::TooMany)
    );
    // CR LF line ends and tabs are fine; a name may be missing.
    let mut e = [Entity::default(); 2];
    let mut k = [Key::default(); 2];
    let t = PrefixTable::load(b"E\t291 NA 5 8\r\nP\tK W\r\n", &mut e, &mut k).unwrap();
    assert_eq!(t.lookup(b"K1ABC").map(|r| r.dxcc), Ok(291));
    assert_eq!(t.name(0), b"");
}

#[test]
fn the_first_of_a_repeated_prefix_wins() {
    let t =
        load("E 1 NA 5 9 First\nP XX\nE 2 NA 5 9 Second\nP XX\nC XX1A\nE 3 NA 5 9 Third\nC XX1A\n");
    assert_eq!(t.lookup(b"XX2B").map(|r| r.dxcc), Ok(1));
    assert_eq!(t.lookup(b"XX1A").map(|r| r.dxcc), Ok(2));
}

/// No input makes the loader or the lookup panic.
#[test]
fn random_tables_and_calls_never_panic() {
    let mut seed = 0x1234_5678u32;
    let mut rnd = || {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        seed
    };
    let alphabet = b"EPC #@,0123456789ANKWV/\n\r\t";
    for _ in 0..3000 {
        let len = (rnd() % 80) as usize;
        let text: Vec<u8> = (0..len)
            .map(|_| alphabet[(rnd() as usize) % alphabet.len()])
            .collect();
        let text: &'static [u8] = Box::leak(text.into_boxed_slice());
        let mut e = vec![Entity::default(); 16];
        let mut k = vec![Key::default(); 32];
        if let Ok(t) = PrefixTable::load(text, &mut e, &mut k) {
            for _ in 0..5 {
                let cl = (rnd() % 14) as usize;
                let call: Vec<u8> = (0..cl)
                    .map(|_| alphabet[(rnd() as usize) % alphabet.len()])
                    .collect();
                let _ = t.lookup(&call);
            }
        }
    }
}
