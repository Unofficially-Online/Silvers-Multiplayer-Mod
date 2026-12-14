/* UI trade, part: the hooks' install, the pass and the restore; the UITRADE_1 receipt row and
 * the UI_TRADE_STATUS row. */

/* ---- Install and the pass ---- */

/* Hook i's part of the page: the copied prefix with its jump back, then the jump to the wrapper. */
static unsigned char *uitrade_stride(unsigned i) {
    return uitrade_page + UIREP_STRIDE * i;
}
/* The entries back that still hold our jump; restored says whether all of them are X4's again. */
static void uitrade_uninstall(void) {
    for (unsigned i = UITRADE_HOOKS; i-- > 0;) {
        const uiguard_entry *e = uitrade_entry[i];
        if (!e || !uitrade_page || memcmp(X4B(pnat_base, e->rva), uitrade_patched[i], 5)) {
            continue;
        }
        pview_cas(e->rva, uitrade_patched[i], UIGUARD_BYTES(e), 5);
    }
    int clean = 1;
    for (unsigned i = 0; i < UITRADE_HOOKS; i++) {
        if (uitrade_entry[i] && uitrade_page &&
            memcmp(X4B(pnat_base, uitrade_entry[i]->rva), uitrade_entry[i]->bytes, 5)) {
            clean = 0;
        }
    }
    uitrade_restored = clean;
    if (clean) {
        uitrade_installed = 0;
    }
}
/* The trampolines and the entries' jumps; all of them or none. */
static int uitrade_install(void) {
    if (uitrade_installed) {
        return 1;
    }
    for (unsigned i = 0; i < UITRADE_HOOKS; i++) {
        if (!uitrade_entry[i] || memcmp(X4B(pnat_base, uitrade_entry[i]->rva), uitrade_entry[i]->bytes,
                                        uitrade_entry[i]->prefix)) {
            return 0;
        }
    }
    if (!uitrade_page && !(uitrade_page = uirep_alloc_page())) {
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(uitrade_page, UIREP_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(uitrade_page, 0xcc, UIREP_PAGE);
    for (unsigned i = 0; i < UITRADE_HOOKS; i++) {
        const uiguard_entry *e = uitrade_entry[i];
        unsigned char *p = uitrade_stride(i);
        memcpy(p, UIGUARD_BYTES(e), e->prefix);
        pview_abs_jump(p + e->prefix, X4B(pnat_base, e->rva) + e->prefix);
        pview_abs_jump(p + UITRADE_STUB, uitrade_wrappers[i]);
    }
    if (!VirtualProtect(uitrade_page, UIREP_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), uitrade_page, UIREP_PAGE);
    for (unsigned i = 0; i < UITRADE_HOOKS; i++) {
        if (!uitrade_tramp[i]) {
            uitrade_tramp[i] = uitrade_stride(i);
        }
        int64_t rel = (intptr_t)(uitrade_stride(i) + UITRADE_STUB) -
                      (intptr_t)(X4B(pnat_base, uitrade_entry[i]->rva) + 5);
        if (rel < INT32_MIN || rel > INT32_MAX) {
            return 0;
        }
        int32_t r32 = (int32_t)rel;
        uitrade_patched[i][0] = 0xe9;
        memcpy(uitrade_patched[i] + 1, &r32, 4);
    }
    uitrade_restored = 0;
    uitrade_installed = 1;
    for (unsigned i = 0; i < UITRADE_HOOKS; i++) {
        if (!pview_cas(uitrade_entry[i]->rva, uitrade_entry[i]->bytes, uitrade_patched[i], 5)) {
            uitrade_uninstall();
            uitrade_installed = 0;
            return 0;
        }
    }
    return 1;
}
/* 1 while every entry still holds our jump. */
static int uitrade_intact(void) {
    if (!uitrade_installed || !uitrade_page) {
        return 0;
    }
    for (unsigned i = 0; i < UITRADE_HOOKS; i++) {
        if (memcmp(X4B(pnat_base, uitrade_entry[i]->rva), uitrade_patched[i], 5)) {
            return 0;
        }
    }
    return 1;
}
/* The replay's pass (uirep_guard_pass): 0 = stop with uitrade_why_text. */
static int uitrade_pass(uint64_t tick) {
    if (!uitrade_wanted()) {
        return 1;
    }
    if (uitrade_scope_open) {
        uitrade_scope_leave();
        return uitrade_fail("ui_trade_scope_open");
    }
    if (tick > pilot_stop) {
        if (uitrade_installed) {
            uitrade_uninstall();
            if (!uitrade_restored) {
                return uitrade_fail("ui_trade_restore");
            }
            uitrade_stage = "stopped";
        }
        return 1;
    }
    if (!uitrade_installed) {
        if (!uitrade_pins()) {
            return uitrade_fail("ui_trade_pins");
        }
        if (!uitrade_install()) {
            return uitrade_fail("ui_trade_install");
        }
        uitrade_stage = "live";
        return 1;
    }
    if (!uitrade_intact()) {
        return uitrade_fail("ui_trade_hook_lost");
    }
    return 1;
}
/* The replay's restore: the scope closed, the entries X4's again. */
static void uitrade_restore(void) {
    if (uitrade_scope_open) {
        uitrade_scope_leave();
    }
    if (uitrade_installed) {
        uitrade_uninstall();
    }
    if (uitrade_installed) {
        uitrade_stage = "restore_refused";
    }
}

/* ---- Rows ---- */

/* UITRADE_1:<slot 1 faction balance>,<slot 2>,... in cents, x without a faction, n without an account.
 * Every client reads the same world. */
static int uitrade_frame_text(char *out, size_t capacity) {
    int n = snprintf(out, capacity, "UITRADE_1:");
    for (unsigned k = 1; n > 0 && (size_t)n < capacity && k <= pilot_slot_count && k <= PILOT_SLOTS; k++) {
        int64_t cents = 0;
        void *faction = uitrade_slot_faction(k);
        int more, b = faction ? uitrade_balance(faction, &cents) : 0;
        if (b > 0) {
            more = snprintf(out + n, capacity - (size_t)n, "%s%lld", k > 1 ? "," : "", (long long)cents);
        } else {
            more = snprintf(out + n, capacity - (size_t)n, "%s%s", k > 1 ? "," : "", b < 0 ? "n" : "x");
        }
        if (more < 0 || (size_t)more >= capacity - (size_t)n) {
            return 0;
        }
        n += more;
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
/* The UI_TRADE_STATUS row. */
static int uitrade_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_text(&row, "ui_trade", uitrade_stage);
    status_text(&row, "why", uitrade_why_text);
    status_uint(&row, "hooks", UITRADE_HOOKS);
    status_int(&row, "installed", uitrade_installed);
    status_int(&row, "restored", uitrade_restored);
    status_i64(&row, "captured", uitrade_captured);
    status_i64(&row, "refused", uitrade_refused);
    status_i64(&row, "passed", uitrade_passed);
    status_i64(&row, "runs", uitrade_runs);
    status_i64(&row, "skipped", uitrade_skipped);
    status_key(&row, "scopes");
    status_append_i64(&row, uitrade_scopes);
    status_append_text(&row, "/");
    status_append_i64(&row, uitrade_scope_same);
    status_append_text(&row, "/");
    status_append_i64(&row, uitrade_scope_refused);
    status_i64(&row, "accounts", uitrade_accounts_made);
    return status_end(&row);
}
