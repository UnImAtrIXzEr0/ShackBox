//! Routes, headers, the repeater list and the nearest repeaters. Calls and
//! repeaters are made up (N0CALL, N0RPT, KA1RPT...); any match with a real
//! station is chance.
use dstar_dr::{
    call8, crc_x25, distance_m, header, module_call, parse_header, reply_route, Access, ListReader,
    Nearest, Repeater, Route, RouteKind, CQCQCQ, DIRECT, HEADER_LEN,
};

fn hex(s: &str) -> Vec<u8> {
    s.split_whitespace()
        .map(|b| u8::from_str_radix(b, 16).unwrap())
        .collect()
}

/// Headers made by running Open705's `dstar_header_make` once as a tool
/// (see docs/PROVENANCE.md): only these bytes are kept.
const REF_LOCAL: &str = "40 00 00 4E 30 52 50 54 20 20 47 4E 30 52 50 54 20 20 42 43 51 43 51 43 51 20 20 4E 30 43 41 4C 4C 20 20 37 30 35 20 03 06";
const REF_SIMPLEX: &str = "00 00 00 44 49 52 45 43 54 20 20 44 49 52 45 43 54 20 20 43 51 43 51 43 51 20 20 4E 30 43 41 4C 4C 20 20 20 20 20 20 96 B9";
const REF_GATEWAY: &str = "40 00 00 4E 30 52 50 54 20 20 47 4E 30 52 50 54 20 20 42 2F 4B 41 31 52 50 54 43 4E 30 43 41 4C 4C 20 20 49 44 35 31 A0 B5";
const REF_CALLSIGN: &str = "40 00 00 4E 30 52 50 54 20 20 47 4E 30 52 50 54 20 20 43 4E 31 41 42 43 20 20 20 4E 30 43 41 4C 4C 20 20 20 20 20 20 15 46";

#[test]
fn call_fields() {
    assert_eq!(&call8(b"n0call").unwrap(), b"N0CALL  ");
    assert_eq!(&call8(b" N0CALL/P ").unwrap(), b"N0CALL/P");
    assert_eq!(call8(b"N0CALL/PX"), None);
    assert_eq!(call8(b""), None);
    assert_eq!(call8(b"N0-CALL"), None);
    assert_eq!(&module_call(b"N0RPT", b'b').unwrap(), b"N0RPT  B");
    assert_eq!(&module_call(b"KA1RPTX", b'C').unwrap(), b"KA1RPTXC");
    assert_eq!(module_call(b"KA1RPTXY", b'C'), None);
    assert_eq!(module_call(b"N0 RPT", b'C'), None);
    assert_eq!(module_call(b"N0RPT", b'1'), None);
}

fn access() -> Access {
    Access::new(b"N0RPT", b'B').unwrap()
}

#[test]
fn routes() {
    let a = access();
    let l = Route::local_cq(a);
    assert_eq!(
        (&l.ur, &l.rpt1, &l.rpt2),
        (b"CQCQCQ  ", b"N0RPT  B", b"N0RPT  G")
    );
    assert_eq!(l.kind(), RouteKind::LocalCq);

    let s = Route::simplex();
    assert_eq!((s.ur, s.rpt1, s.rpt2), (CQCQCQ, DIRECT, DIRECT));
    assert_eq!(s.kind(), RouteKind::Simplex);

    let g = Route::gateway_cq(a, b"KA1RPT", b'c').unwrap();
    assert_eq!(&g.ur, b"/KA1RPTC");
    let g5 = Route::gateway_cq(a, b"N1RPT", b'A').unwrap();
    assert_eq!(&g5.ur, b"/N1RPT A");
    assert_eq!(g5.kind(), RouteKind::GatewayCq);
    assert_eq!(Route::gateway_cq(a, b"KA1RPTX", b'A'), None);
    assert_eq!(Route::gateway_cq(a, b"N1RPT", b'7'), None);

    let c = Route::callsign(a, b"n1abc").unwrap();
    assert_eq!(&c.ur, b"N1ABC   ");
    assert_eq!(c.kind(), RouteKind::Callsign);
    assert_eq!(Route::callsign(a, b"CQCQCQ"), None);
    assert_eq!(Route::callsign(a, b"/N1RPT A"), None);

    let k = Route::link(a, b"REF001", b'c').unwrap();
    assert_eq!(&k.ur, b"REF001CL");
    assert_eq!(k.kind(), RouteKind::Link);
    assert_eq!(Route::link(a, b"REF0001", b'C'), None);
    for (l, want) in [
        (b'u', b"       U"),
        (b'E', b"       E"),
        (b'i', b"       I"),
    ] {
        let r = Route::command(a, l).unwrap();
        assert_eq!(&r.ur, want);
        assert_eq!(r.kind(), RouteKind::Command);
    }
    assert_eq!(Route::command(a, b'X'), None);
    // A 7-character call ending in L is still a callsign; only a full
    // 8-character UR ending in a letter and L reads as a link command (as
    // a gateway would take it too).
    assert_eq!(
        Route::callsign(a, b"N1ABCDL").unwrap().kind(),
        RouteKind::Callsign
    );
    assert_eq!(
        Route::callsign(a, b"N1ABC/PL").unwrap().kind(),
        RouteKind::Link
    );
}

