//! A fixed-size set of small numbers.

/// A set of numbers below `32 * W`.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Bits<const W: usize>([u32; W]);

impl<const W: usize> Bits<W> {
    pub const fn new() -> Self {
        Bits([0; W])
    }

    /// Add `n`; true if it was not there before. Numbers out of range are
    /// ignored (false).
    pub fn insert(&mut self, n: usize) -> bool {
        let Some(w) = self.0.get_mut(n / 32) else {
            return false;
        };
        let m = 1u32 << (n % 32);
        let new = *w & m == 0;
        *w |= m;
        new
    }

    pub fn contains(&self, n: usize) -> bool {
        self.0.get(n / 32).is_some_and(|w| w & (1 << (n % 32)) != 0)
    }

    pub fn count(&self) -> u32 {
        self.0.iter().map(|w| w.count_ones()).sum()
    }

    pub fn clear(&mut self) {
        self.0 = [0; W];
    }
}

impl<const W: usize> Default for Bits<W> {
    fn default() -> Self {
        Self::new()
    }
}
