/* Player 1's own collections (a playtest report of 9 Dec, 0.26.4: player 1's pick-ups in
 * player 2's ticker). X4's collect events name no object; delivered by the event order from
 * player 1's object outside every scope, a notice frame (DropCollected,
 * CollectDropFailed_NoCargoStorage) is slot 1's: what it shows runs on client 1 only. The
 * same events of slots 3 and 8 (PILOT_SLOTS) delivered in their scopes stay theirs; another
 * event of player 1's, a source that is no player's, another script, the rule switched off
 * and a forward of slot k's event are as before. */
{
    static _Alignas(16) unsigned char ev_ware[0x40], ev_ammo[0x40], ev_failed[0x40], ev_crafted[0x40],
            ev_crate[0x40], stranger[0x40], pk[0x40];
    void *vtp;
    const LONG64 deeds_was = mpp_notice_deeds1;
    mpp_notice_deeds1 = 0;
    const uint32_t active_was = stats.active, slot_was = stats.slot;
    const int mdp_was = mdp_armed;
    unsigned char *const p3_was = pslots[3].player, *const p8_was = pslots[PILOT_SLOTS].player;
    vtp = X4P(0x2baa230u);
    memcpy(ev_ware, &vtp, 8);
    vtp = X4P(0x2ba9d98u);
    memcpy(ev_ammo, &vtp, 8);
    vtp = X4P(0x2baa2d8u);
    memcpy(ev_failed, &vtp, 8);
    vtp = X4P(0x2baa348u);
    memcpy(ev_crafted, &vtp, 8);
    vtp = X4P(0x2ba9970u);
    memcpy(ev_crate, &vtp,
           8); /* U::CrateOpenedEvent: not one of the four (posted at once, not by the order) */
    unsigned char *const deeds[MPP_DEEDS1] = {ev_ware, ev_ammo, ev_failed, ev_crafted};
    kind = 2;
    memcpy(cue + MPP_EVENT_OBJECT_KIND, &kind, 4);
    memset(cue + MPP_EVENT_PARAM_KIND, 0, 0x10); /* no event.object, no param */
    assert(!mpp_frame_enter(cue) && !mpp_notice_deeds1); /* no delivery: nobody's */
    mdp_armed = 1;
    stats.active = 1;
    for (unsigned i = 0; i < MPP_DEEDS1; i++) {
        event_order_now_source = p1;
        event_order_now_event = deeds[i];
        const unsigned c = mpp_frame_enter(cue);
        assert(c == (MPP_FRAME_OWNED1 | MPP_FRAME_NOTICE) && mpp_depth1 == 1 && mpp_show_slot() == 1 &&
               mpp_notice_open == 1 && mpp_notice_deeds1 == (LONG64)i + 1 && !pstk_scope_slot);
        stats.slot = 1;
        assert(!mdp_foreign()); /* client 1 shows it */
        for (unsigned s = 2; s <= PILOT_SLOTS; s++) {
            stats.slot = s;
            assert(mdp_foreign());
        } /* clients 2..N do not */
        mpp_frame_leave(c);
        assert(!mpp_depth1 && !mpp_notice_open && !mpp_show_slot());
        stats.slot = 2;
        assert(!mdp_foreign()); /* after it: as before */
    }
    event_order_now_source = p1;
    event_order_now_event = ev_crate;
    assert(!mpp_frame_enter(cue) && mpp_notice_deeds1 == MPP_DEEDS1);
    event_order_now_event = ev_ware;
    assert(!mpp_frame_enter(foreign) && mpp_notice_deeds1 == MPP_DEEDS1); /* another script */
    event_order_now_source = stranger;
    assert(!mpp_frame_enter(cue) && mpp_notice_deeds1 == MPP_DEEDS1); /* not player 1's */
    event_order_now_source = p1;
    mpp_notices_on = 0;
    assert(!mpp_frame_enter(cue) && mpp_notice_deeds1 == MPP_DEEDS1);
    mpp_notices_on = 1;
    {
        unsigned char *const kept = pslot_p1;
        pslot_p1 = NULL;
        assert(!mpp_frame_enter(cue));
        pslot_p1 = kept;
    } /* no players named */
    frame.source = SR_TIMED;
    assert(!mpp_frame_enter(cue));
    frame.source = SR_CUE; /* not an event frame */
    /* slots 3 and 8: their own collect event, delivered in their scope (and its forward), is
     * theirs, never slot 1's */
    for (unsigned dk = 3; dk <= PILOT_SLOTS; dk += PILOT_SLOTS - 3) {
        pslots[dk].player = pk;
        event_order_now_source = pk;
        event_order_now_event = ev_ware;
        pstk_scope_slot = dk;
        {
            const unsigned c = mpp_frame_enter(cue);
            assert(c == (MPP_FRAME_OWNED | MPP_FRAME_NOTICE) && mpp_show_slot() == dk &&
                   mpp_notice_open == dk && mpp_notice_deeds1 == MPP_DEEDS1);
            stats.slot = dk;
            assert(!mdp_foreign());
            stats.slot = 1;
            assert(mdp_foreign());
            mpp_frame_leave(c);
        }
        /* the forward of slot dk's event to player 1's listeners: player 1's object as the source
         * stands for slot dk */
        event_order_now_source = p1;
        pvehk_forward_slot = dk;
        {
            const unsigned c = mpp_frame_enter(cue);
            assert(c == (MPP_FRAME_OWNED | MPP_FRAME_NOTICE) && mpp_show_slot() == dk &&
                   mpp_notice_deeds1 == MPP_DEEDS1);
            mpp_frame_leave(c);
        }
        pvehk_forward_slot = 0;
        pstk_scope_slot = 0;
        /* outside every scope (slot dk not seated: delivered plain) its event stays nobody's, as
         * before */
        event_order_now_source = pk;
        assert(!mpp_frame_enter(cue) && mpp_notice_deeds1 == MPP_DEEDS1);
    }
    {
        static char text[8192];
        assert(mpp_status(text, sizeof(text)) > 0 && strstr(text, " deeds1=4"));
    }
    event_order_now_source = event_order_now_event = NULL;
    pslots[3].player = p3_was;
    pslots[PILOT_SLOTS].player = p8_was;
    mdp_armed = mdp_was;
    stats.active = active_was;
    stats.slot = slot_was;
    mpp_notice_deeds1 = deeds_was;
    pstk_scope_slot = 0;
}
