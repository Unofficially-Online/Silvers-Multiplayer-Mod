"""The running build's RVA of a 9.00 RVA, for the checkers of native evidence (as the gate's x4_rva, lockstep_builds.h).

The evidence of a native test or a live run names X4 9.00 RVAs (the sources' constants, and X4R() of pointers) and
raw pointers of the running image. A checker that compares a raw pointer with image + a 9.00 RVA asks this map for the
running build's RVA. The image is the one of X4LAN_NATIVE_IMAGE (tools/dev/build_native_gate.py sets it for its checks);
without it, or for X4 9.00, every RVA is its own.

    from x4_rva_map import RVA
    expected = image + RVA(0xeacf66)
"""
import bisect
import os
import re
import struct
from pathlib import Path

TABLE = Path(__file__).resolve().parents[2] / 'src/native/engine/lockstep_build_table.h'


def pe_timestamp(path):
    with open(path, 'rb') as f:
        head = f.read(0x400)
    pe = struct.unpack_from('<I', head, 0x3c)[0]
    if head[pe:pe + 4] != b'PE\0\0':
        raise ValueError(f'{path}: no PE image')
    return struct.unpack_from('<I', head, pe + 8)[0]


class RvaMap:
    """x4_rva of one build: identity for 9.00 (no rows), else through the build's forward segments."""

    def __init__(self, rows=(), name='9.00'):
        self.name = name
        self.rows = sorted(rows)
        self.starts = [r[0] for r in self.rows]

    def __call__(self, rva):
        if not self.rows or rva < 0x1000:
            return rva
        k = bisect.bisect_right(self.starts, rva) - 1
        if k >= 0 and self.rows[k][0] <= rva < self.rows[k][1]:
            return rva + self.rows[k][2]
        return rva

    def __bool__(self):
        return bool(self.rows)


def for_timestamp(timestamp, table=TABLE):
    text = table.read_text(encoding='utf-8')
    builds = re.findall(r'\{"([^"]+)",(\d+)u,(\d+)u,\d+ull,"[0-9a-f]{64}",0x([0-9a-f]+)u,0x[0-9a-f]+u,(\w+|NULL),', text)
    for name, _number, _steam, stamp, forward in builds:
        if int(stamp, 16) != timestamp:
            continue
        if forward == 'NULL':
            return RvaMap(name=name)
        a = text.index(f'{forward}[')
        body = text[a:text.index('};', a)]
        rows = [(int(s, 16), int(e, 16), int(d)) for s, e, d in re.findall(r'\{0x([0-9a-f]+)u,0x([0-9a-f]+)u,(-?\d+)\}', body)]
        return RvaMap(rows, name)
    raise ValueError(f'no build with PE timestamp {timestamp:#x} in {table.name}')


def for_image(path):
    return for_timestamp(pe_timestamp(path))


def from_environment():
    path = os.environ.get('X4LAN_NATIVE_IMAGE')
    return for_image(path) if path else RvaMap()


RVA = from_environment()
