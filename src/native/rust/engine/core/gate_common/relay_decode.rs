//! The four decimal octets accepted by gate.relay_host, in network byte order.

/// Consume one octet and its required separator, stopping at the first invalid byte.
fn octet(bytes: &mut impl Iterator<Item = u8>, separator: u8) -> Option<u8> {
    let mut value = 0u8;
    for digits in 0..=3 {
        let byte = bytes.next()?;
        if !byte.is_ascii_digit() {
            return (digits != 0 && byte == separator).then_some(value);
        }
        if digits == 3 {
            return None;
        }
        value = value.checked_mul(10)?.checked_add(byte - b'0')?;
    }
    None
}

/// The first octet occupies the first byte of the stored address, as with htonl.
pub fn address(mut bytes: impl Iterator<Item = u8>) -> Option<u32> {
    let mut octets = [0; 4];
    for (octet_out, separator) in octets.iter_mut().zip(*b"...\0") {
        *octet_out = octet(&mut bytes, separator)?;
    }
    Some(u32::from_ne_bytes(octets))
}
