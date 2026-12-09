/* Deflate, kept C part: the worker threads and the gzip frame (header, the chunks end to end, CRC-32 and
 * size).
 * Included by session/join/deflate.h at this spot, and at the end of deflate/rust.h. */

/* ---- The whole input: chunks on worker threads ---- */

typedef struct {
    const unsigned char *in;
    size_t n, chunks;
    gzd_out *out;
    volatile long next, failed;
} gzd_job;
static void gzd_work(gzd_job *j) {
    for (;;) {
#ifdef _WIN32
        const long k = InterlockedIncrement(&j->next) - 1;
#else
        const long k = __sync_fetch_and_add(&j->next, 1);
#endif
        if (k < 0 || (size_t)k >= j->chunks || j->failed) {
            return;
        }
        const size_t at = (size_t)k * gzd_chunk_bytes,
                     len = j->n - at < gzd_chunk_bytes ? j->n - at : gzd_chunk_bytes;
        if (!gzd_chunk(j->in + at, len, (size_t)k + 1u == j->chunks, &j->out[k])) {
            j->failed = 1;
        }
    }
}
#ifdef _WIN32
/* The helpers keep the caller's (normal) priority: a burst of about a second on eight threads. */
static DWORD WINAPI gzd_thread(void *arg) {
    gzd_work(arg);
    return 0;
}
#endif
/* in[0..n) as gzip into *out (malloc'd; the caller frees *out->data): every byte of it, header and trailer
 * included. */
static int gzd_gzip(const unsigned char *in, size_t n, unsigned threads, gzd_out *result) {
    gzd_crc_init();
    memset(result, 0, sizeof(*result));
    gzd_job j;
    memset(&j, 0, sizeof(j));
    j.in = in;
    j.n = n;
    j.chunks = n ? (n + gzd_chunk_bytes - 1u) / gzd_chunk_bytes : 1u;
    j.out = calloc(j.chunks, sizeof(*j.out));
    if (!j.out) {
        return 0;
    }
    if (threads < 1u) {
        threads = 1u;
    }
    if (threads > GZD_THREADS_MAX) {
        threads = GZD_THREADS_MAX;
    }
    if (threads > j.chunks) {
        threads = (unsigned)j.chunks;
    }
#ifdef _WIN32
    HANDLE pool[GZD_THREADS_MAX];
    unsigned started = 0;
    for (unsigned t = 1; t < threads; t++) {
        pool[started] = CreateThread(NULL, 0, gzd_thread, &j, 0, NULL);
        if (pool[started]) {
            started++;
        }
    }
#endif
    const uint32_t crc = gzd_crc(0, in, n); /* beside the workers */
    gzd_work(&j);
#ifdef _WIN32
    for (unsigned t = 0; t < started; t++) {
        WaitForSingleObject(pool[t], INFINITE);
        CloseHandle(pool[t]);
    }
#endif
    size_t total = 18u;
    int ok = !j.failed;
    for (size_t k = 0; k < j.chunks; k++) {
        total += j.out[k].size;
        if (j.out[k].failed) {
            ok = 0;
        }
    }
    if (ok) {
        result->data = malloc(total);
        if (!result->data) {
            ok = 0;
        }
    }
    if (ok) {
        static const unsigned char header[10] = {0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 0xff};
        memcpy(result->data, header, 10);
        result->size = 10;
        for (size_t k = 0; k < j.chunks; k++) {
            memcpy(result->data + result->size, j.out[k].data, j.out[k].size);
            result->size += j.out[k].size;
        }
        const uint32_t isize = (uint32_t)n;
        memcpy(result->data + result->size, &crc, 4);
        memcpy(result->data + result->size + 4, &isize, 4);
        result->size += 8;
        result->cap = total;
    }
    for (size_t k = 0; k < j.chunks; k++) {
        free(j.out[k].data);
    }
    free(j.out);
    return ok;
}
