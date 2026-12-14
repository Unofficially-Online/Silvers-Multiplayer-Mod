/* Pass the read selected by the including unit, including a test's replacement. */
int thunk_query_page(const unsigned char *page, thunk_page_info *out);
typedef BOOL(WINAPI *thunk_read_fn)(HANDLE, LPCVOID, LPVOID, SIZE_T, SIZE_T *);
int x4b5_copy_slot(thunk_read_fn read_bytes, const unsigned char *page, unsigned offset, unsigned char *out,
                   size_t size, size_t *copied);

static int thunk_copy_slot(unsigned offset, unsigned char *out, size_t size, size_t *copied) {
    return x4b5_copy_slot(ReadProcessMemory, thunk, offset, out, size, copied);
}
