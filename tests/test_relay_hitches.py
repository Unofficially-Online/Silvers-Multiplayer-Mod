"""The relay's hitches (docs/NETPLAY.md "Hitches"): its report while a journaled game runs is a light checkpoint whose
cost does not grow with the game, the full report is written at the end (also on SIGTERM), and the HITCH and PACE rows
name who held the steps. Synthetic: no X4; a relay process on loopback for the end-of-game writes."""
import json
import os
from pathlib import Path
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/dev'))
import native_gate_relay as relay  # noqa: E402
import native_gate_adaptive as adaptive  # noqa: E402
TOKEN = 'a'*32
STEP = 1/30


def fill(barrier, ticks, clients=3, first_mismatch=None):
    """A barrier that released `ticks` ticks of three slots (states, release times, arrivals), as a long game leaves it."""
    for tick in range(ticks):
        rows = {}
        for slot in range(1, clients+1):
            digest = ('c' if first_mismatch is not None and tick >= first_mismatch and slot == 2 else 'b')*64
            rows[slot] = {'game': tick/30, 'real': tick/30, 'digest': digest, 'blob': '4d01'+'00'*20, 'epoch': 1}
        barrier.states[tick] = rows
        barrier.released_at[tick] = 100+tick*STEP
        barrier.slot_arrivals[tick] = {slot: 100+tick*STEP-0.01*slot for slot in range(1, clients+1)}
    barrier.released = ticks-1
    if first_mismatch is not None:
        barrier.mismatches = list(range(first_mismatch, ticks))
        barrier.mismatch_slots = {tick: [2] for tick in barrier.mismatches}
    return barrier


class LightCheckpointTests(unittest.TestCase):
    def test_light_checkpoint_size_does_not_grow_with_the_game(self):
        short = fill(relay.Barrier(TOKEN, clients=3, tick_hz=30, lookahead=1), 600)
        long = fill(relay.Barrier(TOKEN, clients=3, tick_hz=30, lookahead=1), 30000)
        light_short, light_long = (len(json.dumps(b.summary(light=True), indent=2)) for b in (short, long))
        self.assertLess(abs(light_long-light_short), 200)          # only the numbers' widths differ
        full = json.dumps(long.summary(), indent=2)
        self.assertGreater(len(full), 100*light_long)
        saved = long.summary(light=True)
        self.assertTrue(saved['checkpoint']['light'])
        self.assertEqual(saved['checkpoint']['released'], 29999)
        self.assertEqual(saved['common_tick_count'], 30000)
        self.assertEqual(sorted(saved['states']), [29997, 29998, 29999])
        for heavy in ('common_ticks', 'released_at', 'arrived'):
            self.assertNotIn(heavy, saved)
        self.assertEqual(long.summary()['common_tick_count'], 30000)

    def test_light_counts_follow_the_game(self):
        """The light checkpoint's counts are kept as the game goes on (each settled tick counted once): equal to the
        full report's at every checkpoint, a tick with a missing slot not common."""
        b = fill(adaptive.AdaptiveBarrier(TOKEN, clients=3, kmax=8, tick_hz=30), 1000)
        b.meta = {tick: (None if tick % 7 == 0 else tick-2, 1, 0) for tick in range(1000)}
        for upto in (1000, 1500, 2600):
            for tick in range(len(b.states), upto):
                b.states[tick] = {1: {}, 2: {}} if tick % 11 == 0 else {1: {}, 2: {}, 3: {}}
                b.meta[tick] = (None if tick % 7 == 0 else tick-2, 1, 0)
            b.released = upto-1
            light, full = b.summary(light=True), b.summary()
            self.assertEqual(light['common_tick_count'], full['common_tick_count'])
            self.assertEqual(light['adaptive']['gap_permits'], full['adaptive']['gap_permits'])
        self.assertEqual(full['common_tick_count'], 1000 + sum(1 for t in range(1000, 2600) if t % 11))

    def test_light_checkpoint_keeps_the_first_desync(self):
        """A report sent during the game still shows the digests where the game split (fetch_reports digest_parts)."""
        b = fill(relay.Barrier(TOKEN, clients=3, tick_hz=30, lookahead=1, observe=True), 5000, first_mismatch=1200)
        saved = b.summary(light=True)
        self.assertEqual(saved['first_digest_mismatch'], 1200)
        self.assertEqual(saved['verdict'], 'diverged')
        self.assertTrue(set(range(1197, 1204)) <= set(saved['states']))
        self.assertNotEqual(saved['states'][1200][1]['digest'], saved['states'][1200][2]['digest'])

    def test_adaptive_light_checkpoint_leaves_out_the_permits(self):
        b = fill(adaptive.AdaptiveBarrier(TOKEN, clients=3, kmax=8, tick_hz=30), 2000)
        b.meta = {tick: (tick-2, 1, 0) for tick in range(2000)}
        self.assertNotIn('permits', b.summary(light=True))
        self.assertIn('adaptive', b.summary(light=True))
        self.assertEqual(len(b.summary()['permits']), 2000)

    def test_drop_barrier_light(self):
        b = fill(relay.DropBarrier(TOKEN, clients=3, tick_hz=30, lookahead=1, stall_drop_ms=15000), 100)
        saved = b.summary(light=True)
        self.assertIn('drop', saved)
        self.assertNotIn('released_at', saved)


