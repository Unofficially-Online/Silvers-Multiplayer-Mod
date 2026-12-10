/* players/slots/pilot_collect: X4's functions the kept C part finds (pkup_pins) or a test's (both builds). */
static struct {
    void **(*occupied)(void *player, void **out);
    const unsigned char *(*ship_data)(const void *macro);
    pkup_sound_fn sound;
} pkup_fn;
