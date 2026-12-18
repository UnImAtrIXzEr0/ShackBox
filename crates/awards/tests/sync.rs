mod common;

use awards::adif::{write_header, write_record, Reader};
use awards::sync::export::{export, export_adif, ExportError};
use awards::sync::lotw::{self, LotwError};
use awards::sync::proto::*;
use awards::sync::sha256::{hmac, sha256, Sha256};
use awards::sync::upload::*;
use awards::{AwardQso, QSL_LOTW};
use common::*;

fn hex(b: &[u8]) -> String {
    b.iter().map(|x| format!("{x:02x}")).collect()
}

fn numbered(n: u32) -> Vec<AwardQso> {
    (1..=n)
        .map(|i| {
            let mut q = qso(&format!("K{}ABC", i % 10), 20261201, 1000 + i, "20M", "FT8");
            q.id = i;
            q
        })
        .collect()
}

fn ids(text: &[u8]) -> Vec<u32> {
    let mut r = Reader::new(text);
    let mut v = vec![];
    while let Some(q) = r.next_record() {
        v.push(q.id);
    }
    v
}

// ---------------------------------------------------------------- export

#[test]
fn export_sends_each_contact_once_in_number_order_across_calls() {
    let mut log = numbered(30);
    log.reverse(); // order in memory does not matter
    log.swap(3, 17);
    let mut got = vec![];
    let mut marker = 0;
    let mut calls = 0;
    loop {
        let mut buf = [0u8; 700]; // a few records a call
        let r = export(&log, marker, b"N0CALL", false, &mut buf).unwrap();
        if r.records == 0 {
            assert_eq!(r.remaining, 0);
            break;
        }
        let these = ids(&buf[..r.bytes]);
        assert_eq!(these.len() as u32, r.records);
        assert_eq!(*these.last().unwrap(), r.through);
        got.extend(these);
        marker = r.through; // the other side acknowledged
        calls += 1;
        assert_eq!(r.remaining, 30 - marker);
    }
    assert_eq!(got, (1..=30).collect::<Vec<_>>());
    assert!(calls > 3);
}

#[test]
fn a_dropped_link_resends_from_the_marker() {
    let log = numbered(10);
    let mut buf = [0u8; 600];
    let first = export(&log, 0, b"N0CALL", false, &mut buf).unwrap();
    // Not acknowledged: the same call gives the same records again.
    let mut again = [0u8; 600];
    let second = export(&log, 0, b"N0CALL", false, &mut again).unwrap();
    assert_eq!(first, second);
    assert_eq!(buf[..first.bytes], again[..second.bytes]);
    // New contacts logged meanwhile come after the old ones.
    let mut log = log;
    let mut q = qso("K1NEW", 20261202, 0, "40M", "CW");
    q.id = 11;
    log.push(q);
    let mut big = [0u8; 8000];
    let r = export(&log, 7, b"N0CALL", true, &mut big).unwrap();
    assert!(big.starts_with(b"ShackBox log"));
    assert_eq!(ids(&big[..r.bytes]), [8, 9, 10, 11]);
}

#[test]
fn export_errors() {
    let mut log = numbered(3);
    log[2].id = 2;
    assert_eq!(
        export(&log, 0, b"", false, &mut [0u8; 4000]),
        Err(ExportError::DuplicateId(2))
    );
    // Duplicates below the marker are already synced: no error.
    assert!(export(&log, 2, b"", false, &mut [0u8; 4000]).is_ok());
    let log = numbered(3);
    assert_eq!(
        export(&log, 0, b"", false, &mut [0u8; 20]),
        Err(ExportError::BufferTooSmall)
    );
    // Unnumbered contacts are never sent, but counted.
    let mut log = numbered(2);
    log.push(qso("K1NONE", 20261201, 0, "20M", "CW"));
    let r = export(&log, 0, b"", false, &mut [0u8; 4000]).unwrap();
    assert_eq!((r.records, r.unnumbered), (2, 1));
}

