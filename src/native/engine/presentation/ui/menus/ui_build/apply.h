/* UI build, part: a batch's parts reassembled; the whole batch checked by the kept walk. */

/* One part, in the probe's frame on every client, in the slot's order: 1 = the batch is whole and checked,
 * 0 = more to come, -1 = dropped (a torn batch: the same parts on every client, so dropped everywhere),
 * -2 = stop (malformed). */
static int uibuild_part(unsigned slot, const unsigned char *data, unsigned n, const char **why) {
    if (slot < 1 || slot > PILOT_SLOTS || !uibuild_armed ||
        !uibuild_event_ok(slot, UIBUILD_OP_PART, data, n, why)) {
        if (!*why) {
            *why = "ui_build";
        }
        return -2;
    }
    uibuild_rx *x = &uibuild_rx_slot[slot - 1];
    unsigned seq = data[0], index = data[1], count = data[2], length = n - UIBUILD_PART_HEAD;
    InterlockedIncrement64(&uibuild_parts_in);
    if (x->state == UIBUILD_RX_READY || x->state == UIBUILD_RX_LUA) {
        *why = "ui_build_overlap";
        return -2;
    } /* the Lua core runs a batch at once */
    if (index == 0) {
        if (x->state == UIBUILD_RX_PARTS) {
            InterlockedIncrement64(&uibuild_torn);
        }
        x->state = UIBUILD_RX_PARTS;
        x->seq = (unsigned char)seq;
        x->count = (unsigned char)count;
        x->next = 0;
        x->length = 0;
    } else if (x->state != UIBUILD_RX_PARTS || seq != x->seq || index != x->next || count != x->count) {
        if (x->state == UIBUILD_RX_PARTS) {
            InterlockedIncrement64(&uibuild_torn);
        }
        x->state = UIBUILD_RX_IDLE;
        *why = "torn";
        return -1;
    }
    if (length > sizeof(x->buf) - x->length) {
        *why = "ui_build_batch";
        return -2;
    }
    memcpy(x->buf + x->length, data + UIBUILD_PART_HEAD, length);
    x->length += length;
    ++x->next;
    if (x->next < x->count) {
        return 0;
    }
    if (!uibuild_batch_ok(x, why)) {
        x->state = UIBUILD_RX_IDLE;
        return -2;
    }
    x->state = UIBUILD_RX_READY;
    x->at = UIBUILD_HEAD;
    x->record = 0;
    x->records = x->buf[1];
    x->strings = 0;
    x->pool_length = 0;
    memset(x->results, 0, sizeof(x->results));
    memset(x->ran, 0, sizeof(x->ran));
    x->hash = pstk_fnv(x->buf, x->length, 0x5549425549444231ULL ^ slot); /* "UIBUILD1" */
    InterlockedIncrement64(&uibuild_batches_in);
    return 1;
}
