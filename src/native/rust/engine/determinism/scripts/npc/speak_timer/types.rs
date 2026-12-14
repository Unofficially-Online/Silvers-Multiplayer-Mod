//! The sites, the bytes they hold and the record of the calls presentation/ui/speech_local.h re-points.
use x4::data::{body_class, entity_speak_data};

/// The timer site: SpeakNextLine's jne to the audio's path (C's SPEAK_TIMER_SITE).
pub const TIMER_SITE: u32 = entity_speak_data::proposed::site::SPEAK_NEXT_LINE_SOUND_PATH_SITE.rva;
/// X4's bytes there: jne rel8 +0x72 (little endian 75 72).
pub const TIMER_ORIGINAL: u16 = 0x7275;
/// Ours: two nops.
pub const TIMER_PATCHED: u16 = 0x9090;
/// The mute site in the same block, speech_local's: whether a line's voice sound starts (C's SPEAK_MUTE_SITE).
pub const MUTE_SITE: u32 = entity_speak_data::proposed::site::SPEAK_NEXT_LINE_MUTE_SITE.rva;
/// X4's bytes there: je rel8 +7 (little endian 74 07).
pub const MUTE_ORIGINAL: u16 = 0x0774;
/// speech_local's: two nops.
pub const MUTE_PATCHED: u16 = 0x9090;
/// The lipsync site: the jnc over the store of a body's lipsync length into the duration (C's SPEAK_LIPSYNC_SITE).
pub const LIPSYNC_SITE: u32 = body_class::proposed::site::START_LIPSYNC_ANIM_DURATION_SITE.rva;
/// X4's bytes there: jnc rel8 +5 (little endian 73 05).
pub const LIPSYNC_ORIGINAL: u16 = 0x0573;
/// Ours: jmp rel8 +5.
pub const LIPSYNC_PATCHED: u16 = 0x05eb;
/// The re-pointed calls speech_local records (C's SPEAK_TIMER_SITES).
pub const SITES: usize = 4;
/// The largest pinned range hashed with re-pointed calls read back (C's `copy[0x600]`).
pub const RANGE_CAPACITY: usize = 0x600;
/// The bytes of a call instruction (`e8 rel32`).
pub const CALL_BYTES: usize = 5;

/// A call of SpeakNextLine inside a pinned range that speech_local re-points (C's speak_timer_site_t).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct SiteRecord {
    /// The call's 9.00 RVA.
    pub rva: u32,
    /// X4's call bytes.
    pub original: [u8; CALL_BYTES],
    /// speech_local's call bytes.
    pub patched: [u8; CALL_BYTES],
    /// 1 while speech_local holds the call.
    pub on: i32,
}

/// An empty record (C's zeroed static).
pub const EMPTY_SITE: SiteRecord =
    SiteRecord { rva: 0, original: [0; CALL_BYTES], patched: [0; CALL_BYTES], on: 0 };
