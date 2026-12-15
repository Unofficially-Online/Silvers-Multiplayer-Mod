/* Engine entry lookup and require_docked checks use the pinned functions and the slot tag table. */
static unsigned char *uics_slot_player(unsigned k) {
    unsigned char *universe = NULL, *player = NULL;
    if (uics_slot_player_test) {
        return uics_slot_player_test(k);
    }
    if (k >= 2 && k <= PILOT_SLOTS) {
        return pslots[k].player;
    }
    if (pslot_p1) {
        return pslot_p1;
    }
    if (!pnat_base || !read_local(X4B(pnat_base, VPL_UNIVERSE), &universe, 8) || !universe ||
        !x4_universe_read_player_at(universe, &player, 8)) {
        return NULL;
    }
    return player;
}

/* A player's entry of the part. The transporter locks the nearby list regardless of which list the floor part
 * itself uses for the ride effect (nearby: that list, ui_compslot/c_kept_booth.h). */
static unsigned char *uics_entry_in(unsigned char *player, unsigned char *component, unsigned char *record,
                                    int nearby) {
    unsigned char *entry = NULL;
    int fault = 0;
    if (!player || !component || !record) {
        return NULL;
    }
    if (uics_entry_test) {
        return uics_entry_test(player, component, record);
    }
    if (!uics_parts_pinned) {
        return NULL;
    }
    uint64_t flags = 0;
    if (!nearby && !read_local(record + UICS_RECORD_FLAGS, &flags, 8)) {
        return NULL;
    }
    __try {
        entry = uics_entry_fns[nearby || (flags & UICS_RECORD_ABOVE) ? 1 : 0](player, component, record);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (fault) {
        InterlockedIncrement64(&uics_faults);
        return NULL;
    }
    return entry;
}
static unsigned char *uics_part_entry(unsigned char *player, unsigned char *component,
                                      unsigned char *record) {
    return uics_entry_in(player, component, record, 0);
}

static int uics_part_docked(unsigned char *component, unsigned char *record) {
    int tag = 0, has = 0, fault = 0;
    if (uics_docked_test) {
        return uics_docked_test(component, record);
    }
    if (!pnat_base || !pfslot_fn.tag_has || !read_local(X4B(pnat_base, UICS_REQUIRE_DOCKED_TAG), &tag, 4)) {
        return 0;
    }
    __try {
        has = pfslot_fn.tag_has(record + PFSLOT_RECORD_TAGS, &tag) != 0 &&
              !pfslot_ancestor(component, UICS_DOCK_CLASS);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (fault) {
        InterlockedIncrement64(&uics_faults);
        return 0;
    }
    return !has;
}
static int uics_can_toggle(void) {
    return uics_toggle_test || uics_toggle_x4;
}
static int uics_toggle(unsigned char *player, unsigned char *component, unsigned char *record) {
    uics_toggle_fn toggle = uics_toggle_test ? uics_toggle_test : uics_toggle_x4;
    int fault = 0;
    __try {
        toggle(player, component, record);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (fault) {
        InterlockedIncrement64(&uics_faults);
        return 0;
    }
    return 1;
}

#include "presentation/ui/menus/ui_compslot/c_kept_lift.h"
#include "presentation/ui/menus/ui_compslot/c_kept_booth.h"
