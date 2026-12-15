{
    script_rng_frame frame;
    memset(&frame, 0, sizeof(frame));
    script_rng_frame *const current_was = script_rng_current;
    const int state = 0;
    memcpy(data + 0x10, &state, 4);
    memset(spl_speakers, 0, sizeof(spl_speakers));
    spl_voices_noted = 0;
    pstk_scope_slot = 0;
    mpp_depth = 0;
    mpp_depth1 = 0;
    frame.id.kind = SCRIPT_RNG_MD;
    script_rng_current = &frame;
    spl_queue_note(data);
    assert(!spl_speaker_owner(data) && spl_speaker_voice(data) == 1 && spl_voices_noted == 1);
    spl_next(data);
    assert(test_spl_next_seen == 1);
    /* client 2: muted */
    stats.slot = 1;
    spl_next(data);
    assert(test_spl_next_seen == 0);
    stats.slot = 2;
    /* client 1: voiced */
    assert(spl_muted == 1);
    frame.id.kind = SCRIPT_RNG_AI;
    spl_queue_note(data);
    assert(!spl_speaker_voice(data));
    /* an AI frame nobody commands */
    spl_next(data);
    assert(test_spl_next_seen == 1);
    /* the step's answer again */
    mpp_cmd_show_depth[3] = 1;
    spl_queue_note(data);
    assert(spl_speaker_voice(data) == 3 && !spl_speaker_owner(data));
    mpp_cmd_show_depth[3] = 0;
    stats.slot = 3;
    assert(spl_set(1));
    spl_next(data);
    assert(test_spl_next_seen == 0);
    stats.slot = 2;
    /* client 3: voiced */
    frame.id.kind = SCRIPT_RNG_MD;
    pstk_scope_slot = 2;
    spl_queue_note(data);
    assert(spl_speaker_owner(data) == 2);
    pstk_scope_slot = 0;
    /* slot 2's scope: its own rule */
    memset(spl_speakers, 0, sizeof(spl_speakers));
    spl_conv_note(id, 2);
    spl_queue_note(data);
    assert(spl_speaker_owner(data) == 2 && spl_speaker_voice(data) == 2 && spl_voices_noted == 2);
    /* a conversation's person stays its own */
    {
        char status[1024];
        assert(spl_status(status, sizeof(status)) > 0 && strstr(status, " voices=2"));
    }
    script_rng_current = current_was;
    memset(spl_speakers, 0, sizeof(spl_speakers));
}
