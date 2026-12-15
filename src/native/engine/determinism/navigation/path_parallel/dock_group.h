/* Flag tasks with an active behaviour or a pending waypoint request during the key stage. */
static void pdock_key(uint32_t i, const unsigned char *agent) {
    if (!pdock_mode) {
        pdock_flag[i] = 0;
        pdock_steer[i] = 0;
        return;
    }
    const unsigned char *model = pdock_model(agent);
    pdock_steer[i] = model != NULL;
    pdock_flag[i] = !model                         ? 0
                    : pdock_model_behaviour(model) ? PDOCK_FLAG_ACTIVE
                    : pdock_asked(agent)           ? PDOCK_FLAG_ASKED
                                                   : 0;
}
/* After formations, group flagged tasks by the first one. Observe mode counts without merging. */
static void pdock_merge(uint32_t t) {
    if (!pdock_mode) {
        return;
    }
    uint32_t first = UINT32_MAX, count = 0;
    for (uint32_t i = 0; i < t; i++) {
        if (!pdock_flag[i]) {
            continue;
        }
        ++count;
        pdock_seq[i] = 0;
        pdock_asked_sum += pdock_flag[i] == PDOCK_FLAG_ASKED;
        if (first == UINT32_MAX) {
            first = i;
            continue;
        }
        if (ppar_find(i) != ppar_find(first)) {
            ++pdock_at_risk;
            if (pdock_mode == PDOCK_ON) {
                ppar_union(first, i);
                ++pdock_merged;
            }
        }
    }
    pdock_flagged += count;
    ++pdock_passes;
}
