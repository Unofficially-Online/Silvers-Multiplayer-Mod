/* World position passive hooks: the callback table a second observer plugs into the position receipts.
 * One table at most, null by default; world_safe_position.h sets it. Its callbacks only watch: the wrapper
 * always makes the one call of X4's original, also for a refused scope or an exception.
 * Part of native_gate_world_safe_position (diagnostic, off by default).
 * History: docs/native/history/world_position.md */

/* Entry points.
 *   wp_passive   read by the wrappers of world_position.h for every call; set once by world_safe_position.h
 *                (gps_configure_using, UI thread, before the first step, under wp_lock and gps_lock) */

/* ---- The callback table ---- */

struct wp_scope;
typedef struct wp_passive_callbacks {
    void (*begin)(struct wp_scope *, void *, void *, void *, void *, uintptr_t, uintptr_t);
    void (*normal)(struct wp_scope *, uintptr_t);
    void (*finish)(struct wp_scope *, unsigned);
    void (*radius_begin)(struct wp_scope *, void *, void *, void *, uintptr_t, uintptr_t);
    void (*radius_normal)(struct wp_scope *, float);
    void (*radius_finish)(struct wp_scope *, unsigned);
    void (*sample_begin)(struct wp_scope *, void *, float, unsigned, unsigned, uintptr_t, uintptr_t);
    void (*sample_normal)(struct wp_scope *, float);
    void (*sample_finish)(struct wp_scope *, unsigned);
} wp_passive_callbacks;
static const wp_passive_callbacks *wp_passive;
