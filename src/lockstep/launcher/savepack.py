"""A session save packed smaller for the master's upload only, and the exact save unpacked again by the joiner.

The session's identity is the SHA-256 of session-save.xml.gz as the launcher wrote it (gzip at a fast level: the recipe's
snapshot_sha, session.json). A long game's save outgrows the master's cap for that file (64 MiB before Dec 11), so the host
uploads a pack in its place: the XML in xz (about 40 % of the fast gzip, measured on a 453 MB save) and what it takes to
write the very same gzip bytes again: the gzip header and trailer as they are and the deflate level. The joiner unpacks the
XML and deflates it again at that level, fed in fixed blocks, and keeps the result only when its SHA-256 is the session's.
The host proves this in the same pass that packs: it deflates the XML again as it reads it and compares every byte with
its own file, so a save it cannot give back exactly (another writer, another zlib) is never packed. The same release runs
the same Python and zlib on every PC (the master refuses a join of another release).

A pack: MAGIC, a 4-byte big-endian length, that many bytes of JSON (HEADER_FORMAT), then one xz stream of the XML."""
import hashlib
import json
import lzma
import os
from pathlib import Path
import zlib

MAGIC = b'X4MP-SAVE-PACK\n'          # never the start of a gzip file (1f 8b)
HEADER_FORMAT = 'x4mp-save-pack-1'
HEADER_MAX = 64 * 1024
CHUNK = 1 << 20                      # the XML goes to the deflater in blocks of this size, on both sides
XZ_PRESET = 2                        # 453 MB of XML: 26.7 MB in about 8 s of one core (preset 6: 22 MB, 54 s)
PROBE_BYTES = 4 << 20                # the XML at the start that picks the deflate level before the whole pass
GZIP_MAGIC = b'\x1f\x8b'


class PackError(Exception):
    """A save that cannot be packed (or a pack that cannot be unpacked) exactly: why, in words for the page."""


def is_pack(path):
    try:
        with open(path, 'rb') as handle:
            return handle.read(len(MAGIC)) == MAGIC
    except OSError:
        return False


def gzip_head_length(data):
    """The length of a gzip member's header at the start of data; PackError when data is not one gzip member with deflate."""
    if len(data) < 10 or data[:2] != GZIP_MAGIC or data[2] != 8:
        raise PackError('the session save is not a gzip file')
    flags, pos = data[3], 10
    if flags & 0xe0:
        raise PackError('the session save has gzip flags this launcher does not know')
    try:
        if flags & 4:
            pos += 2 + int.from_bytes(data[pos:pos + 2], 'little')
        if flags & 8:
            pos = data.index(b'\0', pos) + 1
        if flags & 16:
            pos = data.index(b'\0', pos) + 1
    except ValueError:
        raise PackError('the session save\'s gzip header is cut short') from None
    if flags & 2:
        pos += 2
    if pos > len(data):
        raise PackError('the session save\'s gzip header is cut short')
    return pos


def candidate_levels(xfl):
    """The deflate levels to try, likeliest first, by the header's XFL byte (Python's gzip: 4 for level 1, 2 for 9)."""
    first = {4: [1], 2: [9]}.get(xfl, [6, 5])
    return first + [level for level in (1, 6, 5, 9, 2, 3, 4, 7, 8) if level not in first]


def deflater(level):
    return zlib.compressobj(level, zlib.DEFLATED, -zlib.MAX_WBITS, zlib.DEF_MEM_LEVEL, zlib.Z_DEFAULT_STRATEGY)


class Blocks:
    """Bytes in, fixed CHUNK blocks out to fn (the last block on close): the deflater sees the same blocks on both sides."""

    def __init__(self, fn):
        self.fn = fn
        self.held = bytearray()

    def add(self, data):
        self.held += data
        if len(self.held) >= CHUNK:
            whole = len(self.held) - len(self.held) % CHUNK
            view = memoryview(self.held)
            for start in range(0, whole, CHUNK):
                self.fn(bytes(view[start:start + CHUNK]))
            view.release()
            del self.held[:whole]

    def close(self):
        if self.held:
            self.fn(bytes(self.held))
            self.held = bytearray()