#[test]
fn export_from_the_log_file_text() {
    let log = numbered(12);
    let mut file = vec![0u8; 8000];
    let mut n = write_header(&mut file).unwrap();
    for (i, q) in log.iter().enumerate() {
        if i == 5 {
            // An unnumbered record in the middle.
            n += write_record(
                &qso("K1NONE", 20261201, 0, "20M", "CW"),
                b"",
                &mut file[n..],
            )
            .unwrap();
        }
        n += write_record(q, b"N0CALL", &mut file[n..]).unwrap();
    }
    let file = &file[..n];
    let mut got = vec![];
    let mut marker = 3;
    loop {
        let mut buf = [0u8; 500];
        let r = export_adif(file, marker, &mut buf).unwrap();
        if r.records == 0 {
            break;
        }
        let these = ids(&buf[..r.bytes]);
        // Each record comes out exactly as it is in the file.
        for id in &these {
            let q = log.iter().find(|q| q.id == *id).unwrap();
            let mut one = [0u8; 1000];
            let l = write_record(q, b"N0CALL", &mut one).unwrap();
            let s = std::str::from_utf8(&buf[..r.bytes]).unwrap();
            assert!(s.contains(std::str::from_utf8(&one[..l - 1]).unwrap()));
        }
        assert_eq!(r.unnumbered, 1);
        got.extend(these);
        marker = r.through;
    }
    assert_eq!(got, (4..=12).collect::<Vec<_>>());
    // A file out of order is refused.
    let mut bad = vec![0u8; 2000];
    let mut m = 0;
    for id in [1, 3, 2] {
        let mut q = qso("K1ABC", 20261201, 0, "20M", "CW");
        q.id = id;
        m += write_record(&q, b"", &mut bad[m..]).unwrap();
    }
    assert_eq!(
        export_adif(&bad[..m], 0, &mut [0u8; 2000]),
        Err(ExportError::OutOfOrder(2))
    );
}

// ------------------------------------------------------------------ LoTW

/// A report in the shape LoTW's documentation describes (made up).
const REPORT: &str = "ARRL Logbook of the World Status Report
Generated at 2026-12-18 08:00:00
<PROGRAMID:4>LoTW
<APP_LoTW_LASTQSL:19>2026-12-17 21:14:03
<APP_LoTW_NUMREC:1>4
<eoh>
<APP_LoTW_OWNCALL:6>N0CALL
<CALL:5>VE3AB
<BAND:3>20M
<MODE:3>FT8
<APP_LoTW_MODEGROUP:4>DATA
<QSO_DATE:8>20261201
<TIME_ON:6>102000
<QSL_RCVD:1>Y
<QSLRDATE:8>20261217
<DXCC:1>1
<CQZ:1>4
<ITUZ:1>9
<STATE:2>ON
<GRIDSQUARE:6>FN03AB
<eor>
<CALL:5>K1ABC
<BAND:3>40M
<MODE:2>CW
<QSO_DATE:8>20261201
<TIME_ON:6>235000
<QSL_RCVD:1>Y
<DXCC:3>291
<STATE:2>MA
<eor>
<CALL:5>G4XYZ
<BAND:3>20M
<MODE:3>SSB
<QSO_DATE:8>20261202
<TIME_ON:6>120000
<QSL_RCVD:1>Y
<eor>
<CALL:5>K2DEF
<BAND:3>20M
<MODE:3>FT8
<QSO_DATE:8>20261202
<TIME_ON:6>120000
<QSL_RCVD:1>N
<eor>
<APP_LoTW_EOF:0>
";

#[test]
fn lotw_report_marks_matching_contacts_confirmed() {
    let mut log = vec![
        // Within 30 minutes, FT4 is the same kind of mode as FT8.
        qso("VE3AB", 20261201, 104500, "20M", "FT4"),
        // Across midnight: 23:50 against 00:15 the next day.
        qso("K1ABC", 20261202, 1500, "40M", "CW"),
        // Wrong band: no match.
        qso("G4XYZ", 20261202, 120000, "40M", "SSB"),
        // Not confirmed in the report: untouched.
        qso("K2DEF", 20261202, 120000, "20M", "FT8"),
        // Too far in time (31 minutes) for the VE3AB confirmation.
        qso("VE3AB", 20261201, 94900, "20M", "FT8"),
    ];
    let a = lotw::apply(REPORT.as_bytes(), &mut log).unwrap();
    assert_eq!((a.qsls, a.confirmed, a.already, a.unmatched), (3, 2, 0, 1));
    assert_eq!(a.last_qsl.as_bytes(), b"2026-12-17 21:14:03");
    assert_eq!(log[0].qsl, QSL_LOTW);
    assert_eq!((log[0].dxcc, log[0].cqz, log[0].ituz), (1, 4, 9));
    assert_eq!(log[0].state.as_bytes(), b"ON");
    assert_eq!(log[0].base.grid.as_bytes(), b"FN03AB");
    assert_eq!(log[1].qsl, QSL_LOTW);
    assert_eq!(log[1].state.as_bytes(), b"MA");
    assert_eq!(log[2].qsl, 0);
    assert_eq!(log[3].qsl, 0);
    assert_eq!(log[4].qsl, 0);
    // Applying it again finds them already confirmed.
    let a = lotw::apply(REPORT.as_bytes(), &mut log).unwrap();
    assert_eq!((a.confirmed, a.already), (0, 2));
}

