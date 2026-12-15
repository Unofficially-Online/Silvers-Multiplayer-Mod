/* World census, Lua surface: the captures, the spread census, the record files and the watched objects' rows.
 * gate.world_capture(tick) and gate.world_capture_spread(...) answer the census summary; gate.world_page(i)
 * and the watch rows show the objects behind it.
 * Turn on: native_gate_world_hash_stride = 1800, schema 'WORLD_IMPORTED_2', spread 900, record 8 (all on).
 * Module: session/world_hash.h. History: docs/native/history/world_hash.md */

#ifndef X4MP_RUST_WORLD_HASH /* the C Lua methods; Rust: rust_lua.h */
/* ---- Watched objects ---- */

static int lua_world_watch(lua_State *L) {
    size_t size = 0;
    const char *text = p_lua_tolstring(L, 1, &size);
    p_lua_pushnumber(L, accept_ui() && world_hash_watch_add(text, size));
    return 1;
}
static int lua_world_detail(lua_State *L) {
    double number = p_lua_tonumber(L, 1);
    if (!accept_ui() || !isfinite(number) || number < 0 || floor(number) != number || !world_hash_scans ||
        world_hash_failures) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned count = world_hash_watch_count * WORLD_HASH_DOMAINS;
    if (number == 0) {
        p_lua_pushnumber(L, count);
        return 1;
    }
    if (number > count) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned index = (unsigned)number - 1, domain = index % WORLD_HASH_DOMAINS;
    const char *names[WORLD_HASH_DOMAINS] = {"topology", "health", "motion", "timing"};
    world_hash_watch *watch = &world_hash_watches[index / WORLD_HASH_DOMAINS];
    world_hash_data *data = &watch->data[domain];
    char out[2300];
    int n = snprintf(out, sizeof(out),
                     "tick=%llu id=%016llx domain=%s bytes=", (unsigned long long)world_hash_tick,
                     (unsigned long long)watch->saved, names[domain]);
    static const char digits[] = "0123456789abcdef";
    if (n < 0 || (size_t)n + data->length * 2 >= sizeof(out)) {
        p_lua_pushnil(L);
        return 1;
    }
    for (unsigned i = 0; i < data->length; i++) {
        out[n++] = digits[data->data[i] >> 4];
        out[n++] = digits[data->data[i] & 15];
    }
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
/* world_controller(0) = the watch count; world_controller(i) = watch i's WORLD_CONTROLLER row now
 * (diagnostic). */
static int lua_world_controller(lua_State *L) {
    double number = p_lua_tonumber(L, 1);
    char out[1024];
    int n = 0;
    if (!accept_ui() || !isfinite(number) || number < 0 || floor(number) != number) {
        p_lua_pushnil(L);
        return 1;
    }
    if (number == 0) {
        p_lua_pushnumber(L, world_hash_watch_count);
        return 1;
    }
    if (number <= world_hash_watch_count) {
        n = world_controller_row((unsigned)number - 1, stats.issued, out, sizeof(out));
    }
    if (n > 0) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* world_health(0) = the watch count; world_health(i) = watch i's WORLD_HEALTH row now. */
static int lua_world_health(lua_State *L) {
    double number = p_lua_tonumber(L, 1);
    char out[320];
    int n = 0;
    if (!accept_ui() || !isfinite(number) || number < 0 || floor(number) != number) {
        p_lua_pushnil(L);
        return 1;
    }
    if (number == 0) {
        p_lua_pushnumber(L, world_hash_watch_count);
        return 1;
    }
    if (number <= world_hash_watch_count) {
        n = world_health_row((unsigned)number - 1, stats.issued, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_world_banks(lua_State *L) {
    if (GetCurrentThreadId() != ui_thread || !world_hash_scans || world_hash_failures) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[160];
    int n = snprintf(out, sizeof(out),
                     "tick=%llu read_before=%u write_before=%u read_after=%u write_after=%u",
                     (unsigned long long)world_hash_tick, world_banks_before.read, world_banks_before.write,
                     world_banks_after.read, world_banks_after.write);
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}

/* ---- Captures ---- */

static int lua_world_capture_schema(lua_State *L, unsigned schema) {
    double number = p_lua_tonumber(L, 1);
    if (!accept_ui() || !stats.active || !boot_mode || boot_phase != 3 || !world_identity_installed ||
        !isfinite(number) || number < 1 || number != (double)stats.issued ||
        !world_hash_capture((uint64_t)number, schema)) {
        char error[128];
        snprintf(error, sizeof(error), "saved=%016llx stage=%s", (unsigned long long)world_hash_failure_id,
                 world_hash_stage);
        ++world_hash_failures;
        p_lua_pushnil(L);
        p_lua_pushlstring(L, error, strlen(error));
        return 2;
    }
    p_lua_pushlstring(L, world_hash_summary, strlen(world_hash_summary));
    return 1;
}
static int lua_world_capture(lua_State *L) {
    return lua_world_capture_schema(L, 1);
}
/* gate.world_capture_spread(tick, first, publish, finish, schema): one part of the spread census
 * (world_spread_step): the summary once the cycle is published, 0 while it reads on, nil and the stage on a
 * failure. */
static int lua_world_capture_spread(lua_State *L) {
    const double tick = p_lua_tonumber(L, 1), first = p_lua_tonumber(L, 2), publish = p_lua_tonumber(L, 3),
                 finish = p_lua_tonumber(L, 4), schema = p_lua_tonumber(L, 5);
    int published = 0;
    if (!accept_ui() || !stats.active || !boot_mode || boot_phase != 3 || !world_identity_installed ||
        !isfinite(tick) || tick < 2 || tick != (double)stats.issued || !isfinite(first) ||
        floor(first) != first || !isfinite(publish) || floor(publish) != publish ||
        (finish != 0 && finish != 1) || (schema != 1 && schema != 2) ||
        !world_spread_step((uint64_t)tick, (uint64_t)first, (uint64_t)publish, finish == 1, (unsigned)schema,
                           (world_hash_find_fn)(X4P(0xced70)), &published)) {
        char error[128];
        snprintf(error, sizeof(error), "saved=%016llx stage=%s", (unsigned long long)world_hash_failure_id,
                 world_hash_stage);
        ++world_hash_failures;
        p_lua_pushnil(L);
        p_lua_pushlstring(L, error, strlen(error));
        return 2;
    }
    if (published) {
        p_lua_pushlstring(L, world_hash_summary, strlen(world_hash_summary));
    } else {
        p_lua_pushnumber(L, 0);
    }
    return 1;
}
static int lua_world_spread_status(lua_State *L) {
    char out[320];
    int n = world_spread_status(out, sizeof(out));
    if (n > 0 && (size_t)n < sizeof(out)) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Record files ---- */

/* gate.world_record(prefix, N): arms the census record at the probe's load; 1 or 0.
 * Config time, as the crash note: the UI thread is not known yet. */
static int lua_world_record(lua_State *L) {
    size_t length = 0;
    const char *prefix = p_lua_tolstring(L, 1, &length);
    const double keep = p_lua_tonumber(L, 2);
    const int ok = prefix && length && length < MAX_PATH - 8 && isfinite(keep) && floor(keep) == keep &&
                   keep >= 1 && keep <= WORLD_RECORD_KEEP_MAX && world_record_arm(prefix, (unsigned)keep);
    p_lua_pushnumber(L, ok);
    return 1;
}
/* gate.world_record_write(tick): after the capture published at tick, its record file; the status, or nil
 * and the stage. */
static int lua_world_record_write(lua_State *L) {
    const double tick = p_lua_tonumber(L, 1);
    char out[256];
    if (!accept_ui() || !isfinite(tick) || tick < 1 || floor(tick) != tick ||
        !world_record_write((uint64_t)tick)) {
        p_lua_pushnil(L);
        p_lua_pushlstring(L, world_record_stage, strlen(world_record_stage));
        return 2;
    }
    int n = world_record_status(out, sizeof(out));
    if (n > 0 && (size_t)n < sizeof(out)) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_world_record_first_whole(lua_State *L) {
    char out[256];
    if (!accept_ui() || !world_record_first_whole()) {
        p_lua_pushnil(L);
        p_lua_pushlstring(L, world_record_stage, strlen(world_record_stage));
        return 2;
    }
    int n = world_record_status(out, sizeof(out));
    if (n > 0 && (size_t)n < sizeof(out)) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_world_record_status(lua_State *L) {
    char out[256];
    int n = world_record_status(out, sizeof(out));
    if (n > 0 && (size_t)n < sizeof(out)) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- The navigation hash ---- */

static int lua_world_capture_nav_v2(lua_State *L) {
    return lua_world_capture_schema(L, 2);
}
/* gate.world_nav_hash(tick): NAV_1:tick:count:sha256 of the indexed navigation parts, after a schema-2
 * capture; or nil and the stage. */
static int lua_world_nav_hash(lua_State *L) {
    double number = p_lua_tonumber(L, 1);
    char out[128];
    if (!accept_ui() || !stats.active || !boot_mode || boot_phase != 3 || !world_identity_installed ||
        !isfinite(number) || number < 1 || number != (double)stats.issued ||
        !world_nav_hash((uint64_t)number, out, sizeof(out))) {
        p_lua_pushnil(L);
        p_lua_pushlstring(L, world_nav_stage, strlen(world_nav_stage));
        return 2;
    }
    p_lua_pushlstring(L, out, strlen(out));
    return 1;
}
static int lua_world_nav_status(lua_State *L) {
    char out[256];
    out[0] = 0;
    int n = srow_done("world_nav_status", out, sizeof(out),
                      accept_ui() ? world_nav_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Static rows ---- */

/* gate.world_static(tick): WORLD_STATIC rows at that tick's capture (diagnostic; up to 8 ticks). */
static int lua_world_static(lua_State *L) {
    const double n = p_lua_tonumber(L, 1);
    const int ok = isfinite(n) && floor(n) == n && n >= 1 && n <= 1e9 &&
                   world_static_add((uint64_t)n); /* config time: before the UI thread is known */
    if (ok) {
        world_static_sink = crash_note_write;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Changed objects ---- */

static int lua_world_page(lua_State *L) {
    double number = p_lua_tonumber(L, 1);
    if (!accept_ui() || !isfinite(number) || number < 0 || floor(number) != number || !world_hash_scans ||
        world_hash_failures) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned pages = (world_hash_changes + WORLD_HASH_PAGE - 1) / WORLD_HASH_PAGE;
    if (number == 0) {
        p_lua_pushnumber(L, pages);
        return 1;
    }
    if (number > pages) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[12288];
    int n = 0;
    unsigned begin = ((unsigned)number - 1) * WORLD_HASH_PAGE, end = begin + WORLD_HASH_PAGE;
    if (end > world_hash_changes) {
        end = world_hash_changes;
    }
    for (unsigned i = begin; i < end; i++) {
        world_hash_item *item = world_hash_item_at(world_hash_changed[i]);
        char hashes[WORLD_HASH_DOMAINS][65], timing[WORLD_TIMING_BYTES * 2 + 1];
        if (item->timing_length > WORLD_TIMING_BYTES || item->nav_raw_length > WORLD_NAV_RAW_BYTES) {
            ++world_hash_failures;
            p_lua_pushnil(L);
            return 1;
        }
        for (unsigned d = 0; d < WORLD_HASH_DOMAINS; d++) {
            hex32(item->hash[d], hashes[d]);
        }
        static const char digits[] = "0123456789abcdef";
        for (unsigned j = 0; j < item->timing_length; j++) {
            timing[2 * j] = digits[item->timing[j] >> 4];
            timing[2 * j + 1] = digits[item->timing[j] & 15];
        }
        timing[2 * item->timing_length] = 0;
        char raw[WORLD_NAV_RAW_BYTES * 2 + 1], suffix[WORLD_NAV_RAW_BYTES * 2 + 16];
        suffix[0] = 0;
        if (world_hash_schema == 2) {
            for (unsigned j = 0; j < item->nav_raw_length; j++) {
                raw[2 * j] = digits[item->nav_raw[j] >> 4];
                raw[2 * j + 1] = digits[item->nav_raw[j] & 15];
            }
            raw[2 * item->nav_raw_length] = 0;
            snprintf(suffix, sizeof(suffix), " nav_raw=%s", item->nav_raw_length ? raw : "-");
        }
        n += snprintf(
                out + n, sizeof(out) - (size_t)n,
                "[X4LAN] NATIVE_GATE WORLD_OBJECT tick=%llu id=%016llx type=%x flags=%x parent=%016llx topology=%s health=%s motion=%s timing=%s timing_fields=%s%s\n",
                (unsigned long long)world_hash_tick, (unsigned long long)item->saved, item->type, item->flags,
                (unsigned long long)item->parent, hashes[0], hashes[1], hashes[2], hashes[3],
                item->timing_length ? timing : "-", suffix);
        if (n < 0 || (size_t)n >= sizeof(out)) {
            ++world_hash_failures;
            p_lua_pushnil(L);
            return 1;
        }
    }
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "session/world_hash/rust_check.h"
#endif
#else
#include "session/world_hash/rust_lua.h"
#endif
