/* Join part: diagnostic rows of the jobs: dump, queue, counts, code counter, raw words, watch.
 * Included by session/join/join.h only. */

/* ---- Job dump, queue and count rows (diagnostic) ---- */

/* JOIN_JOBDUMP (native_gate_join_jobdump: up to 8 job ID hashes; with the watch at s, k and t): the job's
 * first bytes and its state's. */
static uint64_t join_jobdump_hash[8];
static unsigned join_jobdump_n;
static int join_jobdump_add(uint64_t hash) {
    for (unsigned i = 0; i < join_jobdump_n; i++) {
        if (join_jobdump_hash[i] == hash) {
            return 1;
        }
    }
    if (!hash || join_jobdump_n >= 8u) {
        return 0;
    }
    join_jobdump_hash[join_jobdump_n++] = hash;
    return 1;
}
typedef struct {
    char side;
    uint64_t tick;
} join_jobdump_ctx;
static void join_jobdump_one(void *c, uint32_t index, uint64_t hash, unsigned char *state) {
    const join_jobdump_ctx *x = c;
    unsigned k = 0;
    for (; k < join_jobdump_n; k++) {
        if (join_jobdump_hash[k] == hash) {
            break;
        }
    }
    if (k >= join_jobdump_n || !join_jobs_node) {
        return;
    }
    static unsigned char job[0x600], st[0x1c0];
    static const char digits[] = "0123456789abcdef";
    memset(job, 0, sizeof(job));
    memset(st, 0, sizeof(st));
    (void)join_read(join_jobs_node + 0x48, job, sizeof(job));
    (void)join_read(state, st, sizeof(st));
    const size_t cap = 2u * (sizeof(job) + sizeof(st)) + 256u;
    char *out = malloc(cap);
    size_t at = 0;
    if (!out) {
        return;
    }
    at += (size_t)snprintf(out + at, cap - at,
                           "[X4LAN] NATIVE_GATE JOIN_JOBDUMP side=%c tick=%llu hash=%016llx index=%u job=",
                           x->side, (unsigned long long)x->tick, (unsigned long long)hash, index);
    for (unsigned b = 0; b < sizeof(job); b++) {
        out[at++] = digits[job[b] >> 4];
        out[at++] = digits[job[b] & 15u];
    }
    at += (size_t)snprintf(out + at, cap - at, " state=");
    for (unsigned b = 0; b < sizeof(st); b++) {
        out[at++] = digits[st[b] >> 4];
        out[at++] = digits[st[b] & 15u];
    }
    at += (size_t)snprintf(out + at, cap - at, "\r\n");
    crash_note_write(out, (int)at);
    free(out);
}
static void join_jobdump(char side, uint64_t tick) {
    if (!join_jobdump_n) {
        return;
    }
    join_jobdump_ctx x = {side, tick};
    join_jobs_walk(join_jobdump_one, &x);
}
/* JOIN_JOBQ (with native_gate_join_jobdump, at s, k and t): the job engine's spawn request queue, which a
 * pass takes ten from its front. A row per request: the job's ID hash, its three runtime IDs as portable
 * keys, and its flags. */
typedef struct {
    unsigned char *job;
    uint64_t hash;
} join_jobq_job;
typedef struct {
    join_jobq_job *v;
    uint32_t n, cap;
} join_jobq_jobs;
static void join_jobq_job_one(void *c, uint32_t index, uint64_t hash, unsigned char *state) {
    (void)index;
    (void)state;
    join_jobq_jobs *x = c;
    if (!join_jobs_node) {
        return;
    }
    join_jobq_job e = {join_jobs_node + 0x48, hash};
    (void)JOIN_PUSH(x->v, x->n, x->cap, e);
}
/* JOIN_JOBCNT (native_gate_join_jobcnt_at=N, with the watch): after step N every job with a state whose
 * active or waiting vector is not empty or whose state word is set: its ID hash, the two lengths, the word,
 * the last update time and the flag. */
