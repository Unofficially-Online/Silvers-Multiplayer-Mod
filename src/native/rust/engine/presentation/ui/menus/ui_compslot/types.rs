//! The module's own constants and types: the call modes, the verdict rows and the event's names.

/// The longest connection name an event carries (UICS_NAME_MAX).
pub const NAME_MAX: usize = 60;
/// The longest control panel type id an event carries ("hack_shieldgenerators") (UICS_TYPE_MAX).
pub const TYPE_MAX: usize = 40;
/// The vtable words copied for a seat's apply: the class has 14, what follows is copied and never called
/// (UICS_SHADOW_SLOTS).
pub const SHADOW_SLOTS: usize = 16;
/// The event's connection name for "Go to Ship" (UICS_TELEPORT_NAME).
pub const TELEPORT_NAME: &[u8] = b"ship";
/// The event's connection name for a spacesuit asked through the transporter menu (UICS_TRANSPORT_NAME).
pub const TRANSPORT_NAME: &[u8] = b"transporter";
/// No guard entry claimed (C's UINT_MAX).
pub const NO_INDEX: u32 = u32::MAX;

/// What the perform hooks do in a call of ours (C's UICS_PASS, UICS_PEEK, UICS_APPLY).
pub const MODE_PASS: i32 = 0;
/// The hooks note the class and run nothing.
pub const MODE_PEEK: i32 = 1;
/// The hooks run X4's perform of the expected class.
pub const MODE_APPLY: i32 = 2;

/// A verdict row's bit: slot 1 may use the class (UICS_SLOT_ONE).
pub const SLOT_ONE: u32 = 1;
/// A verdict row's bit: slots 2..N may use the class (UICS_SLOT_OTHERS).
pub const SLOT_OTHERS: u32 = 2;

/// A verdict row: the class, the slots that may use it, its name (uics_verdict_row).
#[derive(Clone, Copy)]
pub struct VerdictRow {
    /// The action's class: its vtable's RVA.
    pub class: u32,
    /// SLOT_ONE and SLOT_OTHERS bits.
    pub slots: u32,
    /// The class's name in X4 (C's row carries it; nothing reads it).
    #[allow(dead_code)]
    pub name: &'static str,
}
