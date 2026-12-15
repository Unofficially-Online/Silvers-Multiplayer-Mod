//! The joiner's refusals of a package (join_load): this client's own fixture configuration against the package,
//! the package's version, and the admission's unpaired sample rows for the Lua probe.
use core::ffi::c_int;

use x4::{CText, Row};

use super::c_api::{
    KEY_SAVED, PACKAGE_VERSION, STRICT, Tables, VIEW_BARE, VIEW_DRIFT, VIEW_NAV, fence_ticks_on_c,
    fixture_actor_saved, flag_fence_ticks_c, flag_probe_roles, flag_storage_ticks_c, forced_ref_on_c,
    join_anit_on_c, join_ids_on_c, probe_roles_on, route_forced_flag_c, row_count, row_text,
    snapshot_configured, storage_ticks_on_c, view_name,
};

/// The snapshot fixture's actors (C's 12: snapshot_actors[12], the GATE record's fixture[12]).
const FIXTURE_ACTORS: u32 = 12;

/// The session tick from which every client has enrolled the fixture's actors.
const FIXTURE_TICK: u64 = 4;

/// C's first checks in join_config_refused: the package's forced_ref / storage_ticks (needs join IDs and ANIT) /
/// fence_ticks payloads against this client's native_gate_join_* switches; true with the reason in `why`.
fn switches_refused(t: Tables, why: &mut Row) -> bool {
    let on = |value: c_int| value != 0;
    if t.route_head_flags().is_some_and(|flags| (flags & route_forced_flag_c() != 0) != on(forced_ref_on_c()))
    {
        why.append_text("forced_ref");
        return true;
    }
    let storage = on(storage_ticks_on_c());
    if (t.flags() & flag_storage_ticks_c() != 0) != storage
        || (storage && (!on(join_ids_on_c()) || !on(join_anit_on_c())))
    {
        why.append_text("storage_ticks");
        return true;
    }
    if (t.flags() & flag_fence_ticks_c() != 0) != on(fence_ticks_on_c()) {
        why.append_text("fence_ticks");
        return true;
    }
    false
}

/// C's join_config_refused: the configured fixture's twelve actors against the package (past tick 4, saved
/// identities, the session's bindable views); true with the reason in `why` (snprintf's cut).
pub fn config_refused(t: Tables, why: &mut Row) -> bool {
    // native_gate_join_probe_roles: the package's AGCB probe order and this client agree
    if t.agcb_count() != 0 && (t.flags() & flag_probe_roles() != 0) != probe_roles_on() {
        why.append_text("probe_roles");
        return true;
    }
    if switches_refused(t, why) {
        return true;
    }
    if !snapshot_configured() {
        return false;
    }
    if t.tick() < FIXTURE_TICK {
        why.append_text("fixture_early:").append_u64(t.tick());
        return true;
    }
    for a in 0..FIXTURE_ACTORS {
        let mut found = false;
        let mut i = 0;
        while i < t.id_count() && !found {
            found = t.id_class(i) == KEY_SAVED && t.id_portable(i) == fixture_actor_saved(a);
            i += 1;
        }
        if !found {
            why.append_text("fixture_unmapped:").append_hex64(fixture_actor_saved(a));
            return true;
        }
    }
    // the session's view of each actor at T: the joiner binds what the session's gate saw
    if !t.fixture_any() {
        why.append_text("fixture_view_missing");
        return true;
    }
    for a in 0..FIXTURE_ACTORS {
        let view = t.fixture_view(a);
        if view != VIEW_NAV && view != VIEW_DRIFT && view != VIEW_BARE {
            why.append_text("fixture_view:")
                .append_uint(a + 1)
                .append_text(":")
                .append_ctext(view_name(view));
            return true;
        }
    }
    false
}

/// C's join_version_refused: a strict joiner refuses a package older than this build's (a version 1 one carries
/// no HEALTH or POSE, a version 2 one no SHIELD, NAV, ATTN or KEYS); a report joiner admits it.
pub fn version_refused(t: Tables, mode: i32) -> bool {
    t.version() < PACKAGE_VERSION && mode == STRICT
}

/// C's join_version_name: the refusal's name of an old package version.
pub fn version_name(version: u32) -> CText {
    CText::of(match version {
        0..2 => c"package_v1",
        2 => c"package_v2",
        3 => c"package_v3",
        4 => c"package_v4",
        5 => c"package_v5",
        6 => c"package_v6",
        7 => c"package_v7",
        8 => c"package_v8",
        9 => c"package_v9",
        10 => c"package_v10",
        11 => c"package_v11",
        _ => c"package_v12",
    })
}

/// C's join_unpaired_row (gate.join_unpaired(i)): the i-th unpaired sample row of the admission (1-based); NULL
/// past the last.
pub fn unpaired_row(i: u32) -> CText {
    if i >= 1 && i <= row_count() { row_text(i - 1) } else { CText::NULL }
}
