//! 'observe' armed: the guard pages' owner map (regions, the reentry flag, the neighbours) and the environment.
//! gate.virtual_players('observe') arms before the first admitted tick, on the UI thread, pins intact; an
//! identical rerun after a loading-UI reload succeeds.
use x4::data::{game, player_controller};
use x4::{Address, CText, os};

use super::c_api;
use super::regions_read::block_bytes;
use super::state::STATE;
use super::types::{ALL_CLASSES, BLOCK_MAX, ControllerFn, Env, PAGE, base};

/// The owner of each guard byte (vpl_guard_setup): 1 a region's byte or the reentry flag, 2 + k neighbour k's
/// (never a declared byte: the tables are disjoint), 0 undeclared; the guard counters start again.
fn guard_setup() {
    let page_bytes = PAGE as u32;
    STATE.guard_declared.with_mut(|declared| {
        declared.iter_mut().for_each(|page| page.fill(0));
        for (g, owners) in declared.iter_mut().enumerate() {
            let page = c_api::guard_page(g);
            for region in c_api::regions().iter().filter(|r| r.base == base::IMAGE) {
                for j in 0..region.size {
                    let a = region.offset.wrapping_add(j);
                    if a >= page && a < page.wrapping_add(page_bytes) {
                        owners[(a - page) as usize] = 1;
                    }
                }
            }
        }
        let reentry = player_controller::global::UPDATE_REENTRY.rva;
        for (g, owners) in declared.iter_mut().enumerate() {
            let page = c_api::guard_page(g);
            if reentry >= page && reentry < page.wrapping_add(page_bytes) {
                owners[(reentry - page) as usize] = 1;
            }
        }
        for (k, neighbour) in c_api::neighbours().iter().enumerate() {
            for (g, owners) in declared.iter_mut().enumerate() {
                let (low, high, page) =
                    (neighbour.offset, neighbour.offset.wrapping_add(neighbour.size), c_api::guard_page(g));
                let mut a = low.max(page);
                while a < high && a < page.wrapping_add(page_bytes) {
                    if owners[(a - page) as usize] == 0 {
                        owners[(a - page) as usize] = (2 + k) as u8;
                    }
                    a += 1;
                }
            }
        }
    });
    STATE.guard_have.set(0);
    STATE.guard_ever.with_mut(|ever| ever.iter_mut().for_each(|page| page.fill(0)));
    STATE.undeclared_changes.set(0);
    STATE.neighbour_changes.fill(0);
}

/// 'observe' armed on `base_at` with this controller lookup (vpl_arm_using): an armed module answers whether it
/// runs on the same base; refused without a base or a lookup, or when the block outgrows its buffer.
pub fn arm_using(base_at: Address, controller: Option<ControllerFn>) -> bool {
    if STATE.armed.get() != 0 {
        return STATE.env.get().base == base_at;
    }
    if base_at.is_null() || controller.is_none() || block_bytes(ALL_CLASSES) > BLOCK_MAX as i32 {
        return false;
    }
    STATE.env.set(Env { base: base_at, controller });
    guard_setup();
    STATE.armed.set(1);
    STATE.stage.set(CText::of(c"armed"));
    true
}

/// gate.virtual_players('observe') (vpl_arm): before the first admitted tick, on the UI thread, pins intact.
pub fn arm() -> bool {
    let image = c_api::image();
    if STATE.armed.get() != 0 {
        return STATE.env.get().base == image;
    }
    if c_api::issued() != 0 || os::thread_id() != c_api::ui_thread() || image.is_null() || !c_api::pins() {
        return false;
    }
    arm_using(image, Some(game::proposed::function::PLAYER_CONTROLLER.as_c_fn::<ControllerFn>()))
}
