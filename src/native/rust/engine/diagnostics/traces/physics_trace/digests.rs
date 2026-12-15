//! Physics word packing, identity separation and the two contact orderings.
use super::c_api as c;
use super::types::{Body, CREATED, Contact, Identity, Step, WORDS};
use super::x4_needs::INVALIDATE;

/// Fold one group of words. The ordinal restarts for each group.
pub fn fold(seed: u64, words: &[u64]) -> u64 {
    words
        .iter()
        .enumerate()
        .fold(seed, |h, (i, &word)| c::mix(h ^ word ^ (i as u64).wrapping_mul(0x9e37_79b9_7f4a_7c15)))
}

/// The first of each pair is the low half.
pub fn pair(lo: u32, hi: u32) -> u64 {
    u64::from(lo) | (u64::from(hi) << 32)
}

/// The high half of an unpaired final word is zero.
fn pack(words: &[u32], out: &mut [u64]) {
    for (slot, chunk) in out.iter_mut().zip(words.chunks(2)) {
        *slot = pair(chunk[0], chunk.get(1).copied().unwrap_or_default());
    }
}

/// Hash the manager header before adding any bodies.
pub fn manager(r: &Step) -> u64 {
    fold(0x5054_5241_434d_474e, &[u64::from(r.scene), r.size, u64::from(r.num), r.manager])
}

/// Class, record selector and scene occupy separate bytes.
fn owner(id: Identity, scene: u8) -> u64 {
    u64::from(scene) | (u64::from(id.klass) << 8) | (u64::from(id.which) << 16)
}

/// Fold all 13 state words, including the final velocity component.
pub fn state(id: Identity, motion: u8, words: &[u32; WORDS], scene: u8) -> u64 {
    let mut group = [0; 2 + WORDS.div_ceil(2)];
    group[0] = owner(id, scene) | (u64::from(motion) << 24);
    group[1] = id.key;
    pack(words, &mut group[2..]);
    c::mix(fold(0x5054_5241_4345_5354, &group))
}

/// Include the cache invalidation flag only in the flags digest.
pub fn before(r: &mut Step, b: &Body) {
    let base = owner(b.id, r.scene);
    let tagged = base | (u64::from(b.flags & !INVALIDATE) << 24) | (u64::from(b.layer) << 32);
    let geometry = base | (u64::from(b.children) << 24);
    let digest = |seed, tag, value| c::mix(fold(seed, &[tag, b.id.key, value]));
    let ids = digest(0x5054_5241_4345_4944, tagged, u64::from(b.body_id));
    let pre = state(b.id, b.motion, &b.words, r.scene);
    let shape = digest(0x5054_5241_4353_4844, geometry, b.shape);
    let mass = digest(0x5054_5241_434d_4153, geometry, b.mass);
    r.ids = r.ids.wrapping_add(ids);
    r.active = r.active.wrapping_add(digest(0x5054_5241_4345_4143, base, u64::from(b.active)));
    r.flags = r.flags.wrapping_add(digest(0x5054_5241_4346_4c47, base, u64::from(b.flags)));
    r.shape = r.shape.wrapping_add(shape);
    r.mass = r.mass.wrapping_add(mass);
    r.pre = r.pre.wrapping_add(pre);
    r.keyed += 1;
    if u32::from(b.id.klass) == CREATED {
        r.cids = r.cids.wrapping_add(ids);
        r.cshape = r.cshape.wrapping_add(shape);
        r.cmass = r.cmass.wrapping_add(mass);
        r.cpre = r.cpre.wrapping_add(pre);
        r.created += 1;
    }
}

/// Preserve both the unordered sum and the order-sensitive stream of callbacks.
pub fn contact(r: &mut Step, row: &Contact, added: u32) -> bool {
    let [a, b] = row.id;
    let mut words = [0; 13];
    words[0] = u64::from(a.klass)
        | (u64::from(a.which) << 8)
        | (u64::from(b.klass) << 16)
        | (u64::from(b.which) << 24)
        | (u64::from(added) << 32);
    words[1] = a.key;
    words[2] = b.key;
    words[3] = pair(row.sub[0], row.sub[1]);
    words[4] = pair(row.base[0], row.base[1]);
    words[5] = pair(row.base[2], row.normal[0]);
    words[6] = pair(row.normal[1], row.normal[2]);
    words[7] = pair(row.depth, row.count);
    words[8] = row.points;
    pack(&row.settings, &mut words[9..]);
    let hash = fold(0x5054_5241_4352_4543, &words);
    r.cset = r.cset.wrapping_add(c::mix(hash));
    r.corder = c::mix(r.corder ^ hash);
    r.ckeyed = r.ckeyed.wrapping_add(1);
    r.flips = r.flips.wrapping_add(u32::from(row.flip));
    r.sensors = r.sensors.wrapping_add(u32::from(row.sensor != 0));
    let created = u32::from(a.klass) == CREATED || u32::from(b.klass) == CREATED;
    if created {
        r.ccset = r.ccset.wrapping_add(c::mix(hash));
        r.ccreated = r.ccreated.wrapping_add(1);
    }
    created
}