class PaceWatchTests(unittest.TestCase):
    def feed_steady(self, watch, start, ticks, t0, late=None):
        """`ticks` steps a frame apart from t0; late: {slot: extra seconds} for the first of them."""
        t = t0
        for tick in range(start, start+ticks):
            t += STEP
            arrived = {1: t-0.004, 2: t-0.002, 3: t-0.001}
            watch.feed(tick, t, arrived)
        return t

    def test_every_slot_late_is_a_pause_on_every_pc(self):
        """The 10-minute save of 3 Dec (tick 18000): every PC stops ~3 s at the same tick, the host a little longer."""
        watch = relay.PaceWatch(30)
        t = self.feed_steady(watch, 0, 10, 100.0)
        watch.feed(10, t+3.48, {3: t+3.11, 2: t+3.21, 1: t+3.48})
        rows = watch.take_notices()
        self.assertEqual(rows, ['NATIVE_GATE HITCH tick=10 gap_ms=3480 kind=every held_by=1,2,3 late=1:+3480,2:+3210,3:+3110'])

    def test_one_slot_late_names_it(self):
        watch = relay.PaceWatch(30)
        t = self.feed_steady(watch, 0, 10, 100.0)
        watch.feed(10, t+2.29, {2: t+0.02, 3: t+0.04, 1: t+2.29})
        [row] = watch.take_notices()
        self.assertIn('kind=slot held_by=1 ', row)

    def test_relay_busy_is_the_relays_own(self):
        """3 Dec 21:21:35: the report write held every report 4.2 s; they were all read at once after it."""
        watch = relay.PaceWatch(30)
        t = self.feed_steady(watch, 0, 10, 100.0)
        watch.note_busy(t+0.001, t+4.18)
        watch.feed(10, t+4.19, {3: t+4.189, 2: t+4.1895, 1: t+4.19})
        [row] = watch.take_notices()
        self.assertIn('kind=relay', row)
        # Without a timed span, reports read within 5 ms of each other after the gap say the same.
        watch = relay.PaceWatch(30)
        t = self.feed_steady(watch, 0, 10, 100.0)
        watch.feed(10, t+1.0, {3: t+0.9995, 2: t+0.9998, 1: t+1.0})
        self.assertIn('kind=relay', watch.take_notices()[0])

    def test_two_slots_read_together_are_the_relay(self):
        """3 Dec 21:17:35: slot 1's report was in before the gap; slots 2 and 3 were read within 1 ms after 3.6 s."""
        watch = relay.PaceWatch(30)
        t = self.feed_steady(watch, 0, 10, 100.0)
        watch.feed(10, t+3.596, {1: t-0.002, 2: t+3.5955, 3: t+3.596})
        self.assertIn('kind=relay held_by=3,2 ', watch.take_notices()[0])

    def test_hold_and_drop(self):
        watch = relay.PaceWatch(30)
        t = self.feed_steady(watch, 0, 10, 100.0)
        watch.feed(10, t+3.0, {1: t+0.03, 2: t+0.02, 3: t+0.05})        # the start hold: every report in, held 3 s
        self.assertIn('kind=hold held_by=- ', watch.take_notices()[0])
        t = self.feed_steady(watch, 11, 5, t+3.0)
        watch.feed(16, t+15.0, {1: t+0.03, 3: t+0.02})                  # slot 2 stopped answering: dropped after 15 s
        self.assertIn('kind=drop held_by=2 late=1:+30,2:+15000,3:+20', watch.take_notices()[0])

    def test_the_shares_of_the_last_seconds_for_the_players_panel(self):
        watch = relay.PaceWatch(30)
        self.assertEqual(watch.shares(100.0), {})
        t = self.feed_steady(watch, 0, 60, 100.0)
        self.assertEqual(watch.shares(t), {1: 0, 2: 0, 3: 0})
        for tick in range(60, 260):                                    # slot 3 takes 50 ms a step, the others 25: 10 s
            t += 0.05
            watch.feed(tick, t, {1: t-0.03, 2: t-0.025, 3: t})
        shares = watch.shares(t)
        self.assertEqual((shares[1], shares[2]), (0, 0))
        self.assertTrue(490 <= shares[3] <= 510, shares)              # half of the last 5 s was waiting for slot 3
        t = self.feed_steady(watch, 260, 200, t)                       # 6.6 s later it is over
        self.assertEqual(watch.shares(t), {1: 0, 2: 0, 3: 0})
        # a step that is late now: whose report is missing holds it; nobody when no report has come
        self.assertEqual(watch.shares(t+2.5, arrived={1: t, 3: t}), {1: 0, 2: 500, 3: 0})
        self.assertEqual(watch.shares(t+2.5, arrived={}), {1: 0, 2: 0, 3: 0})
        self.assertEqual(watch.shares(t+60, arrived={1: t, 3: t})[2], 1000)
        self.assertEqual(len(watch.recent), 0)

    def test_pace_row_names_the_slow_slot(self):
        """3 Dec 21:26: slot 3's X4 needed 46-54 ms a step; the others waited for it in most releases."""
        watch = relay.PaceWatch(30, pace_s=10)
        t = 100.0
        for tick in range(400):
            t += 0.05
            watch.feed(tick, t, {1: t-0.03, 2: t-0.025, 3: t})
        rows = watch.take_notices()
        self.assertTrue(rows and rows[0].startswith('NATIVE_GATE PACE ticks='))
        fields = dict(part.split('=', 1) for part in rows[0].split()[2:])
        self.assertAlmostEqual(float(fields['steps_per_s']), 20.0, delta=0.3)
        self.assertEqual(fields['p50_ms'], '50.0')
        held = dict(item.split(':') for item in fields['held'].split(','))
        self.assertEqual(list(held), ['3'])
        self.assertEqual(held['3'].split('/')[1], fields['ticks'])   # every release of the window waited for slot 3


