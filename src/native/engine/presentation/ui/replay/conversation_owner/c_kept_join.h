/* Conversation owner, part kept in C in both builds: the hot join's text (snprintf; sscanf with a trailing %c
 * that refuses trailing characters). */

/* "v3|owner:tick:left_idle:ended:ended_tick:grace". Read too: "v2|..." with the grace CVO_GRACE, and
 * "v1|owner:tick:left_idle" with nothing ended. */
static int cvo_join_state(char *out, size_t cap) {
    int n = snprintf(out, cap, "v3|%u:%llu:%d:%u:%llu:%u", cvo_owner, (unsigned long long)cvo_owner_tick,
                     cvo_owner_left_idle, cvo_ended, (unsigned long long)cvo_ended_tick, cvo_owner_grace);
    return n > 0 && (size_t)n < cap ? n : 0;
}
static int cvo_join_restore(const char *text, size_t length) {
    char copy[64];
    unsigned owner = 0, left = 0, ended = 0, grace = CVO_GRACE;
    unsigned long long tick = 0, ended_tick = 0;
    char end = 0;
    if (!cvo_armed || length < 4 || length >= sizeof(copy)) {
        return 0;
    }
    memcpy(copy, text, length);
    copy[length] = 0;
    if (!strncmp(copy, "v3|", 3)) {
        if (sscanf(copy, "v3|%u:%llu:%u:%u:%llu:%u%c", &owner, &tick, &left, &ended, &ended_tick, &grace,
                   &end) != 6 ||
            ended > PILOT_SLOTS || (grace != CVO_GRACE && grace != CVO_ANSWER_GRACE)) {
            return 0;
        }
    } else if (!strncmp(copy, "v2|", 3)) {
        if (sscanf(copy, "v2|%u:%llu:%u:%u:%llu%c", &owner, &tick, &left, &ended, &ended_tick, &end) != 5 ||
            ended > PILOT_SLOTS) {
            return 0;
        }
    } else if (sscanf(copy, "v1|%u:%llu:%u%c", &owner, &tick, &left, &end) != 3) {
        return 0;
    }
    if (owner > PILOT_SLOTS || left > 1) {
        return 0;
    }
    cvo_owner = owner;
    cvo_owner_tick = tick;
    cvo_owner_left_idle = (int)left;
    cvo_ended = ended;
    cvo_ended_tick = ended_tick;
    cvo_owner_grace = grace;
    return 1;
}