#[test]
fn headers_match_the_reference() {
    let a = access();
    let cases = [
        (REF_LOCAL, header(b"N0CALL", b"705", &Route::local_cq(a))),
        (REF_SIMPLEX, header(b"N0CALL", b"", &Route::simplex())),
        (
            REF_GATEWAY,
            header(
                b"N0CALL",
                b"ID51",
                &Route::gateway_cq(a, b"KA1RPT", b'C').unwrap(),
            ),
        ),
        (
            REF_CALLSIGN,
            header(
                b"n0call",
                b"",
                &Route::callsign(Access::new(b"N0RPT", b'C').unwrap(), b"n1abc").unwrap(),
            ),
        ),
    ];
    for (want, got) in cases {
        assert_eq!(got.unwrap().to_vec(), hex(want));
    }
    assert_eq!(header(b"N0CALL", b"12345", &Route::simplex()), None);
    assert_eq!(header(b"N0CALL", b"a-b", &Route::simplex()), None);
}

#[test]
fn headers_parse_back_and_damage_is_found() {
    let r = Route::gateway_cq(access(), b"KA1RPT", b'C').unwrap();
    let h = header(b"N0CALL", b"ID51", &r).unwrap();
    let p = parse_header(&h).unwrap();
    assert_eq!(p.route, r);
    assert_eq!(&p.my, b"N0CALL  ");
    assert_eq!(&p.suffix, b"ID51");
    assert_eq!(p.flags, [0x40, 0, 0]);
    let mut n = 0;
    for k in 0..HEADER_LEN {
        for b in 0..8 {
            let mut x = h;
            x[k] ^= 1 << b;
            assert!(parse_header(&x).is_none(), "byte {k} bit {b}");
            n += 1;
        }
    }
    assert_eq!(n, 328);
    assert!(parse_header(&h[..40]).is_none());
    assert_eq!(crc_x25(b"123456789"), 0x906E);
}

#[test]
fn reply_goes_back_through_the_same_module() {
    let a = access();
    let sent = header(b"N1ABC", b"", &Route::local_cq(a)).unwrap();
    let mut heard = parse_header(&sent).unwrap();
    let r = reply_route(&heard).unwrap();
    assert_eq!(
        (&r.ur, &r.rpt1, &r.rpt2),
        (b"N1ABC   ", b"N0RPT  B", b"N0RPT  G")
    );
    // The same with RPT1 and RPT2 the other way round (as a repeater may
    // send them on its output).
    core::mem::swap(&mut heard.route.rpt1, &mut heard.route.rpt2);
    assert_eq!(reply_route(&heard).unwrap(), r);
    // Heard direct: answer direct.
    let d = parse_header(&header(b"N1ABC", b"", &Route::simplex()).unwrap()).unwrap();
    assert_eq!(reply_route(&d).unwrap(), Route::simplex());
}

const OURS: &str = "\
# made-up D-STAR repeaters
Name,Call,Module,Frequency,Offset,Latitude,Longitude
Harbor,N0RPT,B,145.150000,-0.600,42.3601,-71.0589
Hilltop,KA1RPT,C,442.100,+5.000,40.7128,-74.0060
\"Ridge, North\",N1RPT,A,1293.000,-20.000,41.8240,-71.4128
No position,N2RPT,B,146.000,-0.600,,
broken,N3RPT,B,abc,-0.6,1,1
too long call,KA1RPTXY,B,146.0,-0.6,1,1
";

const ICOM: &str = "\
Group No,Group Name,Name,Sub Name,Repeater Call Sign,Gateway Call Sign,Frequency,Dup,Offset,Mode,Latitude,Longitude
1,Test,Harbor,,N0RPT  B,N0RPT  G,145.150000,DUP-,0.600000,DV,42.360100,-71.058900
1,Test,Simplex spot,,N9RPT  A,,438.010000,OFF,0.000000,DV,10.0,-40.0
1,Test,Up,,N8RPT  C,N8RPT  G,442.100000,DUP+,5.000000,DV,-33.8688,151.2093
";

fn read(text: &str) -> (Vec<Repeater>, ListReader) {
    let mut r = ListReader::new();
    let v = text.lines().filter_map(|l| r.line(l.as_bytes())).collect();
    (v, r)
}

