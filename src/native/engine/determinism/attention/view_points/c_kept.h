/* View points, kept C part while the sites are Rust: the lists of X4 functions the tests check
 * (view_points_needs, VIEW_NEEDS, view_points_connect_needs). The Rust lists (patches_install.rs NEEDS,
 * CONNECT_NEEDS) hold the same functions in the same order; VIEW_NEEDS is compared with NEEDS' length at
 * start. They move into the Rust state when the shell generator takes a Needs<N> state entry
 * (CORE-REQUESTS.md "B3i follow-up"). */

static const x4_function *const view_points_needs[] = {
        &x4_fn_positional_compute_attention,
        &x4_fn_object_compute_attention,
        &x4_fn_ship_compute_attention,
        &x4_fn_controllable_compute_attention,
        &x4_fn_room_compute_attention,
        &x4_fn_zone_compute_attention,
        &x4_fn_sector_compute_attention,
        &x4_fn_cluster_compute_attention,
        &x4_fn_component_has_camera_anchor,
        &x4_fn_walkable_module_compute_attention,
        &x4_fn_cutscene_anchor_compute_attention,
        &x4_fn_component_set_attention,
};
static const x4_function *const view_points_connect_needs[] = {&x4_fn_component_connect_to};
#define VIEW_NEEDS (sizeof(view_points_needs) / sizeof(*view_points_needs))
