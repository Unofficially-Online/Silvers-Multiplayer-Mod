//! One claim's bytes, the hits payload, a projectile's portable key.
use super::c_api::lockstep_seed;
use super::types::{CLAIM_BYTES, CLAIM_VERSION, CLAIMS_MAX, Claim, INCOMING, OUTGOING, PROJECTILE_DOMAIN};

/// A projectile's portable key: the same on every client.
pub fn projectile_key(tick: u64, shooter: u64, weapon: u32, ordinal: u32) -> u64 {
    lockstep_seed(PROJECTILE_DOMAIN, tick, shooter, u64::from(weapon), u64::from(ordinal), 0) | 1
}

/// A claim as its 26 wire bytes.
pub fn claim_encode(claim: &Claim, out: &mut [u8; CLAIM_BYTES]) {
    out.fill(0);
    out[0] = (CLAIM_VERSION << 4 | claim.kind) as u8;
    out[1] = claim.flags as u8;
    out[2] = claim.observe16 as u8;
    out[3] = (claim.observe16 >> 8) as u8;
    for i in 0..8 {
        out[4 + i] = (claim.projectile >> (8 * i)) as u8;
        out[12 + i] = (claim.target >> (8 * i)) as u8;
    }
    for i in 0..3 {
        let v = claim.point[i] as u16;
        out[20 + 2 * i] = v as u8;
        out[21 + 2 * i] = (v >> 8) as u8;
    }
}

/// A claim from its wire bytes; `claim` is cleared first and holds what was read when the answer is false.
pub fn claim_decode(bytes: &[u8; CLAIM_BYTES], claim: &mut Claim) -> bool {
    *claim = Claim::default();
    let kind = u32::from(bytes[0] & 15);
    if u32::from(bytes[0] >> 4) != CLAIM_VERSION || (kind != INCOMING && kind != OUTGOING) || bytes[1] != 0 {
        return false;
    }
    claim.kind = kind;
    claim.observe16 = u16::from(bytes[2]) | u16::from(bytes[3]) << 8;
    for i in 0..8 {
        claim.projectile |= u64::from(bytes[4 + i]) << (8 * i);
        claim.target |= u64::from(bytes[12 + i]) << (8 * i);
    }
    for i in 0..3 {
        claim.point[i] = (u16::from(bytes[20 + 2 * i]) | u16::from(bytes[21 + 2 * i]) << 8) as i16;
        if claim.point[i] == i16::MIN {
            return false;
        }
    }
    claim.projectile != 0 && claim.target != 0
}

/// Return the size of a nonempty payload with a legal claim count.
pub fn payload_size(count: usize) -> Option<usize> {
    (1..=CLAIMS_MAX).contains(&count).then(|| 1 + count * CLAIM_BYTES)
}

/// Encode only if the full payload fits.
pub fn payload_encode(claims: &[Claim], out: &mut [u8]) -> usize {
    let count = claims.len();
    let Some(size) = payload_size(count) else { return 0 };
    if out.len() < size {
        return 0;
    }
    out[0] = count as u8;
    for (i, claim) in claims.iter().enumerate() {
        let at = 1 + i * CLAIM_BYTES;
        let Some(bytes) =
            out.get_mut(at..at + CLAIM_BYTES).and_then(|b| <&mut [u8; CLAIM_BYTES]>::try_from(b).ok())
        else {
            return 0;
        };
        claim_encode(claim, bytes);
    }
    size
}

/// Decode distinct projectile claims, leaving any partial result in place on failure.
pub fn payload_decode(section: &[u8], claims: &mut [Claim]) -> Option<u32> {
    let count = usize::from(*section.first()?);
    if section.len() != payload_size(count)? || claims.len() < count {
        return None;
    }
    for i in 0..count {
        let at = 1 + i * CLAIM_BYTES;
        let bytes = <&[u8; CLAIM_BYTES]>::try_from(&section[at..at + CLAIM_BYTES]).ok()?;
        if !claim_decode(bytes, &mut claims[i]) {
            return None;
        }
        for j in 0..i {
            if claims[j].projectile == claims[i].projectile {
                return None;
            }
        }
    }
    Some(count as u32)
}
