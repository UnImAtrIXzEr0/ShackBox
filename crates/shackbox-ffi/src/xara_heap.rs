//! The heap XARA's modem allocates from on the radio (ShackBox).
//!
//! XARA (`crates/xara-phy`, `crates/xara-arq`) uses `alloc`; nothing else
//! in this library does. On the radio (`target_os = "none"`) this file
//! makes [`Arena`] the global allocator, over memory the firmware lends
//! with `sbx_xara_heap()`: until it does, every allocation fails, and the
//! XARA C interface refuses to start without it. On a PC the system
//! allocator is used and [`Arena`] is only tested.
//!
//! First fit over an address-ordered free list, neighbours merged on free:
//! simple and checked against a model in the tests below. Every block
//! carries a two-word header (where the block starts and how long it is)
//! just before the pointer handed out.
//!
//! **Out of memory:** Rust's `alloc` cannot report a failed allocation to
//! the code that asked; it calls the panic handler, which on the radio
//! stops in a loop. Lend at least `SBX_XARA_HEAP_MIN` bytes (measured
//! high-water plus margin, see `xara_if`).

use core::alloc::Layout;
use core::ptr;

/// Free block: where the next one is and how long this one is.
#[repr(C)]
struct Free {
    size: usize,
    next: *mut Free,
}

const WORD: usize = core::mem::size_of::<usize>();
/// Header before each payload: block start, block size.
const HDR: usize = 2 * WORD;
/// Every block starts and ends on this.
const GRAIN: usize = 2 * WORD;
const MIN_BLOCK: usize = if core::mem::size_of::<Free>() > GRAIN { core::mem::size_of::<Free>() } else { GRAIN };

fn align_up(x: usize, a: usize) -> usize {
    (x + a - 1) & !(a - 1)
}

/// A heap over one span of memory.
pub struct Arena {
    head: *mut Free,
    used: usize,
    peak: usize,
    size: usize,
}

impl Arena {
    pub const fn empty() -> Self {
        Self { head: ptr::null_mut(), used: 0, peak: 0, size: 0 }
    }

    /// Takes `len` bytes at `base` as the whole heap (anything allocated
    /// before is forgotten).
    ///
    /// # Safety
    /// The span must be valid, writable, unused by anything else for as
    /// long as this arena hands out memory from it.
    pub unsafe fn init(&mut self, base: *mut u8, len: usize) {
        let start = align_up(base as usize, GRAIN);
        let end = (base as usize + len) & !(GRAIN - 1);
        *self = Self::empty();
        if end >= start + MIN_BLOCK {
            let f = start as *mut Free;
            // SAFETY: inside the caller's span, aligned to GRAIN.
            unsafe { f.write(Free { size: end - start, next: ptr::null_mut() }) };
            self.head = f;
            self.size = end - start;
        }
    }

    pub fn used(&self) -> usize {
        self.used
    }

    pub fn peak(&self) -> usize {
        self.peak
    }

    pub fn size(&self) -> usize {
        self.size
    }

    /// Null when nothing fits.
    ///
    /// # Safety
    /// The arena must have been set up with [`Arena::init`] (or be empty).
    pub unsafe fn alloc(&mut self, layout: Layout) -> *mut u8 {
        let align = layout.align().max(GRAIN);
        let need = layout.size().max(1);
        let mut prev: *mut Free = ptr::null_mut();
        let mut cur = self.head;
        while !cur.is_null() {
            let b = cur as usize;
            // SAFETY: every list node is a Free written by this arena.
            let (size, next) = unsafe { ((*cur).size, (*cur).next) };
            let p = align_up(b + HDR, align);
            let end = align_up(p + need, GRAIN);
            if end <= b + size {
                let rest = b + size - end;
                let (taken, link) = if rest >= MIN_BLOCK {
                    let r = end as *mut Free;
                    // SAFETY: the remainder lies inside this free block.
                    unsafe { r.write(Free { size: rest, next }) };
                    (end - b, r)
                } else {
                    (size, next)
                };
                if prev.is_null() {
                    self.head = link;
                } else {
                    // SAFETY: prev is a live list node.
                    unsafe { (*prev).next = link };
                }
                let h = (p - HDR) as *mut usize;
                // SAFETY: the header lies between b and p, inside the block.
                unsafe {
                    h.write(b);
                    h.add(1).write(taken);
                }
                self.used += taken;
                self.peak = self.peak.max(self.used);
                return p as *mut u8;
            }
            prev = cur;
            cur = next;
        }
        ptr::null_mut()
    }

