/* The pinned conversation input handler, its key ids and the destinations of its tail calls. */
static void test_cvc_dialog_image(void) {
    const unsigned char *h = X4B(image, CVC_DIALOG);
    int32_t rel = 0;
    uint32_t id = 0;
    assert(cvc_dialog_ptr == (cvc_dialog_fn)(void *)h && hash_ok(h, CVC_DIALOG_SIZE, CVC_DIALOG_SHA));
    assert(h[4] == 0x83 && h[5] == 0xf9 && h[6] == CVC_ID_BACK);
    assert(h[0x19] == 0x83 && h[0x1a] == 0xf9 && h[0x1b] == CVC_ID_CLOSE);
    memcpy(&id, h + 0x32, 4);
    assert(h[0x30] == 0x81 && h[0x31] == 0xf9 && id == CVC_ID_SKIPLINE);
    assert(h[0x14] == 0xe9 && h[0x2b] == 0xe9);
    memcpy(&rel, h + 0x15, 4);
    assert(X4REL(CVC_DIALOG + 0x19u, rel) == 0x11799c0u);
    memcpy(&rel, h + 0x2c, 4);
    assert(X4REL(CVC_DIALOG + 0x30u, rel) == CVC_ENTRY);
}