class Same:
    """Two byte streams that must be equal: the file's own deflate bytes and the deflater's, compared as both arrive."""

    def __init__(self):
        self.ours = bytearray()
        self.again = bytearray()
        self.equal = True

    def _match(self):
        common = min(len(self.ours), len(self.again))
        if common:
            if self.ours[:common] != self.again[:common]:
                self.equal = False
            del self.ours[:common]
            del self.again[:common]

    def add_ours(self, data):
        if self.equal and data:
            self.ours += data
            self._match()

    def add_again(self, data):
        if self.equal and data:
            self.again += data
            self._match()

    def done(self):
        return self.equal and not self.ours and not self.again


def pick_level(path, head_len, xfl):
    """The deflate level whose output starts like the file's deflate stream (over the first PROBE_BYTES of XML), or None."""
    inflater = zlib.decompressobj(-zlib.MAX_WBITS)
    deflate_bytes = bytearray()
    xml = bytearray()
    with open(path, 'rb') as handle:
        handle.seek(head_len)
        while len(xml) < PROBE_BYTES and not inflater.eof:
            block = handle.read(CHUNK)
            if not block:
                break
            deflate_bytes += block
            xml += inflater.decompress(block, PROBE_BYTES - len(xml))
            while inflater.unconsumed_tail and len(xml) < PROBE_BYTES:
                xml += inflater.decompress(inflater.unconsumed_tail, PROBE_BYTES - len(xml))
    whole = len(xml) - len(xml) % CHUNK
    for level in candidate_levels(xfl):
        packer = deflater(level)
        out = b''.join(packer.compress(bytes(xml[start:start + CHUNK])) for start in range(0, whole, CHUNK))
        if out and deflate_bytes.startswith(out):
            return level
    return None if whole else candidate_levels(xfl)[0]   # a save this small: the whole pass decides


def pack(source, dest, progress=None, check=None):
    """Pack the gzip session save `source` into `dest` (see the module). Returns the header (dict). PackError when the
    save cannot be given back byte for byte; progress(fraction) as the save is read; check() may raise to cancel."""
    source, dest = Path(source), Path(dest)
    size = source.stat().st_size
    with open(source, 'rb') as handle:
        start = handle.read(HEADER_MAX)
    head_len = gzip_head_length(start)
    head = start[:head_len]
    level = pick_level(source, head_len, head[8])
    if level is None:
        raise PackError('the session save was not written by this launcher\'s gzip (its deflate stream is another one)')
    digest = hashlib.sha256(head)
    inflater = zlib.decompressobj(-zlib.MAX_WBITS)
    again = deflater(level)
    same = Same()
    xz = lzma.LZMACompressor(lzma.FORMAT_XZ, preset=XZ_PRESET)
    part = dest.with_name(dest.name + '.part')
    xml_size = 0
    tail = b''
    try:
        with open(source, 'rb') as handle, open(part, 'wb') as out:
            out.write(MAGIC + bytes(4) + bytes(HEADER_MAX))   # the header's room: written last, the room cut to its size
            body_at = out.tell()
            blocks = Blocks(lambda block: same.add_again(again.compress(block)))
            handle.seek(head_len)
            done = head_len
            while True:
                if check:
                    check()
                block = handle.read(CHUNK)
                if not block:
                    break
                digest.update(block)
                done += len(block)
                if inflater.eof:
                    tail += block
                    continue
                xml = inflater.decompress(block)
                if inflater.eof:
                    tail = inflater.unused_data
                    same.add_ours(block[:len(block) - len(tail)])
                else:
                    same.add_ours(block)
                if xml:
                    xml_size += len(xml)
                    out.write(xz.compress(xml))
                    blocks.add(xml)
                if not same.equal:
                    break
                if progress:
                    progress(done / size)
            if same.equal:
                blocks.close()
                same.add_again(again.flush())
            if not same.equal:
                raise PackError('the session save cannot be written again byte for byte here (another writer or zlib)')
            if not inflater.eof:
                raise PackError('the session save is cut short (its gzip stream does not end)')
            if len(tail) != 8:
                raise PackError('the session save holds more than one gzip stream')
            if not same.done():
                raise PackError('the session save cannot be written again byte for byte here (another writer or zlib)')
            if int.from_bytes(tail[4:], 'little') != xml_size & 0xffffffff:
                raise PackError('the session save\'s gzip trailer does not match its contents')
            out.write(xz.flush())
            header = {'format': HEADER_FORMAT, 'size': size, 'sha256': digest.hexdigest(), 'xml_size': xml_size,
                      'level': level, 'chunk': CHUNK, 'zlib': zlib.ZLIB_RUNTIME_VERSION, 'packer': 'xz',
                      'head': head.hex(), 'tail': tail.hex()}
            text = json.dumps(header, sort_keys=True).encode('ascii')
            if len(text) > HEADER_MAX:
                raise PackError('the session save\'s gzip header is too long to pack')
        _close_room(part, body_at, text)
        os.replace(part, dest)
        return header
    except OSError as error:
        raise PackError(f'the packed save could not be written ({error.__class__.__name__}: {error})') from None
    finally:
        part.unlink(missing_ok=True)


