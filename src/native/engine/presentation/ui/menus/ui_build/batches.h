/* UI build, part: the open batch out as parts; a received part's check. */

/* ---- Batches out ---- */

/* The open batch goes out as parts, all of them or none (nothing ran anywhere when it is dropped). */
static int uibuild_flush(const char *reason) {
    (void)reason;
    if (!uibuild_open_records || uibuild_flushing) {
        return 0;
    }
    unsigned total = UIBUILD_HEAD + uibuild_open_length,
             parts = (total + UIBUILD_PART_DATA - 1) / UIBUILD_PART_DATA;
    static unsigned char batch[UIBUILD_BATCH_MAX];
    batch[0] = UIBUILD_VERSION;
    batch[1] = (unsigned char)uibuild_open_records;
    memcpy(batch + UIBUILD_HEAD, uibuild_open, uibuild_open_length);
    const char *why = NULL;
    if (parts > UIBUILD_PARTS_MAX || total > UIBUILD_BATCH_MAX) {
        why = "too_long";
    } else if (UIREP_QUEUE - uirep_queue_count < parts) {
        why = "queue_full";
    }
    if (why) {
        uibuild_note("batch", why);
        InterlockedIncrement64(&uibuild_dropped);
        uibuild_reset_open();
        ++uibuild_seq;
        return 0;
    }
    uibuild_flushing = 1;
    unsigned pushed = 0;
    for (unsigned p = 0; p < parts; p++) {
        unsigned char part[UIREP_EVENT_MAX];
        unsigned at = p * UIBUILD_PART_DATA,
                 n = total - at < UIBUILD_PART_DATA ? total - at : UIBUILD_PART_DATA;
        part[0] = uibuild_seq;
        part[1] = (unsigned char)p;
        part[2] = (unsigned char)parts;
        memcpy(part + UIBUILD_PART_HEAD, batch + at, n);
        if (!uirep_push(UIBUILD_OP_PART, part, UIBUILD_PART_HEAD + n)) {
            break;
        }
        ++pushed;
    }
    uibuild_flushing = 0;
    if (pushed != parts) {
        uibuild_note("batch", pushed ? "torn" : "refused");
        InterlockedIncrement64(&uibuild_dropped);
    } else {
        InterlockedIncrement64(&uibuild_batches_out);
        InterlockedExchangeAdd64(&uibuild_parts_out, (LONG64)parts);
    }
    uibuild_reset_open();
    ++uibuild_seq;
    return pushed == parts;
}
/* uirep_push: an event of another family closes the open batch first (call order across families). */
static void uibuild_before_push(unsigned op) {
    if (op != UIBUILD_OP_PART && uibuild_open_records && !uibuild_flushing) {
        uibuild_flush("event");
    }
}

/* ---- The wire (every client) ---- */

/* A received part: its slot may send this family's parts. */
static int uibuild_event_ok(unsigned slot, unsigned op, const unsigned char *data, unsigned n,
                            const char **why) {
    (void)slot;
    if (op != UIBUILD_OP_PART || !(uirep_families & UIBUILD_FAMILIES) || n <= UIBUILD_PART_HEAD || !data[2] ||
        data[2] > UIBUILD_PARTS_MAX || data[1] >= data[2]) {
        *why = "ui_build";
        return 0;
    }
    return 1;
}
