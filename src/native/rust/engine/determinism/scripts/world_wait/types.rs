//! World wait's records and constants: the guard record of one Wait restore (C's world_wait_guard), the thunk
//! stub's layout on the gate's thunk page, the program bound of the guard read and the load's frame pins.
use core::ffi::{CStr, c_char};

use x4::data::{frame_tick, wait_action};

/// Bytes of the Wait's duration expression record the guard copies.
pub const EXPRESSION_BYTES: usize = wait_action::DURATION_EXPRESSION_SIZE as usize;

/// What the guard read finds about one Wait restore (C's world_wait_guard; ai_wait_rng reads it).
#[repr(C)]
pub struct Guard {
    /// The WaitAction.
    pub self_: usize,
    /// The ExecState.
    pub exec: usize,
    /// The script value inside the ExecState.
    pub value: usize,
    /// The AI script context.
    pub context: usize,
    /// The context's vtable.
    pub context_vtable: usize,
    /// The context's entity.
    pub entity: usize,
    /// The context's script.
    pub script: usize,
    /// The ExecState's program.
    pub program: usize,
    /// The program's first action.
    pub begin: usize,
    /// The program's end.
    pub end: usize,
    /// The WaitAction's vtable.
    pub vtable: usize,
    /// The context's lifetime ID.
    pub lifetime: u64,
    /// The entity's runtime ID.
    pub runtime: u64,
    /// The entity's saved ID (0: none).
    pub saved: u64,
    /// The program counter.
    pub pc: u64,
    /// The program slot of the blocking action.
    pub slot: u64,
    /// The saved action start time's bits.
    pub time: u64,
    /// The script's saved version.
    pub version: u32,
    /// The script version the action exists since.
    pub since: u32,
    /// The script value's type tag.
    pub tag: u32,
    /// The ExecState's blocking byte.
    pub blocking: u8,
    /// C's padding before listeners (zeroed with the record, as C's memset).
    pub pad: [u8; 3],
    /// The WaitAction's listeners.
    pub listeners: usize,
    /// The timeout value.
    pub timeout: [u8; 16],
    /// The duration expression record.
    pub expression: [u8; EXPRESSION_BYTES],
    /// The script's name, zero-terminated.
    pub name: [c_char; 96],
}

impl Guard {
    /// A zeroed record (C's memset of the guard before the read).
    pub const fn new() -> Self {
        Self {
            self_: 0,
            exec: 0,
            value: 0,
            context: 0,
            context_vtable: 0,
            entity: 0,
            script: 0,
            program: 0,
            begin: 0,
            end: 0,
            vtable: 0,
            lifetime: 0,
            runtime: 0,
            saved: 0,
            pc: 0,
            slot: 0,
            time: 0,
            version: 0,
            since: 0,
            tag: 0,
            blocking: 0,
            pad: [0; 3],
            listeners: 0,
            timeout: [0; 16],
            expression: [0; EXPRESSION_BYTES],
            name: [0; 96],
        }
    }
}

/// The ExecState's address may not lie within this many bytes of the top of the address space.
pub const EXEC_ROOM: usize = 0x40;
/// A program holds at most this many actions (8 bytes each) for the guard to trust its blocking slot.
pub const ACTIONS_MAX: usize = 65536;
/// Bytes of one action pointer in a program.
pub const ACTION_BYTES: usize = 8;

/// The stub's offset in the gate's thunk page (thunk + 2752; x4/thunk_emit.h leaves 2752..2815 to this module).
pub const STUB_AT: usize = 2752;
/// The stub's bytes.
pub const STUB_BYTES: usize = 64;
/// X4's first instruction at the entry, moved into the stub: mov [rsp+8], rbx.
pub const STOLEN: [u8; 5] = [0x48, 0x89, 0x5c, 0x24, 0x08];
/// An indirect jump through the 8 bytes after it: jmp [rip+0] (ff 25, a zero displacement).
pub const JUMP_INDIRECT: [u8; 2] = [0xff, 0x25];
/// The stub's jump back into X4 after the moved instruction.
pub const RESUME_JUMP: usize = 5;
/// Where that jump's absolute target (the entry + 5) sits.
pub const RESUME_TARGET: usize = 11;
/// The stub's jump to the hook (ai_wait_rng's entry patch aims at it: thunk + 2784).
pub const HOOK_JUMP: usize = 32;
/// Where that jump's absolute target (world_wait_restore_call) sits.
pub const HOOK_TARGET: usize = 38;

/// FrameTick's start (gate.c's TICK_RVA).
pub const TICK_RVA: u32 = frame_tick::proposed::function::FRAME_TICK.rva;
/// FrameTick's bytes the load pin hashes.
pub const TICK_BYTES: usize = 2127;
/// The fixed-step branch word's offset in FrameTick (0xfa3302).
pub const TICK_BRANCH: usize = (0xfa3302 - TICK_RVA) as usize;
/// The branch word while our fixed-step patch is installed.
pub const BRANCH_OURS: u16 = 0x9066;
/// X4's branch word.
pub const BRANCH_X4: u16 = 0x0874;
/// FrameTick's SHA-256 with X4's branch word.
pub const TICK_SHA: &CStr = c"5a966bc940eec10249ced85daf2751984ee5f1a2bfd28889d812831b221519be";

/// A pinned range of the image: rva, size, SHA-256 of the 9.00 bytes.
pub struct LoadPin {
    /// The range's start (9.00 rva).
    pub rva: u32,
    /// Its bytes.
    pub size: u32,
    /// The SHA-256 of the 9.00 bytes.
    pub sha: &'static CStr,
}

/// The loading-mode switches, GameClass::Load and the game clock setters (the load's frame), after FrameTick.
pub const LOAD_PINS: [LoadPin; 5] = [
    LoadPin {
        rva: 0xac2a50,
        size: 522,
        sha: c"2202cc0f6f274b684ad3535ea62549911d5f751778bf014b9120ba9aaa66746b",
    },
    LoadPin {
        rva: 0xac2c70,
        size: 446,
        sha: c"a2c4f27ac6dacdce5a58800b74dc3708db0cf10bdf03f1dabbed4760f99813a7",
    },
    LoadPin {
        rva: 0x9ee7a0,
        size: 9772,
        sha: c"38df90e5d9385e30279abbccfdb9f12f4789fe61cc2bed4632dc007cc2f54f9c",
    },
    LoadPin {
        rva: 0x14b8dc0,
        size: 89,
        sha: c"4d33bf40118fbb8789b8d3d92695100f42b704fd820bc0891148dc6d1a969347",
    },
    LoadPin {
        rva: 0x14b8e20,
        size: 101,
        sha: c"e416f11fb3a8d1f3d6c4e40995a2f57582064bd6e68539f636f96c2f3b6c3020",
    },
];
