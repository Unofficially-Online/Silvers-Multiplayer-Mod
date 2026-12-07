"""The relay's input journal in a game of many hours (native_gate_relay.InputJournal): its parts on the disk, the first
desync kept, a full disk. Synthetic: no X4; a relay process on loopback for the whole path."""
import json
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'src'), str(ROOT / 'tools/dev')]
import native_gate_relay as relay                                             # noqa: E402
import relay_hitches                                                          # noqa: E402
from lockstep.master import relays                                            # noqa: E402
TOKEN = 'a' * 32
ROOM = 40000


class Parts(unittest.TestCase):
    def setUp(self):
        self.folder = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.path = self.folder / 'native-inputs.jsonl'

    def game(self, ticks, room=ROOM, desync=None):
        journal = relay.InputJournal(self.path, room)
        for tick in range(ticks):
            line = json.dumps({'tick': tick, 'released_at': tick / 30, 'rows': {}, 'arrived': {'1': tick / 30}}, separators=(',', ':')) + '\n'
            journal.write(tick, line, desync if desync is not None and tick >= desync else None)
            self.assertLessEqual(sum(p.stat().st_size for p in self.folder.iterdir()), room or 10**9)
        journal.close()
        return journal

    def ticks(self, name):
        path = self.folder / name
        return [json.loads(line)['tick'] for line in path.read_text().splitlines()] if path.is_file() else None

    def test_a_short_game_and_a_test_run_have_one_file(self):
        self.game(100)
        self.assertEqual((self.ticks('native-inputs.jsonl'), [p.name for p in self.folder.iterdir()]), (list(range(100)), ['native-inputs.jsonl']))
        self.game(3000, room=0)
        self.assertEqual((self.ticks('native-inputs.jsonl'), len(list(self.folder.iterdir()))), (list(range(3000)), 1))

    def test_a_long_game_keeps_its_start_and_its_end(self):
        self.game(5000)
        start, late = self.ticks('native-inputs.jsonl'), sorted(self.ticks('native-inputs-late1.jsonl') + self.ticks('native-inputs-late2.jsonl'))
        self.assertEqual(start, list(range(len(start))))
        self.assertEqual(late, list(range(late[0], 5000)))          # no tick missing among the newest
        self.assertGreater(len(start), 3 * len(late) // 2)           # most of the room is the game's start
        self.assertIsNone(self.ticks('native-inputs-desync.jsonl'))
        rows, _ = relay_hitches.releases(self.path)
        self.assertEqual([row[0] for row in rows], start + late)

    def test_the_part_with_the_first_desync_stays(self):
        for first in (10, 700, 1234, 4990):                         # in the start, in a late part, in the newest
            with self.subTest(first):
                self.game(5000, desync=first)
                kept = [name for name in ('native-inputs.jsonl', 'native-inputs-desync.jsonl', 'native-inputs-late1.jsonl',
                                          'native-inputs-late2.jsonl') if first in (self.ticks(name) or ())]
                self.assertEqual(len(kept), 1)
                self.assertEqual((self.folder / 'native-inputs-desync.jsonl').exists(), first in (700, 1234))

    def test_a_new_game_starts_clean(self):
        self.game(5000, desync=700)
        self.assertEqual(len(list(self.folder.iterdir())), 4)
        self.game(5)
        self.assertEqual([p.name for p in self.folder.iterdir()], ['native-inputs.jsonl'])

    def test_a_full_disk_ends_the_journal_not_the_game(self):
        class Full:
            def write(self, _): raise OSError(28, 'No space left on device')
            flush = close = lambda self: None
        for room in (ROOM, 0):
            journal = relay.InputJournal(self.path, room)
            journal.file.close()
            journal.file = Full()
            if room:
                journal.write(1, 'x\n')
                journal.write(2, 'y\n')
                journal.flush()
                self.assertEqual(len(journal.notices), 1)
                self.assertIn('JOURNAL stopped', journal.notices[0])
            else:                                                   # a test run: its record is the point
                with self.assertRaises(OSError):
                    journal.write(1, 'x\n')

    def test_a_hosts_game_can_be_replayed_from_its_start_for_a_day(self):
        journal = relay.InputJournal(self.path, relay.JOURNAL_MB << 20)
        self.assertEqual((journal.start_bytes + 3 * journal.late_bytes, journal.late_bytes), (2 << 30, 128 << 20))
        self.assertGreater(journal.start_bytes / 600 / 30 / 3600, 24)       # 600 bytes a step of two players, at 30 Hz
        journal.close()

    def test_the_masters_relays_take_less(self):
        settings = relays.RelaySettings(players=2, open_slots=(), ticks=100, tick_hz=30, lookahead=1)
        command = relays.relay_command(settings, 5000, TOKEN, self.folder, '127.0.0.1', ['192.0.2.1'], self.folder / 'allow.txt')
        self.assertEqual(command[command.index('--journal-mb') + 1], str(relays.JOURNAL_MB))
        self.assertLess(relays.JOURNAL_MB, relay.JOURNAL_MB)


class Process(unittest.TestCase):
    def test_a_relay_process_rotates_and_plays_on(self):
        with tempfile.TemporaryDirectory() as folder:
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as reservation:
                reservation.bind(('127.0.0.1', 0))
                port = reservation.getsockname()[1]
            path = Path(folder) / 'native-inputs.jsonl'
            process = subprocess.Popen([sys.executable, str(ROOT / 'tools/dev/native_gate_relay.py'), '--port', str(port), '--token', TOKEN,
                                        '--hold-tick', '99999', '--ticks', '9000', '--tick-hz', '30', '--relative-real', '--keep-going',
                                        '--journal-mb', '1', '--report', str(Path(folder) / 'report.json'), '--input-journal', str(path)],
                                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            sockets = []
            try:
                while process.stdout.readline().strip() != 'NATIVE_GATE RELAY READY':
                    self.assertIsNone(process.poll())
                import threading
                lines = []
                threading.Thread(target=lambda: lines.extend(process.stdout), daemon=True).start()
                for _ in (1, 2):
                    sockets.append(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
                    sockets[-1].bind(('127.0.0.1', 0))
                    sockets[-1].settimeout(10)
                for tick in range(9000):
                    clock = struct.pack('>d', tick / 30).hex()
                    for slot, peer in enumerate(sockets, 1):
                        peer.sendto(f"NGSTATE|1|{TOKEN}|{slot}|{tick}|{clock}|{clock}|{'b' * 64}".encode(), ('127.0.0.1', port))
                    for peer in sockets:
                        self.assertTrue(peer.recv(1024).startswith(b'NGGO|'), tick)
                parts = relay.journal_files(path)
                self.assertEqual(parts[0], path)
                self.assertEqual(len(parts), 3)
                self.assertLessEqual(sum(p.stat().st_size for p in parts), 1 << 20)
                rows, _ = relay_hitches.releases(path)
                self.assertEqual((rows[0][0], rows[-1][0]), (0, 8999))
                self.assertIn('NATIVE_GATE RELAY JOURNAL part=late1', ''.join(lines))
            finally:
                for peer in sockets:
                    peer.close()
                process.kill()
                process.wait(10)
                process.stdout.close()


if __name__ == '__main__':
    unittest.main()
