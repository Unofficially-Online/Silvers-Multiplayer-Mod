/* Parked: a PC that only hosts simulates every step but draws no picture, or one step of every N.
 * Nobody looks at a hosting PC's X4, yet it must run every step like the others; drawing is wasted work.
 * The patch turns one branch of X4's frame tick so a step ends the way X4 ends a frame without a picture.
 * Turn on: native_gate_parked = {slot = K, every = N}; the launcher sets it from X4LS_PARKED.
 * x4ls server parks its own slot 1; in other sessions it is off.
 * Limits: not with the gate's extra frames (render_fps, render_midstep); the gate stops (245) if both.
 * History: docs/native/history/parked.md */

/* Entry points (callers in core/gate.c; the Lua surface is presentation/render/lua/parked_lua.h).
 *   park_configure(stride, started)     gate.parked(N) before the start: arms; after it only confirms
 *   park_step(tick, extra)              main thread, before each admitted step's FrameTick
 *   park_check()                        every gate tick: else stop PARK_STOP_REASON
 *   park_restore()                      at the stop: X4's byte back
 *   park_overlaps(source, bytes)        the shared fingerprint copy: other modules' pins over this byte
 *   park_unpatch_copy(source, c, n)     the shared fingerprint copy: X4's original byte in the copy
 *   park_status(out, capacity)          gate.parked_status(): the PARKED and PARKED_STOP rows */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_parked   {slot = K, every = N}: client K draws one step of every N (0 none, absent 30); off.
 * Stop reason PARK_STOP_REASON names why: extra_frames, pins, site_lost or site_foreign. */

/* ---- X4 code this module needs ---- */

#define PARK_PIN 0xfa3384u          /* FrameTick: publish, flip, destroy queue, release, draw, present */
#define PARK_PIN_SIZE 0x105u
#define PARK_PIN_SHA "825536b77cc392d6778abbf78535dbb8802b35cbd6a94e0c8920e9241dd0a40f"
#define PARK_BRANCH 0xc9u           /* 0xfa344d - PARK_PIN */
#define PARK_STRIDE_MAX 3600u
#define PARK_STOP_REASON 245u

/* ---- State ---- */

/* Arming and the per-step branch: main thread. */
static int park_armed, park_pins_checked;
static unsigned park_stride;
/* Whether the byte is ours now: main thread writes, the fingerprint copy reads it on any thread. */
static volatile LONG park_patched;
/* Failed checks: main thread, interlocked. */
static volatile LONG64 park_failures;
/* Steps without and with a picture: main thread. */
static uint64_t park_skipped, park_drawn;
/* The stage and the last failure's name, for the status row: main thread. */
static const char *park_why = "-", *park_stage = "off";

/* ---- The patch site ---- */

