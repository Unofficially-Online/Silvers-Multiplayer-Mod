//! The stop reason, the relay copies and X4's code shape the module checks (session/leave/types.h).

/// The stop reason when X4 ends the game: the same as a closed window (LEAVE_STOP_REASON).
pub const STOP_REASON: u32 = 6;
/// NGLEAVE datagrams sent, in case one is lost (LEAVE_COPIES).
pub const COPIES: u32 = 3;
/// QuitModuleAction's first instruction before its displacement: mov rax,[rip+d32] (C's "\x48\x8b\x05").
pub const LOAD_HEAD: [u8; 3] = [0x48, 0x8b, 0x05];
/// The bytes after that load: mov rcx,[rax+0x2a0]; mov al,1; test rcx,rcx; je +7; mov dword [rcx+0x70],2; ret
/// (leave_shape).
pub const SHAPE: [u8; 22] = [
    0x48, 0x8b, 0x88, 0xa0, 0x02, 0x00, 0x00, 0xb0, 0x01, 0x48, 0x85, 0xc9, 0x74, 0x07, 0xc7, 0x41, 0x70,
    0x02, 0x00, 0x00, 0x00, 0xc3,
];
/// The load's instruction length: its displacement is relative to this end (C's LEAVE_QUIT_MODULE + 7u).
pub const LOAD_BYTES: usize = 7;
/// The module states that say X4 ends the game: 2 ended, 3 ended with what comes next named.
pub const STATE_ENDED: u32 = 2;
/// The second ending state (3: ended with what comes next named).
pub const STATE_ENDED_NEXT: u32 = 3;
/// The EXIT_NOTE line's buffer (C's char line[160]).
pub const NOTE_BYTES: usize = 160;
/// A relay datagram's buffer (C's char text[96]).
pub const TEXT_BYTES: usize = 96;
