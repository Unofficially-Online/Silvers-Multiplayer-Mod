/* Step trace, part: a ship's kept calls into its step record. */

/* ---- A ship's kept calls into its step record ---- */

/* Into the step record (after the step): the slot's kept entries, the rest zero; the slot starts again. */
static void st_fm_take(int watched, st_record_t *r) {
    memset(r->formation, 0, sizeof(r->formation));
    memset(r->path, 0, sizeof(r->path));
    st_slot_lock(watched);
    const uint32_t calls = st_fm[watched].calls, kept = calls < ST_FM_ENTRIES ? calls : ST_FM_ENTRIES;
    memcpy(r->formation, st_fm[watched].words, kept * ST_FM_WORDS * 4u);
    for (uint32_t k = 0; k < kept; k++) {
        r->formation[k * ST_FM_WORDS + ST_FM_WORDS - 1] = calls;
    }
    st_fm[watched].calls = 0;
    const uint32_t pt = st_fm[watched].pt_calls, pt_kept = pt < ST_PT_ENTRIES ? pt : ST_PT_ENTRIES;
    memcpy(r->path, st_fm[watched].path, pt_kept * ST_PT_WORDS * 4u);
    for (uint32_t k = 0; k < pt_kept; k++) {
        r->path[k * ST_PT_WORDS + ST_PT_WORDS - 1] = pt;
    }
    st_fm[watched].pt_calls = 0;
    memset(r->settarget, 0, sizeof(r->settarget));
    const uint32_t sg = st_fm[watched].sg_calls, sg_kept = sg < ST_SG_ENTRIES ? sg : ST_SG_ENTRIES;
    memcpy(r->settarget, st_fm[watched].settarget, sg_kept * ST_SG_WORDS * 4u);
    for (uint32_t k = 0; k < sg_kept; k++) {
        r->settarget[k * ST_SG_WORDS + ST_SG_WORDS - 1] = sg;
    }
    st_fm[watched].sg_calls = 0;
    memset(r->pathset, 0, sizeof(r->pathset));
    const uint32_t ps = st_fm[watched].ps_calls, ps_kept = ps < ST_PS_ENTRIES ? ps : ST_PS_ENTRIES;
    memcpy(r->pathset, st_fm[watched].pathset, ps_kept * ST_PS_WORDS * 4u);
    for (uint32_t k = 0; k < ps_kept; k++) {
        r->pathset[k * ST_PS_WORDS + ST_PS_WORDS - 1] = ps;
    }
    st_fm[watched].ps_calls = 0;
    if (st_fm[watched].hw_calls) {
        memcpy(r->hwcap, st_fm[watched].hwcap, sizeof(r->hwcap));
        r->hwcap[ST_HW_WORDS - 1] = st_fm[watched].hw_calls;
    } else {
        memset(r->hwcap, 0, sizeof(r->hwcap));
    }
    st_fm[watched].hw_calls = 0;
    memset(r->spcap, 0, sizeof(r->spcap));
    const uint32_t sp = st_fm[watched].sp_calls, sp_kept = sp < ST_SP_CAPS ? sp : ST_SP_CAPS;
    memcpy(r->spcap, st_fm[watched].spcap, sp_kept * ST_SP_WORDS * 4u);
    for (uint32_t k = 0; k < sp_kept; k++) {
        r->spcap[k * ST_SP_WORDS + ST_SP_WORDS - 1] = sp;
    }
    st_fm[watched].sp_calls = 0;
    st_slot_unlock(watched);
}
