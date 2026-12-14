//! Reads one dock or undock movement controller and writes its evaluator inputs as census text.
use x4::data::{
    dock_movement_controller as dock, movement_controller as movement, undock_movement_controller as undock,
};
use x4::{Address, image};

use super::text_write::Text;

/// 32-bit words of the controller's pose block.
const POSE_WORDS: usize = movement::proposed::TRANSFORM_SIZE as usize / 4;
/// 32-bit words of the undock controller's motion block.
const UNDOCK_MOTION_WORDS: usize = undock::proposed::MOTION_SIZE as usize / 4;
/// 32-bit words of the dock controller's motion block.
const DOCK_MOTION_WORDS: usize = dock::proposed::MOTION_SIZE as usize / 4;
/// 32-bit words of the dock controller's initial velocity block.
const DOCK_VELOCITY_WORDS: usize = dock::proposed::INITIAL_VELOCITY_SIZE as usize / 4;
/// Words of one vector (four floats; the text takes the first three).
const VECTOR_WORDS: usize = 4;
/// Vectors the dock text holds: pose, motion, initial velocity (C's `vectors[14][4]`).
const DOCK_VECTORS: usize = (POSE_WORDS + DOCK_MOTION_WORDS + DOCK_VELOCITY_WORDS) / VECTOR_WORDS;
/// Vectors the undock text holds: pose, motion.
const UNDOCK_VECTORS: usize = (POSE_WORDS + UNDOCK_MOTION_WORDS) / VECTOR_WORDS;
/// Characters of the dock text (DOCKCTL_1).
const DOCK_TEXT_LENGTH: usize = 377;
/// Characters of the undock text (UNDOCKCTL_1).
const UNDOCK_TEXT_LENGTH: usize = 233;

/// The pose, motion and (dock only) initial velocity blocks, one after the other as C's `vectors` holds them.
type Vectors = [u32; DOCK_VECTORS * VECTOR_WORDS];

/// Every float of the first `count` vectors is finite (the fourth word of each is padding, not checked).
fn vectors_finite(vectors: &Vectors, count: usize) -> bool {
    (0..count).all(|i| (0..3).all(|j| f32::from_bits(vectors[i * VECTOR_WORDS + j]).is_finite()))
}

/// The controller's blocks into `vectors` and its start time, traffic level and two flag bytes, read in C's order;
/// None when one read fails or a flag byte is above 1.
fn controller_values(
    controller: Address,
    is_undock: bool,
    vectors: &mut Vectors,
) -> Option<(u64, u32, [u8; 2])> {
    let pose = controller.offset(movement::POSE).read::<[u32; POSE_WORDS]>()?;
    vectors[..POSE_WORDS].copy_from_slice(&pose);
    if is_undock {
        let motion = controller.offset(undock::proposed::MOTION).read::<[u32; UNDOCK_MOTION_WORDS]>()?;
        vectors[POSE_WORDS..POSE_WORDS + UNDOCK_MOTION_WORDS].copy_from_slice(&motion);
    } else {
        let motion = controller.offset(dock::MOTION).read::<[u32; DOCK_MOTION_WORDS]>()?;
        vectors[POSE_WORDS..POSE_WORDS + DOCK_MOTION_WORDS].copy_from_slice(&motion);
        let velocity = controller.offset(dock::INITIAL_VELOCITY).read::<[u32; DOCK_VELOCITY_WORDS]>()?;
        let at = POSE_WORDS + DOCK_MOTION_WORDS;
        vectors[at..at + DOCK_VELOCITY_WORDS].copy_from_slice(&velocity);
    }
    let time_bits = controller.offset(movement::START_TIME).read::<u64>()?;
    let traffic_at = if is_undock { undock::TRAFFIC_LEVEL } else { dock::TRAFFIC_LEVEL };
    let traffic_level = controller.offset(traffic_at).read::<u32>()?;
    // One read as C's: the undock controller's vertical launch byte, or the dock controller's vertical approach
    // byte and the byte after it.
    let mut flags = [0u8; 2];
    if is_undock {
        flags[0] = controller.offset(undock::VERTICAL_LAUNCH).read::<u8>()?;
    } else {
        flags = controller.offset(dock::VERTICAL_APPROACH).read::<[u8; 2]>()?;
    }
    if flags[0] > 1 || flags[1] > 1 {
        return None;
    }
    Some((time_bits, traffic_level, flags))
}

/// The controller's evaluator inputs as text into the caller's 512-byte `out`: true when it is a dock controller
/// of `object`, every value read and finite, and the text has its full length. `out` is touched only at the end.
pub fn controller_state(controller: Address, object: Address, out: Option<&mut [u8]>) -> bool {
    if object.is_null() {
        return false;
    }
    let Some(vtable) = controller.read::<Address>() else { return false };
    let dock_vtable = image::address(dock::global::VTABLE.rva);
    let undock_vtable = image::address(undock::global::VTABLE.rva);
    if vtable != dock_vtable && vtable != undock_vtable {
        return false;
    }
    let is_undock = vtable == undock_vtable;
    let Some(owner) = controller.offset(movement::OWNER).read::<Address>() else { return false };
    if owner != object {
        return false;
    }
    let mut vectors: Vectors = [0; DOCK_VECTORS * VECTOR_WORDS];
    let Some((time_bits, traffic_level, flags)) = controller_values(controller, is_undock, &mut vectors)
    else {
        return false;
    };
    if !f64::from_bits(time_bits).is_finite() {
        return false;
    }
    let count = if is_undock { UNDOCK_VECTORS } else { DOCK_VECTORS };
    if !vectors_finite(&vectors, count) {
        return false;
    }
    // C's snprintf into a NULL buffer faults here, after every read.
    let mut text = Text::new(out.expect("dock_controller_state out"));
    text.label(if is_undock { "UNDOCKCTL_1:" } else { "DOCKCTL_1:" });
    text.hex(time_bits, 16);
    text.label(":");
    text.hex(u64::from(traffic_level), 8);
    text.label(":");
    text.hex(u64::from(flags[0]), 2);
    if !is_undock {
        text.hex(u64::from(flags[1]), 2);
    }
    text.label(":");
    for i in 0..count {
        for j in 0..3 {
            text.hex(u64::from(vectors[i * VECTOR_WORDS + j]), 8);
        }
    }
    text.length() == if is_undock { UNDOCK_TEXT_LENGTH } else { DOCK_TEXT_LENGTH }
}
