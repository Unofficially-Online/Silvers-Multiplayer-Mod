//! Parse the release model without changing the active parameters on failure.
use super::c_api as c;
use super::types::Model;

/// Accept only an uninterrupted unsigned decimal field.
fn decimal(bytes: &[u8]) -> Option<u32> {
    if bytes.is_empty() {
        return None;
    }
    bytes.iter().try_fold(0u32, |value, &byte| {
        let digit = byte.checked_sub(b'0').filter(|&n| n < 10)?;
        value.checked_mul(10)?.checked_add(u32::from(digit))
    })
}

/// Eight fields select the original model. The optional ninth adds the tile and geometry pair cost.
pub fn parse(bytes: &[u8]) -> Option<Model> {
    if !(1..=180).contains(&bytes.len()) {
        return None;
    }
    let mut fields = bytes.split(|&b| b == b':');
    let model = Model {
        base_us: decimal(fields.next()?)?,
        geom_us: decimal(fields.next()?)?,
        tile_us: decimal(fields.next()?)?,
        safety_pct: decimal(fields.next()?)?,
        kmin: decimal(fields.next()?)?,
        kmax: decimal(fields.next()?)?,
        sync_us: decimal(fields.next()?)?,
        coalesce: decimal(fields.next()?)?,
        pair_us: match fields.next() {
            Some(bytes) => decimal(bytes)?,
            None => 0,
        },
    };
    (fields.next().is_none()
        && (100..=1000).contains(&model.safety_pct)
        && model.kmin <= model.kmax
        && model.kmax <= 100000
        && model.coalesce <= 1)
        .then_some(model)
}

/// Fold one value into a mesh receipt as eight bytes, low byte first.
pub fn fold(hash: u64, value: u64) -> u64 {
    value.to_le_bytes().into_iter().fold(hash, |h, byte| (h ^ u64::from(byte)).wrapping_mul(0x100000001b3))
}

/// Fold model fields in declaration order and add the optional simulation pose and agreement tags.
pub fn hash() -> u32 {
    let model = c::model.get();
    let mut hash = 0xcbf29ce484222325;
    for value in [
        model.base_us,
        model.geom_us,
        model.tile_us,
        model.safety_pct,
        model.kmin,
        model.kmax,
        model.sync_us,
        model.coalesce,
        model.pair_us,
    ] {
        hash = fold(hash, u64::from(value));
    }
    if c::pose_sim.get() != 0 {
        hash = fold(hash, u64::from(u32::from_le_bytes(*b"pose")));
    }
    if c::agreed.get() != 0 {
        hash = fold(hash, u64::from(u32::from_le_bytes(*b"agrd")));
    }
    (hash ^ (hash >> 32)) as u32
}