#[test]
fn lotw_marks_the_nearest_of_two_candidates_once() {
    let mut log = vec![
        qso("VE3AB", 20261201, 100000, "20M", "FT8"),
        qso("VE3AB", 20261201, 102100, "20M", "FT8"),
    ];
    lotw::apply(REPORT.as_bytes(), &mut log).unwrap();
    assert_eq!((log[0].qsl, log[1].qsl), (0, QSL_LOTW));
    // Applied again, the confirmation does not move on to the other one.
    let a = lotw::apply(REPORT.as_bytes(), &mut log).unwrap();
    assert_eq!((a.confirmed, a.already, log[0].qsl), (0, 1, 0));
}

#[test]
fn a_login_error_page_is_not_a_report() {
    let page = b"<html><body>Username/password incorrect</body></html>";
    assert_eq!(lotw::apply(page, &mut []), Err(LotwError::NotAReport));
    assert_eq!(lotw::apply(b"", &mut []), Err(LotwError::NotAReport));
    // A report cut before its header ends.
    let cut = &REPORT.as_bytes()[..REPORT.find("<eoh>").unwrap()];
    assert_eq!(lotw::apply(cut, &mut []), Err(LotwError::NotAReport));
}

#[test]
fn lotw_query_string() {
    let mut out = [0u8; 300];
    let n = lotw::query(b"n0call", b"p&ss w=rd", b"2026-12-17 21:14:03", &mut out).unwrap();
    assert_eq!(
        std::str::from_utf8(&out[..n]).unwrap(),
        "login=n0call&password=p%26ss+w%3Drd&qso_query=1&qso_qsl=yes&qso_qsldetail=yes&qso_qslsince=2026-12-17+21%3A14%3A03"
    );
    let n = lotw::query(b"n0call", b"x", b"", &mut out).unwrap();
    assert!(!std::str::from_utf8(&out[..n]).unwrap().contains("since"));
    assert_eq!(lotw::query(b"n0call", b"x", b"", &mut out[..10]), None);
}

// --------------------------------------------------------------- uploads

const SECRET: &str = "Sup3r$ecret!";

fn contact() -> AwardQso {
    let mut q = qso("K1ABC", 20261201, 123400, "", "SSB");
    q.base.set_freq(14_250_000);
    q
}

fn form(body: &[u8]) -> Vec<(String, String)> {
    std::str::from_utf8(body)
        .unwrap()
        .split('&')
        .map(|kv| {
            let (k, v) = kv.split_once('=').unwrap();
            let mut d = vec![0u8; v.len()];
            let n = url_decode(v.as_bytes(), &mut d).unwrap();
            (k.to_string(), String::from_utf8(d[..n].to_vec()).unwrap())
        })
        .collect()
}

#[test]
fn url_encoding_round_trips_every_byte() {
    let all: Vec<u8> = (0..=255).collect();
    let mut e = vec![0u8; 1024];
    let n = url_encode(&all, &mut e).unwrap();
    assert!(e[..n]
        .iter()
        .all(|b| b.is_ascii_alphanumeric() || b"-_.~%+".contains(b)));
    let mut d = vec![0u8; 256];
    let m = url_decode(&e[..n], &mut d).unwrap();
    assert_eq!(&d[..m], &all[..]);
    assert_eq!(url_decode(b"%4", &mut d), None);
    assert_eq!(url_decode(b"%zz", &mut d), None);
}

