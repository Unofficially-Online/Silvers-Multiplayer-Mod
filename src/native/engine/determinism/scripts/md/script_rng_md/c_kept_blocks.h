/* Script RNG MD checks, kept C (both builds): the three calls' original and patched 16-byte blocks
 * (`unsigned __int128`, which the Rust interface does not pass; the tests read them). */

static unsigned __int128 md_timed_original[MD_TIMED_SITES], md_timed_patched[MD_TIMED_SITES];
