/* Pilot predict, part: slot 10: the displayed pose in the ship's pose block while X4 draws, then back. */

/* The own ship's display prediction (presentation/render/own_predict.h) shares this slot-10 call pair. */
static int opred_present_enter(void);
static void opred_present_leave(int entered);
/* Slot 10 on the MoveWorker, from the render RNG split's wrapper, before the
 * original: put this tick's displayed pose into the ship's pose block [A]
 * after re-checking that the block still is the one slot 6 verified and holds
 * S(T). Returns 1 when substituted; predict_present_leave must follow. */
static int predict_present_enter_pilot(void) {
    if (!predict_armed || predict_mode != PREDICT_PRESENT || !stats.active || stats.slot < 1 ||
        stats.slot > pilot_slot_count) {
        return 0;
    }
    ++predict_present_calls;
    if (predict_present_open) {
        InterlockedIncrement64(&predict_present_failures);
        predict_stage = "present_nested";
        return 0;
    }
    predict_slot *p = &predict_slots[stats.slot - 1];
    const pilot_slot *s = &pilot_slots[stats.slot - 1];
    if (!p->present_ready || p->present_tick != stats.issued || pilot_frame_tick != stats.issued) {
        ++predict_present_stale;
        return 0;
    }
    p->present_ready = 0; /* one render per admitted tick */
    unsigned char *block = NULL, *other = NULL, *parent = NULL;
    uint64_t cached = 0;
    float now[16], shown[16];
    double deviation[2];
    if (!predict_view_block(s->object, &block, &other, &cached) || !block || block == other ||
        !read_local(s->object + 0x70, &parent, 8) || cached != (uint64_t)(uintptr_t)parent ||
        !read_local(block, now, sizeof(now))) {
        ++predict_present_refused;
        return 0;
    }
    predict_view_deviation(now, p->present_sim, deviation);
    if (deviation[0] > PREDICT_VIEW_POSITION || deviation[1] > PREDICT_VIEW_ROTATION) {
        ++predict_present_refused;
        return 0;
    }
    memcpy(shown, now, sizeof(shown));
    for (unsigned i = 0; i < 4; i++) {
        memcpy(shown + 4 * i, p->present_shown + 3 * i, 3 * sizeof(float)); /* w components stay */
    }
    memcpy(predict_present_saved, now, sizeof(now));
    memcpy(predict_present_written, shown, sizeof(shown));
    if (!predict_write(block, shown, sizeof(shown))) {
        ++predict_present_refused;
        return 0;
    }
    predict_present_block = block;
    predict_present_open = 1;
    ++predict_present_applied;
    return 1;
}
/* After the original (also on unwind): restore S(T) unless the engine wrote
 * the block meanwhile. A block left holding the displayed pose is a failure. */
static void predict_present_leave_pilot(int entered) {
    if (!entered) {
        return;
    }
    float current[16];
    if (!predict_present_open || !read_local(predict_present_block, current, sizeof(current))) {
        InterlockedIncrement64(&predict_present_failures);
        predict_stage = "present_unreadable";
    } else if (!memcmp(current, predict_present_written, sizeof(current))) {
        if (predict_write(predict_present_block, predict_present_saved, sizeof(predict_present_saved))) {
            ++predict_present_restored;
        } else {
            InterlockedIncrement64(&predict_present_failures);
            predict_stage = "present_restore";
        }
    } else {
        ++predict_present_foreign;
    }
    predict_present_open = 0;
    predict_present_block = NULL;
}
/* Both presenters: bit 0 the pilot prototype's substitution, bit 1 the stock slots' (own predict). */
static int predict_present_enter(void) {
    int own = opred_present_enter() ? 2 : 0;
    return predict_present_enter_pilot() | own;
}
static void predict_present_leave(int entered) {
    if (entered & 1) {
        predict_present_leave_pilot(1);
    }
    if (entered & 2) {
        opred_present_leave(1);
    }
}
/* Main-thread gate tick: any present failure stops the gate (reason 101). */
static int predict_check_live(void) {
    return !predict_armed || predict_mode != PREDICT_PRESENT ||
           !InterlockedCompareExchange64(&predict_present_failures, 0, 0);
}
