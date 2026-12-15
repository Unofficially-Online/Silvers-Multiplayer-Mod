/* While X4 queues speech, lend its cutscene manager the newest call picture shared
 * with the requesting slot. Restore the previous value only if the request left ours there. */
/* Before X4's request: 1 when +0xa8 was changed (put back by mdv_line_leave with the three values). */
static int mdv_line_enter(unsigned owner, unsigned char **manager, unsigned char **was, unsigned char **set) {
    unsigned char *m = NULL, *now = NULL;
    if (!mdv_line_on || !mdv_armed || owner < 1 || owner > PILOT_SLOTS ||
        !read_local(X4B(mdv_base, MDV_MANAGER), &m, 8) || !m || !read_local(m + 0xa8, &now, 8)) {
        return 0;
    }
    unsigned char *const want = mdv_line_picture(m, owner, now);
    if (want == now) {
        InterlockedIncrement64(&mdv_line_kept);
        return 0;
    }
    memcpy(m + 0xa8, &want, 8);
    InterlockedIncrement64(&mdv_line_swaps);
    *manager = m;
    *was = now;
    *set = want;
    return 1;
}
static void mdv_line_leave(unsigned char *manager, unsigned char *was, unsigned char *set) {
    unsigned char *now = NULL;
    if (manager && read_local(manager + 0xa8, &now, 8) && now == set) {
        memcpy(manager + 0xa8, &was, 8);
    }
}
