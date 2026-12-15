/* The zone render call and the traffic member hook at the start of a time window. */
#pragma once
#define X4_ZONE_RENDER_NETWORK_SITE 0x842a58u

/* X4 network, object and queue callback signatures. */
typedef void (*tp_traffic_fn)(void *, void *, void *);
typedef void *(*tp_relative_fn)(void *, float *, void *, unsigned char);
typedef void (*tp_place_fn)(void *, void *, void *, void *);
typedef void *(*tp_filter_fn)(void *, void *, double, double, double, void *);
typedef void (*tp_draw_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef void (*tq_sim_fn)(void *, void *);
typedef char (*tq_check_fn)(void *);
typedef void **(*tq_late_fn)(void *, void **, void *);
typedef char (*tq_member_fn)(void *);
typedef void (*tq_arrive_fn)(void *, float *, double, void *, unsigned char);

/* Replay the two moves. Skip slot 16 for the observe thread or, in view, for all but the pass
 * thread. The jump targets are the native call and the instruction after it. */
static inline unsigned x4_traffic_hook_bytes(unsigned char *p, volatile DWORD *skip,
                                             volatile DWORD *only_thread, void *call, void *after) {
    static const unsigned char head[] = {0x41, 0x0f, 0x28, 0xd4, 0x48, 0x8b, 0xd6, 0x49, 0xbb};
    static const unsigned char only[] = {0x49, 0xba};
    static const unsigned char mid[] = {0x45, 0x8b, 0x1b, 0x45, 0x8b, 0x12, 0x65, 0x44, 0x3b, 0x1c,
                                        0x25, 0x48, 0,    0,    0,    0x74, 0x1e, 0x45, 0x85, 0xd2,
                                        0x74, 0x0b, 0x65, 0x44, 0x3b, 0x14, 0x25, 0x48, 0,    0,
                                        0,    0x75, 0x0e, 0xff, 0x25, 0,    0,    0,    0};
    static const unsigned char jump[] = {0xff, 0x25, 0, 0, 0, 0};
    unsigned n = 0;
    memcpy(p + n, head, sizeof(head));
    n += sizeof(head);
    memcpy(p + n, &skip, 8);
    n += 8;
    memcpy(p + n, only, sizeof(only));
    n += sizeof(only);
    memcpy(p + n, &only_thread, 8);
    n += 8;
    memcpy(p + n, mid, sizeof(mid));
    n += sizeof(mid);
    memcpy(p + n, &call, 8);
    n += 8;
    memcpy(p + n, jump, sizeof(jump));
    n += sizeof(jump);
    memcpy(p + n, &after, 8);
    n += 8;
    return n;
}
