/* Sample profile, part: the sampled thread, the module tables, and the walk of a suspended thread's stack.
 * The walk checks every stack pointer against the thread's own stack bounds and runs under SEH. */

/* ---- The sampled thread ---- */

/* Follows the thread to sample: a snapshot boot moves ui_thread to the in-game thread at the first admitted
 * frame, after the probe armed on the loading thread. On the sampler thread, nothing suspended: a handle and
 * the TEB of the new ID. */
static int sprof_follow(DWORD id) {
    if (id == sprof_target_id && sprof_target) {
        return 1;
    }
    HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, id);
    sprof_thread_info info;
    memset(&info, 0, sizeof(info));
    if (!h || !sprof_query || sprof_query(h, 0, &info, sizeof(info), NULL) < 0 || !info.teb) {
        if (h) {
            CloseHandle(h);
        }
        return 0;
    }
    if (sprof_target) {
        CloseHandle(sprof_target);
    }
    sprof_target = h;
    sprof_teb = (unsigned char *)info.teb;
    sprof_target_id = id;
    ++sprof_retargets;
    return 1;
}

/* ---- Module tables ---- */

/* A mapped image's function table, read from its own headers. */
static int sprof_module_fill(sprof_module *m, const unsigned char *base) {
    const IMAGE_DOS_HEADER *dos = (const void *)base;
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 4096) {
        return 0;
    }
    const IMAGE_NT_HEADERS64 *nt = (const void *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return 0;
    }
    const IMAGE_DATA_DIRECTORY *d = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    m->base = (uintptr_t)base;
    m->end = m->base + nt->OptionalHeader.SizeOfImage;
    m->table = d->VirtualAddress && d->Size >= sizeof(RUNTIME_FUNCTION) &&
                               d->VirtualAddress + d->Size <= nt->OptionalHeader.SizeOfImage
                       ? (const RUNTIME_FUNCTION *)(base + d->VirtualAddress)
                       : NULL;
    m->count = m->table ? d->Size / (DWORD)sizeof(RUNTIME_FUNCTION) : 0;
    return 1;
}
static int sprof_module_order(const void *a, const void *b) {
    const sprof_module *x = a, *y = b;
    return x->base < y->base ? -1 : x->base > y->base;
}
/* Every module loaded now (K32EnumProcessModules), sorted; x4 is the module at x4_base. */
typedef BOOL(WINAPI *sprof_enum_fn)(HANDLE, HMODULE *, DWORD, LPDWORD);
static int sprof_tables(const unsigned char *x4_base) {
    static HMODULE handles[SPROF_MODULES];
    DWORD bytes = 0;
    sprof_enum_fn enumerate =
            (sprof_enum_fn)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32EnumProcessModules");
    if (!enumerate || !enumerate(GetCurrentProcess(), handles, sizeof(handles), &bytes)) {
        return 0;
    }
    unsigned n = 0;
    HMODULE self = NULL;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCWSTR)(void *)sprof_tables, &self);
    for (DWORD i = 0; i < bytes / sizeof(HMODULE) && i < SPROF_MODULES; i++) {
        if (sprof_module_fill(&sprof_modules[n], (const unsigned char *)handles[i])) {
            ++n;
        }
    }
    qsort(sprof_modules, n, sizeof(*sprof_modules), sprof_module_order);
    sprof_module_count = n;
    sprof_x4 = sprof_self = UINT_MAX;
    for (unsigned i = 0; i < n; i++) {
        if (sprof_modules[i].base == (uintptr_t)x4_base) {
            sprof_x4 = i;
        }
        if (sprof_modules[i].base == (uintptr_t)self) {
            sprof_self = i;
        }
    }
    return sprof_x4 != UINT_MAX && sprof_modules[sprof_x4].table;
}
/* The module holding pc; UINT_MAX when none. */
static unsigned sprof_module_of(uintptr_t pc) {
    unsigned lo = 0, hi = sprof_module_count;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (sprof_modules[mid].base <= pc) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo && pc < sprof_modules[lo - 1].end ? lo - 1 : UINT_MAX;
}
/* The function table entry holding pc; NULL when none. */
static const RUNTIME_FUNCTION *sprof_entry(const sprof_module *m, uintptr_t pc) {
    if (!m->table || pc < m->base || pc >= m->end) {
        return NULL;
    }
    uint32_t rva = (uint32_t)(pc - m->base);
    DWORD lo = 0, hi = m->count;
    while (lo < hi) {
        DWORD mid = (lo + hi) / 2;
        const RUNTIME_FUNCTION *f = &m->table[mid];
        if (rva < f->BeginAddress) {
            hi = mid;
        } else if (rva >= f->EndAddress) {
            lo = mid + 1;
        } else {
            return f;
        }
    }
    return NULL;
}
/* The start of the function that owns an entry: a chained (cold) fragment's unwind data
 * ends with its parent's RUNTIME_FUNCTION. */
static uint32_t sprof_owner(const sprof_module *m, const RUNTIME_FUNCTION *f) {
    for (unsigned depth = 0; depth < 8; depth++) {
        uintptr_t info = m->base + (f->UnwindData & ~1u);
        if (info + 4 > m->end) {
            break;
        }
        const unsigned char *u = (const unsigned char *)info;
        if (!((u[0] >> 3) & UNW_FLAG_CHAININFO)) {
            break;
        }
        uintptr_t parent = info + 4 + (((uintptr_t)u[2] + 1u) & ~(uintptr_t)1u) * 2u;
        if (parent + sizeof(RUNTIME_FUNCTION) > m->end) {
            break;
        }
        f = (const RUNTIME_FUNCTION *)parent;
    }
    return f->BeginAddress;
}

/* ---- The walk ---- */

/* Walk a suspended thread's context (modified). Returns the number of pcs; *why: 0 end of stack, 1 depth
 * limit, 2 code outside every module, 3 stack pointer out of bounds. */
static unsigned sprof_walk(CONTEXT *c, uintptr_t lo, uintptr_t hi, uintptr_t *pcs, unsigned cap, int *why) {
    unsigned n = 0;
    *why = 1;
    while (n < cap) {
        uintptr_t pc = (uintptr_t)c->Rip;
        if (!pc) {
            *why = 0;
            return n;
        }
        pcs[n] = pc;
        const unsigned index = sprof_module_of(pc);
        if (index == UINT_MAX) {
            *why = 2;
            return n + 1;
        }
        if (c->Rsp < lo || c->Rsp + 8 > hi) {
            *why = 3;
            return n + 1;
        }
        const sprof_module *m = &sprof_modules[index];
        /* A return address may follow a call that ends its function: look it up one byte back. */
        const RUNTIME_FUNCTION *f = sprof_entry(m, n ? pc - 1 : pc);
        ++n;
        if (!f) {
            c->Rip = *(DWORD64 *)c->Rsp;
            c->Rsp += 8;
        } /* a leaf without unwind data */
        else {
            PVOID data = NULL;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, m->base, pc, (PRUNTIME_FUNCTION)f, c, &data, &frame, NULL);
        }
        if (c->Rip && (c->Rsp < lo || c->Rsp > hi)) {
            *why = 3;
            return n;
        }
    }
    return n;
}
