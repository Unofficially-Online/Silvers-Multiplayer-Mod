/* The file selector is used only by native tests. Keep the C runtime's open, read and close order. */
static size_t x4_build_header(const char *path, unsigned char *head, size_t capacity) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        return 0;
    }
    size_t got = fread(head, 1, capacity, f);
    fclose(f);
    return got;
}
