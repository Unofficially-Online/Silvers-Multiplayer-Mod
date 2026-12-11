"""What differs between a running X4's code and constants and its X4.exe: what the gate has patched, and what it left
patched after it stopped (a second session in the same X4 needs them back: the gate's pins hash X4's bytes).

    python tools/dev/x4_image_diff.py --path C:\\x4ls-lanes-x                       every X4 started from there, once
    python tools/dev/x4_image_diff.py --path C:\\x4ls-lanes-x --every 15 --for 480 --out DIR   a line per look; the full
                                                                                  list in DIR when it changed

Reads only (ReadProcessMemory; nothing is suspended or written): the sections of the image that X4 itself never writes
(no IMAGE_SCN_MEM_WRITE: code, constants, vtables) against the file's, relocated to where the process has them. The
import address table is left out (the loader writes it). X4's writable data is not compared: X4 changes it itself.
A few words the loader fills differ in every process (control flow guard's pointers): the list of an X4 without the
gate is the one to compare with. Addresses are RVAs of the running build. Windows; needs psutil.
"""
import argparse
import ctypes
import json
import struct
import time
from pathlib import Path

PAGE = 4096
WRITE = 0x80000000
GAP = 8   # differing bytes this close are one range


class Image:
    """The read-only sections of an X4.exe, as a process with its image at `base` should have them."""
    def __init__(self, data):
        self.data = data
        pe = struct.unpack_from('<I', data, 0x3c)[0]
        if data[:2] != b'MZ' or data[pe:pe+4] != b'PE\0\0' or struct.unpack_from('<H', data, pe+24)[0] != 0x20b:
            raise ValueError('not a 64-bit executable')
        count, optional = struct.unpack_from('<H', data, pe+6)[0], struct.unpack_from('<H', data, pe+20)[0]
        self.preferred = struct.unpack_from('<Q', data, pe+24+24)[0]
        directories = [struct.unpack_from('<II', data, pe+24+112+8*i) for i in range(16)]
        self.iat, self.reloc = directories[12], directories[5]
        self.sections = []
        for i in range(count):
            at = pe+24+optional+40*i
            size, rva, raw_size, raw = struct.unpack_from('<IIII', data, at+8)
            self.sections.append({'name': data[at:at+8].rstrip(b'\0').decode('ascii', 'replace'), 'rva': rva, 'size': min(size, raw_size) or raw_size,
                                  'raw': raw, 'flags': struct.unpack_from('<I', data, at+36)[0]})

    def section(self, rva):
        return next((s for s in self.sections if s['rva'] <= rva < s['rva']+s['size']), None)

    def constant(self):
        return [s for s in self.sections if not s['flags'] & (WRITE | 0x02000000)]   # (nor the discardable ones)

    def relocations(self):
        rva, size = self.reloc
        s = self.section(rva) if size else None
        at = s['raw']+rva-s['rva'] if s else 0
        end = at+size if s else 0
        while at+8 <= end:
            page, length = struct.unpack_from('<II', self.data, at)
            if length < 8:
                break
            for i in range((length-8)//2):
                word = struct.unpack_from('<H', self.data, at+8+2*i)[0]
                if word >> 12 == 10:
                    yield page+(word & 0xfff)
            at += length

    def expected(self, base):
        """rva -> the section's bytes at `base`."""
        out = {s['rva']: bytearray(self.data[s['raw']:s['raw']+s['size']]) for s in self.constant()}
        delta = (base-self.preferred) & (2**64-1)
        if delta:
            for rva in self.relocations():
                s = self.section(rva)
                if s and s['rva'] in out and rva+8 <= s['rva']+s['size']:
                    at = rva-s['rva']
                    value = (struct.unpack_from('<Q', out[s['rva']], at)[0]+delta) & (2**64-1)
                    struct.pack_into('<Q', out[s['rva']], at, value)
        return out


def ranges(rva, want, have, skip=(0, 0)):
    """[[rva, the file's bytes, the process's bytes], ...] (hex), neighbouring bytes as one range; none inside skip (rva, size)."""
    if len(want) != len(have):
        raise ValueError('lengths differ')
    differing = []
    for page in range(0, len(want), PAGE):
        if want[page:page+PAGE] != have[page:page+PAGE]:
            differing += [i for i in range(page, min(page+PAGE, len(want))) if want[i] != have[i] and not skip[0] <= rva+i < skip[0]+skip[1]]
    out = []
    for i in differing:
        if out and i-out[-1][1] <= GAP:
            out[-1][1] = i
        else:
            out.append([i, i])
    return [[rva+a, bytes(want[a:b+1]).hex(), bytes(have[a:b+1]).hex()] for a, b in out]


class Process:
    def __init__(self, pid):
        self.k = ctypes.WinDLL('kernel32', use_last_error=True)
        self.k.OpenProcess.restype = ctypes.c_void_p
        self.handle = self.k.OpenProcess(0x410, False, pid)   # PROCESS_QUERY_INFORMATION | PROCESS_VM_READ
        if not self.handle:
            raise OSError(f'process {pid}: error {ctypes.get_last_error()}')
        modules, needed = (ctypes.c_void_p*1)(), ctypes.c_ulong()
        if not self.k.K32EnumProcessModulesEx(ctypes.c_void_p(self.handle), modules, ctypes.sizeof(modules), ctypes.byref(needed), 3):
            self.close()
            raise OSError(f'process {pid}: no module list')
        self.base = modules[0]

    def read(self, rva, size):
        buffer, got = ctypes.create_string_buffer(size), ctypes.c_size_t()
        if not self.k.ReadProcessMemory(ctypes.c_void_p(self.handle), ctypes.c_void_p(self.base+rva), buffer, ctypes.c_size_t(size), ctypes.byref(got)) or got.value != size:
            raise OSError(f'read of {size:#x} bytes at {rva:#x} failed')
        return buffer.raw

    def close(self):
        self.k.CloseHandle(ctypes.c_void_p(self.handle))


def look(pid, image, expected):
    """The differences of one process; expected: base -> Image.expected, kept between looks."""
    p = Process(pid)
    try:
        if p.base not in expected:
            expected[p.base] = image.expected(p.base)
        out = []
        for rva, want in sorted(expected[p.base].items()):
            out += ranges(rva, want, p.read(rva, len(want)), image.iat)
        return out
    finally:
        p.close()


def running(path):
    import psutil
    found = []
    for p in psutil.process_iter(['pid', 'name', 'exe']):
        exe = p.info['exe'] or ''
        if (p.info['name'] or '').lower() == 'x4.exe' and exe.lower().startswith(path.lower()):
            found.append((p.info['pid'], exe))
    return sorted(found)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--path', required=True, help='X4 processes started from under this folder')
    parser.add_argument('--every', type=float, default=15, help='seconds between looks (with --for)')
    parser.add_argument('--for', dest='seconds', type=float, default=0, help='look again for this long')
    parser.add_argument('--out', type=Path, help='a JSON file per process and changed list')
    args = parser.parse_args(argv)
    if args.out:
        args.out.mkdir(parents=True, exist_ok=True)
    images, expected, last = {}, {}, {}
    end = time.monotonic()+args.seconds
    while True:
        for pid, exe in running(args.path):
            try:
                if exe not in images:
                    images[exe] = Image(Path(exe).read_bytes())
                found = look(pid, images[exe], expected.setdefault(exe, {}))
            except (OSError, ValueError) as error:
                print(f'{time.strftime("%H:%M:%S")} pid={pid} {error}', flush=True)
                continue
            print(f'{time.strftime("%H:%M:%S")} pid={pid} ranges={len(found)} bytes={sum(len(h)//2 for _, _, h in found)} exe={exe}', flush=True)
            if last.get(pid) != found:
                last[pid] = found
                if args.out:
                    (args.out/f'{pid}-{time.strftime("%H%M%S")}.json').write_text(json.dumps(found), encoding='ascii')
        if time.monotonic() >= end:
            return 0
        time.sleep(args.every)


if __name__ == '__main__':
    raise SystemExit(main())
