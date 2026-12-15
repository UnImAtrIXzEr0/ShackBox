//! `mapbake in.osm out.o7m LAT LON RADIUS_KM [STEP_E6]`
//!
//! Bakes an OpenStreetMap XML extract (e.g. from the Overpass API or JOSM)
//! into a map file for the radio's SD card. The data is (c) OpenStreetMap
//! contributors, ODbL.

use mapbake::{bake, Area, Osm};

fn main() {
    let a: Vec<String> = std::env::args().collect();
    if a.len() < 6 {
        eprintln!("usage: mapbake in.osm out.o7m LAT LON RADIUS_KM [STEP_E6]");
        std::process::exit(2);
    }
    let num = |i: usize| -> f64 {
        a[i].parse().unwrap_or_else(|_| {
            eprintln!("not a number: {}", a[i]);
            std::process::exit(2)
        })
    };
    let xml = std::fs::read_to_string(&a[1]).unwrap_or_else(|e| {
        eprintln!("{}: {e}", a[1]);
        std::process::exit(1)
    });
    let area = Area::around(num(3), num(4), num(5) * 1000.0);
    let step = a.get(6).and_then(|s| s.parse().ok());
    match bake(&Osm::parse(&xml), area, step) {
        Ok(bytes) => {
            if let Err(e) = std::fs::write(&a[2], &bytes) {
                eprintln!("{}: {e}", a[2]);
                std::process::exit(1);
            }
            println!("{}: {} bytes. Show \"(c) OpenStreetMap contributors\" with this map.", a[2], bytes.len());
        }
        Err(e) => {
            eprintln!("nothing baked: {e:?}");
            std::process::exit(1);
        }
    }
}
