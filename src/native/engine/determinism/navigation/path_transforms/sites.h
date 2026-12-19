/* Path transforms, part: row text and the call of a site. */

#include "diagnostics/row_hex.h"

/* ---- Row text ---- */

static void ptf_ref_text(char out[40], ptf_ref_t r) {
    snprintf(out, 40, "%016llx/%u/%u", (unsigned long long)r.key, r.klass, r.depth);
}
/* A dock gate row: native[] holds the tuple, model+0x68, new, cheap, bank and the update counts. */
static void ptf_dock_gate_row(status_row *row, uint64_t index, const ptf_row_t *r, uint64_t time) {
    const unsigned char *in = (const unsigned char *)r->native;
    char ship[40], timer[17];
    uint64_t key, full, cheap;
    unsigned klass;
    int32_t m68;
    ptf_ref_text(ship, r->ship);
    row_hex_bytes(timer, in + 8, 8);
    memcpy(&key, in + 16, 8);
    memcpy(&klass, in + 24, 4);
    memcpy(&m68, in + 32, 4);
    memcpy(&full, in + 40, 8);
    memcpy(&cheap, in + 48, 8);
    status_u64(row, "index", index);
    status_u64(row, "tick", r->tick);
    status_text(row, "site", "dock_gate");
    status_text(row, "dock", "3");
    status_text(row, "ship", ship);
    status_uint(row, "new", in[36]);
    status_uint(row, "pending", in[0]);
    status_uint(row, "f5c", in[1]);
    status_uint(row, "ac8", in[2]);
    status_hex_digits(row, "m68", m68, 8);
    status_uint(row, "list", in[4]);
    status_uint(row, "open", in[5]);
    status_uint(row, "dock_id", in[28]);
    status_key(row, "target");
    status_append_hex64(row, key);
    status_append_text(row, "/");
    status_append_uint(row, klass);
    status_text(row, "timer", timer);
    status_uint(row, "cheap_now", in[37]);
    status_u64(row, "full", full);
    status_u64(row, "cheap", cheap);
    status_uint(row, "bank", in[38]);
    status_hex64(row, "time", time);
}
/* Dock rows' part: ctrl= is the thread class, native[] holds the range test's inputs. */
static void ptf_dock_part(status_row *row, const ptf_row_t *r) {
    const unsigned char *in = (const unsigned char *)r->native;
    char ship[40], slot[33], local[33], range[25], timer[17], flags[13];
    ptf_ref_text(ship, r->ship);
    row_hex_bytes(slot, in, 16);
    row_hex_bytes(local, in + 16, 16);
    row_hex_bytes(range, in + 32, 12);
    row_hex_bytes(timer, in + 48, 8);
    snprintf(flags, sizeof(flags), "%02x%02x%02x%02x%02x%02x", in[44], in[45], in[46], in[47], in[56],
             in[57]);
    status_text(row, "outcome", ptf_outcomes[(r->win - 1u) & 7u]);
    status_text(row, "dock", "1");
    status_text(row, "ship", ship);
    status_text(row, "slot", slot);
    status_text(row, "local", local);
    status_text(row, "range", range);
    status_text(row, "timer", timer);
    status_text(row, "flags", flags);
}
/* Window rows' part: ctrl= is the thread class, native[] holds the chain. */
static void ptf_window_part(status_row *row, const ptf_row_t *r) {
    const uint32_t *c = (const uint32_t *)r->native;
    status_text(row, "outcome", ptf_outcomes[(r->win - 1u) & 7u]);
    status_key(row, "chain");
    for (unsigned i = 0; i < 8; i++) {
        if (i) {
            status_append_text(row, ",");
        }
        status_append_hex(row, c[i]);
    }
}
static int ptf_row_text(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&ptf_rows, 0, 0);
    if (!ptf_ring || (LONG64)index >= count) {
        return 0;
    }
    status_row row = status_begin(out, cap);
    if (count > (LONG64)PTF_RING && index < (uint64_t)(count - (LONG64)PTF_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const ptf_row_t *r = &ptf_ring[index % PTF_RING];
    if (InterlockedCompareExchange64((volatile LONG64 *)&r->ready, 0, 0) != (LONG64)index + 1) {
        return 0;
    }
    char a[40], b[40], o[40], sim[129], native[129];
    uint64_t time;
    memcpy(&time, &r->time, 8);
    if (r->dock == 3) {
        ptf_dock_gate_row(&row, index, r, time);
        return status_end(&row);
    }
    ptf_ref_text(a, r->a);
    ptf_ref_text(b, r->b);
    ptf_ref_text(o, r->obj);
    row_hex_bytes(sim, (const unsigned char *)r->sim, 64);
    row_hex_bytes(native, (const unsigned char *)r->native, 64);
    const int show_native = r->mode == PTF_OBSERVE && r->dock != 1;
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_text(&row, "site", ptf_sites[r->site < PTF_SITES ? r->site : 0].name);
    status_text(&row, "mode", r->mode == PTF_OBSERVE ? "observe" : "sim");
    status_text(&row, "a", a);
    status_text(&row, "b", b);
    status_text(&row, "object", r->object ? o : "-");
    status_hex_digits(&row, "ctrl", r->ctrl_vt, 8);
    status_hex64(&row, "time", time);
    status_uint(&row, "differs", r->differs);
    status_key(&row, "sim");
    status_append_text(&row, sim);
    status_append_text(&row, show_native ? " native=" : "");
    status_append_text(&row, show_native ? native : "");
    if (status_fits(&row) && r->dock == 2) { /* a row made with the dock rows' option: the stepping ship */
        char ship[40];
        ptf_ref_text(ship, r->ship);
        status_text(&row, "ship", ship);
    }
    if (status_fits(&row) && r->dock == 1) {
        ptf_dock_part(&row, r);
    } else if (status_fits(&row) && r->win) {
        ptf_window_part(&row, r);
    }
    return status_end(&row);
}

/* ---- The call of a site ---- */

/* The decision, then the call's dock row and its window row. */
static void *ptf_call_using(unsigned site, void *a, float *out, void *b, uint64_t flag, unsigned cls,
                            const unsigned char *tls, ptf_hier_fn native, ptf_gtr_fn gtr,
                            const unsigned char *manager) {
    InterlockedIncrement64(&ptf_site_calls[site]);
    unsigned outcome = PTF_OUT_OUTSIDE;
    void *result = ptf_call_core(site, a, out, b, flag, cls, tls, native, gtr, manager, &outcome);
    if (site >= PTF_SITE_DOCK && ptf_dock_rows && out) {
        ptf_dock_row(site, a, b, out, cls, outcome);
    }
    const int fallback = outcome == PTF_OUT_OUTSIDE || outcome == PTF_OUT_NAV ||
                         outcome == PTF_OUT_NOT_ANCESTOR || outcome == PTF_OUT_FAILURE;
    if ((site == PTF_SITE_FORMATION || site >= PTF_SITE_DOCK || (ptf_window_all && fallback)) &&
        ptf_window_to && stats.issued >= ptf_window_from && stats.issued <= ptf_window_to && out) {
        __declspec(align(16)) float m[16];
        memcpy(m, out, sizeof(m));
        uint32_t chain[16];
        memset(chain, 0xff, sizeof(chain));
        void *frames[24];
        USHORT n = unwind_capture(1, 24, frames, NULL);
        unsigned k = 0;
        for (USHORT j = 0; j < n && k < 8; j++) {
            const unsigned char *f = frames[j];
            if (f >= image && f < X4P(0x6fa9000)) {
                chain[k++] = (uint32_t)(X4R(f));
            }
        }
        ptf_row(site, a, b, NULL, cls, ptf_last_time, m, (const float *)chain, 0, outcome + 1u);
    }
    return result;
}
/* The hooks' common body: the thread's class and TLS block, X4's functions, the PathingManager. */
static void *ptf_call(unsigned site, void *a, float *out, void *b, uint64_t flag) {
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    const unsigned char *tls = ptf_test_tls ? ptf_test_tls : slots ? (const unsigned char *)slots[0] : NULL;
    return ptf_call_using(site, a, out, b, flag, path_thread_class(), tls,
                          ptf_hier_native ? ptf_hier_native : (ptf_hier_fn)(void *)(X4P(PTF_HIER)),
                          ptf_gtr_native ? ptf_gtr_native : (ptf_gtr_fn)(void *)(X4P(PTF_GTR)),
                          *(const unsigned char *const *)(X4P(PTF_MANAGER)));
}
static void *ptf_hook0(void *a, float *out, void *b, uint64_t flag) {
    return ptf_call(0, a, out, b, flag);
}
static void *ptf_hook1(void *a, float *out, void *b, uint64_t flag) {
    return ptf_call(1, a, out, b, flag);
}
static void *ptf_hook2(void *a, float *out, void *b, uint64_t flag) {
    return ptf_call(2, a, out, b, flag);
}
static void *ptf_hook3(void *a, float *out, void *b, uint64_t flag) {
    return ptf_call(3, a, out, b, flag);
}
static void *ptf_hook4(void *a, float *out, void *b, uint64_t flag) {
    return ptf_call(4, a, out, b, flag);
}
static void *ptf_hook5(void *a, float *out, void *b, uint64_t flag) {
    return ptf_call(5, a, out, b, flag);
}
static void *ptf_hook6(void *a, float *out, void *b, uint64_t flag) {
    return ptf_call(6, a, out, b, flag);
}
static void *ptf_hook7(void *a, float *out, void *b, uint64_t flag) {
    return ptf_call(7, a, out, b, flag);
}
static void *ptf_hook8(void *a, float *out, void *b, uint64_t flag) {
    return ptf_call(8, a, out, b, flag);
}
/* The hook of site i (the last one for any other index). */
static const ptf_hier_fn ptf_hooks[PTF_SITES] = {ptf_hook0, ptf_hook1, ptf_hook2, ptf_hook3, ptf_hook4,
                                                 ptf_hook5, ptf_hook6, ptf_hook7, ptf_hook8};
static void *ptf_hook(unsigned i) {
    return (void *)ptf_hooks[i < PTF_SITES ? i : PTF_SITES - 1u];
}
_Static_assert(PTF_SITES == 9u, "one hook per site");
