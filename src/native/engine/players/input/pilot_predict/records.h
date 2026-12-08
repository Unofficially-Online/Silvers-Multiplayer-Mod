/* Pilot predict, part: the records already on the wire, as targets of the next steps. */

/* gate.pilot_pending text: "frame_tick=N capture:apply:hex ..." -> records for
 * apply ticks first..first+count-1; present[k] marks the ones found. */
static int predict_pending_parse(const char *text, uint64_t first, unsigned count, pilot_record *out,
                                 unsigned char *present) {
    unsigned long long frame = 0, capture, apply;
    int used = 0;
    memset(present, 0, count);
    if (!text || sscanf(text, "frame_tick=%llu%n", &frame, &used) != 1) {
        return 0;
    }
    for (const char *p = text + used; *p;) {
        char hex[2 * PILOT_RECORD_BYTES + 1];
        unsigned char bytes[PILOT_RECORD_BYTES];
        pilot_record r;
        int n = 0;
        if (*p != ' ' || sscanf(p, " %llu:%llu:%56[0-9a-f]%n", &capture, &apply, hex, &n) != 3 || n <= 0) {
            return 0;
        }
        p += n;
        if (strlen(hex) != 2 * PILOT_RECORD_BYTES || !pilot_unhex(hex, strlen(hex), bytes) ||
            !pilot_decode(bytes, &r) || r.capture16 != (uint16_t)capture || apply <= capture) {
            return 0;
        }
        if (apply >= first && apply < first + count) {
            out[apply - first] = r;
            present[apply - first] = 1;
        }
    }
    return 1;
}
/* Targets of the next h steps for one slot; a missing record holds the previous target. */
static unsigned predict_future(unsigned slot, uint64_t tick, unsigned h, const float limits[8],
                               const pilot_record *applied, double (*raw)[PREDICT_AXES]) {
    pilot_record records[PREDICT_HORIZON_MAX];
    unsigned char present[PREDICT_HORIZON_MAX];
    unsigned missing = 0;
    memset(records, 0, sizeof(records));
    memset(present, 0, sizeof(present));
    if (pilot_source == PILOT_SOURCE_SCRIPT) {
        for (unsigned k = 0; k < h; k++) {
            uint64_t t = tick + 1 + k;
            if (t >= pilot_start && t <= pilot_stop) {
                pilot_script(slot, t, pilot_start, &records[k]);
            } else {
                memset(&records[k], 0, sizeof(records[k]));
                records[k].mode = PILOT_MODE_ASSIST;
            }
            present[k] = 1;
        }
    } else {
        char text[2 * PILOT_LOCAL_RING * (2 * PILOT_RECORD_BYTES + 48)];
        if (!pilot_pending(text, sizeof(text)) ||
            !predict_pending_parse(text, tick + 1, h, records, present)) {
            memset(present, 0, sizeof(present));
        }
    }
    pilot_record last = applied ? *applied : records[0];
    for (unsigned k = 0; k < h; k++) {
        if (!present[k]) {
            records[k] = last;
            ++missing;
        }
        last = records[k];
        predict_targets(&records[k], limits, raw[k]);
    }
    return missing;
}
