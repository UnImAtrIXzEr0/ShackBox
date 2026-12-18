use xara_phy::fx::F64Ext;
pub(crate) const NO_SNR: f32 = 1e35;

pub(crate) fn rint(x: f64) -> i64 {
    x.fround_ties_even() as i64
}

pub(crate) fn dec1(x: f32) -> f64 {
    (f64::from(x) * 10.0).fround() / 10.0
}
