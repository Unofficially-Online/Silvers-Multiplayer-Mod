/* UI build, kept C part (both builds until the apply is ported): a whole batch walked without running
 * anything. */

/* ---- Apply: reassembly, then the records one by one ---- */

/* A whole batch, walked without running anything (version, count, every record whole): 0 = malformed
 * (stop). */
static int uibuild_batch_ok(uibuild_rx *x, const char **why) {
    if (x->length < UIBUILD_HEAD || x->buf[0] != UIBUILD_VERSION || !x->buf[1] ||
        x->buf[1] > UIBUILD_RECORDS_MAX) {
        *why = "ui_build_batch";
        return 0;
    }
    unsigned at = UIBUILD_HEAD;
    x->strings = 0;
    x->pool_length = 0;
    for (unsigned record = 0; record < x->buf[1]; record++) {
        if (x->length - at < UIBUILD_RECORD_HEAD) {
            *why = "ui_build_batch";
            return 0;
        }
        unsigned kind = x->buf[at], id = x->buf[at + 1], flags = x->buf[at + 2],
                 length = x->buf[at + 3] | x->buf[at + 4] << 8;
        at += UIBUILD_RECORD_HEAD;
        if (length > x->length - at || (kind == 'N' && flags & ~UIBUILD_FLAG_AFTER) ||
            (kind == 'L' && flags & ~UIBUILD_FLAG_SCOPED)) {
            *why = "ui_build_batch";
            return 0;
        }
        if (kind == 'L') {
            if (!id || id > UIBUILD_LUA_MAX || !(uirep_families & uibuild_lua_family[id])) {
                *why = "ui_build_lua";
                return 0;
            }
        } else if (kind == 'N') {
            if (id >= UIBUILD_CLAIMS || !(uirep_families & uibuild_claims[id].family)) {
                *why = "ui_build_claim";
                return 0;
            }
            uibuild_reader r = {x->buf + at, length, 0, NULL, x, 0};
            uint64_t a[UIBUILD_ARGS] = {0};
            uint32_t bits = 0;
            int gone = 0;
            if (uibuild_decode(&uibuild_claims[id], &r, record, a, &bits, &gone) < 0 || r.at != length) {
                *why = "ui_build_record";
                return 0;
            }
        } else {
            *why = "ui_build_batch";
            return 0;
        }
        at += length;
    }
    if (at != x->length) {
        *why = "ui_build_batch";
        return 0;
    }
    x->strings = 0;
    x->pool_length = 0;
    return 1;
}
