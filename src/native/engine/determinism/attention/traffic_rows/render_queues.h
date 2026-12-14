/* Traffic rows, part: the render pass's queues. */

/* ---- The render pass's queues ---- */

/* 0x8ac5af: the late queue (b = 2 for the pass's). In 'observe' the pass's answers "not queued" (the tree's
 * header). */
static void **tq_late(void *tree, void **out, void *record) {
    InterlockedIncrement64(&rc_stub_calls[TQ_LATE_CALL]);
    const int ours = tp_ours();
    if (ours) {
        InterlockedIncrement64(&tp_late[1]);
    } else {
        InterlockedIncrement64(&tq_late_count);
        InterlockedIncrement64(&tp_late[0]);
    }
    uint64_t id = 0;
    if (record) {
        read_local(record, &id, 8);
    }
    rc_pick_note_ab(0x10bu, tree ? (unsigned char *)tree - 0x290 : NULL, RC_OBJ_R12_TRAFFIC, 0, (uint32_t)id,
                    ours ? 2 : 0, 0);
    if (ours && tp_mode == TP_OBSERVE) {
        *out = tree;
        return out;
    }
    return (tq_late_native ? tq_late_native
                           : (tq_late_fn)(void *)(X4P(rc_calls[TQ_LATE_CALL].target)))(tree, out, record);
}
/* The jump at 0x8abf2d: the member's slot 9 as natively; a row when a tracked member not yet queued (entry ==
 * header) is queued. */
static char tq_tracked(void *member, void *entry, void *header) {
    const char tracked = ((tq_member_fn)(*(void ***)member)[0x48 / 8])(member);
    if (!tracked || entry != header) {
        return tracked;
    }
    const int ours = tp_ours();
    uint64_t id = 0;
    read_local((unsigned char *)member + 8, &id, 8);
    if (ours) {
        InterlockedIncrement64(&tp_early[1]);
    } else {
        InterlockedIncrement64(&tq_early_count);
        InterlockedIncrement64(&tp_early[0]);
    }
    rc_pick_note_ab(0x10au, header ? (unsigned char *)header - 0x290 : NULL, RC_OBJ_R12_TRAFFIC, 0,
                    (uint32_t)id, ours ? 2 : 1, 0);
    return tp_skip(ours) ? 0 : tracked; /* not queued where this call must not write */
}
#include "determinism/attention/traffic_rows/c_kept_early.h"
