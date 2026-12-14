/* Travel determinism, kept C part: the pins over RunPass, the batch job, the job thunk and the barrier
 * semaphore (included by travel_determinism.h in the C build and by rust.h in the Rust build). */

static int travel_pins(void) {
    return hash_ok(X4P(0xeae3c0), 1939,
                   "bf0257fcb5e544638c7b2ce0d85e1a6b3c5abeaf1aa6839ebbf2ee50ccddb13b") && /* RunPass */
           hash_ok(X4P(TRAVEL_BATCH_JOB), 339,
                   "160804451a484e2717cf4d09c259a570fbc7439af163764d020e530b08f9156e") &&
           hash_ok(X4P(TRAVEL_JOB_THUNK), 132,
                   "a16058aac9e81a35586aeadc02cd42ab45f9a194059099ba0af6a548f9b79022") &&
           /* Barrier semaphore created with initial 0, maximum 1: surplus releases fail harmlessly. */
           hash_ok(X4P(0xeabb3b), 17, "e24a397fe29e0d13a58e985c34c9f270ea4df765f51431d7d0327adc7423a767");
}
