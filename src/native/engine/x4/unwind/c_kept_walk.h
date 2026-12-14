/* After a full unwind of rip (registers before: sp, regs; after: c; what it read: ptrs): keep a certain
 * recipe. */
static void unwind_fast_learn(DWORD64 rip, DWORD64 sp, const DWORD64 *regs, CONTEXT *c,
                              const KNONVOLATILE_CONTEXT_POINTERS *ptrs, DWORD64 base,
                              const RUNTIME_FUNCTION *f, unwind_entry_t *e, DWORD64 high, LONG epoch) {
    unwind_fast_t n;
    memset(&n, 0, sizeof(n));
    if (!unwind_own_state) {
        unwind_own_prepare();
    }
    /* code that stays, with the bytes the unwinder may read at rip inside it */
    if (e) {
        if (((uintptr_t)rip & 0xfffu) > 0x1000u - UNWIND_FAST_CODE) {
            return;
        }
    } else if (unwind_x4_state == 1 && base == unwind_x4_base) {
        if (rip - base + UNWIND_FAST_CODE > unwind_x4_span) {
            return;
        }
    } else if (unwind_own_state == 1 && base == unwind_own_base) {
        if (rip - base + UNWIND_FAST_CODE > unwind_own_span) {
            return;
        }
    } else {
        return;
    }
    const int frame = unwind_fast_frame_register(base, f);
    if (frame < 0 || frame == UW_RSP) {
        return;
    }
    n.guard = 0xff;
    if (frame) {
        const int g = unwind_fast_index((unsigned)frame);
        if (g < 0) {
            return;
        }
        const int64_t delta = (int64_t)(regs[g] - sp);
        if (delta < INT32_MIN || delta > INT32_MAX) {
            return;
        }
        n.guard = (unsigned char)g;
        n.guard_delta = (int32_t)delta;
    }
    if (c->Rsp < sp + 8 || c->Rsp - sp > 0x7fffffffu || c->Rsp > high ||
        *(const DWORD64 *)(uintptr_t)(c->Rsp - 8) != c->Rip) {
        return;
    }
    n.d = (int32_t)(c->Rsp - sp);
    for (unsigned reg = 0; reg < 16; reg++) {
        const DWORD64 *from = ptrs->IntegerContext[reg];
        const int i = unwind_fast_index(reg);
        if (!from) {
            if (i >= 0 && *unwind_fast_at(c, (unsigned)i) != regs[i]) {
                return;
            }
            continue;
        } /* changed, from nowhere */
        const DWORD64 at = (DWORD64)(uintptr_t)from;
        if (i < 0 || at < sp || at + 8 > high || at - sp > 0x7fffffffu ||
            *from != *unwind_fast_at(c, (unsigned)i)) {
            return;
        }
        n.mask |= (unsigned char)(1u << i);
        n.off[i] = (int32_t)(at - sp);
    }
    /* the memory itself, as the unwinder reads it (inside the walk's __try) */
    memcpy(n.code, (const void *)(uintptr_t)rip, UNWIND_FAST_CODE);
    n.rip = rip;
    n.epoch = epoch;
    n.e = e;
    unwind_fast_t *slot = NULL;
    for (unsigned probe = 0; probe < UNWIND_FAST_PROBES && !slot; probe++) {
        unwind_fast_t *r = unwind_fast_slot(rip, probe);
        if (r->seq & 1) {
            continue;
        }
        if (r->rip == rip) {
            if (r->epoch == epoch && !memcmp(r->code, n.code, UNWIND_FAST_CODE)) {
                return; /* kept: a frame register elsewhere this time */
            }
            slot = r;
        } else if (!r->rip || r->epoch != epoch) {
            slot = r;
        }
    }
    if (!slot) {
        return;
    }
    const LONG s = slot->seq;
    if ((s & 1) || InterlockedCompareExchange(&slot->seq, s + 1, s) != s) {
        return;
    }
    slot->rip = 0;
    slot->epoch = n.epoch;
    slot->d = n.d;
    slot->guard_delta = n.guard_delta;
    memcpy(slot->off, n.off, sizeof(n.off));
    slot->mask = n.mask;
    slot->guard = n.guard;
    slot->e = n.e;
    slot->memo = 0;
    memcpy(slot->code, n.code, UNWIND_FAST_CODE);
    slot->rip = rip;
    InterlockedExchange(&slot->seq, s + 2);
    InterlockedIncrement64(&unwind_fast_learned);
}

/* ---- The walk ---- */

