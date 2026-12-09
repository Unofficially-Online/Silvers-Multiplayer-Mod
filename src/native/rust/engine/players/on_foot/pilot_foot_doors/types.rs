//! Foot doors' own numbers: the near page's layout, the slots, the transform, and the last trigger's answer.
use x4::{Address, Cell};

/// The near page's size (pilot_stock_view's PVIEW_PAGE: pilot_slots' page).
pub const PAGE_BYTES: usize = 4096;
/// Where the entry's jump to the wrapper sits on pilot_slots' page, after the figure's (PFDOOR_STUB).
pub const STUB: u32 = 0xf80;
/// Where the trampoline sits: X4's first instruction, then a jump to the rest (PFDOOR_TRAMPOLINE).
pub const TRAMPOLINE: u32 = 0xfa0;
/// The bytes of the entry's first instruction, which the jump replaces.
pub const HEAD_BYTES: usize = 5;
/// The last slot (pilot_inputs' PILOT_SLOTS; the Rust name differs, FAQ S30).
pub const LAST_SLOT: u32 = 8;
/// The floats X4's box record holds: half sizes [0..2], centre [4..6], radius [12], height [13].
pub const BOX_FLOATS: usize = 14;
/// The floats of a transform (pftr_identity's and GetTransformRelativeTo's matrix).
pub const MATRIX_FLOATS: usize = 16;

/// A 16-byte aligned transform, as C's `__attribute__((aligned(16))) float m[16]`; C reads its first three floats
/// as the player's place.
#[repr(C, align(16))]
pub struct Matrix {
    /// The sixteen floats.
    pub m: [f32; MATRIX_FLOATS],
}

/// The last trigger's answer, kept for the rest of that tick's walk of it (C: pfdoor_kept; main thread).
#[repr(C)]
pub struct Kept {
    /// The component the trigger belongs to.
    pub component: Cell<Address>,
    /// The trigger.
    pub trigger: Cell<Address>,
    /// The tick of the answer (stats.issued).
    pub tick: Cell<u64>,
    /// 1 when a walking slot's player stood at the trigger.
    pub present: Cell<i32>,
    /// 1 when the record holds an answer.
    pub valid: Cell<i32>,
}
x4::cell_struct!(Kept { component, trigger, tick, present, valid });

impl Kept {
    /// A cleared record (a static's initial value).
    pub const fn new() -> Self {
        Self {
            component: Cell::new(Address::NULL),
            trigger: Cell::new(Address::NULL),
            tick: Cell::new(0),
            present: Cell::new(0),
            valid: Cell::new(0),
        }
    }

    /// Zero every field (C's memset of pfdoor_last at install).
    pub fn clear(&self) {
        self.component.set(Address::NULL);
        self.trigger.set(Address::NULL);
        self.tick.set(0);
        self.present.set(0);
        self.valid.set(0);
    }
}
