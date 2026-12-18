#![allow(dead_code)]

use awards::table::{Entity, Key, PrefixTable};
use awards::AwardQso;

/// A small table written for these tests. The ADIF entity codes (1
/// Canada, 6 Alaska, 110 Hawaii, 223 England, 230 Germany, 291 United
/// States) are from the ADIF 3.1.6 DXCC enumeration; the zones and
/// prefixes are approximate and only for the tests (the code under test
/// does not depend on them being right). "Testland" (900) is made up.
pub const TABLE: &str = "\
# ShackBox test prefix table
E 291 NA 5 8 United States
P K W N AA AB AC AD AE AF AG AI AJ AK
P W6@3,6 K6@3,6 N6@3,6 W7@3,6
C N0CALL@4
E 6 NA 1 1 Alaska
P KL AL7 KL7
E 110 OC 31 61 Hawaii
P KH6 AH6 KH7
E 1 NA 5 9 Canada
P VE VA VO VY
P VY0@2,4
E 223 EU 14 27 England
P G M 2E
E 230 EU 14 28 Germany
P DL DA DB DC DD DE DF DG DH DJ DK DM DN DO DP DQ DR
E 900 AF 35 47 Testland
P 9Z
C 9Z9ZZ@36,48
E 0 NA 5 8 Not an entity (test)
P 4U1UN
";

/// Load `text` with arrays sized by `count`, leaked for the test's length.
pub fn load(text: &'static str) -> PrefixTable<'static> {
    let (e, k) = PrefixTable::count(text.as_bytes());
    let ents: &'static mut [Entity] = Box::leak(vec![Entity::default(); e].into_boxed_slice());
    let keys: &'static mut [Key] = Box::leak(vec![Key::default(); k].into_boxed_slice());
    PrefixTable::load(text.as_bytes(), ents, keys).expect("table loads")
}

pub fn table() -> PrefixTable<'static> {
    load(TABLE)
}

/// A contact. `band` is an ADIF band name.
pub fn qso(call: &str, date: u32, time: u32, band: &str, mode: &str) -> AwardQso {
    let mut q = AwardQso::new();
    q.base.call.set_upper(call.as_bytes());
    q.base.date = date;
    q.base.time = time;
    q.base.band.set_upper(band.as_bytes());
    q.base.mode.set_upper(mode.as_bytes());
    q
}
