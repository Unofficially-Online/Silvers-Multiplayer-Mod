/* Request entry, part: the tests' thunk emitter and the pins of the pilot inputs' install. */

/* ---- Test emitter ---- */

/* The tests' own emitter of the trampoline and dispatch, checked against the real image; unused here. */
static __attribute__((unused)) int request_emit_thunks(unsigned char *trampoline, unsigned char *dispatch,
                                                       const unsigned char *entry, void *target) {
    static const unsigned char prefix[] = {0x48, 0x89, 0x5c, 0x24, 0x08};
    if (memcmp(entry, prefix, 5)) {
        return 0;
    }
    memcpy(trampoline, entry, 5);
    trampoline[5] = 0xff;
    trampoline[6] = 0x25;
    memset(trampoline + 7, 0, 4);
    const void *continuation = entry + 5;
    memcpy(trampoline + 11, &continuation, 8);
    dispatch[0] = 0xff;
    dispatch[1] = 0x25;
    memset(dispatch + 2, 0, 4);
    memcpy(dispatch + 6, &target, 8);
    return 1;
}

/* ---- The six call sites (the pilot inputs' product path) ---- */

/* A Steering step's request: group 0 angular, 1 linear; axis 0..2. 0 for any other caller. */
static int request_site(uintptr_t caller, unsigned *group, unsigned *axis) {
    static const uintptr_t sites[] = {0xec91cc, 0xec91ee, 0xec9210, 0xec9230, 0xec9252, 0xec9274};
    for (unsigned i = 0; i < 6; i++) {
        if (caller == sites[i]) {
            *group = i / 3;
            *axis = i % 3;
            return 1;
        }
    }
    return 0;
}

/* ---- Pins (the pilot inputs' install) ---- */

static int tsnap_unpatched_hash(unsigned rva, ULONG length, const char *expected);
static int request_pins(void) {
    /* Agent update holds the travel snapshot's one-byte read patch; pin its pre-patch bytes. */
    return hash_ok(X4P(0x00e5d380), 214,
                   "ef39acf755eaecacd63bb4b33fe48ad93094952929135412787ef0efe0b3b4b4") &&
           hash_ok(X4P(0x01a051ac), 104,
                   "be7f7a85a2ed85a1e43da3c16eae7855355364090586e265546c95748cae83b0") &&
           hash_ok(X4P(0x00ec7200), 10109,
                   "bff420d07fb655ff195560b395af5decc0ab5b2ecf9691481e578eb3282eb796") &&
           hash_ok(X4P(0x00e95fb0), 2048,
                   "c72b49324fed4c46ad78a1b40c100ec7c710e9ae636e6f5cfe6ccd19d258e20d") &&
           hash_ok(X4P(0x00ecce50), 189,
                   "29a4f53de85b2366df267d731d0aa30e47e8d2b97972b627161628a3d23ed4eb") &&
           hash_ok(X4P(0x00eccf10), 614,
                   "b200de0820044acdca15139e69ef7b73c49665c3763173fdd5ca6e1c727333a4") &&
           hash_ok(X4P(0x00e88160), 4760,
                   "0e48033bdb74b55f24f2a490504340d445cc70b07c8606105c97778b99bf84ab") &&
           tsnap_unpatched_hash(0x00e8f250, 10613,
                                "ae0d8b729a39a75f83b1c3d783585f587de1cc2e5eff846620f2f0c482504f52") &&
           hash_ok(X4P(0x00e8dfc0), 4180,
                   "3ceb3030f466a8d7346de9359a97b67e0fc1098593d0ed14188b434527b2306c") &&
           hash_ok(X4P(0x00e8d850), 1892,
                   "e32a6ed0c9172b1d4c28fdc3880a0b1aff3b7678e96e9d47fa0c0b765f6efa79") &&
           hash_ok(X4P(0x00ec91c7), 5, "63d718a279939ef0f627d716dc194730c66e61ce05bb42bb382696d27046fe2e") &&
           hash_ok(X4P(0x00ec91e9), 5, "c01b130a5c7534d91ce911815a4170b2e65f81a382cc79afff72100623a729c3") &&
           hash_ok(X4P(0x00ec920b), 5, "a758f665596b9690079ab7f214579f51486195e394cfac6917b974c60f497cf8") &&
           hash_ok(X4P(0x00ec922b), 5, "e147e23010699a356a075bdf80b5ce746b8cb7a83b9b9b64e05fe4d6a46aff32") &&
           hash_ok(X4P(0x00ec924d), 5, "e9e7351993e36ff6bd05550b036968b03c6d572a1c35e352958ddd2ff391e973") &&
           hash_ok(X4P(0x00ec926f), 5, "a8ce9a44abb9c4d5dd86e745bba614dcf005ac1755f07bf185c80f593a27f903") &&
           hash_ok(X4P(0x02cbe470), 8, "244daf676b076b34d5be3f723196f6a9a2fa7e81a05c781394a14fa645e1d6d8");
}