    /// # Safety
    /// `p` must have come from [`Arena::alloc`] on this arena and not been
    /// freed since.
    pub unsafe fn dealloc(&mut self, p: *mut u8) {
        let h = (p as usize - HDR) as *const usize;
        // SAFETY: alloc wrote the header just before p.
        let (start, size) = unsafe { (h.read(), h.add(1).read()) };
        self.used -= size;
        let blk = start as *mut Free;
        let mut prev: *mut Free = ptr::null_mut();
        let mut cur = self.head;
        while !cur.is_null() && (cur as usize) < start {
            prev = cur;
            // SAFETY: cur is a live list node.
            cur = unsafe { (*cur).next };
        }
        // SAFETY: blk is the freed block; prev and cur are live nodes or null.
        unsafe {
            blk.write(Free { size, next: cur });
            if !cur.is_null() && start + size == cur as usize {
                (*blk).size += (*cur).size;
                (*blk).next = (*cur).next;
            }
            if prev.is_null() {
                self.head = blk;
            } else if prev as usize + (*prev).size == start {
                (*prev).size += (*blk).size;
                (*prev).next = (*blk).next;
            } else {
                (*prev).next = blk;
            }
        }
    }

    /// Free bytes in the list, and how many pieces (for tests).
    pub fn free_bytes(&self) -> (usize, usize) {
        let (mut bytes, mut n, mut cur) = (0, 0, self.head);
        while !cur.is_null() {
            // SAFETY: list nodes are live.
            unsafe {
                bytes += (*cur).size;
                cur = (*cur).next;
            }
            n += 1;
        }
        (bytes, n)
    }
}

#[cfg(target_os = "none")]
mod global {
    use super::Arena;
    use core::alloc::{GlobalAlloc, Layout};
    use core::cell::UnsafeCell;

    pub struct XaraAlloc(pub UnsafeCell<Arena>);
    // SAFETY: the library runs from one task and never allocates from an
    // interrupt (see lib.rs).
    unsafe impl Sync for XaraAlloc {}

    // SAFETY: Arena hands out non-overlapping blocks of the requested
    // size and alignment, or null.
    unsafe impl GlobalAlloc for XaraAlloc {
        unsafe fn alloc(&self, layout: Layout) -> *mut u8 {
            // SAFETY: single task, no re-entry.
            unsafe { (*self.0.get()).alloc(layout) }
        }

        unsafe fn dealloc(&self, p: *mut u8, _: Layout) {
            // SAFETY: as above; p came from alloc.
            unsafe { (*self.0.get()).dealloc(p) }
        }
    }

    #[global_allocator]
    pub static HEAP: XaraAlloc = XaraAlloc(UnsafeCell::new(Arena::empty()));
}

/// Lends `len` bytes at `mem` to the global heap (radio only). Everything
/// allocated before is forgotten, so call it once, before the XARA
/// session starts.
///
/// # Safety
/// As [`Arena::init`].
#[cfg(target_os = "none")]
pub(crate) unsafe fn lend(mem: *mut u8, len: usize) -> bool {
    // SAFETY: single task; the caller vouches for the span.
    unsafe { (*global::HEAP.0.get()).init(mem, len) };
    // SAFETY: as above.
    unsafe { (*global::HEAP.0.get()).size() > 0 }
}