static uint64_t join_jobcnt_at;
typedef struct {
    char *out;
    size_t at, cap;
    uint64_t tick;
} join_jobcnt_ctx;
static void join_jobcnt_one(void *c, uint32_t index, uint64_t hash, unsigned char *state) {
    join_jobcnt_ctx *x = c;
    uint64_t v48 = 0, vd0 = 0;
    unsigned char f10 = 0;
    const uint32_t active = join_jobs_ships(state, JOIN_JOBS_ACTIVE),
                   waiting = join_jobs_ships(state, JOIN_JOBS_WAITING);
    (void)join_read(state + 0x48, &v48, 8);
    (void)join_read(state + 0xd0, &vd0, 8);
    (void)join_read(state + 0x10, &f10, 1);
    if (!active && !waiting && !v48) {
        return;
    }
    if (x->at + 160u >= x->cap) {
        crash_note_write(x->out, (int)x->at);
        x->at = 0;
    }
    x->at += (size_t)snprintf(
            x->out + x->at, x->cap - x->at,
            "[X4LAN] NATIVE_GATE JOIN_JOBCNT tick=%llu hash=%016llx index=%u active=%u waiting=%u v48=%llx vd0=%016llx f10=%u"
            "\r\n",
            (unsigned long long)x->tick, (unsigned long long)hash, index, active, waiting,
            (unsigned long long)v48, (unsigned long long)vd0, f10);
}
/* JOIN_CODEW (with JOIN_JOBCNT): the object code counter after every step of the 400 before N, each change as
 * tick:from>to, written with the JOBCNT rows. */
#define JOIN_CODEW_MAX 256u
static struct {
    uint64_t tick;
    uint32_t from, to;
} join_codew[JOIN_CODEW_MAX];
static uint32_t join_codew_n, join_codew_last;
static int join_codew_seen;
static void join_codew_step(uint64_t completed) {
    if (!join_jobcnt_at || completed > join_jobcnt_at || completed + 400u < join_jobcnt_at) {
        return;
    }
    uint32_t c = 0;
    if (!join_read(X4P(JOIN_CODE_COUNTER), &c, 4)) {
        return;
    }
    if (join_codew_seen && c != join_codew_last && join_codew_n < JOIN_CODEW_MAX) {
        join_codew[join_codew_n].tick = completed;
        join_codew[join_codew_n].from = join_codew_last;
        join_codew[join_codew_n].to = c;
        ++join_codew_n;
    }
    join_codew_last = c;
    join_codew_seen = 1;
}
static void join_jobcnt_dump(uint64_t tick) {
    if (!join_jobcnt_at || tick != join_jobcnt_at) {
        return;
    }
    join_jobcnt_ctx x = {malloc(1u << 16), 0, 1u << 16, tick};
    if (!x.out) {
        return;
    }
    x.at += (size_t)snprintf(x.out + x.at, x.cap - x.at,
                             "[X4LAN] NATIVE_GATE JOIN_CODEW tick=%llu counter=%x changes=%u:",
                             (unsigned long long)tick, join_codew_last, join_codew_n);
    for (uint32_t i = 0; i < join_codew_n && x.at + 64 < x.cap; i++) {
        x.at += (size_t)snprintf(x.out + x.at, x.cap - x.at, " %llu:%x>%x",
                                 (unsigned long long)join_codew[i].tick, join_codew[i].from,
                                 join_codew[i].to);
    }
    x.at += (size_t)snprintf(x.out + x.at, x.cap - x.at, "\r\n");
    join_jobs_walk(join_jobcnt_one, &x);
    if (x.at) {
        crash_note_write(x.out, (int)x.at);
    }
    free(x.out);
}
static void join_jobq_dump(char side, uint64_t tick) {
    if (!join_jobdump_n) {
        return;
    }
    unsigned char *e = join_jobe_engine(), *map = NULL;
    uint64_t mapsize = 0, off = 0, size = 0;
    if (!e || !join_read(e + 0x48, &map, 8) || !join_read(e + 0x50, &mapsize, 8) ||
        !join_read(e + 0x58, &off, 8) || !join_read(e + 0x60, &size, 8)) {
        return;
    }
    join_jobq_jobs jobs = {NULL, 0, 0};
    join_jobs_walk(join_jobq_job_one, &jobs);
    const size_t cap = 1u << 16;
    char *out = malloc(cap);
    size_t at = 0;
    if (!out) {
        free(jobs.v);
        return;
    }
    at += (size_t)snprintf(out + at, cap - at,
                           "[X4LAN] NATIVE_GATE JOIN_JOBQ side=%c tick=%llu size=%llu mapsize=%llu off=%llu"
                           "\r\n",
                           side, (unsigned long long)tick, (unsigned long long)size,
                           (unsigned long long)mapsize, (unsigned long long)off);
    for (uint64_t i = 0; i < size && i < 256u && mapsize && !(mapsize & (mapsize - 1)) && at + 256u < cap;
         i++) {
        unsigned char *blk = NULL, r[0x30];
        uint64_t q[6];
        if (!join_read(map + ((off + i) & (mapsize - 1)) * 8u, &blk, 8) || !blk ||
            !join_read(blk, r, sizeof(r))) {
            break;
        }
        memcpy(q, r, sizeof(q));
        uint64_t hash = 0;
        unsigned k1 = 0, k2 = 0, k3 = 0;
        for (uint32_t k = 0; k < jobs.n; k++) {
            if ((uint64_t)(uintptr_t)jobs.v[k].job == q[0]) {
                hash = jobs.v[k].hash;
                break;
            }
        }
        const uint64_t a = q[1] ? world_identity_key(q[1], &k1) : 0,
                       b = q[3] ? world_identity_key(q[3], &k2) : 0,
                       c = q[4] ? world_identity_key(q[4], &k3) : 0;
        at += (size_t)snprintf(
                out + at, cap - at,
                "[X4LAN] NATIVE_GATE JOIN_JOBQ side=%c tick=%llu i=%llu job=%016llx a=%llx b=%llx c=%llx v10=%llx flags=%02x%02x%02x"
                "\r\n",
                side, (unsigned long long)tick, (unsigned long long)i, (unsigned long long)hash,
                (unsigned long long)(a ? a : q[1] | (q[1] ? 1ull << 62 : 0)),
                (unsigned long long)(b ? b : q[3] | (q[3] ? 1ull << 62 : 0)),
                (unsigned long long)(c ? c : q[4] | (q[4] ? 1ull << 62 : 0)), (unsigned long long)q[2],
                r[0x28], r[0x29], r[0x2a]);
    }
    crash_note_write(out, (int)at);
    free(out);
    free(jobs.v);
}

