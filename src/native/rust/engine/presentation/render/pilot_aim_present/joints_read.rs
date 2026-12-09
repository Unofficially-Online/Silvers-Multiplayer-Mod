//! A gun's joints with their limits as X4's bone transform 0xe20370 lays them out, and the value slot's answers
//! from the table while it is up.
use x4::Address;
use x4::data::{
    component, component_definition as definition, ik_joint, ik_joint_definition as joint_definition,
};
use x4::image;

use super::c_api;
use super::state::STATE;
use super::types::{CHAIN_JOINTS_MAX, Gun, HALF_TURN, JOINT_DOFS_MAX, JOINTS};

/// The value slot: this gun's presented joint while the table answers (frame thread, inside slot 10), else X4's
/// (paimp_value_answer).
pub fn value_answer(this: Address) -> f32 {
    if STATE.active.is_set() && x4::os::thread_id() == c_api::ui_thread() {
        for g in 0..STATE.gun_count.get() as usize {
            let gun = STATE.guns.at(g);
            for joint in gun.j.iter().take(gun.count as usize) {
                if joint.at.offset(ik_joint::proposed::VALUE_BASE) == this {
                    STATE.values.set(STATE.values.get().wrapping_add(1));
                    return joint.value;
                }
            }
        }
    }
    c_api::value_original(this)
}

/// A vector's begin and end words (C's `read_local(p, v, 16)`); None unreadable.
fn vector_at(at: Address) -> Option<[usize; 2]> {
    let mut words = [0usize; 2];
    at.read_slice(&mut words).then_some(words)
}

/// A joint's DOF entry (type, min, max) as e20370 lays them out: groups one per chain, a chain's joint definitions
/// in order, each with its DOF entries, one joint per entry; None not found or unreadable (paimp_dof).
pub fn dof(gun: Address, group: u32, index: u32) -> Option<(i32, f32, f32)> {
    let def = gun.offset(component::DEFINITION).read::<Address>()?;
    if def.is_null() {
        return None;
    }
    let mut chains = def.offset(definition::proposed::IK_CHAINS).read::<Address>()?;
    if chains.is_null() {
        chains = image::address(definition::global::IK_EMPTY_CHAINS.rva);
    }
    let chain_bytes = definition::proposed::IK_CHAIN_ENTRY_SIZE as usize;
    let cv = vector_at(chains)?;
    if cv[1] < cv[0] || (cv[1] - cv[0]) % chain_bytes != 0 || group as usize >= (cv[1] - cv[0]) / chain_bytes
    {
        return None;
    }
    let jv = vector_at(Address::new(cv[0] + group as usize * chain_bytes))?;
    if jv[1] < jv[0] || (jv[1] - jv[0]) % 8 != 0 || (jv[1] - jv[0]) / 8 > CHAIN_JOINTS_MAX {
        return None;
    }
    let dof_bytes = joint_definition::proposed::DOF_ENTRY_SIZE as usize;
    let mut acc = 0u32;
    let mut at = jv[0];
    while at < jv[1] {
        let joint = Address::new(at).read::<Address>()?;
        if joint.is_null() {
            return None;
        }
        let mut dofs = joint.offset(joint_definition::proposed::DOFS).read::<Address>()?;
        if dofs.is_null() {
            dofs = image::address(joint_definition::global::EMPTY_DOFS.rva);
        }
        let dv = vector_at(dofs)?;
        if dv[1] < dv[0] || (dv[1] - dv[0]) % dof_bytes != 0 || (dv[1] - dv[0]) / dof_bytes > JOINT_DOFS_MAX {
            return None;
        }
        let n = ((dv[1] - dv[0]) / dof_bytes) as u32;
        if index < acc + n {
            // C reads the 12-byte entry {type, min, max} in one read.
            let mut entry = [0u32; 3];
            if !Address::new(dv[0] + (index - acc) as usize * dof_bytes).read_slice(&mut entry) {
                return None;
            }
            return Some((entry[0] as i32, f32::from_bits(entry[1]), f32::from_bits(entry[2])));
        }
        acc += n;
        at += 8;
    }
    None
}

/// The joint walk's callback for the gun being collected (paimp_collect_one): appends one joint, or marks the
/// walk bad (more than JOINTS, or a value or limit unreadable).
pub fn collect_one(group: u16, joint: u16, at: Address) {
    if STATE.collect_bad.is_set() {
        return;
    }
    let g = STATE.collecting.get() as usize;
    let mut gun = STATE.guns.at(g);
    if gun.count as usize >= JOINTS {
        STATE.collect_bad.set(true);
        return;
    }
    let k = gun.count as usize;
    gun.j[k] = super::types::Joint::ZEROED;
    gun.j[k].at = at;
    let sim = at.offset(ik_joint::proposed::VALUE).read::<f32>();
    if let Some(sim) = sim {
        gun.j[k].sim = sim;
    }
    let found = match sim {
        Some(sim) if sim.is_finite() => dof(gun.gun, u32::from(group), u32::from(joint)),
        _ => None,
    };
    let Some((r#type, lo, hi)) = found else {
        STATE.guns.set_at(g, gun);
        STATE.collect_bad.set(true);
        return;
    };
    let j = &mut gun.j[k];
    j.r#type = r#type;
    j.lo = lo;
    j.hi = hi;
    if !j.lo.is_finite() || !j.hi.is_finite() || j.lo > j.hi {
        j.lo = -HALF_TURN;
        j.hi = HALF_TURN;
    }
    j.value = j.sim;
    gun.count += 1;
    STATE.guns.set_at(g, gun);
}

/// Gun `g`'s joints through join's IKValue walk (a test's override first): true with at least one joint and none
/// bad (paimp_collect).
pub fn collect(g: usize) -> bool {
    if let Some(found) = c_api::collect_by_override(g) {
        return found;
    }
    STATE.collecting.set(g as u32);
    STATE.collect_bad.set(false);
    let mut gun: Gun = STATE.guns.at(g);
    gun.count = 0;
    STATE.guns.set_at(g, gun);
    let walked = c_api::ikv_walk(gun.gun);
    walked == 1 && !STATE.collect_bad.is_set() && STATE.guns.at(g).count != 0
}