class Cancelled(Exception):
    """A PackJob ended before its pack was made (the host's job ended)."""


def lower_this_thread():
    """This thread below normal priority (Windows: THREAD_PRIORITY_BELOW_NORMAL; Linux: nice 10 for this thread only), so
    packing never takes a core from X4 or the page. Best effort."""
    try:
        if os.name == 'nt':
            import ctypes
            kernel = ctypes.windll.kernel32
            kernel.SetThreadPriority(kernel.GetCurrentThread(), -1)
        elif hasattr(os, 'setpriority'):
            import threading
            os.setpriority(os.PRIO_PROCESS, threading.get_native_id(), 10)
    except (OSError, AttributeError, ValueError):
        pass


class PackJob:
    """pack() on a thread of its own at below-normal priority, started as soon as the session save is known (the host's
    other steps go on meanwhile: X4's start, the ports, the master's registration); wait() takes the result."""

    def __init__(self, source, dest):
        import threading
        self.source, self.dest = Path(source), Path(dest)
        self.done = 0.0
        self.header = None
        self.error = None
        self.seconds = 0.0
        self.stopped = False
        self.finished = threading.Event()
        self.thread = threading.Thread(target=self.run, name='save-pack', daemon=True)
        self.thread.start()

    def run(self):
        import time
        lower_this_thread()
        began = time.monotonic()
        try:
            self.header = pack(self.source, self.dest, progress=self.moved, check=self.still_wanted)
        except (PackError, Cancelled) as error:
            self.error = error
        except Exception as error:   # a thread's failure is the host's to report, never lost
            self.error = PackError(f'{error.__class__.__name__}: {error}')
        finally:
            self.seconds = time.monotonic() - began
            self.finished.set()

    def moved(self, done):
        self.done = done

    def still_wanted(self):
        if self.stopped:
            raise Cancelled('the pack is no longer wanted')

    def wait(self, check=None, progress=None, every=0.2):
        """(path, header) of the finished pack; PackError when it could not be made; check() may raise to stop waiting
        (the pack stops too)."""
        while not self.finished.wait(every):
            if progress:
                progress(self.done)
            if check:
                try:
                    check()
                except BaseException:
                    self.stop()
                    raise
        if self.error is not None:
            raise self.error if isinstance(self.error, PackError) else PackError(str(self.error))
        return self.dest, self.header

    def stop(self):
        """No longer wanted: the thread stops at its next block, the pack's file is deleted."""
        self.stopped = True
        self.finished.wait(10)
        self.dest.unlink(missing_ok=True)


def _close_room(path, body_at, text):
    """The header put in its room after MAGIC and the xz stream moved up behind it (a rewrite of the file, in blocks)."""
    moved = path.with_name(path.name + '.2')
    try:
        with open(path, 'rb') as old, open(moved, 'wb') as new:
            new.write(MAGIC + len(text).to_bytes(4, 'big') + text)
            old.seek(body_at)
            while True:
                block = old.read(CHUNK * 4)
                if not block:
                    break
                new.write(block)
        os.replace(moved, path)
    finally:
        moved.unlink(missing_ok=True)


