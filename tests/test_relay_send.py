"""A send the operating system refuses never ends the relay (native_gate_relay.SendGuard; 13 Dec: WinError 10055 in
deliver() ended a 3-player game). Synthetic: fake sockets, no X4, no network."""
import contextlib
import errno
import io
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/dev'))
import native_gate_relay as relay  # noqa: E402

TOKEN = 'a'*32
P1, P2 = ('127.0.0.1', 10001), ('127.0.0.1', 10002)


def refused():
    """The refusal of 13 Dec: WSAENOBUFS on Windows, ENOBUFS elsewhere."""
    if sys.platform == 'win32':
        return OSError(0, 'no buffer space', None, 10055)
    return OSError(errno.ENOBUFS, 'no buffer space')


class Sock:
    def __init__(self, refuse=lambda dest, n: False):
        self.refuse, self.calls, self.sent = refuse, {}, []

    def sendto(self, packet, dest):
        n = self.calls[dest] = self.calls.get(dest, 0)+1
        if self.refuse(dest, n):
            raise refused()
        self.sent.append((dest, packet))


class SendGuardTests(unittest.TestCase):
    def guard(self, sock):
        rows, sleeps = [], []
        guard = relay.SendGuard(sock, {P1: 1, P2: 2}.get, sleep=sleeps.append, out=lambda row, flush: rows.append(row))
        return guard, rows, sleeps

    def test_a_short_refusal_is_retried_and_nothing_is_lost(self):
        sock = Sock(lambda dest, n: dest == P2 and n <= 2)
        guard, rows, sleeps = self.guard(sock)
        self.assertTrue(guard.send(b'x', P2, 7))
        self.assertEqual((guard.refused, rows, sock.sent), (0, [], [(P2, b'x')]))
        self.assertEqual(sleeps, [relay.SEND_RETRY_S]*2)

    def test_a_burst_is_counted_logged_once_and_the_other_client_still_served(self):
        sock = Sock(lambda dest, n: dest == P2 and n <= 1+relay.SEND_RETRIES+4)   # the first datagram and 4 more lost
        guard, rows, sleeps = self.guard(sock)
        for tick in range(10, 16):
            self.assertTrue(guard.send(b'p1', P1, tick))
            guard.send(b'p2', P2, tick)
        code = 10055 if sys.platform == 'win32' else errno.ENOBUFS
        self.assertEqual(guard.refused, 5)
        self.assertEqual(rows, [f'NATIVE_GATE RELAY SEND_REFUSED err={code} dest=2 n=1 tick=10 burst=begin',
                                f'NATIVE_GATE RELAY SEND_REFUSED err={code} dest=2 n=5 tick=15 burst=end'])
        self.assertEqual(len(sleeps), relay.SEND_RETRIES)       # only the burst's first datagram waited
        self.assertEqual([d for d, _ in sock.sent].count(P1), 6)
        self.assertEqual(sock.sent[-1], (P2, b'p2'))
        self.assertFalse(any('127.0.0.1' in row for row in rows))

    def test_a_reset_stays_silent(self):
        class Reset(Sock):
            def sendto(self, packet, dest): raise ConnectionResetError(10054, 'reset')
        guard, rows, _ = self.guard(Reset())
        self.assertFalse(guard.send(b'x', P1, 1))
        self.assertEqual((guard.refused, rows), (0, []))


class ReceiveGuardTests(unittest.TestCase):
    def test_transient_burst_ends_on_success_and_other_errors_still_stop(self):
        out = mock.Mock()
        guard = relay.RecvGuard(out)
        for tick in (3, 4):
            self.assertFalse(guard.failed(refused(), tick))
        self.assertEqual(out.call_count, 1)
        self.assertIn('burst=begin', out.call_args.args[0])
        guard.ok(5)
        guard.ok(6)
        self.assertEqual(out.call_count, 2)
        self.assertIn('n=2 tick=5 burst=end', out.call_args.args[0])
        self.assertTrue(guard.failed(OSError(errno.EBADF, 'closed'), 7))
        self.assertEqual(guard.refused, 2)

    def test_datagram_faults_keep_a_count_without_flooding_the_log(self):
        out = mock.Mock()
        errors = relay.PacketErrors(out)
        for tick in range(100):
            try:
                raise ValueError('synthetic datagram')
            except ValueError as error:
                errors.note(error, tick)
        self.assertEqual(out.call_count, 2)
        self.assertIn('ValueError: synthetic datagram', out.call_args_list[0].args[0])
        self.assertIn('tick=99 n=100', out.call_args.args[0])

    def test_closed_log_counts_both_writes_and_flushes(self):
        stream = mock.Mock(wraps=io.StringIO())
        out = relay.SafeOut(stream)
        out.write('first')
        self.assertEqual(stream.getvalue(), 'first')
        stream.close()
        stream.flush.side_effect = OSError(errno.ENOSPC, 'full')
        self.assertEqual(out.write('second'), 6)
        out.flush()
        self.assertEqual(out.lost, 2)


class MainLoopTests(unittest.TestCase):
    def test_the_relay_plays_on_while_one_client_refuses_every_send(self):
        def packet(slot, tick):
            bits = struct.pack('>d', 20+tick/60).hex()
            return (f'NGSTATE|1|{TOKEN}|{slot}|{tick}|{bits}|{bits}|{"b"*64}'.encode(), P1 if slot == 1 else P2)

        class FakeSocket(Sock):
            def __init__(self):
                super().__init__(lambda dest, n: dest == P2)
                self.inputs = iter([packet(slot, tick) for tick in range(4) for slot in (1, 2)])
            def bind(self, address): pass
            def settimeout(self, value): pass
            def recvfrom(self, size): return next(self.inputs)
            def close(self): pass
        fake = FakeSocket()
        with tempfile.TemporaryDirectory() as d:
            argv = ['relay', '--port', '1', '--token', TOKEN, '--ticks', '3', '--hold-tick', '99',
                    '--report', str(Path(d)/'r.json')]
            out = io.StringIO()
            with mock.patch('sys.argv', argv), mock.patch.object(relay.socket, 'socket', return_value=fake), \
                    mock.patch.object(relay.time, 'sleep'), contextlib.redirect_stdout(out):
                with self.assertRaises(StopIteration): relay.main()   # the inputs ran out: no OSError ended it
        text = out.getvalue()
        self.assertIn('NATIVE_GATE RELAY SEND_REFUSED err=', text)
        self.assertEqual(text.count('SEND_REFUSED'), 1)            # one row for the whole burst
        self.assertIn('done=True', text)                          # the game reached its end
        self.assertGreaterEqual([d for d, _ in fake.sent].count(P1), 3)
        self.assertNotIn(P2, [d for d, _ in fake.sent])


if __name__ == '__main__':
    unittest.main()
