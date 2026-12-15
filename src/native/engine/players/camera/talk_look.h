/* Every client looks at the same point on a standing conversation partner.
 * The observation mode counts the original box and leaves the target alone.
 * The status and optional row stream report the sampled and selected boxes. */
#include "x4/talk_look/site.h"
#define TLOOK_STOP_REASON 265u
#define TLOOK_STUB_SIZE 64u
#define TLOOK_ROWS 4096u
enum {
    TLOOK_OFF = 0,
    TLOOK_ON = 1,
    TLOOK_OBSERVE = 2
};
/* The centre and vertical extent place the target 1.5 metres above the partner's location. */
static const float tlook_box[8]
        __attribute__((aligned(16))) = {0.0f, 0.9f, 0.0f, 0.0f, 0.0f, 0.9f, 0.0f, 0.0f};
#include "x4/talk_look/hook.h"

static int tlook_status(char *out, size_t capacity) {
    const int n = snprintf(
            out, capacity,
            "installed=%d on=%d mode=%s calls=%lld npc=%lld empty=%lld held=%lld first=%lld last=%lld "
            "rows=%llu stale=%lld why=%s",
            tlook_installed, tlook_mode != TLOOK_OFF,
            tlook_mode == TLOOK_ON        ? "on"
            : tlook_mode == TLOOK_OBSERVE ? "observe"
                                          : "off",
            (long long)tlook_calls, (long long)tlook_npc, (long long)tlook_empties, (long long)tlook_held,
            (long long)tlook_first, (long long)tlook_last, (unsigned long long)tlook_row_seq,
            (long long)cvo_look_stale, tlook_why);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
static int tlook_row_text(uint64_t seq, char *out, size_t capacity, uint64_t *next) {
    if (seq >= tlook_row_seq) {
        return 0;
    }
    if (tlook_row_seq - seq > TLOOK_ROWS) {
        seq = tlook_row_seq - TLOOK_ROWS;
    }
    const tlook_row *r = &tlook_ring[seq % TLOOK_ROWS];
    const int n = snprintf(
            out, capacity,
            "seq=%llu tick=%llu slot=%u npc=%016llx at=%.6f,%.6f,%.6f x4=%.6f,%.6f,%.6f,%.6f,%.6f,%.6f "
            "empty=%u used=%s "
            "yaw=%.6f pitch=%.6f",
            (unsigned long long)r->seq, (unsigned long long)r->tick, r->slot, (unsigned long long)r->npc,
            r->at[0], r->at[1], r->at[2], r->x4[0], r->x4[1], r->x4[2], r->x4[3], r->x4[4], r->x4[5],
            r->empty, r->used ? "on" : "x4", r->yaw, r->pitch);
    *next = seq + 1;
    return n > 0 && (size_t)n < capacity ? n : 0;
}