#[test]
fn clublog_body_and_replies() {
    let mut out = [0u8; 2000];
    let n = clublog_realtime(
        b"op@example.com",
        SECRET.as_bytes(),
        b"N0CALL",
        b"KEY-FROM-CALLER",
        &contact(),
        &mut out,
    )
    .unwrap();
    let f = form(&out[..n]);
    let names: Vec<_> = f.iter().map(|(k, _)| k.as_str()).collect();
    assert_eq!(names, ["email", "password", "callsign", "adif", "api"]);
    assert_eq!(f[1].1, SECRET);
    let rec = Reader::new(f[3].1.as_bytes()).next_record().unwrap();
    assert_eq!(rec.base.call.as_bytes(), b"K1ABC");
    assert_eq!(rec.base.freq_hz, 14_250_000);
    assert!(f[3].1.matches("<EOR>").count() == 1, "exactly one record");
    assert_eq!(clublog_reply(200, b"QSO OK"), ClubLogReply::Ok);
    assert_eq!(
        clublog_reply(200, b"QSO Duplicate"),
        ClubLogReply::Duplicate
    );
    assert_eq!(
        clublog_reply(200, b"QSO Modified: band"),
        ClubLogReply::Modified
    );
    assert_eq!(clublog_reply(400, b"QSO Rejected"), ClubLogReply::Rejected);
    assert_eq!(clublog_reply(403, b""), ClubLogReply::Forbidden);
    assert_eq!(clublog_reply(500, b""), ClubLogReply::Retry);
    assert_eq!(clublog_reply(302, b""), ClubLogReply::Unknown);
    assert_eq!(
        clublog_realtime(b"a", b"b", b"c", b"d", &contact(), &mut out[..50]),
        None
    );
}

#[test]
fn qrz_body_and_replies() {
    let mut out = [0u8; 2000];
    let n = qrz_insert(SECRET.as_bytes(), b"N0CALL", &contact(), false, &mut out).unwrap();
    let f = form(&out[..n]);
    assert_eq!(
        f.iter().map(|(k, _)| k.as_str()).collect::<Vec<_>>(),
        ["KEY", "ACTION", "ADIF"]
    );
    assert_eq!(f[1].1, "INSERT");
    let n = qrz_insert(SECRET.as_bytes(), b"N0CALL", &contact(), true, &mut out).unwrap();
    assert!(std::str::from_utf8(&out[..n])
        .unwrap()
        .ends_with("&OPTION=REPLACE"));
    assert_eq!(
        qrz_reply(b"RESULT=OK&LOGID=130877825&COUNT=1"),
        QrzReply::Inserted { logid: 130877825 }
    );
    assert_eq!(
        qrz_reply(b"RESULT=OK&LOGIDS=130877825&COUNT=1\n"),
        QrzReply::Inserted { logid: 130877825 }
    );
    assert_eq!(
        qrz_reply(b"RESULT=REPLACE&LOGID=7&COUNT=1"),
        QrzReply::Replaced { logid: 7 }
    );
    assert_eq!(
        qrz_reply(b"RESULT=FAIL&REASON=wrong+station_callsign&COUNT=0"),
        QrzReply::Failed {
            reason: b"wrong+station_callsign"
        }
    );
    assert_eq!(qrz_reply(b"<html>"), QrzReply::Unknown);
    assert!(USER_AGENT.starts_with("ShackBox/"));
}

#[test]
fn eqsl_body() {
    let mut out = [0u8; 3000];
    let n = eqsl_import(b"N0CALL", SECRET.as_bytes(), &contact(), &mut out).unwrap();
    let f = form(&out[..n]);
    assert_eq!(f.len(), 1);
    assert_eq!(f[0].0, "ADIFData");
    let data = &f[0].1;
    assert!(data.contains("<EQSL_USER:6>N0CALL"));
    assert!(data.contains(&format!("<EQSL_PSWD:{}>{SECRET}", SECRET.len())));
    let rec = Reader::new(data.as_bytes()).next_record().unwrap();
    assert_eq!(rec.base.call.as_bytes(), b"K1ABC");
}

