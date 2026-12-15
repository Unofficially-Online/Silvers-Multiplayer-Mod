/* An owned frame may signal a waiting static cue in a different script. Remember only which
 * client should present its next unscoped frame. No claim, listener or player scope changes. */
static void mdp_signal_note(uint64_t id, unsigned slot, uint64_t tick) {
    unsigned i = 0;
    while (i < mdp_signal_count && mdp_counts.signals[i].id != id) {
        ++i;
    }
    if (i == MDP_SIGNALS) {
        memmove(mdp_counts.signals, mdp_counts.signals + 1, (i - 1) * sizeof(*mdp_counts.signals));
        --i;
    } else if (i == mdp_signal_count) {
        ++mdp_signal_count;
    }
    mdp_counts.signals[i].id = id;
    mdp_counts.signals[i].slot = slot;
    mdp_counts.signals[i].tick = tick;
}

/* Consume the matching note even when it is stale. */
static unsigned mdp_signal_shift(uint64_t id, uint64_t tick) {
    for (unsigned i = 0; i < mdp_signal_count; i++) {
        if (mdp_counts.signals[i].id == id) {
            const uint64_t age = tick - mdp_counts.signals[i].tick;
            const unsigned slot = age <= MDP_SIGNAL_TICKS ? mdp_counts.signals[i].slot : 0u;
            --mdp_signal_count;
            memmove(mdp_counts.signals + i, mdp_counts.signals + i + 1,
                    (mdp_signal_count - i) * sizeof(*mdp_counts.signals));
            return slot;
        }
    }
    return 0;
}

#include "x4/md_presentation/signal.h"
