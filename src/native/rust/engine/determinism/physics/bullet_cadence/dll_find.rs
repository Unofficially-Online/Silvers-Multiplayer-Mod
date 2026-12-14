//! The DLLs whose own patches of the bullet code ours must not race (C's bullet_cadence_foreign_module).
use x4::os;

/// The old fixed-tick mod's DLL (C's L"x4lan_fixedtick_64.dll").
const FIXED_TICK_DLL: [u16; 23] = wide(b"x4lan_fixedtick_64.dll\0");
/// The combat DLL (C's L"x4mp_combat.dll").
const COMBAT_DLL: [u16; 16] = wide(b"x4mp_combat.dll\0");

/// An ASCII text as a UTF-16 one (the terminating 0 included in `text`).
const fn wide<const N: usize>(text: &[u8; N]) -> [u16; N] {
    let mut out = [0u16; N];
    let mut i = 0;
    while i < N {
        out[i] = text[i] as u16;
        i += 1;
    }
    out
}

/// Either foreign DLL is loaded, the fixed-tick one asked first (C's bullet_cadence_foreign_module).
pub fn foreign_dll_find() -> bool {
    os::module_loaded(&FIXED_TICK_DLL) || os::module_loaded(&COMBAT_DLL)
}
