/* Mission owners, part: join and continue. */

/* ---- Join and continue: the table's hash, text and restore; a slot's active mission set ---- */

/* The claims as the rows compare them: a hash of (cue, slot) in table order. */
static uint64_t mpp_owners_hash(void) {
    uint64_t h = 14695981039346656037ULL;
    for (unsigned i = 0; i < mpp_count; i++) {
        h = (h ^ lockstep_mix(mpp_owners[i].cue * 31u + mpp_owners[i].slot)) * 1099511628211ULL;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (mpp_active[k]) {
            h = (h ^ lockstep_mix(mpp_active[k] * 31u + k + 0x100u)) * 1099511628211ULL;
        }
    }
    return h;
}
/* The table as one line for the join package: "v2|", the claims, "|", the active missions of slots 2..N.
 * 0 when there is no room. */
static int mpp_state(char *out, size_t cap) {
    int n = snprintf(out, cap, "v2|");
    unsigned listed = 0;
    for (unsigned i = 0; n > 0 && (size_t)n < cap && i < mpp_count; i++) {
        n += snprintf(out + n, cap - (size_t)n, "%s%u:%llx", i ? "," : "", mpp_owners[i].slot,
                      (unsigned long long)mpp_owners[i].cue);
    }
    if (n > 0 && (size_t)n < cap) {
        n += snprintf(out + n, cap - (size_t)n, "|");
    }
    for (unsigned k = 2; n > 0 && (size_t)n < cap && k <= PILOT_SLOTS; k++) {
        if (mpp_active[k]) {
            n += snprintf(out + n, cap - (size_t)n, "%s%u:%llx", listed++ ? "," : "", k,
                          (unsigned long long)mpp_active[k]);
        }
    }
    return n > 0 && (size_t)n < cap ? n : 0;
}
/* One "slot:hexid" list up to the text's end or a '|': the rows and their count, -1 malformed. Slots first..PILOT_SLOTS,
 * an ID never 0 and never twice; one_per_slot for the active missions. */
static int mpp_parse_list(const char *text, size_t *at, size_t length, unsigned first, int one_per_slot,
                          mpp_owner_rec *rows, unsigned cap) {
    unsigned count = 0;
    while (*at < length && text[*at] != '|') {
        unsigned slot = 0;
        uint64_t id = 0;
        size_t digits = 0;
        while (*at < length && text[*at] >= '0' && text[*at] <= '9' && slot < 100) {
            slot = slot * 10u + (unsigned)(text[(*at)++] - '0');
            ++digits;
        }
        /* A claim may be a first player's (MPP_SLOT_ONCE). */
        const unsigned plain = one_per_slot ? slot : slot & ~MPP_SLOT_ONCE;
        if (!digits || plain < first || plain > PILOT_SLOTS || *at >= length || text[(*at)++] != ':') {
            return -1;
        }
        digits = 0;
        for (; *at < length && text[*at] != ',' && text[*at] != '|'; (*at)++, digits++) {
            const char c = text[*at];
            const unsigned v = c >= '0' && c <= '9'   ? (unsigned)(c - '0')
                               : c >= 'a' && c <= 'f' ? (unsigned)(c - 'a' + 10)
                                                      : 16u;
            if (v > 15 || digits >= 16) {
                return -1;
            }
            id = id << 4 | v;
        }
        if (!digits || !id || count >= cap) {
            return -1;
        }
        for (unsigned i = 0; i < count; i++) {
            if (rows[i].cue == id || (one_per_slot && rows[i].slot == slot)) {
                return -1;
            }
        }
        if (*at < length && text[*at] == ',' && (++*at == length || text[*at] == '|')) {
            return -1; /* a trailing comma */
        }
        rows[count].cue = id;
        rows[count].slot = slot;
        ++count;
    }
    return (int)count;
}
/* The joiner's admission restores the table natively (session/join/join.h join_admit_mpp) and notes the
 * text's hash here; the probe's later restore of that same text answers 1. */
static uint64_t mpp_admitted_hash;
static uint64_t mpp_text_hash(const char *text, size_t length) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < length; i++) {
        h ^= (unsigned char)text[i];
        h *= 0x100000001b3ull;
    }
    return h | 1u;
}
static int mpp_restore_table(const char *text, size_t length);
/* gate.mpp_restore(text): 1 restored or already admitted, 0 refused. */
static int mpp_restore(const char *text, size_t length) {
    if (mpp_admitted_hash && text && mpp_text_hash(text, length) == mpp_admitted_hash) {
        mpp_admitted_hash = 0;
        return 1;
    }
    return mpp_restore_table(text, length);
}
/* A joiner's table and active missions from the saver's line, armed and still empty: 1 restored; 0 refused
 * and nothing kept. The IDs are the session's, so the cues need not resolve here. */
