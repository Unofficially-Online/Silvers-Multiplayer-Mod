//! The layout and kinds of the gate's thunk slot recipes.
use crate::Address;

/// Jump to the hook.
pub const JUMP: u32 = 0;
/// The hook address alone.
pub const POINTER: u32 = 1;
/// Direct return to the original function.
pub const TRAMPOLINE: u32 = 2;
/// An original function and a dispatch entry.
pub const PAIR: u32 = 3;
/// The nested action entry.
pub const NESTED: u32 = 4;
/// The NPC deadline callback.
pub const DEADLINE: u32 = 5;
/// The NPC ready callback.
pub const READY: u32 = 6;
/// An original function with its own unwind record.
pub const UNWIND_TRAMPOLINE: u32 = 7;
/// An original function and dispatch entry with an unwind record.
pub const UNWIND_PAIR: u32 = 8;
/// The rotation callback that forwards two arguments.
pub const ROTATION_FORWARD: u32 = 9;

/// Layout of a C-owned recipe. The C unit binds all targets and prologues.
#[repr(C)]
pub struct Recipe {
    /// Start of the slot in the page.
    pub offset: u32,
    /// Reserved space in bytes.
    pub size: u32,
    /// Slot kind, including values that validation refuses.
    pub kind: u32,
    /// Original function RVA for the slot writer.
    pub entry: u32,
    /// Length of the displaced prologue.
    pub prefix_size: u32,
    /// Offset within a pair at which the hook is entered.
    pub dispatch: u32,
    /// C or Rust callback address held by the original table.
    pub target: Address,
    /// Displaced bytes from the selected recipe.
    pub prefix: [u8; 15],
}

/// One permanent record of a copied prologue and its unwind metadata.
#[repr(C)]
pub struct UnwindRecipe {
    /// The slot's byte offset in the page.
    pub offset: u32,
    /// Size of the copied prologue.
    pub prefix_size: u32,
    /// Where the record is placed within the slot.
    pub info_offset: u32,
    /// Occupied bytes of unwind metadata.
    pub info_size: u32,
    /// The metadata stored in the C recipe.
    pub info: [u8; 20],
}

/// The five fields used by the page check, in the order returned by the Windows query adapter.
#[derive(Default)]
#[repr(C)]
pub struct PageInfo {
    /// The region's allocation state.
    pub state: u32,
    /// Page access and modifiers.
    pub protect: u32,
    /// The first byte of the allocation.
    pub allocation: Address,
    /// The first byte of the queried region.
    pub base: Address,
    /// Bytes in this region.
    pub size: usize,
}
