/* Pilot aim present, part: the state and the pins check (types.h holds X4's numbers and the records). */

static paimp_fns paimp_fn;
static paimp_gun paimp_guns[PFIRE_GUNS];
static unsigned paimp_gun_count;
static volatile int paimp_active; /* the value slot answers the table (frame thread, inside slot 10) */
static int paimp_armed, paimp_installed, paimp_pins_checked;
static const char *paimp_why = "-";
static paimp_value_fn paimp_value_original;
/* point: as sampled; now: as the cursor is in this frame; ray: the cursor's ray when the sample was taken
 * (ray_ok) */
static paimp_sample_record paimp_sample;
static uint64_t paimp_refreshed;
static uint64_t paimp_frames, paimp_guns_seen, paimp_shown, paimp_locks, paimp_points, paimp_rest,
        paimp_stale, paimp_shape, paimp_unsolved, paimp_clamped, paimp_values, paimp_icons, paimp_icon_locks,
        paimp_samples;
static float paimp_last_error = -1.0f;
#include "presentation/render/pilot_aim_present/c_shared.h"
static uint64_t paimp_dots, paimp_dots_refused;
static double paimp_dot_sum, paimp_dot_max;
/* The first own gun of the last frame drawn: its presented and simulated joint values, its lock (the trace
 * rows). */
static paimp_last_record paimp_last;
static char paimp_dofs_seen[160] = "-"; /* the first own gun's joints as found: type:min:max */
static unsigned (*paimp_own_override)(void); /* tests */

static int paimp_pins(void) {
    if (!paimp_pins_checked) {
        paimp_pins_checked = 1;
        int32_t offset = 0;
        void *entry = NULL;
        for (unsigned i = 0; i < sizeof(paimp_pins_list) / sizeof(*paimp_pins_list); i++) {
            if (!hash_ok(X4P(paimp_pins_list[i].rva), paimp_pins_list[i].size, paimp_pins_list[i].sha)) {
                paimp_pins_checked = -1;
            }
        }
        if (!read_local(X4P(PAIMP_VBT_OFFSET), &offset, 4) || offset != (int32_t)PAIMP_VALUE_AT) {
            paimp_pins_checked = -1;
        }
        if (!read_local(X4B(pnat_base, PAIMP_VALUE_VTABLE) + PAIMP_VALUE_SLOT, &entry, 8) ||
            entry != (void *)(X4P(PAIMP_VALUE_THUNK))) {
            paimp_pins_checked = -1;
        }
    }
    return paimp_pins_checked > 0;
}
