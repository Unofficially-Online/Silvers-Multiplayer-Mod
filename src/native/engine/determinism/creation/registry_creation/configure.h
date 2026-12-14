/* Registry creation, part: configuration, and the creation RNG's view of it. */

/* ---- Configuration ---- */

static int registry_creation_extended(const char *text, size_t length, const char *manifest,
                                      size_t manifest_length) {
    size_t suffix = sizeof(REGISTRY_CREATION_SUFFIX) - 1;
    return text && length > suffix && !memcmp(text + length - suffix, REGISTRY_CREATION_SUFFIX, suffix) &&
           creation_rng_preimage(text, length - suffix, manifest, manifest_length);
}
static unsigned registry_creation_extended_mode(const char *text, size_t length, const char *manifest,
                                                size_t manifest_length) {
    if (registry_creation_extended(text, length, manifest, manifest_length)) {
        return 1;
    }
    size_t suffix = sizeof(REGISTRY_CREATION_SUFFIX) - 1;
    return text && length > suffix && !memcmp(text + length - suffix, REGISTRY_CREATION_SUFFIX, suffix)
                   ? creation_rng_preimage_mode(text, length - suffix, manifest, manifest_length)
                   : 0;
}
static int registry_creation_attachment_snapshot(registry_creation_attachment *out) {
    AcquireSRWLockShared(&registry_creation_lock);
    *out = (registry_creation_attachment){(unsigned)registry_creation_configured, registry_creation_ack_mode,
                                          registry_creation_acks, registry_creation_ack_phase,
                                          registry_creation_closing};
    int ok = !registry_creation_configured ||
             (!registry_creation_closing && !registry_creation_sequence && !registry_creation_failures &&
              !registry_creation_open && !registry_creation_identity_open);
    ReleaseSRWLockShared(&registry_creation_lock);
    return ok;
}
static int registry_creation_rng_preimage(const char *text, size_t length, const char *manifest,
                                          size_t manifest_length) {
    unsigned mode = registry_creation_extended_mode(text, length, manifest, manifest_length);
    if (!InterlockedCompareExchange(&registry_creation_configured, 0, 0) || !mode) {
        return 0;
    }
    AcquireSRWLockShared(&registry_creation_lock);
    int ok = !registry_creation_closing && !registry_creation_sequence && !registry_creation_failures &&
             strlen(registry_creation_rng_manifest) == manifest_length &&
             !memcmp(registry_creation_rng_manifest, manifest, manifest_length) &&
             !strcmp(registry_creation_digest, initial_state_digest) && registry_creation_ack_mode == mode;
    ReleaseSRWLockShared(&registry_creation_lock);
    return ok ? (int)mode : 0;
}
static int registry_creation_configure(const char *marker, size_t marker_length, const char *manifest,
                                       size_t manifest_length, const char *preimage, size_t preimage_length) {
    uint32_t epoch = 0;
    unsigned mode = registry_creation_extended_mode(preimage, preimage_length, manifest, manifest_length);
    if (!marker || marker_length != sizeof(REGISTRY_CREATION_MANIFEST) - 1 ||
        memcmp(marker, REGISTRY_CREATION_MANIFEST, marker_length) ||
        !creation_rng_parse(manifest, manifest_length, &epoch) || !mode ||
        !hash_ok(preimage, preimage_length, initial_state_digest) || !registry_pins() ||
        !hash_ok(X4P(0xced70), 184, "3209f7be0616de6d0ecc20ce3cfd82fd16d0524c09635d86995210598b0a5f36")) {
        creation_attach_reject();
        return 0;
    }
    registry_creation_attachment prior = {0};
    if (!registry_creation_attachment_snapshot(&prior)) {
        creation_attach_reject();
        return 0;
    }
    AcquireSRWLockShared(&creation_lock);
    int ok = stats.active && used && boot_mode && !stats.issued && GetCurrentThreadId() == ui_thread &&
             creation_enabled && !creation_closing && !creation_count && !creation_selected.state &&
             !creation_failures && !creation_rng_count && !creation_rng_active && !creation_rng_attempted &&
             !creation_rng_closing && registry_origin_enabled && !registry_origin_closing &&
             !registry_failures && !registry_origin_failures && !registry_md_failures &&
             creation_rng_composition() && creation_rng_pins_locked();
    unsigned phase = (unsigned)boot_phase, expected_rng = creation_rng_started ? creation_rng_acks : 0;
    if (mode == 1) {
        ok = ok && phase == 0;
    } else {
        ok = ok && !creation_attach_rejected && !creation_open && !creation_restore_failures &&
             !creation_restore_open && !creation_rng_restore_failures && !creation_rng_restore_open &&
             (prior.configured ? (prior.mode == 2 && prior.acks == expected_rng && phase >= 1 && phase <= 3 &&
                                  phase >= prior.phase && phase >= creation_rng_ack_phase &&
                                  creation_rng_boot_matches(2, epoch, manifest, manifest_length) &&
                                  creation_attach_matches(manifest, manifest_length, preimage,
                                                          preimage_length, epoch, 1))
                               : (!creation_rng_started && phase == 0 && !prior.acks));
    }
    ReleaseSRWLockShared(&creation_lock);
    /* A prepared ACK2 identity is published only under the exclusive creation lock, without X4 calls. */
    if (ok && mode == 2 && !prior.configured) {
        AcquireSRWLockExclusive(&creation_lock);
        ok = creation_attach_prepare(manifest, manifest_length, preimage, preimage_length, epoch, 1);
        ReleaseSRWLockExclusive(&creation_lock);
    }
    AcquireSRWLockExclusive(&registry_creation_lock);
    unsigned accepted_phase = (unsigned)boot_phase;
    ok = ok && stats.active && !stats.issued && !registry_creation_closing && !registry_creation_sequence &&
         !registry_creation_failures;
    if (mode == 1) {
        ok = ok && accepted_phase == 0;
    } else {
        ok = ok && !registry_creation_open && !registry_creation_identity_open &&
             (unsigned)registry_creation_configured == prior.configured &&
             registry_creation_acks == expected_rng && expected_rng < CREATION_RNG_ACK_LIMIT &&
             (prior.configured ? (accepted_phase >= phase && accepted_phase <= 3 && accepted_phase >= 1)
                               : accepted_phase == 0);
    }
    if (registry_creation_configured) {
        ok = ok && !strcmp(registry_creation_digest, initial_state_digest) &&
             strlen(registry_creation_rng_manifest) == manifest_length &&
             !memcmp(registry_creation_rng_manifest, manifest, manifest_length) &&
             registry_creation_ack_mode == mode;
    } else if (ok) {
        strcpy(registry_creation_digest, initial_state_digest);
        memcpy(registry_creation_rng_manifest, manifest, manifest_length);
        registry_creation_rng_manifest[manifest_length] = 0;
        registry_creation_ack_mode = mode;
        InterlockedExchange(&registry_creation_configured, 1);
    }
    if (ok && mode == 2) {
        ++registry_creation_acks;
        registry_creation_ack_phase = accepted_phase;
    }
    ReleaseSRWLockExclusive(&registry_creation_lock);
    if (!ok && mode == 2) {
        creation_attach_reject();
    }
    return ok;
}
