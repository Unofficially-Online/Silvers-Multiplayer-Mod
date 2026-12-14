/* Pilot predict, part: the one write to X4's memory, the displayed pose into the ship's pose block (slot 10;
 * kept C in both builds: the core has no such write). */

static int predict_write(void *destination, const void *source, size_t bytes) {
    SIZE_T done = 0;
    return destination && WriteProcessMemory(GetCurrentProcess(), destination, source, bytes, &done) &&
           done == bytes;
}
