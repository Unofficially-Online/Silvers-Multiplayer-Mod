# Physics calls: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/physics_calls.h`. Newest last.

## 6 Dec: the cost in a big battle

Stack samples of the simulation thread in a big battle (ms per step) showed X4's physics step spending:

- 0.77 ms in Sleep(0). Jolt's jobs all run on the simulation thread, one after the other
  (XPhys::XJobSystem::XBarrier::Wait `0xc5dc0`), and X4 calls Sleep(0) after each: meant for workers that do not
  exist. On a busy PC it also hands the processor to any other ready program for a whole time slice.
- 0.42 ms in SetEvent in XPhys::IgnoreCollisionMap_Contains `0xb9020` (asked for pairs of bodies): X4's own reader
  lock {readers `+0x90`, CRITICAL_SECTION `+0x98`, event `+0xc0`}, whose last reader signals although no writer
  waits. The same lock and the same reasoning as determinism/threads/traffic_signal.h: a writer owns the section before it reads
  the count and waits, so a free section (LockCount -1) after the count went to 0 means nobody waits.

## 7 Dec: the change

Both calls (`call [import]`) get their displacement pointed at a slot near the image: the Sleep goes to `pause; ret`
(a spin, should another thread ever run a job), the signal to a stub that leaves it out while the section is free.
The stubs use no stack. Checked first (the code in front of each call, and that the import holds Sleep or SetEvent),
written with every other thread suspended and none inside the six bytes, put back at the stop; other modules' pins
read X4's bytes. The pages stay after the stop: a thread may stand in a stub, or behind it in SetEvent.
