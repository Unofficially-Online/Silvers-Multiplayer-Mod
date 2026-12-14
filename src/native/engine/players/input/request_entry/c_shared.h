/* Request entry, part: the owner flag and the pilot inputs' entry (C in both builds: pilot_inputs and the
 * tests write the flag; the Rust part reads it through its import). */

/* The pilot inputs own this entry and thunk slot (on by default). */
static volatile LONG pilot_entry_owner;
static uintptr_t pilot_request(request_fn, void *, double, int, double, uintptr_t);