def read_header(handle):
    if handle.read(len(MAGIC)) != MAGIC:
        raise PackError('the file is not a packed session save')
    length = int.from_bytes(handle.read(4), 'big')
    if not 0 < length <= HEADER_MAX:
        raise PackError('the packed session save\'s header is damaged')
    try:
        header = json.loads(handle.read(length).decode('ascii'))
    except (UnicodeDecodeError, ValueError):
        raise PackError('the packed session save\'s header is damaged') from None
    if not isinstance(header, dict) or header.get('format') != HEADER_FORMAT or header.get('packer') != 'xz':
        raise PackError('the session save is packed in a way this launcher does not know (another release?)')
    try:
        level, chunk = int(header['level']), int(header['chunk'])
        head, tail = bytes.fromhex(header['head']), bytes.fromhex(header['tail'])
        size, xml_size, sha = int(header['size']), int(header['xml_size']), str(header['sha256'])
    except (KeyError, TypeError, ValueError):
        raise PackError('the packed session save\'s header is damaged') from None
    if not 1 <= level <= 9 or chunk != CHUNK or len(tail) != 8 or len(sha) != 64:
        raise PackError('the session save is packed in a way this launcher does not know (another release?)')
    return {'level': level, 'head': head, 'tail': tail, 'size': size, 'xml_size': xml_size, 'sha256': sha,
            'zlib': str(header.get('zlib') or '')}


def unpack(source, dest, expect_sha=None, progress=None, check=None):
    """The exact session save of the pack `source`, written to `dest` (dest.part first). PackError when the result is
    not the save the pack names (or not expect_sha, the session's own). Returns dest."""
    source, dest = Path(source), Path(dest)
    total = source.stat().st_size
    part = dest.with_name(dest.name + '.part')
    try:
        with open(source, 'rb') as handle, open(part, 'wb') as out:
            header = read_header(handle)
            if expect_sha and header['sha256'] != expect_sha:
                raise PackError('the packed save is not the session\'s save (another SHA-256)')
            digest = hashlib.sha256(header['head'])
            out.write(header['head'])
            packer = deflater(header['level'])

            def put(block):
                data = packer.compress(block)
                if data:
                    digest.update(data)
                    out.write(data)
            blocks = Blocks(put)
            xz = lzma.LZMADecompressor(lzma.FORMAT_XZ)
            xml_size = 0
            while True:
                if check:
                    check()
                block = handle.read(CHUNK)
                if not block:
                    break
                if xz.eof:
                    raise PackError('the packed session save has bytes after its end')
                while block or (xz.needs_input is False and not xz.eof):
                    xml = xz.decompress(block, CHUNK * 8)
                    block = b''
                    xml_size += len(xml)
                    if xml_size > header['xml_size']:
                        raise PackError('the packed session save holds more than its header says')
                    blocks.add(xml)
                if progress:
                    progress(handle.tell() / total)
            if not xz.eof or xml_size != header['xml_size']:
                raise PackError('the packed session save is cut short')
            if xz.unused_data:
                raise PackError('the packed session save has bytes after its end')
            blocks.close()
            put_end = packer.flush()
            digest.update(put_end)
            out.write(put_end)
            digest.update(header['tail'])
            out.write(header['tail'])
            size = out.tell()
        if size != header['size'] or digest.hexdigest() != header['sha256']:
            mine = zlib.ZLIB_RUNTIME_VERSION
            why = 'the unpacked session save is not the host\'s byte for byte'
            if header['zlib'] and header['zlib'] != mine:
                why += f' (the host packs with zlib {header["zlib"]}, this PC has {mine}: install the host\'s release)'
            raise PackError(why)
        os.replace(part, dest)
        return dest
    except lzma.LZMAError:
        raise PackError('the packed session save is damaged (its xz stream does not read)') from None
    except OSError as error:
        raise PackError(f'the session save could not be written ({error.__class__.__name__}: {error})') from None
    finally:
        part.unlink(missing_ok=True)