/* The branch byte in X4's frame tick: X4's je draws the picture, our jmp leaves it out. */
static unsigned char *park_site(void) {
    return (unsigned char *)(X4P(PARK_PIN)) + PARK_BRANCH;
}
/* 1 when the byte is ours and lies in the range a fingerprint reads. */
static int park_overlaps(const void *source, size_t bytes) {
    if (!InterlockedCompareExchange(&park_patched, 0, 0) || !image) {
        return 0;
    }
    const unsigned char *s = source, *p = park_site();
    return p >= s && p < s + bytes;
}
/* X4's byte in a copy of that range, so other modules' pins hash X4's code. */
static void park_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!park_overlaps(source, bytes)) {
        return;
    }
    unsigned char *c = (unsigned char *)copy + (park_site() - (const unsigned char *)source);
    if (*c == 0xebu) {
        *c = 0x74u;
    }
}
/* The byte from expected to value by compare-and-swap; 0 when it was not expected. */
static int park_swap(unsigned char expected, unsigned char value) {
    unsigned char *p = park_site();
    DWORD old, ignored;
    if (!VirtualProtect(p, 1, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned char actual = __sync_val_compare_and_swap(p, expected, value);
    VirtualProtect(p, 1, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), p, 1);
    return actual == expected;
}

/* ---- Arming ---- */

static int park_fail(const char *why) {
    park_why = why;
    park_stage = "failed";
    InterlockedIncrement64(&park_failures);
    return 0;
}
/* Arms with one picture every stride steps (0 none), before the start; after it, 1 only if the same. */
static int park_configure(double stride, int started) {
    if (!isfinite(stride) || floor(stride) != stride || stride < 0 || stride > (double)PARK_STRIDE_MAX) {
        return 0;
    }
    if (started) {
        return park_armed && park_stride == (unsigned)stride;
    }
    park_stride = (unsigned)stride;
    park_armed = 1;
    park_stage = "armed";
    park_why = "-";
    park_skipped = park_drawn = 0;
    InterlockedExchange64(&park_failures, 0);
    return 1;
}

/* ---- Each step ---- */

/* Whether the step of this tick shows a picture. */
static int park_draws(unsigned stride, uint64_t tick) {
    return stride && tick % stride == 0;
}
/* Before a step's FrameTick, on the main thread: the branch for this step.
 * extra: the gate's extra frames are on. */
static int park_step(uint64_t tick, int extra) {
    if (!park_armed) {
        return 1;
    }
    if (InterlockedCompareExchange64(&park_failures, 0, 0)) {
        return 0;
    }
    if (extra) {
        return park_fail("extra_frames");
    }
    if (!park_pins_checked) {
        park_pins_checked = hash_ok(X4P(PARK_PIN), PARK_PIN_SIZE, PARK_PIN_SHA) ? 1 : -1;
    }
    if (park_pins_checked != 1) {
        return park_fail("pins");
    }
    const unsigned char now = *(volatile unsigned char *)park_site();
    if (park_draws(park_stride, tick)) {
        if (InterlockedCompareExchange(&park_patched, 0, 0)) {
            if (!park_swap(0xebu, 0x74u)) {
                return park_fail("site_lost");
            }
            InterlockedExchange(&park_patched, 0);
        } else if (now != 0x74u) {
            return park_fail("site_foreign");
        }
        ++park_drawn;
    } else {
        if (!InterlockedCompareExchange(&park_patched, 0, 0)) {
            /* The flag first: a view of the pin taken between the two shows X4's byte either way. */
            InterlockedExchange(&park_patched, 1);
            if (!park_swap(0x74u, 0xebu)) {
                InterlockedExchange(&park_patched, 0);
                return park_fail("site_foreign");
            }
        } else if (now != 0xebu) {
            return park_fail("site_lost");
        }
        ++park_skipped;
    }
    park_stage = "active";
    return 1;
}
/* 1 while nothing failed: the gate stops with PARK_STOP_REASON otherwise. */
static int park_check(void) {
    return !park_armed || !InterlockedCompareExchange64(&park_failures, 0, 0);
}

/* ---- Stop and status ---- */

/* At the gate's stop: X4's byte back, and the client draws every frame again.
 * A byte somebody else changed stays. */
static int park_restore(void) {
    int ok = 1;
    if (InterlockedCompareExchange(&park_patched, 0, 0)) {
        if (park_swap(0xebu, 0x74u)) {
            InterlockedExchange(&park_patched, 0);
        } else {
            ok = 0;
            park_stage = "restore_failed";
        }
    }
    if (ok && park_armed) {
        park_stage = InterlockedCompareExchange64(&park_failures, 0, 0) ? "failed" : "restored";
    }
    park_armed = 0;
    return ok;
}
/* The PARKED row. */
static int park_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_text(&row, "stage", park_stage);
    status_uint(&row, "stride", park_stride);
    status_int(&row, "patched", InterlockedCompareExchange(&park_patched, 0, 0));
    status_u64(&row, "skipped", park_skipped);
    status_u64(&row, "drawn", park_drawn);
    status_i64(&row, "failures", InterlockedCompareExchange64(&park_failures, 0, 0));
    status_text(&row, "why", park_why);
    return status_end(&row);
}
