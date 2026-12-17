"""The continue's copy by runs (launcher/milestone.py one_player with _Source.span, fastsync-3): the copy it writes, the
players it keeps and takes out and its flight counts are those of the line by line copy (X4MP_COPY_RUNS=0), for the saves
of test_launcher_milestone and for lines placed where a run must end: an empty <connections> pair, a '<script id=' inside
a line, the walking figures' <vars>, CRLF line ends, a last line without a line end, and any block size (runs cut at
every block end). Synthetic saves only."""
import gzip
import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from test_launcher_milestone import save_text
from lockstep.launcher import milestone  # noqa: E402 (tests.test_launcher_milestone puts src on the path)

REST = ['0000000000069534', '000000000003ce11']
FOOT = ('<script id="314" name="X4LAN_UiReplay">\n<cue id="9" name="Avatar" state="waiting">\n<vars>\n'
        '<value name="$slot" type="integer" value="2"/>\n<value name="$walks" type="integer" value="1"/>\n'
        '<value name="$room" type="component" value="[0x78]"/>\n<value name="$body" type="integer" value="1"/>\n'
        '<value name="$polls" type="integer" value="3"/>\n<value name="$yaw" type="float" value="0.5"/>\n</vars>\n</cue>\n</script>\n')


def odd_lines(text):
    """save_text with the lines a run must stop before or around."""
    text = text.replace('<connection connection="clusters">\n',
                        '<connection connection="clusters">\n<extra/>\n<connections>\n</connections>\n', 1)
    text = text.replace('<info>\n', '<info>\n<note text="a" other="b"/><script id="900" name="X4LAN_UiReplay"/>\n', 1)
    return text.replace('</md>\n', FOOT + '</md>\n', 1)


class CopyRunsTests(unittest.TestCase):
    def setUp(self):
        self.root = Path(tempfile.mkdtemp())

    def copy(self, text, runs, block=None, keep=None, rest=REST, name='save'):
        save = self.root / f'{name}.xml.gz'
        save.write_bytes(gzip.compress(text.encode('utf-8')))
        out = self.root / f'{name}-{runs}-{block}.xml.gz'
        report = {}
        with mock.patch.dict(os.environ, {milestone.RUNS_SWITCH: '1' if runs else '0'}), \
                mock.patch.object(milestone, 'RUN_BLOCK', block or milestone.RUN_BLOCK):
            kept, removed = milestone.one_player(save, out, keep, rest, report)
        return gzip.decompress(out.read_bytes()), kept, removed, report

    def same(self, text, **kwargs):
        lines = self.copy(text, False, **kwargs)
        for block in (None, 5, 64, 300, 4096):
            with self.subTest(block=block):
                self.assertEqual(self.copy(text, True, block, **kwargs), lines)
        return lines

    def test_the_saves_of_the_continue_tests_copy_alike(self):
        shapes = [dict(players=2), dict(players=2, flying=True), dict(players=2, slot2_suit=True),
                  dict(players=2, p1_in_ship=False, p1_last='[0x69534]'), dict(players=1)]
        for shape in shapes:
            for rest in (REST, None):
                with self.subTest(shape=shape, rest=rest):
                    self.same(save_text(**shape), rest=rest)

    def test_a_flying_save_is_stopped_alike_and_the_counts_agree(self):
        copied, kept, removed, report = self.same(save_text(2, flying=True))
        self.assertEqual(kept, '0000000000069539')
        self.assertEqual(sorted(removed), ['0000000000160455'])
        self.assertGreater(report['effects'] + report['travel'] + report['boost'], 0)
        self.assertNotIn(b'travel="1"', copied)

    def tally(self, text, runs):
        save = self.root / 'tally.xml.gz'
        save.write_bytes(gzip.compress(text.encode('utf-8')))
        tally = {}
        with mock.patch.dict(os.environ, {milestone.RUNS_SWITCH: '1' if runs else '0'}):
            milestone.one_player(save, self.root / f'tally-{runs}.xml.gz', None, REST, {}, tally=tally)
        return tally

    def test_the_tally_counts_the_lines_and_those_copied_in_runs(self):
        text = save_text(2, flying=True)
        off, on = self.tally(text, False), self.tally(text, True)
        self.assertEqual(off['lines'], text.count('\n'))
        self.assertEqual(on['lines'], off['lines'])
        self.assertEqual(off['run_lines'], 0)                            # the switch off: nothing in runs
        self.assertGreater(on['run_lines'], 0)                           # on: it acted
        self.assertLess(on['run_lines'], on['lines'])

    def test_the_stage_row_names_each_switch_and_the_run_lines(self):
        row = milestone.stage_row(9.06, 12.345, True, False, {'lines': 900, 'run_lines': 0})
        self.assertEqual(row, 'continue: stages: reference scan 9.1 s (X4MP_SCAN_SPANS on), one-player copy 12.3 s '
                              '(X4MP_COPY_RUNS off: 0 of 900 lines copied in runs)')
        self.assertIn('X4MP_SCAN_SPANS off', milestone.stage_row(1, 2, False, True, {}))
        self.assertIn('X4MP_COPY_RUNS on: 0 of 0 lines', milestone.stage_row(1, 2, False, True, {}))

    def test_lines_a_run_ends_at_copy_alike(self):
        for shape in (dict(players=2), dict(players=2, flying=True)):
            with self.subTest(shape=shape):
                copied = self.same(odd_lines(save_text(**shape)))[0]
                self.assertNotIn(b'value="2"/>\n<value name="$walks" type="integer" value="1"', copied)   # figures_off ran

    def test_crlf_and_a_last_line_without_its_end_copy_alike(self):
        text = odd_lines(save_text(2, flying=True)).replace('\n', '\r\n')
        self.same(text)
        self.same(text.rstrip('\r\n'))

    def test_runs_switch_is_on_by_default(self):
        with mock.patch.dict(os.environ, {milestone.RUNS_SWITCH: '1'}):
            self.assertTrue(milestone.runs_on())
        with mock.patch.dict(os.environ, {milestone.RUNS_SWITCH: '0'}):
            self.assertFalse(milestone.runs_on())
        with mock.patch.dict(os.environ, {milestone.RUNS_SWITCH: ''}):
            self.assertTrue(milestone.runs_on())    # empty = unset
        with mock.patch.dict(os.environ, {}, clear=True):
            self.assertTrue(milestone.runs_on())    # on by default since the live OFF / ON pair

    def test_a_span_never_takes_an_edits_line(self):
        text = save_text(2, flying=True)
        save = self.root / 'e.xml.gz'
        save.write_bytes(gzip.compress(text.encode('utf-8')))
        import io
        lines = text.encode('utf-8').splitlines(keepends=True)
        source = milestone._Source(io.BytesIO(text.encode('utf-8')), 64)
        stack, got, number = [], [], 0
        while True:
            run, count = source.span(stack, set(), '0000000000069539', 3)
            if count:
                self.assertLessEqual(count, 3)
                self.assertEqual(run, b''.join(lines[number:number + count]))
                got.append(run)
                number += count
                continue
            line = source.line()
            if line is None:
                break
            self.assertEqual(line, lines[number])
            got.append(line)
            number += 1
            if line.lstrip().startswith(b'<component') and not line.rstrip().endswith(b'/>') \
                    and b'class="player"' not in line and b'class="engine"' not in line:
                stack.append(('x', None))
            elif line.lstrip().startswith(b'</component>') and stack:
                stack.pop()
        self.assertEqual(b''.join(got), text.encode('utf-8'))


if __name__ == '__main__':
    unittest.main()