#[test]
fn redacted_bodies_never_hold_the_secret() {
    let mut out = [0u8; 3000];
    let mut red = [0u8; 3000];
    let bodies: Vec<Vec<u8>> = vec![
        {
            let n = clublog_realtime(
                b"op@example.com",
                SECRET.as_bytes(),
                b"N0CALL",
                SECRET.as_bytes(),
                &contact(),
                &mut out,
            )
            .unwrap();
            out[..n].to_vec()
        },
        {
            let n = qrz_insert(SECRET.as_bytes(), b"N0CALL", &contact(), false, &mut out).unwrap();
            out[..n].to_vec()
        },
        {
            let n = eqsl_import(b"N0CALL", SECRET.as_bytes(), &contact(), &mut out).unwrap();
            out[..n].to_vec()
        },
        {
            let n = lotw::query(b"n0call", SECRET.as_bytes(), b"", &mut out).unwrap();
            out[..n].to_vec()
        },
    ];
    let mut enc = [0u8; 100];
    let en = url_encode(SECRET.as_bytes(), &mut enc).unwrap();
    for body in bodies {
        let n = redact(&body, &mut red).unwrap();
        let r = std::str::from_utf8(&red[..n]).unwrap();
        assert!(
            !r.contains(SECRET) && !r.contains(std::str::from_utf8(&enc[..en]).unwrap()),
            "{r}"
        );
        assert!(r.contains("=***"));
    }
    // Other values are kept.
    let n = redact(b"login=n0call&password=x&qso_query=1", &mut red).unwrap();
    assert_eq!(&red[..n], b"login=n0call&password=***&qso_query=1");
}

// ------------------------------------------------------------- SHA-256

#[test]
fn sha256_standard_vectors() {
    // FIPS 180-4 examples (also in RFC 6234).
    assert_eq!(
        hex(&sha256(b"abc")),
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
    );
    assert_eq!(
        hex(&sha256(b"")),
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"
    );
    assert_eq!(
        hex(&sha256(
            b"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"
        )),
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"
    );
    let mut s = Sha256::new();
    for _ in 0..1000 {
        s.update(&[b'a'; 1000]);
    }
    assert_eq!(
        hex(&s.finish()),
        "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"
    );
    // Fed in odd pieces it gives the same answer.
    let data: Vec<u8> = (0..300u32).map(|i| (i * 7) as u8).collect();
    let whole = sha256(&data);
    for step in [1, 3, 63, 64, 65] {
        let mut s = Sha256::new();
        for c in data.chunks(step) {
            s.update(c);
        }
        assert_eq!(s.finish(), whole);
    }
}

#[test]
fn hmac_rfc4231_vectors() {
    // Test cases 1, 2 and 6 of RFC 4231.
    assert_eq!(
        hex(&hmac(&[0x0b; 20], &[b"Hi There"])),
        "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7"
    );
    assert_eq!(
        hex(&hmac(b"Jefe", &[b"what do ya want ", b"for nothing?"])),
        "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"
    );
    assert_eq!(
        hex(&hmac(
            &[0xaa; 131],
            &[b"Test Using Larger Than Block-Size Key - Hash Key First"]
        )),
        "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54"
    );
}

// ------------------------------------------------------- companion frames

const RADIO_ID: [u8; 8] = *b"RADIO001";
const PC_ID: [u8; 8] = *b"SHACKPC1";
const RN: [u8; 16] = [1; 16];
const PN: [u8; 16] = [2; 16];

#[test]
fn frames_round_trip_and_any_change_is_caught() {
    let key = [7u8; 32];
    let mut buf = [0u8; 200];
    let payload = Offer {
        first: 1,
        last: 99,
        pending: 12,
    }
    .to_bytes();
    let n = encode(Kind::Offer, 5, &payload, Some(&key), &mut buf).unwrap();
    let (f, used) = decode(&buf[..n], Some(&key)).unwrap();
    assert_eq!(used, n);
    assert_eq!((f.kind, f.seq, f.authenticated), (Kind::Offer, 5, true));
    assert_eq!(
        Offer::parse(f.payload),
        Some(Offer {
            first: 1,
            last: 99,
            pending: 12
        })
    );
    // Every single flipped bit is refused.
    for i in 0..n {
        for bit in 0..8 {
            let mut b = buf;
            b[i] ^= 1 << bit;
            assert!(decode(&b[..n], Some(&key)).is_err(), "byte {i} bit {bit}");
        }
    }
    // Every cut asks for more bytes.
    for cut in 0..n {
        assert_eq!(
            decode(&buf[..cut], Some(&key)),
            Err(FrameError::NeedMore),
            "cut {cut}"
        );
    }
    // The wrong key, or no key, is refused.
    assert_eq!(decode(&buf[..n], Some(&[8u8; 32])), Err(FrameError::BadTag));
    assert_eq!(decode(&buf[..n], None), Err(FrameError::NoSession));
    // Two frames back to back.
    let m = encode(Kind::Done, 6, &[], Some(&key), &mut buf[n..]).unwrap();
    let (f2, used2) = decode(&buf[n..n + m], Some(&key)).unwrap();
    assert_eq!((f2.kind, used2), (Kind::Done, m));
}

