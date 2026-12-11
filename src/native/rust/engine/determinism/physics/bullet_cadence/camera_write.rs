//! The player camera as X4's camera distance sees it, as text for the status row: mode, anchor, whether a
//! cutscene camera is set, the view-cache indexes, and per view bank the attached component and the number of
//! cached transforms (C's bullet_cadence_camera). Diagnostic; guarded reads; IDs are runtime IDs.
use x4::c::c_int;
use x4::data::{camera, component, cutscene_manager, universe};
use x4::{Address, Component, Row, image};

/// View banks shown.
const BANKS: usize = 2;

/// A guarded pointer read at `at`; NULL when unreadable (C's read_local into a NULL-initialised pointer).
fn pointer_read(at: Address) -> Address {
    at.read::<Address>().unwrap_or(Address::NULL)
}

/// The runtime ID of the component at `object`, 0 for NULL or unreadable.
fn id_read(object: Address) -> u64 {
    object.component().and_then(Component::runtime_id).unwrap_or(0)
}

/// The camera text into `out` as C's snprintf calls write it; their counted length ("none" without a camera).
pub fn camera_write(out: &mut [u8]) -> c_int {
    let capacity = out.len();
    let mut row = Row::begin(out);
    let player_camera = image::read_global::<Address>(&universe::global::INSTANCE)
        .filter(|universe| !universe.is_null())
        .map(|universe| pointer_read(universe.offset(universe::proposed::PLAYER_CAMERA)))
        .unwrap_or(Address::NULL);
    if player_camera.is_null() {
        row.append_text("none");
        return row.length();
    }
    let cut_camera = image::read_global::<Address>(&cutscene_manager::global::INSTANCE)
        .filter(|cutscene| !cutscene.is_null())
        .map(|cutscene| pointer_read(cutscene.offset(cutscene_manager::CAMERA)))
        .unwrap_or(Address::NULL);
    let mode = player_camera.offset(camera::MODE).read::<u32>().unwrap_or(0);
    let anchor_id = id_read(pointer_read(player_camera.offset(camera::ANCHOR)));
    let index = image::read_global::<u32>(&component::global::VIEW_CACHE_INDEX).unwrap_or(0);
    let alt = image::read_global::<u32>(&component::global::VIEW_CACHE_LATEST_INDEX).unwrap_or(0);
    row.format_u32(c"%u", mode).append_text(":");
    row.format_u64(c"%llx", anchor_id).append_text(":");
    row.format_u32(c"%u", u32::from(!cut_camera.is_null())).append_text(":");
    row.format_u32(c"%u", index).append_text(":");
    row.format_u32(c"%u", alt);
    for bank in 0..BANKS {
        let n = row.length();
        if n <= 0 || n as usize >= capacity {
            break;
        }
        let at = player_camera.offset(bank * camera::proposed::VIEW_BANK_BYTES as usize);
        let attached_id = id_read(pointer_read(at.offset(camera::VIEW_BANKS)));
        let count = at.offset(camera::CACHED_CONTEXT_COUNT).read::<u64>().unwrap_or(u64::MAX);
        let shown = if count == u64::MAX { -1 } else { count as i64 };
        row.append_text(":").format_u64(c"%llx", attached_id).append_text("/").format_i64(c"%lld", shown);
    }
    row.length()
}
