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