#[test]
fn only_handshake_frames_travel_without_a_session() {
    let mut buf = [0u8; 200];
    let h = Hello {
        radio_id: RADIO_ID,
        nonce: RN,
        paired: false,
    };
    let n = encode(Kind::Hello, 0, &h.to_bytes(), None, &mut buf).unwrap();
    let (f, _) = decode(&buf[..n], None).unwrap();
    assert_eq!(Hello::parse(f.payload), Some(h));
    // Contacts may not be sent unauthenticated...
    let n = encode(Kind::Records, 1, &[0; 8], None, &mut buf).unwrap();
    assert_eq!(decode(&buf[..n], None), Err(FrameError::NoSession));
    // ...and once a session is open, nothing unauthenticated is taken.
    let n = encode(Kind::Hello, 0, &h.to_bytes(), None, &mut buf).unwrap();
    assert_eq!(
        decode(&buf[..n], Some(&[1; 32])),
        Err(FrameError::NoSession)
    );
    assert_eq!(
        encode(
            Kind::Records,
            1,
            &[0; MAX_PAYLOAD + 1],
            None,
            &mut [0u8; 5000]
        ),
        Err(FrameError::TooBig)
    );
    assert_eq!(
        encode(Kind::Done, 1, &[], None, &mut buf[..HEAD + TAG - 1]),
        Err(FrameError::TooBig)
    );
}

#[test]
fn pairing_then_a_later_session_then_a_sync() {
    let code = b"482916";
    // Pairing: the PC proves the code; both derive the same key.
    let proof = pair_proof(code, &RN, &PN);
    let claim = Claim {
        pc_id: PC_ID,
        nonce: PN,
        proof,
    };
    let mut buf = [0u8; 200];
    let n = encode(Kind::Pair, 0, &claim.to_bytes(), None, &mut buf).unwrap();
    let (f, _) = decode(&buf[..n], None).unwrap();
    let got = Claim::parse(f.payload).unwrap();
    assert!(check_proof(&pair_proof(code, &RN, &got.nonce), &got.proof));
    assert!(
        !check_proof(&pair_proof(b"482917", &RN, &got.nonce), &got.proof),
        "wrong code"
    );
    let radio_key = pair_key(code, &RADIO_ID, &got.pc_id, &RN, &got.nonce);
    let pc_key = pair_key(code, &RADIO_ID, &PC_ID, &RN, &PN);
    assert_eq!(radio_key, pc_key);
    assert!(check_proof(
        &paired_proof(&pc_key, &PN),
        &paired_proof(&radio_key, &PN)
    ));
    assert_eq!(fingerprint(&radio_key), fingerprint(&pc_key));
    // Another pairing (new nonces) gives another key.
    assert_ne!(pair_key(code, &RADIO_ID, &PC_ID, &[3; 16], &PN), pc_key);

    // A later session: new nonces, proof under the pairing key.
    let (rn2, pn2) = ([9u8; 16], [10u8; 16]);
    let auth = auth_proof(&pc_key, &rn2, &pn2);
    assert!(check_proof(&auth_proof(&radio_key, &rn2, &pn2), &auth));
    assert!(!check_proof(&auth_proof(&[0; 32], &rn2, &pn2), &auth));
    let s_pc = session_key(&pc_key, &rn2, &pn2);
    let s_radio = session_key(&radio_key, &rn2, &pn2);
    assert_eq!(s_pc, s_radio);
    assert_ne!(s_pc, pc_key);

    // The sync: PC asks above its marker, the radio sends RECORDS made by
    // the export, the PC acknowledges, and sends a confirmation back.
    let log = numbered(20);
    let mut pc_rx = Receiver::new();
    let mut radio_rx = Receiver::new();
    pc_rx.open(s_pc);
    radio_rx.open(s_radio);
    let mut pc_marker = 0u32;
    let mut pc_store = vec![];
    let (mut pc_seq, mut radio_seq) = (1u32, 1u32);
    let mut wire = vec![0u8; 5000];
    loop {
        let req = Request {
            after: pc_marker,
            max_bytes: 1500,
        };
        let n = encode(
            Kind::Request,
            pc_seq,
            &req.to_bytes(),
            Some(&s_pc),
            &mut wire,
        )
        .unwrap();
        pc_seq += 1;
        let (f, _) = radio_rx.take(&wire[..n]).unwrap();
        let req = Request::parse(f.payload).unwrap();
        let mut adif = vec![0u8; req.max_bytes as usize];
        let ex = export(&log, req.after, b"N0CALL", false, &mut adif).unwrap();
        if ex.records == 0 {
            break;
        }
        let mut p = vec![0u8; MAX_PAYLOAD];
        let pl = records_payload(req.after + 1, ex.through, &adif[..ex.bytes], &mut p).unwrap();
        let n = encode(
            Kind::Records,
            radio_seq,
            &p[..pl],
            Some(&s_radio),
            &mut wire,
        )
        .unwrap();
        radio_seq += 1;
        let (f, _) = pc_rx.take(&wire[..n]).unwrap();
        let (_, last, text) = parse_records(f.payload).unwrap();
        pc_store.extend(ids(text));
        pc_marker = last;
        let n = encode(
            Kind::Ack,
            pc_seq,
            &ack_payload(last),
            Some(&s_pc),
            &mut wire,
        )
        .unwrap();
        pc_seq += 1;
        let (f, _) = radio_rx.take(&wire[..n]).unwrap();
        assert_eq!(parse_ack(f.payload), Some(last));
    }
    assert_eq!(pc_store, (1..=20).collect::<Vec<_>>());
    let mut p = [0u8; 100];
    let pl = confirm_payload(&[(3, QSL_LOTW), (17, QSL_LOTW)], &mut p).unwrap();
    let n = encode(Kind::Confirm, pc_seq, &p[..pl], Some(&s_pc), &mut wire).unwrap();
    let (f, _) = radio_rx.take(&wire[..n]).unwrap();
    assert_eq!(
        parse_confirm(f.payload).unwrap().collect::<Vec<_>>(),
        [(3, QSL_LOTW), (17, QSL_LOTW)]
    );
    // The same frame again is a replay.
    assert_eq!(radio_rx.take(&wire[..n]), Err(FrameError::Replay));
}

