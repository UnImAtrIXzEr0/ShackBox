//! Float functions for `no_std` (ShackBox port; not in XARA). XARA called
//! `std`'s `f64::sin` and friends; `core` has no such methods, so the port
//! calls these, which use `libm` on every target (PC tests included), so
//! the radio and the PC compute the same numbers. They are named with an
//! `f` in front (`x.fsin()`) so they never clash with `std`'s methods.
//!
//! `libm` and the C library may differ in the last bit of a result;
//! `sqrt`, `floor`, `ceil`, `round`, `trunc` and `rint` are exact in both.

pub trait F64Ext: Sized {
    fn fsin(self) -> f64;
    fn fcos(self) -> f64;
    fn ftan(self) -> f64;
    fn fsin_cos(self) -> (f64, f64);
    fn fasin(self) -> f64;
    fn facos(self) -> f64;
    fn fatan(self) -> f64;
    fn fatan2(self, x: f64) -> f64;
    fn fsqrt(self) -> f64;
    fn fcbrt(self) -> f64;
    fn fhypot(self, o: f64) -> f64;
    fn fexp(self) -> f64;
    fn fexp2(self) -> f64;
    fn fln(self) -> f64;
    fn flog10(self) -> f64;
    fn flog2(self) -> f64;
    fn fpowf(self, e: f64) -> f64;
    fn fpowi(self, e: i32) -> f64;
    fn ffloor(self) -> f64;
    fn fceil(self) -> f64;
    fn fround(self) -> f64;
    fn fround_ties_even(self) -> f64;
    fn ftrunc(self) -> f64;
    fn ffract(self) -> f64;
    fn frem_euclid(self, m: f64) -> f64;
    fn ftanh(self) -> f64;
    fn fmul_add(self, a: f64, b: f64) -> f64;
}

impl F64Ext for f64 {
    fn fsin(self) -> f64 {
        libm::sin(self)
    }
    fn fcos(self) -> f64 {
        libm::cos(self)
    }
    fn ftan(self) -> f64 {
        libm::tan(self)
    }
    fn fsin_cos(self) -> (f64, f64) {
        libm::sincos(self)
    }
    fn fasin(self) -> f64 {
        libm::asin(self)
    }
    fn facos(self) -> f64 {
        libm::acos(self)
    }
    fn fatan(self) -> f64 {
        libm::atan(self)
    }
    fn fatan2(self, x: f64) -> f64 {
        libm::atan2(self, x)
    }
    fn fsqrt(self) -> f64 {
        libm::sqrt(self)
    }
    fn fcbrt(self) -> f64 {
        libm::cbrt(self)
    }
    fn fhypot(self, o: f64) -> f64 {
        libm::hypot(self, o)
    }
    fn fexp(self) -> f64 {
        libm::exp(self)
    }
    fn fexp2(self) -> f64 {
        libm::exp2(self)
    }
    fn fln(self) -> f64 {
        libm::log(self)
    }
    fn flog10(self) -> f64 {
        libm::log10(self)
    }
    fn flog2(self) -> f64 {
        libm::log2(self)
    }
    fn fpowf(self, e: f64) -> f64 {
        libm::pow(self, e)
    }
    /// Square and multiply, reciprocal last: the order of compiler-rt's
    /// `__powidf2`, which `std`'s `powi` calls, so results are the same.
    fn fpowi(self, e: i32) -> f64 {
        let mut a = self;
        let mut b = e;
        let mut r = 1.0;
        loop {
            if b & 1 != 0 {
                r *= a;
            }
            b /= 2;
            if b == 0 {
                break;
            }
            a *= a;
        }
        if e < 0 { 1.0 / r } else { r }
    }
    fn ffloor(self) -> f64 {
        libm::floor(self)
    }
    fn fceil(self) -> f64 {
        libm::ceil(self)
    }
    fn fround(self) -> f64 {
        libm::round(self)
    }
    fn fround_ties_even(self) -> f64 {
        libm::rint(self)
    }
    fn ftrunc(self) -> f64 {
        libm::trunc(self)
    }
    fn ffract(self) -> f64 {
        self - libm::trunc(self)
    }
    fn frem_euclid(self, m: f64) -> f64 {
        let r = self % m;
        if r < 0.0 { r + m.abs() } else { r }
    }
    fn ftanh(self) -> f64 {
        libm::tanh(self)
    }
    fn fmul_add(self, a: f64, b: f64) -> f64 {
        libm::fma(self, a, b)
    }
}

pub trait F32Ext: Sized {
    fn fsin(self) -> f32;
    fn fcos(self) -> f32;
    fn fsqrt(self) -> f32;
    fn fexp(self) -> f32;
    fn fln(self) -> f32;
    fn flog10(self) -> f32;
    fn fpowf(self, e: f32) -> f32;
    fn ffloor(self) -> f32;
    fn fceil(self) -> f32;
    fn fround(self) -> f32;
    fn fround_ties_even(self) -> f32;
    fn ftrunc(self) -> f32;
}

impl F32Ext for f32 {
    fn fsin(self) -> f32 {
        libm::sinf(self)
    }
    fn fcos(self) -> f32 {
        libm::cosf(self)
    }
    fn fsqrt(self) -> f32 {
        libm::sqrtf(self)
    }
    fn fexp(self) -> f32 {
        libm::expf(self)
    }
    fn fln(self) -> f32 {
        libm::logf(self)
    }
    fn flog10(self) -> f32 {
        libm::log10f(self)
    }
    fn fpowf(self, e: f32) -> f32 {
        libm::powf(self, e)
    }
    fn ffloor(self) -> f32 {
        libm::floorf(self)
    }
    fn fceil(self) -> f32 {
        libm::ceilf(self)
    }
    fn fround(self) -> f32 {
        libm::roundf(self)
    }
    fn fround_ties_even(self) -> f32 {
        libm::rintf(self)
    }
    fn ftrunc(self) -> f32 {
        libm::truncf(self)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn powi_matches_repeated_products() {
        assert_eq!(2.0f64.fpowi(10), 1024.0);
        assert_eq!(2.0f64.fpowi(-2), 0.25);
        assert_eq!(1.5f64.fpowi(0), 1.0);
    }

    #[test]
    fn rounding_rules() {
        assert_eq!(2.5f64.fround(), 3.0);
        assert_eq!((-2.5f64).fround(), -3.0);
        assert_eq!(2.5f64.fround_ties_even(), 2.0);
        assert_eq!(3.5f64.fround_ties_even(), 4.0);
        assert_eq!((-7.5f64).frem_euclid(2.0), 0.5);
        assert_eq!(2.5f32.fround_ties_even(), 2.0);
    }
}
