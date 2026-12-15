//! The step cuts' switches. Each cut module reads its own X4MP_* variable once at arm: 1 takes the
//! shortcut, 2 verifies it with the original answer authoritative, 0 keeps the original path.
//! An unset variable takes the measured default from `DEFAULTS`; any other value is off.

/// The cuts that are on when their variable is unset (measured on the perf line, cut 5a).
const DEFAULTS: [(&[u8], u32); 5] = [
    (b"X4MP_PM_FAST", 1),
    (b"X4MP_PATH_COLLECT", 1),
    (b"X4MP_PLAIN_STAMPS", 1),
    (b"X4MP_ID_STEP", 1),
    (b"X4MP_REGION_DELTA", 1),
];

/// One exact digit; the default when the variable is unset; every other setting is off.
pub fn mode(name: &core::ffi::CStr) -> u32 {
    let mut value = [0; 2];
    match (x4::net::environment_variable(name, &mut value), value[0]) {
        (0, _) => DEFAULTS.iter().find(|(key, _)| *key == name.to_bytes()).map_or(0, |&(_, mode)| mode),
        (1, b'1') => 1,
        (1, b'2') => 2,
        _ => 0,
    }
}
