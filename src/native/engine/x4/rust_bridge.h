/* The C side of the Rust boundary (docs/NATIVE-RUST.md): thin external wrappers around the gate's one
 * implementation of each policy the Rust core needs. Included at the end of core/gate.c, only with
 * -DX4_RUST_BRIDGE, so the C-only DLL is unchanged. Rust declares these in src/native/rust/x4/src/bridge.rs;
 * keep both lists in step. */
#ifndef X4_RUST_BRIDGE_H
#define X4_RUST_BRIDGE_H

#ifndef X4_API
#define X4_API __attribute__((used))
#endif

/* ---- X4 memory, the build map, pins ---- */

X4_API int x4c_read(const void *source, void *dest, size_t bytes);
X4_API int x4c_read(const void *source, void *dest, size_t bytes) {
    return read_local(source, dest, bytes);
}

X4_API size_t x4c_rva(size_t rva);
X4_API size_t x4c_rva(size_t rva) {
    return x4_rva(rva);
}

X4_API size_t x4c_rva900(size_t rva);
X4_API size_t x4c_rva900(size_t rva) {
    return x4_rva900(rva);
}

X4_API int x4c_hash_ok(const void *data, uint32_t length, const char *expected);
X4_API int x4c_hash_ok(const void *data, uint32_t length, const char *expected) {
    return hash_ok(data, (ULONG)length, expected);
}

X4_API unsigned char *x4c_image(void);
X4_API unsigned char *x4c_image(void) {
    return image;
}

/* ---- SEH the Rust side cannot write: a lock left on every exit, an unwind included ---- */

X4_API int x4c_call_locked(CRITICAL_SECTION *lock, int (*body)(void *), void *context);
X4_API int x4c_call_locked(CRITICAL_SECTION *lock, int (*body)(void *), void *context) {
    int result = 0;
    EnterCriticalSection(lock);
    __try {
        result = body(context);
    } __finally {
        LeaveCriticalSection(lock);
    }
    return result;
}

/* ---- Fault guards the Rust side cannot write: a C __try around a Rust body (x4::guard) ---- */

/* Which exceptions a guard takes, and what it saw. kind: 0 access violation, 1 access violation or guard
 * page, 2 any, 3 one code, 4 the Rust filter `custom` (EXCEPTION_EXECUTE_HANDLER or
 * EXCEPTION_CONTINUE_SEARCH). */
typedef struct {
    int kind;
    unsigned code;
    LONG (*custom)(EXCEPTION_POINTERS *info, void *context);
    void *custom_context;
    unsigned caught_code;
    void *caught_address;
} x4c_guard;
static LONG x4c_guard_filter(EXCEPTION_POINTERS *info, x4c_guard *guard) {
    const DWORD code = info->ExceptionRecord->ExceptionCode;
    LONG verdict;
    switch (guard->kind) {
        case 0:
            verdict = code == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                         : EXCEPTION_CONTINUE_SEARCH;
            break;
        case 1:
            verdict = code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_GUARD_PAGE
                              ? EXCEPTION_EXECUTE_HANDLER
                              : EXCEPTION_CONTINUE_SEARCH;
            break;
        case 2:
            verdict = EXCEPTION_EXECUTE_HANDLER;
            break;
        case 3:
            verdict = code == guard->code ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
            break;
        default:
            verdict = guard->custom ? guard->custom(info, guard->custom_context) : EXCEPTION_CONTINUE_SEARCH;
            break;
    }
    if (verdict == EXCEPTION_EXECUTE_HANDLER) {
        guard->caught_code = code;
        guard->caught_address = info->ExceptionRecord->ExceptionAddress;
    }
    return verdict;
}

/* body(context) inside __try; 1 when it returned, 0 when the guard's filter took an exception out of it. */
X4_API int x4c_try(x4c_guard *guard, void (*body)(void *), void *context);
X4_API int x4c_try(x4c_guard *guard, void (*body)(void *), void *context) {
    __try {
        body(context);
    } __except (x4c_guard_filter(GetExceptionInformation(), guard)) {
        return 0;
    }
    return 1;
}

/* body(context) inside __try; cleanup(context) in __finally: also when an exception unwinds through. */
X4_API void x4c_try_finally(void (*body)(void *), void (*cleanup)(void *), void *context);
X4_API void x4c_try_finally(void (*body)(void *), void (*cleanup)(void *), void *context) {
    __try {
        body(context);
    } __finally {
        cleanup(context);
    }
}

/* body(context) inside __try; cleanup(context, AbnormalTermination()) in __finally. */
X4_API void x4c_try_finally_flow(void (*body)(void *), void (*cleanup)(void *, int), void *context);
X4_API void x4c_try_finally_flow(void (*body)(void *), void (*cleanup)(void *, int), void *context) {
    __try {
        body(context);
    } __finally {
        cleanup(context, AbnormalTermination() ? 1 : 0);
    }
}

/* ---- The gate's stack walk (through its stub pages), skip counted from the Rust caller ---- */

X4_API __attribute__((noinline)) unsigned short x4c_unwind_capture(uint32_t skip, uint32_t capacity,
                                                                   void **frames);
X4_API __attribute__((noinline)) unsigned short x4c_unwind_capture(uint32_t skip, uint32_t capacity,
                                                                   void **frames) {
    volatile USHORT got = unwind_capture(skip + 1u, capacity, frames, NULL); /* +1: this wrapper's frame */
    return got;
}

/* ---- Status rows: the test program's widest mode (test_wide_snprintf.h) ---- */

X4_API int x4c_row_widest(void);
X4_API int x4c_row_widest(void) {
#ifdef TEST_WIDE_SNPRINTF_H
    return test_wide;
#else
    return 0;
#endif
}

