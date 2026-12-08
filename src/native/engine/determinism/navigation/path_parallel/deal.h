/* Parallel pathing, part: the deal file (diagnostic) and recording the batch jobs. */

/* ---- The deal file (diagnostic: native_gate_path_deal) ---- */

/* Every N steps the pass as dealt, appended to <census record prefix>deal.txt (binary): "DEAL", the step,
 * tasks and batches, per batch its kind byte and count, per task its portable key, batch, place after the
 * cursor and cheap flag. Pathing thread, after the pass; nothing of the simulation. */
static void ppar_deal_write(void) {
    if (!ppar_deal_every || stats.issued % ppar_deal_every || !world_record_prefix[0]) {
        return;
    }
    if (!ppar_deal_file) {
        WCHAR path[MAX_PATH + 16];
        const unsigned at = world_record_prefix_length;
        memcpy(path, world_record_prefix, sizeof(WCHAR) * at);
        memcpy(path + at, L"deal.txt", sizeof(WCHAR) * 9u);
        ppar_deal_file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL,
                                     CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    if (ppar_deal_file == INVALID_HANDLE_VALUE) {
        ++ppar_deal_failures;
        return;
    }
    const size_t size = 20u + 8u * (size_t)ppar_pass_batches + 16u * (size_t)ppar_ntasks;
    unsigned char *b = calloc(1, size), *p = b;
    if (!b) {
        ++ppar_deal_failures;
        return;
    }
    const uint64_t tick = stats.issued;
    const uint32_t head[2] = {ppar_ntasks, ppar_pass_batches};
    memcpy(p, "DEAL", 4);
    memcpy(p + 4, &tick, 8);
    memcpy(p + 12, head, 8);
    p += 20;
    for (unsigned i = 0; i < ppar_pass_batches; i++, p += 8) {
        const uint32_t v[2] = {ppar_jobs[i].batch[0], ppar_jobs[i].count};
        memcpy(p, v, 8);
    }
    for (uint32_t i = 0; i < ppar_ntasks; i++, p += 16) {
        const ppar_task *k = &ppar_tasks[i];
        const uint16_t place = (uint16_t)(i - ppar_jobs[k->batch].first);
        memcpy(p, &ppar_ids[i], 8);
        memcpy(p + 8, &k->batch, 2);
        memcpy(p + 10, &place, 2);
        p[12] = k->cheap;
    }
    DWORD done = 0;
    if (!WriteFile(ppar_deal_file, b, (DWORD)size, &done, NULL) || done != (DWORD)size) {
        ++ppar_deal_failures;
    }
    free(b);
}

/* ---- Recording (the travel module's QueueJob hook, inside RunPass's queue loop) ---- */

/* 1: recorded (nothing runs now); 0: refused (the caller queues it natively and the gate stops). */
static int ppar_record(void *payload) {
    if (!ppar_pass_open) {
        ppar_pass_open = 1;
        ppar_count = 0;
    }
    if (ppar_count >= PPAR_MAX_BATCHES) {
        ppar_fail("batches");
        return 0;
    }
    ppar_job *j = &ppar_jobs[ppar_count];
    memset(j, 0, sizeof(*j));
    j->batch = *(unsigned char **)payload;
    if (!j->batch || !read_local(j->batch + 8, &j->members, 8)) {
        ppar_fail("batch");
        return 0;
    }
    j->ordinal = ++ppar_count;
    return 1;
}