/* ---- Job raw rows and the job watch (diagnostic) ---- */

static unsigned char *join_jobraw_seen[8];
static unsigned join_jobraw_nseen;
static int join_jobraw_done(unsigned char *state) {
    for (unsigned k = 0; k < join_jobraw_nseen; k++) {
        if (join_jobraw_seen[k] == state) {
            return 1;
        }
    }
    if (join_jobraw_nseen < 8u) {
        join_jobraw_seen[join_jobraw_nseen++] = state;
    }
    return 0;
}
static void join_jobraw_dump(char side, uint64_t job, unsigned char *state, unsigned char *dbnode) {
    unsigned char s[0x1c0];
    size_t cap = 1u << 15, at = 0;
    char *out = malloc(cap);
    if (!out) {
        return;
    }
    if (!join_read(state, s, sizeof(s))) {
        free(out);
        return;
    }
    at += (size_t)snprintf(out + at, cap - at,
                           "[X4LAN] NATIVE_GATE JOIN_JOBRAW side=%c job=%llu state=", side,
                           (unsigned long long)job);
    for (unsigned k = 0; k < sizeof(s); k++) {
        at += (size_t)snprintf(out + at, cap - at, "%02x", s[k]);
    }
    { /* the DB node's first bytes, and 32 bytes behind each of its pointers */
        unsigned char nb[0x50];
        at += (size_t)snprintf(out + at, cap - at, " node=");
        if (dbnode && join_read(dbnode, nb, sizeof(nb))) {
            for (unsigned k = 0; k < sizeof(nb); k++) {
                at += (size_t)snprintf(out + at, cap - at, "%02x", nb[k]);
            }
            for (unsigned q = 0x18; q + 8 <= 0x48; q += 8) {
                unsigned char *p = NULL, tb[32];
                memcpy(&p, nb + q, 8);
                if (!p || !join_read(p, tb, sizeof(tb))) {
                    continue;
                }
                at += (size_t)snprintf(out + at, cap - at, " n%x=", q);
                for (unsigned k = 0; k < sizeof(tb); k++) {
                    at += (size_t)snprintf(out + at, cap - at, "%02x", tb[k]);
                }
            }
        } else {
            at += (size_t)snprintf(out + at, cap - at, "-");
        }
    }
    for (unsigned off = 0; off + 24 <= sizeof(s) && at + 0x700 < cap; off += 8) {
        uintptr_t v[3];
        memcpy(v, s + off, 24);
        if (!v[0] || v[1] < v[0] || v[2] < v[1] || v[1] == v[0] || v[1] - v[0] > 0x800u ||
            ((v[1] - v[0]) & 7u)) {
            continue;
        }
        unsigned char d[0x300];
        const size_t n = v[1] - v[0] < sizeof(d) ? (size_t)(v[1] - v[0]) : sizeof(d);
        if (!join_read((void *)v[0], d, n)) {
            continue;
        }
        at += (size_t)snprintf(out + at, cap - at, " v%x=%llu:", off, (unsigned long long)(v[1] - v[0]));
        for (size_t k = 0; k < n; k++) {
            at += (size_t)snprintf(out + at, cap - at, "%02x", d[k]);
        }
    }
    { /* the hashed container's list, each node's bytes, runtime IDs as keys */
        unsigned char *head = NULL, *node = NULL;
        memcpy(&head, s + 0xb0, 8);
        at += (size_t)snprintf(out + at, cap - at, " list=");
        if (head && join_read(head, &node, 8)) {
            for (unsigned k = 0; k < 16u && node && node != head && at + 600 < cap; k++) {
                unsigned char nb[0x40];
                if (!join_read(node, nb, sizeof(nb))) {
                    break;
                }
                at += (size_t)snprintf(out + at, cap - at, "[");
                for (unsigned q = 0; q < sizeof(nb); q++) {
                    at += (size_t)snprintf(out + at, cap - at, "%02x", nb[q]);
                }
                for (unsigned q = 0x10; q + 8 <= sizeof(nb); q += 8) {
                    uint64_t id;
                    memcpy(&id, nb + q, 8);
                    unsigned klass;
                    const uint64_t key = id && id < (1ull << 40) ? join_key(id, &klass) : 0;
                    if (key) {
                        at += (size_t)snprintf(out + at, cap - at, " +%x=%llx", q, (unsigned long long)key);
                    }
                }
                at += (size_t)snprintf(out + at, cap - at, "]");
                memcpy(&node, nb, 8);
            }
        }
        { /* the bucket array and every node it names, in bucket order, runtime IDs as keys */
            uintptr_t b0 = 0, b1 = 0;
            memcpy(&b0, s + 0x98, 8);
            memcpy(&b1, s + 0xa0, 8);
            at += (size_t)snprintf(out + at, cap - at, " buckets=");
            if (b0 && b1 > b0 && b1 - b0 <= 0x400u) {
                uintptr_t bk[128];
                const unsigned nb = (unsigned)((b1 - b0) / 8u);
                if (join_read((void *)b0, bk, (size_t)nb * 8u)) {
                    for (unsigned k = 0; k < nb && at + 400 < cap; k++) {
                        unsigned char e[0x30];
                        if (!bk[k] || !join_read((void *)bk[k], e, sizeof(e))) {
                            at += (size_t)snprintf(out + at, cap - at, "{%u:-}", k);
                            continue;
                        }
                        at += (size_t)snprintf(out + at, cap - at, "{%u:%llx:", k,
                                               (unsigned long long)(bk[k] & 0xffffu));
                        for (unsigned q = 0; q < sizeof(e); q++) {
                            at += (size_t)snprintf(out + at, cap - at, "%02x", e[q]);
                        }
                        for (unsigned q = 0x10; q + 8 <= sizeof(e); q += 8) {
                            uint64_t id;
                            memcpy(&id, e + q, 8);
                            unsigned klass;
                            const uint64_t key = id && id < (1ull << 40) ? join_key(id, &klass) : 0;
                            if (key) {
                                at += (size_t)snprintf(out + at, cap - at, " +%x=%llx", q,
                                                       (unsigned long long)key);
                            }
                        }
                        at += (size_t)snprintf(out + at, cap - at, "}");
                    }
                }
            }
        }
        unsigned char *p190 = NULL, pb[0x80];
        memcpy(&p190, s + 0x190, 8);
        at += (size_t)snprintf(out + at, cap - at, " p190=");
        if (p190 && join_read(p190, pb, sizeof(pb))) {
            for (unsigned q = 0; q < sizeof(pb); q++) {
                at += (size_t)snprintf(out + at, cap - at, "%02x", pb[q]);
            }
            for (unsigned q = 0; q + 8 <= sizeof(pb); q += 8) {
                uint64_t id;
                memcpy(&id, pb + q, 8);
                unsigned klass;
                const uint64_t key = id && id < (1ull << 40) ? join_key(id, &klass) : 0;
                if (key) {
                    at += (size_t)snprintf(out + at, cap - at, " +%x=%llx", q, (unsigned long long)key);
                }
            }
        } else {
            at += (size_t)snprintf(out + at, cap - at, "-");
        }
    }
    at += (size_t)snprintf(out + at, cap - at, "\r\n");
    crash_note_write(out, (int)at);
    free(out);
}