/* ---- Status rows: one value through this unit's snprintf (the test program's: the widest-value one) ---- */

X4_API int x4c_format_f64(char *out, size_t room, const char *format, double value);
X4_API int x4c_format_f64(char *out, size_t room, const char *format, double value) {
    return snprintf(out, room, format, value);
}

X4_API int x4c_format_f64_precision(char *out, size_t room, const char *format, int precision, double value);
X4_API int x4c_format_f64_precision(char *out, size_t room, const char *format, int precision, double value) {
    return snprintf(out, room, format, precision, value);
}

X4_API int x4c_format_u32(char *out, size_t room, const char *format, unsigned value);
X4_API int x4c_format_u32(char *out, size_t room, const char *format, unsigned value) {
    return snprintf(out, room, format, value);
}

X4_API int x4c_format_i32(char *out, size_t room, const char *format, int value);
X4_API int x4c_format_i32(char *out, size_t room, const char *format, int value) {
    return snprintf(out, room, format, value);
}

X4_API int x4c_format_u64(char *out, size_t room, const char *format, unsigned long long value);
X4_API int x4c_format_u64(char *out, size_t room, const char *format, unsigned long long value) {
    return snprintf(out, room, format, value);
}

X4_API int x4c_format_i64(char *out, size_t room, const char *format, long long value);
X4_API int x4c_format_i64(char *out, size_t room, const char *format, long long value) {
    return snprintf(out, room, format, value);
}

X4_API int x4c_format_text(char *out, size_t room, const char *format, const char *text);
X4_API int x4c_format_text(char *out, size_t room, const char *format, const char *text) {
    return snprintf(out, room, format, text);
}

X4_API int x4c_format_text_precision(char *out, size_t room, const char *format, int precision,
                                     const char *text);
X4_API int x4c_format_text_precision(char *out, size_t room, const char *format, int precision,
                                     const char *text) {
    return snprintf(out, room, format, precision, text);
}

/* A Lua status method's answer: a row that fits, or a cut one marked and counted
 * (diagnostics/status_row.h). */
X4_API int x4c_srow_done(const char *name, char *out, size_t capacity, int n);
X4_API int x4c_srow_done(const char *name, char *out, size_t capacity, int n) {
    return srow_done(name, out, capacity, n);
}

/* ---- X4's Lua runtime: the functions luaopen_x4lan_gate resolved (core/gate_lua_abi.h) ---- */

X4_API double x4c_lua_tonumber(lua_State *L, int index);
X4_API double x4c_lua_tonumber(lua_State *L, int index) {
    return p_lua_tonumber(L, index);
}

X4_API const char *x4c_lua_tolstring(lua_State *L, int index, size_t *length);
X4_API const char *x4c_lua_tolstring(lua_State *L, int index, size_t *length) {
    return p_lua_tolstring(L, index, length);
}

X4_API void *x4c_lua_touserdata(lua_State *L, int index);
X4_API void *x4c_lua_touserdata(lua_State *L, int index) {
    return p_lua_touserdata ? p_lua_touserdata(L, index) : NULL;
}

X4_API int x4c_lua_has_touserdata(void);
X4_API int x4c_lua_has_touserdata(void) {
    return p_lua_touserdata != NULL;
}

X4_API void x4c_lua_pushnumber(lua_State *L, double value);
X4_API void x4c_lua_pushnumber(lua_State *L, double value) {
    p_lua_pushnumber(L, value);
}

X4_API void x4c_lua_pushnil(lua_State *L);
X4_API void x4c_lua_pushnil(lua_State *L) {
    p_lua_pushnil(L);
}

X4_API void x4c_lua_pushlstring(lua_State *L, const char *text, size_t length);
X4_API void x4c_lua_pushlstring(lua_State *L, const char *text, size_t length) {
    p_lua_pushlstring(L, text, length);
}

X4_API void x4c_lua_createtable(lua_State *L, int array, int hash);
X4_API void x4c_lua_createtable(lua_State *L, int array, int hash) {
    p_lua_createtable(L, array, hash);
}

X4_API void x4c_lua_setfield(lua_State *L, int index, const char *key);
X4_API void x4c_lua_setfield(lua_State *L, int index, const char *key) {
    p_lua_setfield(L, index, key);
}

X4_API int x4c_lua_has_rawseti(void);
X4_API int x4c_lua_has_rawseti(void) {
    return p_lua_rawseti != NULL;
}

X4_API void x4c_lua_rawseti(lua_State *L, int index, int n);
X4_API void x4c_lua_rawseti(lua_State *L, int index, int n) {
    p_lua_rawseti(L, index, n);
}

/* ---- Pins: a module's needs list (x4/function.h) ---- */

X4_API int x4c_require(const x4_function *const *needs, unsigned count, unsigned char *copy, size_t capacity);
X4_API int x4c_require(const x4_function *const *needs, unsigned count, unsigned char *copy,
                       size_t capacity) {
    return x4_require(needs, count, copy, capacity);
}

/* ---- The gate's state ---- */

X4_API uint64_t x4c_gate_tick(void);
X4_API uint64_t x4c_gate_tick(void) {
    return stats.issued;
}

X4_API uint32_t x4c_gate_active(void);
X4_API uint32_t x4c_gate_active(void) {
    return stats.active;
}

X4_API int x4c_gate_boot_mode(void);
X4_API int x4c_gate_boot_mode(void) {
    return boot_mode;
}

X4_API int x4c_gate_boot_phase(void);
X4_API int x4c_gate_boot_phase(void) {
    return boot_phase;
}

X4_API uint32_t x4c_gate_ui_thread(void);
X4_API uint32_t x4c_gate_ui_thread(void) {
    return ui_thread;
}

#endif