def send_state(sock, port, slot, tick, blob=''):
    clock = struct.pack('>d', tick/60).hex()
    sock.sendto(f'NGSTATE|3|{TOKEN}|{slot}|{tick}|{clock}|{clock}|'.encode()+b'0'*64+f'|2|{blob}'.encode(), ('127.0.0.1', port))


class RelayEndTests(unittest.TestCase):
    def run_relay(self, directory, ticks):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as reservation:
            reservation.bind(('127.0.0.1', 0))
            port = reservation.getsockname()[1]
        report, journal = Path(directory)/'report.json', Path(directory)/'inputs.jsonl'
        process = subprocess.Popen([sys.executable, str(ROOT/'tools/dev/native_gate_relay.py'), '--port', str(port), '--token', TOKEN,
                                    '--hold-tick', '99', '--ticks', str(ticks), '--report', str(report), '--input-journal', str(journal)],
                                   stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        self.assertEqual(process.stdout.readline().strip(), 'NATIVE_GATE RELAY READY')
        return process, port, report

    def play(self, port, ticks):
        sockets = []
        for _ in (1, 2):
            peer = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            peer.bind(('127.0.0.1', 0))
            peer.settimeout(5)
            sockets.append(peer)
        for tick in range(ticks):
            for slot, peer in enumerate(sockets, 1):
                send_state(peer, port, slot, tick)
            for peer in sockets:
                peer.recv(1024)
        return sockets

    @unittest.skipIf(os.name == 'nt', 'SIGTERM reaches a Python handler on POSIX only (the master runs on Linux)')
    def test_sigterm_writes_the_full_report(self):
        """The master ends a relay with SIGTERM (relays.py stop): the journaled game's full report is written then."""
        with tempfile.TemporaryDirectory() as directory:
            process, port, report = self.run_relay(directory, 100)
            sockets = []
            try:
                sockets = self.play(port, 5)
                self.assertTrue(json.loads(report.read_text())['checkpoint']['light'])
                process.send_signal(signal.SIGTERM)
                process.communicate(timeout=10)
                saved = json.loads(report.read_text())
                self.assertNotIn('checkpoint', saved)
                self.assertEqual(saved['common_ticks'], [0, 1, 2, 3, 4])
                self.assertEqual(sorted(saved['released_at']), ['0', '1', '2', '3', '4'])
            finally:
                for peer in sockets:
                    peer.close()
                if process.poll() is None:
                    process.kill()
                    process.communicate(timeout=5)

    def test_slow_release_is_a_hitch_row(self):
        """A client that answers 0.6 s late is a HITCH row in the relay's log, naming it."""
        with tempfile.TemporaryDirectory() as directory:
            process, port, report = self.run_relay(directory, 3)
            lines = []
            reader = threading.Thread(target=lambda: lines.extend(line.strip() for line in process.stdout), daemon=True)
            reader.start()
            sockets = []
            try:
                sockets = self.play(port, 2)
                send_state(sockets[0], port, 1, 2)
                time.sleep(0.6)
                send_state(sockets[1], port, 2, 2)
                for peer in sockets:
                    peer.recv(1024)
                for slot, peer in enumerate(sockets, 1):   # the last tick (--ticks 3): every client is stopped
                    send_state(peer, port, slot, 3)
                for peer in sockets:
                    self.assertTrue(peer.recv(1024).startswith(b'NGSTOP|3|'))
                deadline = time.monotonic()+10
                while time.monotonic() < deadline and not any('done=True' in line for line in list(lines)):
                    time.sleep(0.05)
                hitches = [line for line in lines if line.startswith('NATIVE_GATE HITCH')]
                self.assertEqual(len(hitches), 1, lines)
                self.assertIn('tick=2 ', hitches[0])
                self.assertIn('kind=slot held_by=2 ', hitches[0])
                for _ in range(50):   # the end: the full report, not a checkpoint
                    saved = json.loads(report.read_text())
                    if saved.get('verdict') == 'pass':
                        break
                    time.sleep(0.1)
                self.assertNotIn('checkpoint', saved)
                self.assertEqual(saved['common_ticks'], [0, 1, 2, 3])
            finally:
                for peer in sockets:
                    peer.close()
                process.terminate()
                process.communicate(timeout=5)


if __name__ == '__main__':
    unittest.main()