/* JOIN_JOBWATCH (with native_gate_join_watch): for every job, every vector in the job's first bytes whose
 * entries hold a watched object, as its pointer or its runtime ID: the job's node, the offset, the entry's
 * place and the vector's length, at s and j. */

static void join_job_watch_dump(char side) {
    if (!join_watch.n) {
        return;
    }
    join_jobraw_nseen = 0;
    unsigned char *db = join_jobdb_test;
    uint64_t count = 0;
    char out[8192];
    size_t at = 0;
    if (!db) {
        read_local(X4P(JOIN_JOBDB), &db, 8);
    }
    if (!db || !read_local(db + 0x38, &count, 8) || !count || count >= JOIN_JOBDB_MAX) {
        return;
    }
    unsigned char *end = db + 0x10, *node = NULL;
    read_local(db + 0x30, &node, 8);
    uintptr_t want[2 * JOIN_WATCH_MAX];
    unsigned nw = 0;
    for (unsigned w = 0; w < join_watch.n; w++) {
        unsigned char *o = join_watch.runtime[w] ? join_object(join_watch.runtime[w]) : NULL;
        want[nw++] = (uintptr_t)o;
        want[nw++] = (uintptr_t)join_watch.runtime[w];
    }
    for (uint64_t i = 0; i < count && node && node != end && at + 300 < sizeof(out); i++) {
        unsigned char *job = node + 0x48, buf[0x800];
        for (unsigned part = 0; part < 2u; part++) { /* the job, then its state object */
            unsigned char *base = job;
            if (part && (!join_read(job + 0x528, &base, 8) || !base)) {
                break;
            }
            if (!join_read(base, buf, sizeof(buf))) {
                continue;
            }
            for (unsigned off = 0; off + 24 <= sizeof(buf); off += 8) {
                uintptr_t v[3];
                memcpy(v, buf + off, 24);
                if (!v[0] || v[1] < v[0] || v[2] < v[1] || ((v[1] - v[0]) & 7u) ||
                    (v[1] - v[0]) / 8u > 4096u) {
                    continue;
                }
                uint64_t n = (v[1] - v[0]) / 8u;
                uintptr_t e[64];
                if (!n || n > 64u || !join_read((void *)v[0], e, (size_t)n * 8u)) {
                    continue;
                }
                for (uint64_t k = 0; k < n; k++) {
                    for (unsigned w = 0; w < nw; w++) {
                        if (want[w] && e[k] == want[w]) {
                            at += (size_t)snprintf(
                                    out + at, sizeof(out) - at,
                                    "[X4LAN] NATIVE_GATE JOIN_JOBWATCH side=%c job=%llu %s+%x place=%llu of=%llu watched=%llx as=%s\r\n",
                                    side, (unsigned long long)i, part ? "state" : "job", off,
                                    (unsigned long long)k, (unsigned long long)n,
                                    (unsigned long long)join_watch.portable[w / 2],
                                    w & 1 ? "runtime" : "pointer");
                            /* JOIN_JOBRAW: the state object that holds a watched ship in its waiting vector:
                             * its first bytes and every vector in them */
                            if (part && off == 0x30u && !join_jobraw_done(base)) {
                                join_jobraw_dump(side, i, base, node);
                            }
                        }
                    }
                }
            }
        }
        unsigned char *r = *(unsigned char **)(node + 0x10);
        if (r) {
            while (*(unsigned char **)(r + 8)) {
                r = *(unsigned char **)(r + 8);
            }
            node = r;
            continue;
        }
        unsigned char *p = *(unsigned char **)node;
        while (p && p != end && *(unsigned char **)(p + 0x10) == node) {
            node = p;
            p = *(unsigned char **)p;
        }
        node = p;
    }
    if (at) {
        crash_note_write(out, (int)at);
    }
}
