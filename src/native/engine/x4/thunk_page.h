/* Thunk page: checks on the one shared page of stubs that run X4's displaced prologues.
 * Installers use them to see that the page is still execute-read and that a slot holds the expected bytes.
 * Always on once a hook is installed; core/gate.c's make_thunk makes and fills the page at the gate's start.
 * Limits: the page stays execute-read for good; no one changes its protection while a stub may run.
 * History: docs/native/history/thunk_page.md */

#ifndef X4MP_RUST_THUNK_PAGE /* the C module; Rust: src/native/rust/engine */
/* Entry points (any caller runs on the UI thread, at arm time):
 *   thunk_page_rx(page)                  core/gate.c make_thunk_using and the checks: the page is ours and RX
 *   thunk_bytes_match(offset, bytes, n)  a slot holds these bytes: x4/thunk_emit.h, core/gate.c
 *   thunk_slot_ready(offset)             declared here, defined in x4/thunk_emit.h: a slot holds its recipe
 * No switches. The page pointer is core/gate.c's `thunk`. */

/* ---- Page checks ---- */

#include "x4/thunk_page/types.h"

static int thunk_page_rx(const unsigned char *page) {
    MEMORY_BASIC_INFORMATION memory;
    if (!page || !VirtualQuery(page, &memory, sizeof(memory)) || memory.State != MEM_COMMIT ||
        memory.Protect != PAGE_EXECUTE_READ || memory.AllocationBase != page || memory.BaseAddress != page ||
        memory.RegionSize < THUNK_PAGE_SIZE) {
        return 0;
    }
    return 1;
}
static int thunk_bytes_match(unsigned offset, const void *expected, size_t size) {
    unsigned char actual[THUNK_PAGE_SIZE];
    if (!expected || !size || offset > THUNK_PAGE_SIZE || size > THUNK_PAGE_SIZE - offset ||
        !thunk_page_rx(thunk)) {
        return 0;
    }
    SIZE_T copied = 0;
    return ReadProcessMemory(GetCurrentProcess(), thunk + offset, actual, size, &copied) && copied == size &&
           !memcmp(actual, expected, size);
}

#ifdef X4_RUST_BRIDGE
#include "x4/thunk_page/c_kept_access.h"
#endif
#ifdef X4MP_RUST_SHELL_CHECK
#include "x4/thunk_page/rust_check.h"
#endif
#else
#include "x4/thunk_page/rust.h"
#endif
