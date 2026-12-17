//! SGP4 against the published verification cases of Vallado, Crawford,
//! Hujsak and Kelso, "Revisiting Spacetrack Report #3" (AIAA 2006-6753):
//! the element sets in `data/SGP4-VER.TLE` (each line 2 carries the start,
//! stop and step in minutes) and the reference output `data/tcppver.out`
//! (minutes since epoch, then TEME position in km and velocity in km/s).
//! See docs/PROVENANCE.md.

use sat::sgp4::{Error, Sgp4};
use sat::tle::Tle;

const TLES: &str = include_str!("data/SGP4-VER.TLE");
const OUT: &str = include_str!("data/tcppver.out");

/// Position tolerance, km (20 µm) and velocity tolerance, km/s (2 µm/s).
/// The reference is printed to 1e-8 km and 1e-9 km/s.
const POS_TOL: f64 = 2e-8;
const VEL_TOL: f64 = 2e-9;

struct Case {
    tle: Tle,
    stop: f64,
    step: f64,
}

fn cases() -> Vec<Case> {
    let lines: Vec<&str> = TLES.lines().filter(|l| !l.starts_with('#') && !l.trim().is_empty()).collect();
    let mut v = Vec::new();
    for pair in lines.chunks(2) {
        let (l1, l2) = (pair[0], pair[1]);
        assert!(l1.starts_with("1 ") && l2.starts_with("2 "), "{l1} / {l2}");
        let extra: Vec<f64> = l2[69..].split_whitespace().map(|s| s.parse().unwrap()).collect();
        // Some of these hand-edited test sets do not carry valid
        // checksums (see `checksums_of_verification_sets`).
        let tle = Tle::parse_opts(None, &l1[..69.min(l1.len())], &l2[..69], false).unwrap_or_else(|e| panic!("{e:?}: {l1}"));
        v.push(Case { tle, stop: extra[1], step: extra[2] });
    }
    v
}

/// One reference line: minutes since epoch, r (km), v (km/s).
type Point = (f64, [f64; 3], [f64; 3]);

/// (catalog, points) blocks of the reference output, in order.
fn reference() -> Vec<(u32, Vec<Point>)> {
    let mut blocks: Vec<(u32, Vec<Point>)> = Vec::new();
    for l in OUT.lines() {
        let f: Vec<&str> = l.split_whitespace().collect();
        if f.len() == 2 && f[1] == "xx" {
            blocks.push((f[0].parse().unwrap(), Vec::new()));
        } else if f.len() >= 7 {
            let n: Vec<f64> = f[..7].iter().map(|s| s.parse().unwrap()).collect();
            blocks.last_mut().unwrap().1.push((n[0], [n[1], n[2], n[3]], [n[4], n[5], n[6]]));
        }
    }
    blocks
}

#[test]
fn near_earth_matches_published_output() {
    let cases = cases();
    let refs = reference();
    assert_eq!(cases.len(), refs.len());
    let (mut n_sats, mut n_points) = (0, 0);
    let (mut max_dr, mut max_dv) = (0.0f64, 0.0f64);
    let mut deep = 0;
    for (c, (cat, pts)) in cases.iter().zip(refs.iter()) {
        assert_eq!(c.tle.catalog, *cat);
        let sat = match Sgp4::new(&c.tle) {
            Ok(s) => s,
            Err(Error::DeepSpace) => {
                assert!(1440.0 / c.tle.mean_motion >= 200.0, "{cat} refused as deep space");
                deep += 1;
                continue;
            }
            Err(e) => panic!("{cat}: {e:?}"),
        };
        n_sats += 1;
        for (t, r, v) in pts {
            let st = sat.propagate(*t).unwrap_or_else(|e| panic!("{cat} at {t}: {e:?}"));
            for k in 0..3 {
                let dr = (st.r[k] - r[k]).abs();
                let dv = (st.v[k] - v[k]).abs();
                max_dr = max_dr.max(dr);
                max_dv = max_dv.max(dv);
                assert!(dr < POS_TOL, "{cat} t={t} r[{k}] {} vs {}", st.r[k], r[k]);
                assert!(dv < VEL_TOL, "{cat} t={t} v[{k}] {} vs {}", st.v[k], v[k]);
            }
            n_points += 1;
        }
        // Where the reference stops before the case's own stop time, the
        // model reported an error at the next step: so must we.
        let last = pts.last().map_or(0.0, |p| p.0);
        if last + c.step <= c.stop + 1e-9 {
            let r = sat.propagate(last + c.step);
            assert!(r.is_err(), "{cat}: expected an error after t={last}, got {r:?}");
            println!("{cat}: error after t={last} as published: {:?}", r.err());
        }
    }
    println!("near-earth: {n_sats} satellites, {n_points} points, max |dr| {max_dr:.3e} km, max |dv| {max_dv:.3e} km/s; deep space refused: {deep}");
    assert!(n_sats >= 8);
}

#[test]
fn checksums_of_verification_sets() {
    // Report which published test sets have valid column-69 checksums
    // (they were edited by hand for the paper); the checker must accept
    // the valid ones and reject only with Checksum.
    let lines: Vec<&str> = TLES.lines().filter(|l| !l.starts_with('#') && !l.trim().is_empty()).collect();
    let (mut good, mut bad) = (0, 0);
    for pair in lines.chunks(2) {
        match Tle::parse(&pair[0][..69.min(pair[0].len())], &pair[1][..69]) {
            Ok(_) => good += 1,
            Err(sat::TleError::Checksum) => bad += 1,
            Err(e) => panic!("{e:?} for {}", pair[0]),
        }
    }
    println!("verification sets: {good} with valid checksums, {bad} without");
    assert!(good > 0);
}
