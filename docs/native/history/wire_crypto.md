# Wire crypto: history

What was found, and why the code is the way it is. The modules: `src/native/engine/core/net/wire_crypto.h`,
`wire_crypto_gate.h` and `wire_crypto_lib.c` (were `lockstep_wire_crypto*.{h,c}`). Wire layout:
docs/LOCKSTEP-NSLOT-WIRE.txt, WIRE CRYPTO; reports/LOCKSTEP-WIRE-CRYPTO-20261101.txt. Newest last.

## 2026-11-01: sealed, signed lockstep traffic
Every primitive comes from Monocypher 4.0.2 (third_party/monocypher-4.0.2, CC0 or BSD-2-Clause); these files only
lay out bytes and compose its calls. Layers, all off unless a credential is set:
1. Handshake (HELLO/WELCOME, binary, unsealed): ephemeral X25519 between a player and the relay. The relay signs the
   transcript with its long-term Ed25519 key, whose public half is pinned in the player's configuration; the player
   proves its slot with a per-slot pre-shared key that MACs the HELLO and keys the KDF. Result: one key pair per
   player and direction.
2. Sealed datagrams: 16-byte header, ChaCha20-Poly1305 ciphertext, 16-byte tag. The nonce is header bytes 4..15
   (channel, sender, receiver, generation, 64-bit counter); the additional data is session id and header. The
   receiver keeps a 1,024-counter replay window per sender, updated only after the tag checked. A new subkey every
   2^16 datagrams.
3. Input records: every player signs (session, slot, clients, lookahead, tick, blob) with its own Ed25519 key, fresh
   per session. The relay distributes the public keys (NGKEYS) and checks every report's signature; every client
   checks every other slot's signature in every permit.
4. Permits: the relay signs (session, tick, clients, lookahead, source tick, hash of all records and signatures) once
   per released tick.
5. Peer links: a group key from NGKEYS; each sender seals under its own subkey of it and signs the record inside, so
   a player who holds the group key still cannot send inputs as another player.

## One implementation for relay and clients
The same source is compiled into the gates and, behind a flat C ABI (`x4c_*`, wire_crypto_lib.c), into
x4mp_wire_crypto for the relay (tools/dev/native_gate_crypto.py through ctypes, standard library only) and the tests,
so every byte layout has one implementation. The relay refuses to start unless the RFC known answers match
(x4c_selftest). The library's state structs are opaque to the Python side, which allocates x4c_sizeof(kind) bytes;
the kind numbers are part of the ABI.

## On the gate's relay path
Unarmed, gate_wire_send/gate_wire_recv are plain send/recv. Armed (protocol 3 or 4 only), the first gated frame runs
the handshake (HELLO until WELCOME, then NGKEYREQ until NGKEYS, both within the gate timeout, else stop 107), every
report carries a NUL and this client's signature of its input record, every datagram is sealed, and every permit
must carry a valid signature for every other slot's record and the relay's permit signature. Fail closed: a
datagram that is not authentic or is a replay is dropped and counted; an authentic datagram with invalid content (a
bad signature, a roster without this client's key, an unexpected format) stops with 106.

The resend interval of the handshake is 100 ms. After NGKEYS the roster's BLAKE2b-128 fingerprint is kept, so the
players can compare it and their own key out of band, with each other and with the relay's report. A copy of a permit
identical to one already verified is not verified again (a small ring of the last window's permits).

## Real games
Netplay's master relays list native_gate_wire_crypto as not served (the relay command has no key file), so games
started through the master run without it; local relays with --wire-crypto (tests, measurements) use it.
