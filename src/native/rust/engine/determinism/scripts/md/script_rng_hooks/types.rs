//! Script RNG hooks' constants and X4's handler as a scope runs it.
use x4::Cell;
use x4::c::Opaque;
use x4::data::{ai_call_stack_context, cue};

/// The cue's script event entry: MD::Cue vtable entry 565 (C's SCRIPT_RNG_CUE_SLOT).
pub const CUE_SLOT: u32 = cue::proposed::site::VTABLE_HANDLE_SCRIPT_EVENT_ENTRY.rva;
/// Its handler, a tail jump into Cue_CheckConditions (C's SCRIPT_RNG_CUE_HANDLER).
pub const CUE_HANDLER: u32 = cue::rva::HANDLE_SCRIPT_EVENT;
/// The call stack's script event entry: AICallStackContext vtable entry 565 (C's SCRIPT_RNG_STACK_SLOT).
pub const STACK_SLOT: u32 = ai_call_stack_context::proposed::site::VTABLE_HANDLE_SCRIPT_EVENT_ENTRY.rva;
/// Its handler, the call stack's interrupt handler conditions (C's SCRIPT_RNG_STACK_HANDLER).
pub const STACK_HANDLER: u32 = ai_call_stack_context::function::HANDLE_SCRIPT_EVENT.rva;
/// The bytes of the script RNG's frame (C's sizeof(script_rng_frame)).
pub const FRAME_BYTES: usize = 264;
/// The script RNG's source of the interpreter entry (C's SR_EXEC).
pub const SOURCE_EXEC: u32 = 1;
/// The script RNG's source of the interrupt run range (C's SR_RANGE).
pub const SOURCE_RANGE: u32 = 2;
/// The script RNG's source of the AI event handler (C's SR_EVENT).
pub const SOURCE_EVENT: u32 = 3;
/// The script RNG's source of an AI call stack's event (C's SR_STACK).
pub const SOURCE_STACK: u32 = 4;
/// The script RNG's source of an MD cue's event (C's SR_CUE).
pub const SOURCE_CUE: u32 = 5;
/// The script RNG's source of a timed cue check (C's SR_TIMED).
pub const SOURCE_TIMED: u32 = 6;
/// The script RNG's source of a cue entering its waiting state (C's SR_WAIT).
pub const SOURCE_WAIT: u32 = 7;
/// The script RNG's source of a raised cue event's listener (C's SR_RAISE).
pub const SOURCE_RAISE: u32 = 8;
/// An unkeyed entry's reason: its owner was unreadable (C's SR_UNREADABLE).
pub const WHY_UNREADABLE: u32 = 1;
/// An unkeyed entry's reason: its owner has no saved or created ID (C's SR_UNMAPPED).
pub const WHY_UNMAPPED: u32 = 2;
/// An unkeyed entry's reason: its cue has no static path (C's SR_UNNAMED).
pub const WHY_UNNAMED: u32 = 3;
/// An unkeyed entry's reason: a foreign object (C's SR_FOREIGN).
pub const WHY_FOREIGN: u32 = 4;
/// An unkeyed entry's reason: its kind is outside the mask (C's SR_MASKED).
pub const WHY_MASKED: u32 = 5;
/// The script RNG's mode that keys (C's SCRIPT_RNG_KEY); any other mode is OBSERVE.
pub const MODE_KEY: i32 = 1;
/// The script RNG's observing mode (C's SCRIPT_RNG_OBSERVE).
pub const MODE_OBSERVE: i32 = 0;
/// The mask's AI bit (C's SCRIPT_RNG_AI).
pub const MASK_AI: u32 = 1;
/// The mask's MD bit (C's SCRIPT_RNG_MD).
pub const MASK_MD: u32 = 2;
/// The largest mask (C's `mask > 7` refusal).
pub const MASK_ALL: u32 = 7;
/// Option: natural rows (C's SCRIPT_RNG_OPT_NATURAL).
pub const OPTION_NATURAL: u32 = 1;
/// Option: unmapped AI owners keyed (C's SCRIPT_RNG_OPT_UNMAPPED).
pub const OPTION_UNMAPPED: u32 = 2;
/// Option: traced program ranges (C's SCRIPT_RNG_OPT_TRACE).
pub const OPTION_TRACE: u32 = 4;
/// Every option (C's SCRIPT_RNG_OPTIONS).
pub const OPTIONS: u32 = 7;
/// The boot options' bit that keys the boot RNG anchor (C's `boot_options & 140737488355328ULL`, bit 47).
pub const BOOT_RNG_ANCHOR: u64 = 1 << 47;
/// The script RNG's ring of rows (C's SCRIPT_RNG_RING).
pub const RING_ROWS: i64 = 32_768;
/// X4's handler as a scope runs it (C's script_rng_event_fn): the handler object, three registers passed
/// through, the answer.
pub type EventFn = extern "C" fn(Opaque, Opaque, Opaque, Opaque) -> usize;

/// The scope's frame on the hooks' stack: the script RNG's record by its size (its fields are the script RNG's,
/// which writes them through the frame's address while the frame is open).
#[repr(C, align(16))]
pub struct FrameSpace(pub Cell<[u8; FRAME_BYTES]>);

/// The current tick's tally (C's script_rng_now), as a status import's selector.
pub const TALLY_NOW: i32 = 0;
/// The last finished tick's tally (C's script_rng_last), as a status import's selector.
pub const TALLY_LAST: i32 = 1;
