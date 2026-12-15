/* Map edits post UITriggeredEvent directly on the editing client. Capture the two
 * names and an optional macro name during local input. The native replay reconstructs
 * the event against each client's own objects and game clock at the agreed step.
 * The events family controls delivery. When off, discard the local post everywhere.
 * The guard and pins live in x4/ui/plan_events.h. */
static struct {
    int installed, pins_checked, events_on, apply_ready;
    unsigned char *page;
    const char *stage, *last;
    volatile LONG64 seen, sent, dropped, applied, stale;
} uipev = {.stage = "off", .last = "-"};

static void uipev_post(unsigned site, unsigned char *source, unsigned char *event, double time);
#include "x4/ui/plan_events.h"

#ifndef X4MP_RUST_UI_REPLAY
static int uipev_event_ok(unsigned slot, const unsigned char *data, unsigned n, const char **why) {
    if (!(uirep_families & UIREP_FAMILY_EVENTS) || (slot != 1 && !mpp_armed)) {
        *why = "ui_plan_event";
        return 0;
    }
    unsigned k = 0;
    for (unsigned part = 0; part < 2; part++) {
        if (k >= n || data[k] > UIPEV_TEXT_MAX || (!part && !data[k]) || k + 1u + data[k] > n) {
            *why = "ui_plan_event";
            return 0;
        }
        for (unsigned i = 0; i < data[k]; i++) {
            if (data[k + 1 + i] < ' ' || data[k + 1 + i] > '~') {
                *why = "ui_plan_event";
                return 0;
            }
        }
        k += 1u + data[k];
    }
    if (k + 2u > n || data[k] > 1 || data[k + 1] > UIPEV_MACRO_MAX || (data[k] == 1) != (data[k + 1] != 0) ||
        k + 2u + data[k + 1] != n) {
        *why = "ui_plan_event";
        return 0;
    }
    for (unsigned i = 0; i < data[k + 1]; i++) {
        if (data[k + 2 + i] < ' ' || data[k + 2 + i] > '~') {
            *why = "ui_plan_event";
            return 0;
        }
    }
    return 1;
}
#endif

static void uipev_drop(unsigned char *event, const char *why) {
    InterlockedIncrement64(&uipev.dropped);
    uipev.last = why;
    uipev_free(event);
}
/* A construction map's post on this client (the stub of site `site`). */
static void uipev_post(unsigned site, unsigned char *source, unsigned char *event, double time) {
    (void)site;
    (void)time;
    if (!event) {
        return;
    }
    InterlockedIncrement64(&uipev.seen);
    unsigned char data[UIREP_EVENT_FIT];
    unsigned n = 0;
    const char *why = NULL;
    if (!uipev.events_on) {
        why = "no_events";
    } else if (!uirep_capture_now() || InterlockedCompareExchange(&rid_probe_frame, 0, 0)) {
        why = "not_local";
    } else if (pstk_capture_slot != 1 && !mpp_armed) {
        why = "slot";
    } else if (source != uipev_source()) {
        why = "source";
    } else if (!uipev_read(event, data, &n, &why)) {
    } else if (!uirep_push(UIPEV_OP, data, n)) {
        why = "queue";
    }
    if (why) {
        uipev_drop(event, why);
        return;
    }
    InterlockedIncrement64(&uipev.sent);
    uipev_free(event);   /* this client's comes back with the apply, as everyone's */
}

#include "x4/ui/plan_event_sites.h"

static int uipev_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_append_text(&row, " ");
    status_key(&row, "plan_events");
    status_append_int(&row, uipev.installed ? (uipev.events_on ? 1 : 2) : 0);
    status_append_text(&row, "/");
    status_append_i64(&row, uipev.seen);
    status_append_text(&row, "/");
    status_append_i64(&row, uipev.sent);
    status_append_text(&row, "/");
    status_append_i64(&row, uipev.dropped);
    status_append_text(&row, "/");
    status_append_i64(&row, uipev.applied);
    status_append_text(&row, "/");
    status_append_i64(&row, uipev.stale);
    status_text(&row, "last", uipev.last);
    return status_end(&row);
}
