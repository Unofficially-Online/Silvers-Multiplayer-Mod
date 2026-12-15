/* Player one's unscoped pickup notifications have no event object. Match only
 * the four event classes X4 posts on the player's own event source. */
#define MPP_DEEDS1 4u
static int mpp_collect_event(const void *event) {
    static const unsigned kinds[MPP_DEEDS1] = {
            0x2baa230u, /* CollectedWareEvent */
            0x2ba9d98u, /* CollectedAmmoEvent */
            0x2baa2d8u, /* CollectWareFailedEvent */
            0x2baa348u, /* PlayerCraftedAmmoEvent */
    };
    void *vt = NULL;
    if (!sample_read(event, &vt, 8) || !vt) {
        return 0;
    }
    for (unsigned i = 0; i < MPP_DEEDS1; i++) {
        if (vt == (void *)X4P(kinds[i])) {
            return 1;
        }
    }
    return 0;
}
