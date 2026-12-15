//! What cache prefetch needs of X4 (9.00 RVAs; the running build's through the build table): the child loop of
//! U::Component::BuildCache (0x3d4a80), checked byte for byte before anything is written.
//!
//! The loop (9.00):
//!   3d4ccd  mov r15, [rax+r14+0xf8]     the children vector's end   (the bank entry r14 + bank << 7)
//!   3d4cd5  mov rdi, [rax+r14+0xf0]     its begin
//!   3d4cf0  mov rsi, [rdi]              the child            <- our jump (5 bytes; the loop's head and back-edge target)
//!   3d4cf3  mov eax, ebx
//!   3d4cf5  or  eax, [rsi+0x1e0]        the child's cache flags (the miss); the je below takes its flags
//!   3d4cfb  mov [rbp+0x7f], eax         <- where our page goes back
//!   3d4cfe  je  3d4d0f                  (PropagateCacheFlags call at 3d4d0a otherwise)
//!   ...     call BuildCache(child) at 3d4d18; add rdi, 8; cmp rdi, r15; jne 3d4cf0
//! rax is written by `mov eax, ebx` before any read, so the page may use it. Nothing branches into 3d4cf1..3d4cfa.
use x4::Address;
use x4::data::component;
use x4::image;
use x4::patch::Anchor;

/// `mov rsi, [rdi]` at the loop head: our jump goes here.
pub const JUMP_AT: u32 = 0x3d4cf0;
/// The bytes our jump replaces (`mov rsi,[rdi]; mov eax,ebx`); the page runs them again.
pub const STOLEN: [u8; 5] = [0x48, 0x8b, 0x37, 0x8b, 0xc3];
/// The rest of the head up to RESUME (`or eax,[rsi+0x1e0]`): left as X4's bytes, never run while we are in; the
/// page runs it again.
pub const FLAGS_AT: u32 = 0x3d4cf5;
/// Its bytes.
pub const FLAGS_LOAD: [u8; 6] = [0x0b, 0x86, 0xe0, 0x01, 0x00, 0x00];
/// Where the page goes back (`mov [rbp+0x7f], eax; je`).
pub const RESUME: u32 = 0x3d4cfb;
/// Its bytes and the je's (the je reads the flags of our `or`).
pub const RESUME_BYTES: [u8; 5] = [0x89, 0x45, 0x7f, 0x74, 0x0f];
/// The vector's end and begin loads before the loop (r15, rdi).
pub const VECTOR_AT: u32 = 0x3d4ccd;
/// Their bytes.
pub const VECTOR_LOADS: [u8; 16] =
    [0x4e, 0x8b, 0xbc, 0x30, 0xf8, 0x00, 0x00, 0x00, 0x4a, 0x8b, 0xbc, 0x30, 0xf0, 0x00, 0x00, 0x00];
/// The loop's tail: `add rdi, 8; cmp rdi, r15; jne 3d4cf0` (rdi steps by 8 to r15).
pub const TAIL_AT: u32 = 0x3d4d1d;
/// Its bytes.
pub const TAIL: [u8; 9] = [0x48, 0x83, 0xc7, 0x08, 0x49, 0x3b, 0xff, 0x75, 0xca];
/// The cache flags' offset in a component.
pub const FLAGS_OFFSET: u32 = 0x1e0;

/// The live argument of AddCacheSpecification. A failed read invalidates the whole history.
pub fn written_id(object: Address) -> Option<u64> {
    if object.is_null() {
        return None;
    }
    object.offset(component::RUNTIME_ID.offset).read::<u64>()
}

/// Arguments for the preserving stub in the loop body. RSP is used only to order the observations.
pub const VERIFY_LOADS: [u8; 11] = [
    0x48, 0x8b, 0x0f, // mov rcx, [rdi] (current child)
    0x89, 0xda, // mov edx, ebx (flags from parent)
    0x49, 0x89, 0xe0, // mov r8, rsp (same fixed stub frame at every depth)
    0x4d, 0x89, 0xf1, // mov r9, r14 (owner of the vector)
];

/// Recheck the live child at the original read. Neither bank's bounds nor the attachment or child
/// containers are followed. The engine's subtree count includes descendant specifications.
pub fn snapshot(child: Address, inherited: u32, parent: usize) -> (super::cache_verify::Key, bool, bool) {
    let word = |offset| child.offset(offset).load_plain::<u64>();
    let bank = component::VIEW_CACHE_STRIDE;
    let begin = component::proposed::VIEW_CHILDREN;
    let end = component::CACHED_CHILDREN_END;
    let key = [
        child.value() as u64,
        parent as u64,
        word(component::RUNTIME_ID.offset),
        word(component::CHILDREN),
        word(begin),
        word(end),
        word(begin + bank),
        word(end + bank),
    ];
    let zero = inherited | child.offset(component::PENDING_CACHE_FLAGS).load_plain::<u32>() == 0;
    let eligible = zero
        && key[2] != 0
        && word(component::PARENT.offset) == key[1]
        && child.offset(component::LIFECYCLE).load_plain::<u8>() == 0
        && word(component::ATTACHMENTS) == 0
        && child.offset(component::SUBTREE_SPEC_COUNT).load_plain::<u32>() == 0
        && word(component::CACHE_SPECIFICATIONS) == 0;
    (key, zero, eligible)
}

/// The address of a 9.00 RVA in the running image.
pub fn at(rva900: u32) -> Address {
    image::address(rva900)
}

/// The running image holds `bytes` at `rva900`.
pub fn holds(rva900: u32, bytes: &[u8]) -> bool {
    let a = at(rva900);
    bytes.iter().enumerate().all(|(k, b)| a.offset(k).read::<u8>() == Some(*b))
}

/// Every byte this module relies on is the pinned build's (X4's head, not ours: the install checks before writing).
pub fn pins() -> bool {
    !image::base().is_null()
        && holds(VECTOR_AT, &VECTOR_LOADS)
        && holds(JUMP_AT, &STOLEN)
        && holds(FLAGS_AT, &FLAGS_LOAD)
        && holds(RESUME, &RESUME_BYTES)
        && holds(TAIL_AT, &TAIL)
}

/// The page search starts at the jump.
pub struct Near;

impl Anchor for Near {
    /// Anchor the search at the overwritten branch.
    fn rva(&self) -> u32 {
        JUMP_AT
    }
}
