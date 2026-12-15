/* The newest listed call for this owner. Preserve a cutscene started by the UI itself. */
static unsigned char *mdv_line_picture(unsigned char *manager, unsigned owner, unsigned char *now) {
    unsigned char *best = NULL;
    unsigned seq = 0;
    int rid = 0, ours = 0;
    if (now && mdv_listed(manager, now) && read_local(now + 8, &rid, 4) && rid) {
        for (unsigned i = 0; i < MDV_MAX && !ours; i++) {
            ours = mdv[i].used && mdv[i].cutscene == rid;
        }
        if (!ours) {
            return now;   /* the UI's own: X4's */
        }
    }
    for (unsigned i = 0; i < MDV_MAX; i++) {
        unsigned char *at = NULL;
        if (!mdv[i].used || !mdv_shares(owner, mdv[i].owner) || mdv[i].seq <= seq || !mdv[i].cutscene ||
            (at = mdv_find_listed(manager, NULL, mdv[i].cutscene)) == NULL) {
            continue;
        }
        best = at;
        seq = mdv[i].seq;
    }
    return best;
}
