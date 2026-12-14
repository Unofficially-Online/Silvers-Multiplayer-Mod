# Deflate: history

Why the project has its own gzip writer, and the measurements behind its constants. The module:
`src/native/engine/session/join/deflate.h`. Oldest first.

## Why: X4's save compression in the saver's stop (3-4 Dec 2026)

X4 compresses its save inside `GameClass::Save` at zlib's default level, on the main thread. For the 306 MB save XML
of a late game that was about 2.9 s of the saver's stop. In one late join the join save held every client for 11.5 s,
4.07 s of it X4's save. With the gate's switch on X4's compress flag (join.h), X4 writes the plain XML in about a
second, and the join's writer thread compresses it here, off the step.

## The format

RFC 1952 around RFC 1951 DEFLATE data, written for this project. The input is cut into chunks of 4 MB
(`gzd_chunk_bytes`). Each chunk has its own LZ77 window, so no match reaches back into the chunk before it, and its
own dynamic Huffman blocks. A chunk other than the last ends on an empty stored block, which aligns it to a byte, so
the chunks' outputs are one DEFLATE stream when put end to end. The output depends only on the input and the chunk
size, never on the thread count. Periodic saves rely on that (7 Dec): every client that saved the same world has the
same `.xml.gz` and the same hash, whatever its processor count. X4 loads the result like its own `.xml.gz`.

## The encoder and its numbers (4 Dec 2026)

A hash of the next four bytes keys a chain of the earlier positions with that hash, at most `GZD_CHAIN` tried (a quarter
after a match of `GZD_GOOD`), in a 32 KB window. The longest match of at least four bytes wins, with zlib's lazy step:
a match is held while the next position is looked up, and a longer match there makes the first byte a literal. A
match of `GZD_LAZY` or more is taken without looking further; one of `GZD_NICE` ends the search.

A block holds at most `GZD_BLOCK_SYMS` symbols and gets the Huffman codes of its own counts. Code lengths are at most
15, and code length codes at most 7: when a tree is deeper, the counts are halved and the tree built again. Fewer than
two used symbols in a tree get two codes of length 1, so every code is complete.

On the 306 MB save XML: 25.5 MB (X4's own zlib level 6: 25.3 MB in 2.5 s on one thread), 1.4 s on one thread, 0.23 s
on six. Python's gzip read that output exactly. The join save uses half the processors, two to eight threads.

## The helpers' priority (4 Dec 2026)

The helper threads first ran below normal priority. On a test PC running seven X4 clients a join save's gzip took
95 s, which looked like their starved share. At normal priority it took as long: the time was the delete of the raw
file (a virus scanner reading the 359 MB XML before the delete completed), not the encoder. The helpers now keep the
caller's normal priority, a burst of about a second, and the raw file is deleted later on a thread of its own
(join.h).