/* One walk from *c, the caller's context. fast: use the kept recipes; quiet: the comparison's, uncounted. */
static USHORT unwind_walk(CONTEXT *c, ULONG skip, ULONG capacity, void **frames, int fast, int quiet) {
    const NT_TIB *tib = (const NT_TIB *)NtCurrentTeb();
    const DWORD64 low = (DWORD64)(uintptr_t)tib->StackLimit, high = (DWORD64)(uintptr_t)tib->StackBase;
    volatile USHORT n = 0;
    ULONG frame = 0;
    volatile LONG hits = 0, misses = 0;
    const LONG epoch = unwind_fast_epoch;
    __try {
        for (unsigned depth = 0; n < capacity && depth < UNWIND_DEPTH + skip; depth++) {
            const DWORD64 sp = c->Rsp, rip = c->Rip;
            unwind_entry_t *e = NULL;
            unwind_fast_t r, *where = NULL;
            if (fast && unwind_fast_find(rip, epoch, &r, &where) &&
                (r.guard == 0xff || (int64_t)(*unwind_fast_at(c, r.guard) - sp) == (int64_t)r.guard_delta) &&
                sp >= low && sp + (DWORD64)r.d <= high &&
                !memcmp((const void *)(uintptr_t)rip, r.code, UNWIND_FAST_CODE)) {
                int ok = 1;
                for (unsigned i = 0; i < UNWIND_FAST_REGS && ok; i++) {
                    if ((r.mask >> i & 1u) && sp + (DWORD64)r.off[i] + 8 > high) {
                        ok = 0;
                    }
                }
                if (ok) {
                    for (unsigned i = 0; i < UNWIND_FAST_REGS; i++) {
                        if (r.mask >> i & 1u) {
                            *unwind_fast_at(c, i) = *(const DWORD64 *)(uintptr_t)(sp + (DWORD64)r.off[i]);
                        }
                    }
                    c->Rsp = sp + (DWORD64)r.d;
                    c->Rip = *(const DWORD64 *)(uintptr_t)(c->Rsp - 8);
                    ++hits;
                    e = r.e;
                    if (e && !quiet) {
                        InterlockedIncrement64(&e->crossed);
                        if (c->Rip) {
                            const LONG64 memo = where->memo;
                            int plausible;
                            if ((DWORD64)(memo >> 1) == c->Rip && memo) {
                                plausible = (int)(memo & 1);
                            } else {
                                plausible = unwind_return_plausible(e, c->Rip);
                                InterlockedExchange64(&where->memo,
                                                      (LONG64)(c->Rip << 1 | (DWORD64)(plausible != 0)));
                            }
                            if (!plausible) {
                                InterlockedIncrement64(&e->odd);
                            }
                        }
                    }
                    if (!c->Rip || c->Rsp <= sp || c->Rsp < low || c->Rsp >= high) {
                        break;
                    }
                    if (frame++ >= skip) {
                        frames[n++] = (void *)(uintptr_t)c->Rip;
                    }
                    continue;
                }
            }
            DWORD64 base = 0;
            PRUNTIME_FUNCTION f = unwind_lookup(rip, &base);
            if (!f) {
                break;
            }
            PVOID data = NULL;
            DWORD64 establisher = 0;
            KNONVOLATILE_CONTEXT_POINTERS ptrs;
            DWORD64 regs[UNWIND_FAST_REGS];
            memset(&ptrs, 0, sizeof(ptrs));
            for (unsigned i = 0; i < UNWIND_FAST_REGS; i++) {
                regs[i] = *unwind_fast_at(c, i);
            }
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, rip, f, c, &data, &establisher, &ptrs);
            ++misses;
            e = unwind_entry_of(f);
            if (e && !quiet) {
                InterlockedIncrement64(&e->crossed);
                if (c->Rip && !unwind_return_plausible(e, c->Rip)) {
                    InterlockedIncrement64(&e->odd);
                }
            }
            if (!c->Rip || c->Rsp <= sp || c->Rsp < low || c->Rsp >= high) {
                break;
            }
            if (fast && sp >= low) {
                unwind_fast_learn(rip, sp, regs, c, &ptrs, base, f, e, high, epoch);
            }
            if (frame++ >= skip) {
                frames[n++] = (void *)(uintptr_t)c->Rip;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (!quiet) {
            InterlockedIncrement64(&unwind_faults);
        }
    }
    if (fast && !quiet) {
        if (hits) {
            InterlockedExchangeAdd64(&unwind_fast_hits, hits);
        }
        if (misses) {
            InterlockedExchangeAdd64(&unwind_fast_misses, misses);
        }
    }
    return n;
}
