/* Thunk unwind: Windows unwind entries for the stubs whose copied X4 prologue moves the stack.
 * Without them an exception or a stack walk inside such a stub cannot find its caller.
 * Hooks call thunk_unwind_prepare(slot) before they install; five slots have a recipe.
 * Limits: the entries describe the copied bytes only, have no handlers, and are never revoked.
 * History: docs/native/history/thunk_unwind.md */

#ifndef X4MP_RUST_THUNK_UNWIND /* the C module; Rust: src/native/rust/engine */
/* Entry points:
 *   thunk_unwind_prepare(offset)        at install, UI thread, before the entry's compare-and-swap. Slots:
 *                                         320 diagnostics/traces/params_trace.h
 *                                         576 determinism/attention/attention.h
 *                                         736 determinism/physics/damage.h
 *                                        2304 (the removed solver observer's; never prepared now)
 *                                        3456 diagnostics/traces/creation_trace.h
 *   thunk_unwind_prepare_using(o, add)  tests, with a fake RtlAddFunctionTable
 *   thunk_unwind_at(offset)             x4/thunk_emit.h: a slot's recipe, to check and emit the slot
 * No switches. State: thunk_unwind_bases, the page each entry was registered for, under thunk_unwind_lock. */

#include "x4/thunk_unwind/types.h"
#include "x4/thunk_unwind/c_shared.h"

static const thunk_unwind_recipe *thunk_unwind_at(unsigned offset) {
    for (unsigned i = 0; i < THUNK_UNWIND_COUNT; i++) {
        if (thunk_unwind_recipes[i].offset == offset) {
            return &thunk_unwind_recipes[i];
        }
    }
    return NULL;
}
static int thunk_unwind_prepare_using(unsigned offset, thunk_unwind_add_fn add) {
    const thunk_unwind_recipe *r = thunk_unwind_at(offset);
    if (!r || !add) {
        return 0;
    }
    unsigned i = (unsigned)(r - thunk_unwind_recipes);
    int ok = 0;
    AcquireSRWLockExclusive(&thunk_unwind_lock);
    RUNTIME_FUNCTION *f = &thunk_unwind_functions[i];
    DWORD64 base = (DWORD64)(uintptr_t)thunk;
    /* An entry covers the copied prefix and the 13-byte r11 jump back (x4/thunk_emit.h). */
    if (!thunk_slot_ready(offset) || f->BeginAddress != offset ||
        f->EndAddress != offset + r->prefix_size + 13 || f->UnwindData != offset + r->info_offset ||
        (thunk_unwind_bases[i] && thunk_unwind_bases[i] != base)) {
        goto done;
    }
    if (!thunk_unwind_bases[i]) {
        if (!add(f, 1, base)) {
            goto done;
        }
        thunk_unwind_bases[i] = base; /* Never revoke a successful registration. */
    }
    DWORD64 first_base = 0, last_base = 0;
    ok = RtlLookupFunctionEntry(base + f->BeginAddress, &first_base, NULL) == f && first_base == base &&
         RtlLookupFunctionEntry(base + f->EndAddress - 1, &last_base, NULL) == f && last_base == base;
done:
    ReleaseSRWLockExclusive(&thunk_unwind_lock);
    return ok;
}
#include "x4/thunk_unwind/c_kept_native.h"

#ifdef X4_RUST_BRIDGE
#include "x4/thunk_unwind/c_kept_registration.h"
#endif
#ifdef X4MP_RUST_SHELL_CHECK
#include "x4/thunk_unwind/rust_check.h"
#endif
#else
#include "x4/thunk_unwind/rust.h"
#endif
