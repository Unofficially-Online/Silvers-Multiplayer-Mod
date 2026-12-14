/* Nav meshes, part. Keep both block exchanges and process-wide write barriers together. */

static int nmesh_split_cas(unsigned i, int32_t expected, int32_t value) {
    unsigned char *site = X4P(nmesh_sites[i].rva),
                  *nblk = (unsigned char *)((uintptr_t)site & ~(uintptr_t)15), *fblk = nblk + 16;
    /* The opcode at 12..14, k displacement bytes (3..1) in the near block. */
    const unsigned at = (unsigned)(site - nblk), k = 15u - at;
    if (!nmesh_split(i) || at < 12u || at > 14u) {
        return 0;
    }
    unsigned char e[4], v[4];
    memcpy(e, &expected, 4);
    memcpy(v, &value, 4);
    DWORD old, ignored;
    if (!VirtualProtect(nblk, 32, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 n0, n1, n2, f0, f1;
    memcpy(&n0, (const void *)nblk, 16);
    memcpy(&f0, (const void *)fblk, 16);
    unsigned char *nb = (unsigned char *)&n0, *fb = (unsigned char *)&f0;
    int ok = nb[at] == 0xe8 && !memcmp(nb + at + 1, e, k) && !memcmp(fb, e + k, 4u - k);
    if (ok && expected != value) {
        n1 = n0;
        ((unsigned char *)&n1)[at] = 0xeb;
        ((unsigned char *)&n1)[at + 1] = 0xfe; /* jmp $ */
        f1 = f0;
        memcpy((unsigned char *)&f1, v + k, 4u - k);
        n2 = n0;
        memcpy((unsigned char *)&n2 + at + 1, v, k);
        ok = __sync_val_compare_and_swap((unsigned __int128 *)nblk, n0, n1) == n0;
        if (ok) {
            FlushProcessWriteBuffers();
            if (__sync_val_compare_and_swap((unsigned __int128 *)fblk, f0, f1) != f0) {
                ok = 0;
                n2 = n0;
            } /* the far block changed: the call as it was */
            else {
                FlushProcessWriteBuffers();
            }
            /* the jump is ours: the call goes back over it whatever else the block's other bytes now hold */
            for (unsigned __int128 now = n1;;) {
                unsigned __int128 want = now;
                memcpy((unsigned char *)&want + at, (const unsigned char *)&n2 + at, k + 1u);
                unsigned __int128 seen = __sync_val_compare_and_swap((unsigned __int128 *)nblk, now, want);
                if (seen == now) {
                    break;
                }
                now = seen;
            }
        }
    }
    VirtualProtect(nblk, 32, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), nblk, 32);
    return ok;
}
