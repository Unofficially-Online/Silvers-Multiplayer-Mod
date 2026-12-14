/* Virtual players, part: the handler kind and the state. */

static unsigned vpl_handler_kind(uintptr_t handler, const unsigned char *base) {
    if (handler < (uintptr_t)base || X4RB(base, handler) >= VPL_IMAGE_SPAN) {
        return VPL_H_UNKNOWN;
    }
    unsigned rva = (unsigned)(X4RB(base, handler));
    for (unsigned i = 0; i < VPL_HANDLER_COUNT; i++) {
        if (vpl_handlers[i].rva == rva) {
            return vpl_handlers[i].kind;
        }
    }
    return VPL_H_UNKNOWN;
}
static vpl_env vpl_e;
static int vpl_armed, vpl_census_done;
static const char *vpl_stage = "off";
static uint64_t vpl_passes, vpl_missing, vpl_identity_changes, vpl_config_changes, vpl_reentry_seen,
        vpl_unbound, vpl_read_failures, vpl_last_tick;
static uint64_t vpl_class_changes[VPL_CLASSES], vpl_class_hash[VPL_CLASSES];
static uint64_t vpl_region_changes[VPL_REGION_COUNT], vpl_region_first[VPL_REGION_COUNT],
        vpl_region_last[VPL_REGION_COUNT];
static uint64_t vpl_changed_mask; /* regions that changed in the last pass */
static unsigned char vpl_now[VPL_BLOCK_MAX], vpl_prev[VPL_BLOCK_MAX];
static int vpl_have_prev;
static void *vpl_seen_player, *vpl_seen_controller, *vpl_seen_component;
static unsigned char vpl_guard_prev[VPL_GUARD_COUNT][4096], vpl_guard_declared[VPL_GUARD_COUNT][4096],
        vpl_guard_ever[VPL_GUARD_COUNT][4096 / 8];
static int vpl_guard_have;
static uint64_t vpl_undeclared_changes, vpl_neighbour_changes[VPL_NEIGHBOUR_COUNT];
static unsigned vpl_census[3][VPL_H_KINDS], vpl_census_nodes;
static vpl_census_entry vpl_census_list[VPL_CENSUS_LIST];
static unsigned vpl_census_listed, vpl_census_dropped, vpl_census_failures;