#[test]
fn our_list_format() {
    let (v, r) = read(OURS);
    assert_eq!(v.len(), 4);
    assert_eq!(r.bad, 2);
    assert_eq!(&v[0].rpt1, b"N0RPT  B");
    assert_eq!(&v[0].gateway, b"N0RPT  G");
    assert_eq!((v[0].freq_hz, v[0].offset_hz), (145_150_000, -600_000));
    assert_eq!((v[0].lat_e7, v[0].lon_e7), (423_601_000, -710_589_000));
    assert_eq!(&v[2].name[..12], b"Ridge, North");
    assert_eq!(v[1].offset_hz, 5_000_000);
    assert_eq!(v[3].lat_e7, i32::MIN);
    assert_eq!(Route::local_cq(v[1].access()).rpt1, *b"KA1RPT C");
    // A file without a usable header reads nothing.
    let (v, r) = read("Name,Frequency\nX,145.0\n");
    assert!(v.is_empty() && !r.has_header());
}

#[test]
fn icom_style_list() {
    let (v, r) = read(ICOM);
    assert_eq!((v.len(), r.bad), (3, 0));
    assert_eq!((&v[0].rpt1, &v[0].gateway), (b"N0RPT  B", b"N0RPT  G"));
    assert_eq!(v[0].offset_hz, -600_000);
    assert_eq!(&v[1].gateway, b"N9RPT  G");
    assert_eq!(v[1].offset_hz, 0);
    assert_eq!(v[2].offset_hz, 5_000_000);
    assert_eq!(v[2].lat_e7, -338_688_000);
}

#[test]
fn distances() {
    // Boston to New York, about 306 km.
    let d = distance_m(423_601_000, -710_589_000, 407_128_000, -740_060_000);
    assert!((d - 306_000.0).abs() < 2_000.0, "{d}");
    assert_eq!(distance_m(0, 0, 0, 0), 0.0);
    // Across the date line: 0.2 degree at the equator, about 22 km.
    let d = distance_m(0, 1_799_000_000, 0, -1_799_000_000);
    assert!((d - 22_239.0).abs() < 50.0, "{d}");
}

#[test]
fn nearest_matches_a_full_sort() {
    let mut x: u32 = 7;
    let mut rnd = || {
        x = x.wrapping_mul(1_664_525).wrapping_add(1_013_904_223);
        x
    };
    for round in 0..50 {
        let here = (
            ((rnd() % 1_000_000) as i32) + 400_000_000,
            ((rnd() % 1_000_000) as i32) - 720_000_000,
        );
        let mut all = Vec::new();
        let mut near: Nearest<8> =
            Nearest::new(here.0, here.1, if round % 2 == 0 { 0 } else { 40_000 });
        for k in 0..60 {
            let r = Repeater {
                name: [0; 16],
                rpt1: module_call(b"N0RPT", b'A' + (k % 4) as u8).unwrap(),
                gateway: module_call(b"N0RPT", b'G').unwrap(),
                freq_hz: 145_000_000 + k as u32 * 25_000,
                offset_hz: -600_000,
                lat_e7: here.0 + (rnd() % 8_000_000) as i32 - 4_000_000,
                lon_e7: here.1 + (rnd() % 8_000_000) as i32 - 4_000_000,
            };
            near.offer(&r);
            all.push((distance_m(here.0, here.1, r.lat_e7, r.lon_e7) as u32, r));
        }
        all.sort_by_key(|e| e.0);
        let lim = if round % 2 == 0 { u32::MAX } else { 40_000 };
        let want: Vec<u32> = all
            .iter()
            .map(|e| e.0)
            .filter(|&d| d <= lim)
            .take(8)
            .collect();
        let got: Vec<u32> = near.iter().map(|e| e.0).collect();
        assert_eq!(got, want, "round {round}");
    }
    // No position: never offered.
    let (v, _) = read(OURS);
    let mut n: Nearest<4> = Nearest::new(423_000_000, -710_000_000, 0);
    for r in &v {
        n.offer(r);
    }
    assert_eq!(n.iter().count(), 3);
    assert_eq!(&n.get(0).unwrap().1.rpt1, b"N0RPT  B");
}

#[test]
fn random_lines_never_panic() {
    let mut r = ListReader::new();
    r.line(b"Name,Call,Module,Frequency,Offset,Latitude,Longitude");
    let mut x: u32 = 1;
    let alphabet = b"0123456789.,-+\"ABCN \r#";
    let mut ok = 0;
    for _ in 0..200_000 {
        let mut line = Vec::new();
        x = x.wrapping_mul(1_103_515_245).wrapping_add(12345);
        for _ in 0..(x >> 16) % 80 {
            x = x.wrapping_mul(1_103_515_245).wrapping_add(12345);
            line.push(alphabet[((x >> 16) as usize) % alphabet.len()]);
        }
        if let Some(rep) = r.line(&line) {
            ok += 1;
            assert!(rep.freq_hz > 0);
        }
    }
    println!("random lines: {ok} read, {} bad", r.bad);
}