static int mpp_restore_table(const char *text, size_t length) {
    if (!mpp_armed || mpp_count || mpp_active_open || !text || length < 4 || memcmp(text, "v2|", 3)) {
        return 0;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (mpp_active[k]) {
            return 0;
        }
    }
    static mpp_owner_rec rows[MPP_OWNERS];
    mpp_owner_rec active[PILOT_SLOTS];
    size_t at = 3;
    const int count = mpp_parse_list(text, &at, length, 1, 0, rows, MPP_OWNERS);
    if (count < 0 || at >= length || text[at++] != '|') {
        return 0;
    }
    const int actives = mpp_parse_list(text, &at, length, 2, 1, active, PILOT_SLOTS);
    if (actives < 0 || at != length) {
        return 0;
    }
    memcpy(mpp_owners, rows, (size_t)count * sizeof(*rows));
    mpp_count = (unsigned)count;
    mpp_once_recount();
    for (int i = 0; i < actives; i++) {
        mpp_active[active[i].slot] = active[i].cue;
    }
    return 1;
}
/* A continued game: slot k has its saved active mission again, set by the probe at one fixed tick on
 * every PC. 1 set; 0 refused: not armed, k out of range, no mission now, or another slot's (0 is always
 * taken). An open scope of slot k holds the new one too; slot 1's only outside every frame. */
static int mpp_active_set(unsigned k, uint64_t id) {
    unsigned char *m = NULL;
    if (!mpp_armed || k < 1 || k > PILOT_SLOTS || (k == 1 && mpp_a1_open)) {
        return 0;
    }
    if (id && (!(m = uimis_manager(UIMIS_MISSION_MANAGER)) || !mpp_mission_present(m, id) ||
               mpp_active_foreign(k, id))) {
        return 0;
    }
    if (id && mpp_is_course(id)) {
        InterlockedIncrement64(&mpp_active_courses);
        if (!mpp_active_set(k, 0)) {
            return 0;
        }
        if (mpp_local_slot() == k) {
            mpp_course[k] = id;
            mpp_course_base[k] = 0;
            if (k == 1 && !mpp_active_open) {
                mpp_active_put(m, id);
                mpp_a1_left = id;
            }
        }
        return 1;
    }
    if (k == 1) {
        if (!m && !(m = uimis_manager(UIMIS_MISSION_MANAGER))) {
            return 0;
        }
        mpp_active[1] = id;
        mpp_course[1] = 0;
        mpp_a1_known = 1;
        const uint64_t out = mpp_local_slot() == 1 ? mpp_display(m, 1) : mpp_active[1];
        if (mpp_active_open) {
            mpp_active_saved = out; /* another slot's scope holds the manager now: its leave puts this back */
        } else {
            mpp_active_put(m, out);
        }
        mpp_a1_left = out;
        return 1;
    }
    mpp_active[k] = id;
    mpp_course[k] = 0;
    if (mpp_active_open == k && (m || (m = uimis_manager(UIMIS_MISSION_MANAGER)))) {
        mpp_active_put(m, id);
        if (mpp_active_pres) {
            mpp_active_presented = id;
        }
    }
    return 1;
}
/* Slot k's active mission in the simulation; slot 1's before its first frame is X4's own, the save's (outside
 * every scope only). 1 read; 0 not armed, k out of range or the value unreadable now. */
static int mpp_active_of(unsigned k, uint64_t *id) {
    *id = 0;
    if (!mpp_armed || k < 1 || k > PILOT_SLOTS) {
        return 0;
    }
    if (k == 1 && !mpp_a1_known) {
        unsigned char *m = uimis_manager(UIMIS_MISSION_MANAGER);
        return m && !mpp_active_open && !mpp_a1_open && sample_read(m + MPP_MGR_ACTIVE, id, 8);
    }
    *id = mpp_active[k];
    return 1;
}
/* A continued game's repair, after the saved claims are back: a slot whose active mission is another slot's
 * has none from now on. "k:hexid" per slot repaired, comma separated ("-" none); 0 when it does not fit. */
static int mpp_active_repair(char *out, size_t cap) {
    char list[PILOT_SLOTS * 24 + 2];
    size_t used = 0;
    list[0] = 0;
    if (mpp_armed && !mpp_a1_open) {
        for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
            uint64_t id = 0;
            if (!mpp_active_of(k, &id) || !id) {
                continue;
            }
            const int course = mpp_is_course(id);
            if ((!course && !mpp_active_foreign(k, id)) || !mpp_active_set(k, course ? id : 0)) {
                continue;
            }
            InterlockedIncrement64(&mpp_active_repaired);
            const int w = snprintf(list + used, sizeof(list) - used, "%s%u:%llx", used ? "," : "", k,
                                   (unsigned long long)id);
            if (w > 0 && (size_t)w < sizeof(list) - used) {
                used += (size_t)w;
            }
        }
    }
    const int n = snprintf(out, cap, "%s", used ? list : "-");
    return n > 0 && (size_t)n < cap ? n : 0;
}
