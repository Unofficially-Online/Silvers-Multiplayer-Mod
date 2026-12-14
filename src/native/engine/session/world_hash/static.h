/* World census part: WORLD_STATIC rows (diagnostic). Included by session/world_hash.h only. */

/* WORLD_STATIC (diagnostic): at the listed ticks' captures one row per positional object whose motion the
 * census does not hash, every space a destination is composed through, and every controllable: saved key,
 * type, parent, the view index and both views' published poses. The rows go to the sink when the capture
 * completes. */
#define WORLD_STATIC_TICKS 8u
#define WORLD_STATIC_VIEW_INDEX 0x38f4eb4u
static uint64_t world_static_ticks[WORLD_STATIC_TICKS];
static unsigned world_static_nticks;
static void (*world_static_sink)(const char *, int);
static char *world_static_buffer;
static size_t world_static_used, world_static_capacity;
static int world_static_now;
static uint64_t world_static_tick, world_static_rows, world_static_dropped;
/* The spaces a destination is composed through: every U::Zone (temp zones too), U::Sector, U::Cluster and
 * U::Highway, whatever their controller. */
static int world_static_space(unsigned type) {
    return type == 0x2b66080u || type == 0x2b1ea48u || type == 0x2aa2498u || type == 0x2b091e0u;
}
static int world_static_add(uint64_t tick) {
    if (!tick || world_static_nticks >= WORLD_STATIC_TICKS) {
        return 0;
    }
    for (unsigned i = 0; i < world_static_nticks; i++) {
        if (world_static_ticks[i] == tick) {
            return 1;
        }
    }
    world_static_ticks[world_static_nticks++] = tick;
    return 1;
}
/* For a NavigationController's object, both banks' first bytes in memory order and the read selector:
 * ' sel=N bank0=<hex> bank1=<hex>', or '' for any other controller. */
#define WORLD_STATIC_NAV_VTABLE 0x2c51158u
static void world_static_banks(unsigned char *object, char *out, size_t capacity) {
    static const char digits[] = "0123456789abcdef";
    unsigned char *controller = NULL, *slots = NULL, bank[0x60];
    uintptr_t vtable = 0;
    uint32_t sel = 9;
    out[0] = 0;
    if (!world_hash_reader(object + 0x200, &controller, 8) || !controller ||
        !world_hash_reader(controller, &vtable, 8) || vtable != (uintptr_t)X4P(WORLD_STATIC_NAV_VTABLE) ||
        !world_hash_reader(controller + 0x30, &slots, 8) || !slots) {
        return;
    }
    (void)world_hash_reader(X4P(0x38f4ee4), &sel, 4);
    size_t at = (size_t)snprintf(out, capacity, " sel=%u", sel);
    for (unsigned b = 0; b < 2u && at + 8 + 0x60 * 2 < capacity; b++) {
        at += (size_t)snprintf(out + at, capacity - at, " bank%u=", b);
        if (!world_hash_reader(slots + (size_t)b * 0x1a0u, bank, sizeof(bank))) {
            out[at++] = 'x';
            out[at] = 0;
            continue;
        }
        for (unsigned j = 0; j < sizeof(bank); j++) {
            out[at++] = digits[bank[j] >> 4];
            out[at++] = digits[bank[j] & 15];
        }
        out[at] = 0;
    }
}
static void world_static_row(const world_hash_item *item, unsigned char *object) {
    if (world_static_used + 1024u > world_static_capacity) {
        size_t want = world_static_capacity ? world_static_capacity * 2u : (size_t)1 << 22;
        char *grown = realloc(world_static_buffer, want);
        if (!grown) {
            ++world_static_dropped;
            return;
        }
        world_static_buffer = grown;
        world_static_capacity = want;
    }
    uint32_t current = 0;
    (void)world_hash_reader(X4P(WORLD_STATIC_VIEW_INDEX), &current, 4);
    static const char digits[] = "0123456789abcdef";
    char pose[2][0x40 * 2 + 1];
    for (unsigned rel = 0; rel < 2u; rel++) {
        unsigned char *published = NULL, bytes[0x40];
        if (!world_hash_reader(object + 0xe0 + (size_t)((current ^ rel) & 1u) * 0x80u + 0x28u, &published,
                               8) ||
            !published) {
            strcpy(pose[rel], "-");
            continue;
        }
        if (!world_hash_reader(published, bytes, sizeof(bytes))) {
            strcpy(pose[rel], "x");
            continue;
        }
        for (unsigned j = 0; j < sizeof(bytes); j++) {
            pose[rel][2 * j] = digits[bytes[j] >> 4];
            pose[rel][2 * j + 1] = digits[bytes[j] & 15];
        }
        pose[rel][2 * sizeof(bytes)] = 0;
    }
    char banks[16 + 2 * (8 + 0x60 * 2)];
    world_static_banks(object, banks, sizeof(banks));
    int n = snprintf(
            world_static_buffer + world_static_used, world_static_capacity - world_static_used,
            "[X4LAN] NATIVE_GATE WORLD_STATIC tick=%llu id=%016llx type=%x parent=%016llx created=%u view=%u pose0=%s pose1=%s%s\r\n",
            (unsigned long long)world_static_tick, (unsigned long long)item->saved, item->type,
            (unsigned long long)item->parent, (unsigned)(item->saved >> 63), current, pose[0], pose[1],
            banks);
    if (n > 0 && (size_t)n < world_static_capacity - world_static_used) {
        world_static_used += (size_t)n;
        ++world_static_rows;
    } else {
        ++world_static_dropped;
    }
}
