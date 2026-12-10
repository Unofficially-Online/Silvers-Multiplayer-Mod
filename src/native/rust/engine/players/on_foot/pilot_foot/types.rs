//! Slot 1's states, the module's replay id kinds, our own numbers and X4's function types without pointers.
use x4::c::c_char;

x4::c_enum! {
    /// Slot 1's state (C's PFOOT_SEATED .. PFOOT_POST): DOCKED and POST are seated passes off the flight controls.
    pub FootState: u32 {
        /// In its seat with X4's PlayerController.
        SEATED = 0,
        /// A replayed GET_UP waits for X4's stand-up.
        LEAVING = 1,
        /// On foot with X4's FirstPersonController.
        WALKING = 2,
        /// In its seat in a docked ship, whose PlayerController X4 replaced with its docking controller.
        DOCKED = 3,
        /// At a secondary control post of a ship, without a PlayerController.
        POST = 4,
    }
}

x4::c_enum! {
    /// Which of this module's replay ids an input id is (C's PFOOT_NONE .. PFOOT_REFUSE_ID).
    pub ReplayId: u32 {
        /// Not one of this module's.
        NONE = 0,
        /// Slot 1's walking input, replayed through X4's first-person handlers.
        WALK = 1,
        /// Mouse look: slot 1's walking input while its FIRST_PERSON context is on or it walks.
        SPLIT = 2,
        /// The first-person pick click, refused while the component-slot hooks are off.
        REFUSE = 3,
    }
}

/// The stock record's event kinds this module tells apart (pilot_stock's PSTK_* order).
pub mod kind {
    /// An input action.
    pub const ACTION: u32 = 0;
    /// An input state.
    pub const STATE: u32 = 1;
    /// An input range.
    pub const RANGE: u32 = 2;
    /// A context edge: SPACE, and FIRST_PERSON from pfoot_context.
    pub const SPACE: u32 = 3;
}

/// Ticks after a transition without the flight control check (PFOOT_GRACE; ours).
pub const GRACE_TICKS: u64 = 24;

/// A GET_UP X4 did not take (still seated) is over after this many ticks (PFOOT_LEAVE_TICKS; ours).
pub const LEAVE_TICKS: u64 = 90;

/// The bank hash's seed, "PFOOT1L" (PFOOT_DOMAIN; ours).
pub const HASH_DOMAIN: u64 = 0x0050_464f_4f54_314c;

/// FNV-1a's 64-bit prime, the bank hash's multiplier.
pub const HASH_PRIME: u64 = 0x0000_0100_0000_01b3;

/// Parents walked up from a player to find its ship: player, cockpit or room, bridge, ship (PFOOT_POST_DEPTH; ours).
pub const POST_DEPTH: u32 = 4;

/// Most nodes of X4's context request set this module walks (PFOOT_CONTEXT_WALK; ours).
pub const CONTEXT_WALK: usize = 96;

/// Most vector entries a swap looks at (ours).
pub const VECTOR_LIMIT: usize = 256;

/// Most steps of the sensitivity map's walk (ours).
pub const SENSITIVITY_STEPS: u32 = 64;

/// The diagnostic part needs this much room or writes nothing (ours).
pub const DIAG_ROOM: usize = 1024;

/// The bits of a single-precision negative zero (the bank's look values; a menu passes -0.0).
pub const NEGATIVE_ZERO_BITS: u32 = 0x8000_0000;

/// The last slot number (pilot_inputs' PILOT_SLOTS, compared with C at start).
pub const LAST_SLOT: u32 = 8;

/// X4 9.00's word at the look site: `mov rcx,[rip+disp32]; cmp byte` (PFOOT_LOOK_ORIGINAL_900).
pub const LOOK_ORIGINAL_900: u64 = 0x8005_f722_6c0d_8b48;
/// Our word there: `jmp +0x51` (eb 51) to the controller's own +0x2e0 test, the rest as X4's (PFOOT_LOOK_PATCHED_900).
pub const LOOK_PATCHED_900: u64 = 0x8005_f722_6c0d_51eb;

/// The SPACE context's record id in the stock record (the record's context ids are X4's).
pub const SPACE_RECORD_ID: u32 = 8;

/// X4's FIRST_PERSON context callback: (context, active) (pfoot_context_fn).
pub type ContextFn = extern "C" fn(i32, u8);

/// X4's first-person context refresh: (want) (d81d20).
pub type RefreshFn = extern "C" fn(c_char);

/// An X4 function without arguments (the UI's first-person on/off, the get-up request).
pub type PlainFn = extern "C" fn();
