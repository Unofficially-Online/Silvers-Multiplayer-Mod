/* Crash note, part: the line's frame count and the first-chance budgets; it defines no variable and
 * no function. Included first by crash_note.h, and by crash_note/rust.h when the module is Rust. */

/* frames of a line's call chain at most */
#define CRASH_NOTE_CHAIN 16u
/* first-chance lines: in X4's image, and outside it and the gate's module */
#define CRASH_NOTE_FIRST 4u
/* first-chance lines from the gate's own module */
#define CRASH_NOTE_GATE 2u
/* first-chance lines after a session world's teardown */
#define CRASH_NOTE_AFTER 12u
