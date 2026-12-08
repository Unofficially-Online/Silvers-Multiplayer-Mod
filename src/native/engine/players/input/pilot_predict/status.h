/* Pilot predict, part: the rows. */

static double predict_mean(const predict_stat *s) {
    return s->n ? s->sum / (double)s->n : 0.0;
}
static double predict_rms(const predict_stat *s) {
    return s->n ? sqrt(s->sq / (double)s->n) : 0.0;
}
/* Per tick row: last model error and running means per slot (metres / radians). */
static int predict_row(char *out, size_t capacity) {
    int n = snprintf(out, capacity, "tick=%llu horizon=%u", (unsigned long long)predict_last_tick,
                     predict_horizon);
    for (unsigned i = 0; n > 0 && (size_t)n < capacity && i < pilot_slot_count; i++) {
        const predict_slot *p = &predict_slots[i];
        if (!p->enabled) {
            continue;
        }
        n += snprintf(out + n, capacity - (size_t)n, " s%u=%.4g/%.4g/%.4g/%.4g/%.4g/%.4g/%llu", i + 1,
                      p->last_pos, p->last_ang, predict_mean(&p->pos[PREDICT_MODEL]),
                      predict_mean(&p->pos[PREDICT_DEAD]), predict_mean(&p->pos[PREDICT_NONE]),
                      predict_mean(&p->pos[PREDICT_DISPLAY]), (unsigned long long)p->checked);
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
static int predict_status(char *out, size_t capacity) {
    static const char *kinds[PREDICT_KINDS] = {"model", "dead", "none", "display"};
    int n = snprintf(
            out, capacity,
            "mode=%s armed=%d horizon=%u tau_ms=%u frames=%llu tick=%llu stage=%s failures=%lld "
            "present_calls=%llu present_applied=%llu present_restored=%llu present_foreign=%llu present_stale=%llu present_refused=%llu "
            "present_failures=%lld camera_samples=%llu camera_on_ship=%llu camera_cached=%llu camera_unreadable=%llu",
            predict_mode == PREDICT_OBSERVE   ? "observe"
            : predict_mode == PREDICT_PRESENT ? "present"
                                              : "off",
            predict_armed, predict_horizon, predict_tau_ms, (unsigned long long)predict_frames,
            (unsigned long long)predict_last_tick, predict_stage, (long long)predict_failures,
            (unsigned long long)predict_present_calls, (unsigned long long)predict_present_applied,
            (unsigned long long)predict_present_restored, (unsigned long long)predict_present_foreign,
            (unsigned long long)predict_present_stale, (unsigned long long)predict_present_refused,
            (long long)predict_present_failures, (unsigned long long)predict_camera_samples,
            (unsigned long long)predict_camera_on_ship, (unsigned long long)predict_camera_cached,
            (unsigned long long)predict_camera_unreadable);
    for (unsigned i = 0; n > 0 && (size_t)n < capacity && i < pilot_slot_count; i++) {
        const predict_slot *p = &predict_slots[i];
        if (!p->enabled) {
            continue;
        }
        n += snprintf(out + n, capacity - (size_t)n,
                      " s%u: samples=%llu checked=%llu skipped=%llu predictions=%llu bad_reads=%llu "
                      "frame_changes=%llu resets=%llu undriven=%llu missing=%llu snaps=%llu flips=%llu",
                      i + 1, (unsigned long long)p->samples, (unsigned long long)p->checked,
                      (unsigned long long)p->skipped, (unsigned long long)p->predictions,
                      (unsigned long long)p->bad_reads, (unsigned long long)p->frame_changes,
                      (unsigned long long)p->resets, (unsigned long long)p->undriven,
                      (unsigned long long)p->missing_records, (unsigned long long)p->snaps,
                      (unsigned long long)p->model.flips);
        if (n > 0 && (size_t)n < capacity) {
            n += snprintf(out + n, capacity - (size_t)n,
                          " view_ok=%llu view_mismatch=%llu view_shared=%llu "
                          "view_missing=%llu view_parent=%llu view_deviation=%.6g present_bounds=%llu",
                          (unsigned long long)p->view_ok, (unsigned long long)p->view_mismatch,
                          (unsigned long long)p->view_shared, (unsigned long long)p->view_missing,
                          (unsigned long long)p->view_parent, p->view_deviation,
                          (unsigned long long)p->present_bounds);
        }
        for (unsigned k = 0; n > 0 && (size_t)n < capacity && k < PREDICT_KINDS; k++) {
            n += snprintf(out + n, capacity - (size_t)n, " %s=%.4g/%.4g/%.4g,%.4g/%.4g/%.4g", kinds[k],
                          predict_mean(&p->pos[k]), predict_rms(&p->pos[k]), p->pos[k].max,
                          predict_mean(&p->ang[k]), predict_rms(&p->ang[k]), p->ang[k].max);
        }
        if (n > 0 && (size_t)n < capacity) {
            n += snprintf(out + n, capacity - (size_t)n, " hist=");
        }
        for (unsigned b = 0; n > 0 && (size_t)n < capacity && b < PREDICT_BUCKETS; b++) {
            n += snprintf(out + n, capacity - (size_t)n, "%s%llu", b ? "," : "",
                          (unsigned long long)p->pos[PREDICT_MODEL].bucket[b]);
        }
        for (unsigned a = 0; n > 0 && (size_t)n < capacity && a < PREDICT_AXES; a++) {
            n += snprintf(out + n, capacity - (size_t)n, " a%u=%d/%.4g/%.4g/%.4g/%llu/%llu", a,
                          p->model.sign[a], p->model.gain[a], p->model.up[a] / PREDICT_DT,
                          p->model.down[a] / PREDICT_DT, (unsigned long long)p->model.samples[a],
                          (unsigned long long)p->model.refused[a]);
        }
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
/* Raw sample of one slot for offline fitting: tick, driven, pose (12 floats as
 * read, hex bits), the finite-difference rates, the bank's own velocity
 * fields (hex bits) and the record applied this tick. */
static int predict_raw(unsigned slot, char *out, size_t capacity) {
    if (!predict_armed || slot < 1 || slot > pilot_slot_count || !predict_slots[slot - 1].enabled) {
        return 0;
    }
    const predict_slot *p = &predict_slots[slot - 1];
    const predict_entry *e = &p->ring[predict_last_tick % PREDICT_RING];
    if (e->tick != predict_last_tick || !e->valid) {
        return 0;
    }
    int n = snprintf(out, capacity, "slot=%u tick=%llu driven=%u rates=%u pose=", slot,
                     (unsigned long long)e->tick, e->driven, e->rates_valid);
    double values[12];
    memcpy(values, e->sim.p, sizeof(e->sim.p));
    memcpy(values + 3, e->sim.r, sizeof(e->sim.r));
    for (unsigned i = 0; n > 0 && (size_t)n < capacity && i < 12; i++) {
        float f = (float)values[i];
        uint32_t b;
        memcpy(&b, &f, 4);
        n += snprintf(out + n, capacity - (size_t)n, "%s%08x", i ? "," : "", b);
    }
    if (n > 0 && (size_t)n < capacity) {
        n += snprintf(out + n, capacity - (size_t)n, " rates=");
    }
    for (unsigned i = 0; n > 0 && (size_t)n < capacity && i < PREDICT_AXES; i++) {
        n += snprintf(out + n, capacity - (size_t)n, "%s%.6g", i ? "," : "", e->rates[i]);
    }
    if (n > 0 && (size_t)n < capacity) {
        n += snprintf(out + n, capacity - (size_t)n, " native=");
    }
    for (unsigned i = 0; n > 0 && (size_t)n < capacity && i < 8; i++) {
        uint32_t b;
        memcpy(&b, &e->native[i], 4);
        n += snprintf(out + n, capacity - (size_t)n, "%s%08x", i ? "," : "", b);
    }
    if (n > 0 && (size_t)n < capacity) {
        n += snprintf(out + n, capacity - (size_t)n, " record=");
    }
    if (n > 0 && (size_t)n < capacity && (size_t)n + 2 * PILOT_RECORD_BYTES < capacity) {
        unsigned char bytes[PILOT_RECORD_BYTES];
        pilot_encode(&pilot_slots[slot - 1].record, bytes);
        pilot_hex(bytes, PILOT_RECORD_BYTES, out + n);
        n += 2 * PILOT_RECORD_BYTES;
    }
    if (n > 0 && (size_t)n < capacity) {
        ++predict_raw_rows;
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
