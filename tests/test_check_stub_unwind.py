"""tools/dev/check_stub_unwind.py: calls on stub pages without an unwind entry, from synthetic UNWIND_AUDIT rows."""
from pathlib import Path
import importlib.util
import io
import contextlib
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('check_stub_unwind', ROOT/'tools/dev/check_stub_unwind.py')
module = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(module)

# sub rsp,0x28; mov rax,imm64; call rax; add rsp,0x28; jmp [rip] + abs64; int3 padding
STUB = bytes.fromhex('4883ec28') + bytes.fromhex('48b8') + (0x1122334455667788).to_bytes(8, 'little') + bytes.fromhex('ffd0') + \
    bytes.fromhex('4883c428') + bytes.fromhex('ff2500000000') + (0x0102030405060708).to_bytes(8, 'little')
STUB += b'\xcc'*(0x40-len(STUB))


def audit(cover):
    return ('[X4LAN] UNWIND_AUDIT region=0 base=image-10000 size=0x40 protect=0x20 at=0 bytes=%s cover=%s\n' % (STUB.hex(), cover) +
            '[X4LAN] UNWIND_ROW index=0 name=test stub added=1 at=image-10000 size=0x40 site=0x1234 function=0x1200 crossed=0 odd=0 info=02\n')


class CheckStubUnwindTests(unittest.TestCase):
    def run_on(self, text):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d)/'probe.log'
            path.write_text(text)
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                code = module.main_args([str(path)])
            return code, out.getvalue()

    def test_a_covered_call_passes(self):
        code, out = self.run_on(audit('0'*0x40))
        self.assertEqual(code, 0, out)
        self.assertIn('1 calls, 0 without an entry; entries: test stub', out)

    def test_a_call_without_an_entry_is_listed(self):
        code, out = self.run_on(audit('.'*0x40))
        self.assertEqual(code, 1, out)
        self.assertIn('UNCOVERED +0xe: call rax (ffd0)', out)

    def test_no_rows(self):
        code, out = self.run_on('nothing here\n')
        self.assertEqual(code, 2)


if __name__ == '__main__':
    unittest.main()
