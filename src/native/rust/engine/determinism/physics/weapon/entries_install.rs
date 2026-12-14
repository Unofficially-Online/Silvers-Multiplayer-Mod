//! The two Move entries and the creation plus Move pair use the same installation protocol.
use x4::c::CVar;
use x4::{Address, gate, image, os, patch};

/// A pair of C-visible entries with one ownership bit per entry.
pub struct Entries {
    /// Bit mask the gate checks, also writable by the C tests.
    pub installed: &'static CVar<i32>,
    /// Result of the most recent nonempty restore.
    pub restored: &'static CVar<i32>,
    /// The 9.00 entry RVAs in installation order.
    pub sites: [u32; 2],
    /// X4's original target for each entry.
    pub original: fn(usize) -> Address,
    /// The address the C ownership checks compare against.
    pub wrapper: fn(usize) -> Address,
}

/// Build a zero-terminated Windows module name from its ASCII spelling.
const fn wide<const N: usize>(bytes: &[u8; N]) -> [u16; N] {
    let mut result = [0; N];
    let mut i = 0;
    while i < N {
        result[i] = bytes[i] as u16;
        i += 1;
    }
    result
}

/// The two older modules patch the same entries. Query them in boot order.
pub fn conflict() -> bool {
    os::module_loaded(&wide(b"x4lan_fixedtick_64.dll\0")) || os::module_loaded(&wide(b"x4mp_combat.dll\0"))
}

/// The active MoveWorker in an admitted frame, with the checks repeated on each fallback.
pub fn in_frame() -> bool {
    gate::active() && gate::boot_phase() == 3 && gate::on_frame_thread()
}

impl Entries {
    /// Read the current pointer directly as X4's vtable is mapped in the running image.
    fn target(&self, index: usize) -> Address {
        image::address(self.sites[index]).load_plain()
    }

    /// Change one pointer only if the expected owner still has it.
    pub fn swap(&self, index: usize, expected: Address, value: Address) -> bool {
        patch::swap_entry(image::address(self.sites[index]), expected, value)
    }

    /// Check only the bits still installed, in site order.
    pub fn owned(&self) -> bool {
        (0..2).all(|i| self.installed.get() & (1 << i) == 0 || self.target(i) == (self.wrapper)(i))
    }

    /// Restore each entry independently and retain any bit that failed to swap.
    pub fn restore(&self) {
        if self.installed.get() == 0 {
            return;
        }
        for i in 0..2 {
            let bit = 1 << i;
            if self.installed.get() & bit != 0 && self.swap(i, (self.wrapper)(i), (self.original)(i)) {
                self.installed.set(self.installed.get() & !bit);
            }
        }
        self.restored.set(i32::from(self.installed.get() == 0));
    }

    /// Verify both entries before the first swap and roll back on either failure.
    pub fn install(&self) -> bool {
        if (0..2).any(|i| self.target(i) != (self.original)(i)) {
            return false;
        }
        for i in 0..2 {
            if !self.swap(i, (self.original)(i), (self.wrapper)(i)) {
                self.restore();
                return false;
            }
            self.installed.set(self.installed.get() | (1 << i));
        }
        true
    }
}
