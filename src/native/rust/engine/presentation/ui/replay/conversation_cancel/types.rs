//! The module's own numbers and X4's cancel function type.
use x4::c::Opaque;

/// The entry's first bytes the trampoline copies (CVC_HEAD: push rbx; sub rsp, 0x30).
pub const HEAD: usize = 6;
/// The menu-open call sites whose cancel answers from the owner (CVC_SITES).
pub const SITES: usize = 5;
/// The bytes of our page (C's 0x1000 page).
pub const PAGE_BYTES: usize = 4096;
/// The stub's offset on the page: our hook's absolute jump (CVC_STUB).
pub const STUB: u32 = 0;
/// The trampoline's offset on the page: the entry's first bytes, then on in X4's code (CVC_TRAMPOLINE).
pub const TRAMPOLINE: u32 = 32;
/// The bytes of the jump at the entry (C's cvc_patched[5]).
pub const PATCHED: usize = 5;

/// X4's ConversationManager::CancelConversation(manager, force) and the tests' stand-in (cvc_fn).
pub type CancelFn = extern "C" fn(Opaque, u8) -> u8;

/// The rule's answer: a menu open that keeps another player's conversation (cvc_rule 1).
pub const RULE_KEPT: i32 = 1;
/// The rule's answer: this client's own conversation, refused (cvc_rule 0).
pub const RULE_REFUSED: i32 = 0;
/// The rule's answer: X4's own call, run by X4's code (cvc_rule -1).
pub const RULE_PASSED: i32 = -1;
