/* Economy load, part kept in C in both builds: the stub's absolute jump to eco_entry, the site's state,
 * the pins of the call window, the schedule and FloatRange, the near page and the 4-byte displacement
 * swap through view_cas_bytes. The core has no near-page stub or call-site swap yet
 * (RESHAPE/CORE-REQUESTS.md "economy_load"); the Rust module calls these by their C names. */

/* An absolute jump to eco_entry. */
static void eco_write_stub(unsigned char *p) {
    static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    void *to = (void *)eco_entry;
    memset(p, 0xcc, ECO_STUB);
    memcpy(p, jump, sizeof(jump));
    memcpy(p + sizeof(jump), &to, 8);
}

static int32_t eco_rel(const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(ECO_SITE) + 5));
}

/* 0 native call, 1 ours, -1 anything else. */
static int eco_state(void) {
    unsigned char now[5];
    if (!read_local(X4P(ECO_SITE), now, 5) || now[0] != 0xe8) {
        return -1;
    }
    int32_t d;
    memcpy(&d, now + 1, 4);
    if (d == eco_rel(X4P(ECO_SCHEDULE))) {
        return 0;
    }
    if (eco_page && d == eco_rel(eco_page)) {
        return 1;
    }
    return -1;
}

/* The call window, X4's schedule function and FloatRange unchanged. */
static int eco_pins(void) {
    unsigned char copy[0x20];
    if (eco_state() < 0 || !read_local(X4P(ECO_SITE) - 0x10, copy, sizeof(copy))) {
        return 0;
    }
    int32_t d = eco_rel(X4P(ECO_SCHEDULE));
    memcpy(copy + 0x11, &d, 4);
    return hash_ok(copy, sizeof(copy), eco_site_sha) &&
           hash_ok(X4P(ECO_SCHEDULE), ECO_SCHEDULE_SIZE, eco_schedule_sha) &&
           hash_ok(X4P(ECO_FLOAT_RANGE), 32, eco_float_range_sha);
}

/* A page within a near call's reach of the site. */
static unsigned char *eco_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(ECO_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t d = (intptr_t)p - (intptr_t)(X4P(ECO_SITE) + 5);
            if (d > INT32_MIN + 0x1000 && d < INT32_MAX - 0x1000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}

static int eco_cas(int32_t expected, int32_t value) {
    unsigned char e[4], v[4];
    memcpy(e, &expected, 4);
    memcpy(v, &value, 4);
    return view_cas_bytes(ECO_SITE + 1, e, v, 4);
}

#ifdef X4_RUST_BRIDGE /* in every Rust build: x4/rust_imports.h calls them, this module C or Rust */
/* The Rust arming's step, C's eco_arm statements as they stand there (the page's 4096 bytes): the page
 * writable, the stub, executable again, the cache flushed; 0 when a protection change failed. */
static int eco_page_write(void) {
    DWORD old, ignored;
    if (!VirtualProtect(eco_page, 4096, PAGE_READWRITE, &old)) {
        return 0;
    }
    eco_write_stub(eco_page);
    if (!VirtualProtect(eco_page, 4096, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), eco_page, 4096);
    return 1;
}
/* The page holds our stub (C's eco_owned compare). */
static int eco_stub_ok(void) {
    unsigned char want[ECO_STUB];
    eco_write_stub(want);
    return !memcmp(eco_page, want, ECO_STUB);
}
#endif
