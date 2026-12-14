/* Nav meshes, part. Expose the same TLS callback to both implementations and the tests. */

static nmesh_tls_fn nmesh_tls = nmesh_tls_native; /* a test's own block */