#[test]
fn payload_parsers_refuse_wrong_lengths() {
    assert_eq!(Hello::parse(&[0; 24]), None);
    assert_eq!(Claim::parse(&[0; 41]), None);
    assert_eq!(Offer::parse(&[0; 11]), None);
    assert_eq!(Request::parse(&[0; 7]), None);
    assert_eq!(parse_ack(&[0; 3]), None);
    assert!(parse_confirm(&[2, 0, 0, 0, 1, 2]).is_none());
    assert!(parse_confirm(&[]).is_none());
    assert_eq!(
        parse_records(&[0, 0, 0, 2, 0, 0, 0, 1]),
        None,
        "first above last"
    );
    assert_eq!(
        records_payload(1, 2, &[0; MAX_PAYLOAD], &mut [0u8; 5000]),
        None
    );
    assert_eq!(confirm_payload(&[(0, 0); 256], &mut [0u8; 2000]), None);
}

#[test]
fn random_frames_never_panic() {
    let mut seed = 0xdead_beefu32;
    let mut rnd = || {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        seed
    };
    let key = [3u8; 32];
    let mut buf = [0u8; 100];
    let n = encode(Kind::Ack, 1, &ack_payload(5), Some(&key), &mut buf).unwrap();
    for _ in 0..20000 {
        let mut b = buf;
        for _ in 0..(rnd() % 4 + 1) {
            b[rnd() as usize % n] = rnd() as u8;
        }
        let _ = decode(&b[..(rnd() as usize % (n + 1))], Some(&key));
        let _ = decode(&b[..n], None);
    }
}

#[test]
fn day_numbers_match_pythons_datetime() {
    use awards::time::{days, minutes};
    // (date - 1970-01-01).days from Python's datetime.
    for (y, m, d, want) in [
        (1970, 1, 1, 0),
        (2000, 2, 29, 11016),
        (2026, 12, 18, 20805),
        (2100, 3, 1, 47541),
        (1900, 1, 1, -25567),
    ] {
        assert_eq!(days(y, m, d), want, "{y}-{m}-{d}");
    }
    assert_eq!(minutes(20261202, 1500) - minutes(20261201, 235000), 25);
}
