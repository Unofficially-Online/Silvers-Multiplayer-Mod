/* Mission owners, part: claims of a cue for a slot. */

/* ---- Claims ---- */

static unsigned mpp_once_count; /* claims with MPP_SLOT_ONCE in the table */
static void mpp_once_recount(void) {
    mpp_once_count = 0;
    for (unsigned i = 0; i < mpp_count; i++) {
        if (mpp_owners[i].slot & MPP_SLOT_ONCE) {
            ++mpp_once_count;
        }
    }
}
/* A full table: the claims of cues that are gone leave it, the others keep their order (the same on
 * every PC: the cues are the simulation's). Only with the engine's map at hand. Returns how many left. */
static unsigned mpp_prune(void) {
    unsigned kept = 0;
    if (!uirep_fn.find) {
        return 0;
    }
    for (unsigned i = 0; i < mpp_count; i++) {
        if (uimis_cue(mpp_owners[i].cue)) {
            mpp_owners[kept++] = mpp_owners[i];
        }
    }
    const unsigned gone = mpp_count - kept;
    mpp_count = kept;
    mpp_once_recount();
    InterlockedExchangeAdd64(&mpp_pruned, (LONG64)gone);
    return gone;
}
/* Slot k owns this cue from now on (a later claim by another slot takes it over). 1 claimed, 0 the table is full. k may
 * carry MPP_SLOT_ONCE (mpp_place_fired). */
static int mpp_claim_id(unsigned k, uint64_t cue_id) {
    for (unsigned i = 0; i < mpp_count; i++) {
        if (mpp_owners[i].cue == cue_id) {
            if (mpp_owners[i].slot & MPP_SLOT_ONCE) {
                --mpp_once_count;
            }
            if (k & MPP_SLOT_ONCE) {
                ++mpp_once_count;
            }
            mpp_owners[i].slot = k;
            InterlockedIncrement64(&mpp_claims);
            return 1;
        }
    }
    if (mpp_count >= MPP_OWNERS && !mpp_prune()) {
        InterlockedIncrement64(&mpp_full);
        return 0;
    }
    mpp_owners[mpp_count].cue = cue_id;
    mpp_owners[mpp_count].slot = k;
    ++mpp_count;
    InterlockedIncrement64(&mpp_claims);
    if (k & MPP_SLOT_ONCE) {
        ++mpp_once_count;
    }
    return 1;
}
/* A replayed accept: slot k claims the offer cue with this runtime ID. 1 claimed; 0 when the cue is gone
 * here (the same on every PC when the worlds agree) or the table is full. */
static int mpp_claim(unsigned k, uint64_t cue_id) {
    if (!mpp_armed || k < 1 || k > PILOT_SLOTS) {
        return 0;
    }
    if (!uimis_cue(cue_id)) {
        InterlockedIncrement64(&mpp_claim_gone);
        return 0;
    }
    return mpp_claim_id(k, cue_id);
}
/* The claim of the cue `up` parents above this one: a continued game's claim of a generated mission's root,
 * which Lua cannot name. Claimed at the mission alone, the rest of its tree would run as player 1's. */
static unsigned char *(*mpp_claim_cue)(uint64_t) = NULL; /* tests */
static int mpp_claim_up(unsigned k, uint64_t cue_id, unsigned up) {
    if (!mpp_armed || k < 1 || k > PILOT_SLOTS || up >= MPP_DEPTH) {
        return 0;
    }
    unsigned char *cue = mpp_claim_cue ? mpp_claim_cue(cue_id) : (unsigned char *)uimis_cue(cue_id);
    for (unsigned i = 0; cue && i < up; i++) {
        unsigned char *parent = NULL;
        uintptr_t vt = 0;
        if (!sample_read(cue + MPP_CUE_PARENT, &parent, 8) || !parent || !sample_read(parent, &vt, 8) ||
            vt != (uintptr_t)(X4P(SCRIPT_RNG_CUE_VT))) {
            parent = NULL;
        }
        cue = parent;
    }
    uint64_t id = 0;
    if (!cue || !sample_read(cue + MPP_CUE_ID, &id, 8) || !id) {
        InterlockedIncrement64(&mpp_claim_gone);
        return 0;
    }
    return mpp_claim_id(k, id);
}
