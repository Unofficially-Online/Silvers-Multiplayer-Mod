/* Pilot fire, kept C part (C in both builds: at its place in guns.h, after the Rust build's shell): one
 * byte written into X4's memory with WriteProcessMemory (a controller's trigger). It stays C until the core
 * offers that write (RESHAPE CORE-REQUESTS: pilot_fire); the Rust module calls it by its C name. */

static int pfire_write_byte(unsigned char *at, unsigned char value) {
    SIZE_T done = 0;
    return WriteProcessMemory(GetCurrentProcess(), at, &value, 1, &done) && done == 1;
}
