/* Registry creation contract: the words the creation RNG and the registry creation evidence share.
 * Both sides check one manifest, one set of error bits and one attachment state before they trust each other.
 * Use it when you read or extend the provisional creation evidence of the construction fixture.
 * Turn on: native_gate_registry_creation_schema = 1; off by default (D.EXCLUDED, the two-player fixture).
 * Limits: evidence only; nothing here publishes an actor or says that one is ready.
 * History: docs/native/history/registry_creation_contract.md */

/* Users: determinism/creation/registry_creation.h, determinism/random/creation_rng.h and their tests.
 * Included early by determinism/creation/registry.h; the guard lets the creation RNG's tests include it
 * again. */
#ifndef X4LAN_REGISTRY_CREATION_CONTRACT_H
#define X4LAN_REGISTRY_CREATION_CONTRACT_H

/* ---- Manifest ---- */

/* The agreed text, also the end of the agreed preimage; tools/dev/native_registry_creation.lua has it too. */
#define REGISTRY_CREATION_MANIFEST "REGISTRY_CREATION_1;handle=0000000500000003;policy=observe"
#define REGISTRY_CREATION_SUFFIX "|" REGISTRY_CREATION_MANIFEST

/* ---- Limits ---- */

#define REGISTRY_CREATION_OPERATIONS 256u
#define REGISTRY_CREATION_IDENTITIES 4u

/* ---- Attachment and errors ---- */

/* The evidence's state as the creation RNG reads it, to tell a reattachment after a load from a new one. */
typedef struct {
    unsigned configured, mode, acks, phase, closing;
} registry_creation_attachment;
/* Error bits, one per reason the evidence refused. */
enum registry_creation_error {
    RC_READ = 1,
    RC_IDENTITY = 2,
    RC_LOOKUP = 4,
    RC_THREAD = 8,
    RC_SCOPE = 16,
    RC_OVERFLOW = 32,
    RC_STOP = 64,
    RC_UNWIND = 128,
    RC_UNSUPPORTED = 256,
    RC_LIFETIME = 512,
    RC_DUPLICATE = 1024
};
#endif
