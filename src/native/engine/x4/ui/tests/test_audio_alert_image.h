    /* the attack alert: X4's functions as pinned */
assert(laud_attacks.alert == (laud_alert_fn)(void *)(X4P(LAUD_ALERT_FN)) &&
       laud_attacks.event == (laud_event_fn)(void *)(X4P(LAUD_ATTACK_EVENT)) &&
       laud_attacks.pilot == (laud_pilot_fn)(void *)(X4P(LAUD_PILOT)));
/* Verify the recipient check and the cooldown accesses. */
assert(!memcmp(X4P(LAUD_ALERT_FN), "\x48\x3b\xd1\x0f\x85", 5) &&
       !memcmp(X4P(0x706886u), "\x66\x0f\x2f\x91\xa8\x69\x00\x00", 8) &&
       !memcmp(X4P(0x7069a1u), "\xf2\x0f\x11\xb7\xa8\x69\x00\x00", 8) &&
       !memcmp(X4P(LAUD_ALERT_SOUND + 5u), "\x48\x8d\x43\x50", 4));
/* Check the sound arguments at the call site. */
{
    int32_t d;
    memcpy(&d, X4P(0x70696au) + 3, 4);
    assert(!memcmp(X4P(0x70696au), "\x4c\x8d\x05", 3) && X4REL(0x706971u, d) == LAUD_SOUND_NONE);
}
{
    int32_t d;
    memcpy(&d, X4P(0x706979u) + 3, 4);
    assert(!memcmp(X4P(0x706979u), "\x48\x8b\x0d", 3) && X4REL(0x706980u, d) == LAUD_SOUND_MANAGER);
}
assert(!memcmp(X4P(0x70692au), "\xc7\x44\x24\x60\x51\x00\x00\x00", 8));
/* Check that the player receives this event through the expected slot. */
{
    const unsigned char *slot = X4P(0x2b329a8u + 0xab0u);
    uintptr_t fn;
    memcpy(&fn, slot, 8);
    assert(fn == (uintptr_t)X4P(LAUD_ALERT_FN));
}
assert(!memcmp(X4P(0x9c877au), "\x48\x8b\x02", 3) &&
       !memcmp(X4P(0x9c8797u), "\x48\x8b\xb0\xb0\x0a\x00\x00", 7));
/* The event uses the time of the current thread. */
assert(!memcmp(X4P(0xb8c792u), "\x41\xbc\x00\x03\x00\x00", 6) &&
       !memcmp(X4P(0xb8c7ebu), "\xf2\x41\x0f\x10\x34\x34", 6));
{
    int32_t d;
    memcpy(&d, X4P(0xb8c831u) + 1, 4);
    assert(!memcmp(X4P(0xb8c82eu), "\x48\x8b\xcb\xe8", 4) && X4REL(0xb8c836u, d) == 0x99a3f0u);
}
/* Resolve the pilot through the control entity. */
{
    int32_t d;
    memcpy(&d, X4P(0x44f96bu) + 1, 4);
    assert(X4P(0x44f96bu)[0] == 0xe8 && X4REL(0x44f970u, d) == 0x44d680u);
}
memset(&laud_attacks, 0, sizeof(laud_attacks));
