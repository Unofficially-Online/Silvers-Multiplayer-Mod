/* The player decides which client should play the warning. */
static __attribute__((noinline)) uint64_t laud_alert_sound(void *manager, void *id, void *none, void *player,
                                                           uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8,
                                                           uint64_t a9, uint64_t a10, uint64_t a11,
                                                           uint64_t a12, uint64_t a13, uint64_t a14,
                                                           uint64_t a15) {
    if (!laud_alert_keep(player)) {
        return 0;
    }
    return laud_fn.sound(manager, id, none, 0, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15);
}
/* The calling thread's game time (X4's thread block +0x300: the time StartAttackAction posts
 * with). Tests replace it. */
static int (*laud_now_test)(double *now);
static int laud_now(double *now) {
    if (laud_now_test) {
        return laud_now_test(now);
    }
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    unsigned char *block = tls ? (unsigned char *)tls[0] : NULL;
    return block && block[0x10] && read_local(block + LAUD_TLS_TIME, now, 8);
}
/* 0xb8c816 through the page: X4's constructor of the target's AttackStartedEvent, then this
 * client's own player's alert when its ship is the attacker or the target
 * (native_gate_attack_alert). */
static __attribute__((noinline)) void *laud_attack_event(void *event, void *attacker, void *target) {
    void *const made = laud_attacks.event(event, attacker, target);
    double now = 0;
    if (laud_alert_enabled() && laud_now(&now)) {
        laud_attack_alert(attacker, now);
        if (target != attacker) {
            laud_attack_alert(target, now);
        }
    }
    return made;
}

/* Encode only after both offsets have passed the installer's range check. */
static void laud_alert_page(void) {
    memcpy(laud_page + LAUD_PAGE_ALERT, laud_alert_stub, 3);
    pview_abs_jump(laud_page + LAUD_PAGE_ALERT + 3, (void *)laud_alert_sound);
    pview_abs_jump(laud_page + LAUD_PAGE_ATTACK, (void *)laud_attack_event);
}

static void laud_alert_bytes(int32_t da, int32_t dk) {
    memcpy(laud_alert_original, X4B(pnat_base, LAUD_ALERT_SOUND), 5);
    laud_alert_patched[0] = 0xe8;
    memcpy(laud_alert_patched + 1, &da, 4);
    memcpy(laud_attack_original, X4B(pnat_base, LAUD_ATTACK_SITE), 5);
    laud_attack_patched[0] = 0xe8;
    memcpy(laud_attack_patched + 1, &dk, 4);
}