/// Bytes used now and at most, and the heap's size (radio only; zeros on a
/// PC).
pub(crate) fn stats() -> (usize, usize, usize) {
    #[cfg(target_os = "none")]
    {
        // SAFETY: single task.
        let a = unsafe { &*global::HEAP.0.get() };
        (a.used(), a.peak(), a.size())
    }
    #[cfg(not(target_os = "none"))]
    {
        (0, 0, 0)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    struct Rng(u64);
    impl Rng {
        fn next(&mut self) -> u64 {
            self.0 ^= self.0 << 13;
            self.0 ^= self.0 >> 7;
            self.0 ^= self.0 << 17;
            self.0
        }
    }

    fn arena(buf: &mut [u64]) -> Arena {
        let mut a = Arena::empty();
        // SAFETY: the buffer outlives the arena in each test.
        unsafe { a.init(buf.as_mut_ptr().cast(), core::mem::size_of_val(buf)) };
        a
    }

    #[test]
    fn random_allocations_never_overlap_and_all_memory_comes_back() {
        let mut buf = vec![0u64; 1 << 15];
        let lo = buf.as_ptr() as usize;
        let hi = lo + buf.len() * 8;
        let mut a = arena(&mut buf);
        let whole = a.free_bytes();
        assert_eq!(whole.1, 1);
        let mut live: Vec<(usize, usize, u8)> = Vec::new();
        let mut rng = Rng(7);
        for step in 0..20_000u32 {
            if live.len() < 40 && !rng.next().is_multiple_of(3) {
                let size = (rng.next() % 3000) as usize + 1;
                let align = 1usize << (rng.next() % 7);
                let layout = Layout::from_size_align(size, align).unwrap();
                // SAFETY: arena set up above.
                let p = unsafe { a.alloc(layout) } as usize;
                if p == 0 {
                    continue;
                }
                assert_eq!(p % align, 0);
                assert!(p >= lo && p + size <= hi);
                for &(q, n, _) in &live {
                    assert!(p + size <= q || q + n <= p, "step {step}: overlap");
                }
                let tag = (step % 251) as u8;
                // SAFETY: just allocated, inside the buffer.
                unsafe { core::ptr::write_bytes(p as *mut u8, tag, size) };
                live.push((p, size, tag));
            } else if !live.is_empty() {
                let i = (rng.next() as usize) % live.len();
                let (p, n, tag) = live.swap_remove(i);
                // SAFETY: still allocated.
                let s = unsafe { core::slice::from_raw_parts(p as *const u8, n) };
                assert!(s.iter().all(|&b| b == tag), "step {step}: block overwritten");
                // SAFETY: came from alloc.
                unsafe { a.dealloc(p as *mut u8) };
            }
        }
        for (p, _, _) in live.drain(..) {
            // SAFETY: came from alloc.
            unsafe { a.dealloc(p as *mut u8) };
        }
        assert_eq!(a.used(), 0);
        assert_eq!(a.free_bytes(), whole, "all freed memory merges back into one block");
        assert!(a.peak() > 0 && a.peak() <= a.size());
    }

    #[test]
    fn full_heap_returns_null_then_recovers() {
        // Room for three 1000-byte blocks with their headers, not four.
        let mut buf = vec![0u64; 448];
        let mut a = arena(&mut buf);
        let big = Layout::from_size_align(8 * 448, 8).unwrap();
        // SAFETY: arena set up above.
        assert!(unsafe { a.alloc(big) }.is_null());
        let l = Layout::from_size_align(1000, 8).unwrap();
        // SAFETY: as above.
        let p = unsafe { a.alloc(l) };
        let q = unsafe { a.alloc(l) };
        let r = unsafe { a.alloc(l) };
        assert!(!p.is_null() && !q.is_null() && !r.is_null());
        assert!(unsafe { a.alloc(l) }.is_null());
        // SAFETY: came from alloc.
        unsafe { a.dealloc(q) };
        assert!(!unsafe { a.alloc(l) }.is_null(), "a freed hole is reused");
    }

    #[test]
    fn an_empty_arena_gives_nothing() {
        let mut a = Arena::empty();
        // SAFETY: empty arena.
        assert!(unsafe { a.alloc(Layout::from_size_align(1, 1).unwrap()) }.is_null());
        let mut tiny = [0u64; 1];
        let a = arena(&mut tiny);
        assert_eq!(a.size(), 0);
    }
}
