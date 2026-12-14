"""tools/dev/desync_explain.py on synthetic logs shaped as the playtest game 134224's first split (its journal replay's rows)."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools' / 'dev'))
import desync_explain  # noqa: E402

COMMON = [
    '[X4LAN] NATIVE_GATE SYNCVIEW_OUT first=4842 compared=4842 mismatches=1 diverged=false digests=1:aa,2:bb',
    '[X4LAN] NATIVE_GATE DIGEST_PARTS tick=4841 sample=11 pilot=22 identity=33 rid=44 navmesh=55 input=66 world=77 hash=88',
    '[X4LAN] NATIVE_GATE RUNTIME_IDS_CALLER tick=50 phase=play thread=moveworker route=shared count=1 frames=caab18 cue=PerformPath_Pod_Arrival key=29a7ee55',
]
PC1 = COMMON + [
    '[X4LAN] NATIVE_GATE DIGEST_PARTS tick=4842 sample=11 pilot=22 identity=33 rid=9cb8 navmesh=55 input=66 world=77 hash=eff2',
    '[X4LAN] NATIVE_GATE RUNTIME_IDS_ROW index=1 tick=4841 next=00000000001a9b82 count=1 first=0 last=0 threads=1/0/0 seq=0 sum=0 keys=29a7ee55:1',
    '[X4LAN] NATIVE_GATE RUNTIME_IDS_ROW index=2 tick=4842 next=00000000001a9ba6 count=0 first=0 last=0 threads=0/0/0 seq=0 sum=0 keys=',
    '[X4LAN] NATIVE_GATE CHARACTER_PLAY_ROW index=1 tick=4841 mode=sync ordinal=0 pair=0 character=0 motion=0 before=rr loaded=-- load_us=0 result=1 caller=0 seed=0 exit=0 draws=0 level=11 scope=0 from=0 npc=8010eb836266bcde',
    '[X4LAN] NATIVE_GATE BODY_CLOCK_ROW index=1 tick=4786 id=8010eb836266bcde ask=elapsed motion=00000030 value=0.0417 bits=3fa5555555558000',
    '[X4LAN] NATIVE_GATE BODY_CLOCK_ROW index=2 tick=4841 id=8010eb836266bcde ask=active motion=00000030 value=0',
    '[X4LAN] NATIVE_GATE DESYNC_RENDER first=4842 fps=240 eff_fps=144 x4_limit=0 pacing=front refresh=144 focused=1 background=30',
]
PC2 = COMMON + [
    '[X4LAN] NATIVE_GATE DIGEST_PARTS tick=4842 sample=11 pilot=22 identity=33 rid=f010 navmesh=55 input=66 world=77 hash=c7b7',
    '[X4LAN] NATIVE_GATE RUNTIME_IDS_ROW index=1 tick=4841 next=00000000001a9b7d count=0 first=0 last=0 threads=0/0/0 seq=0 sum=0 keys=',
    '[X4LAN] NATIVE_GATE RUNTIME_IDS_ROW index=2 tick=4842 next=00000000001a9ba6 count=1 first=0 last=0 threads=1/0/0 seq=0 sum=0 keys=29a7ee55:1',
    '[X4LAN] NATIVE_GATE CHARACTER_PLAY_ROW index=1 tick=4842 mode=sync ordinal=0 pair=0 character=0 motion=0 before=rr loaded=-- load_us=0 result=1 caller=0 seed=0 exit=0 draws=0 level=11 scope=0 from=0 npc=8010eb836266bcde',
    '[X4LAN] NATIVE_GATE BODY_CLOCK_ROW index=1 tick=4786 id=8010eb836266bcde ask=elapsed motion=b4000030 value=0.0417 bits=3fa5555560000000',
    '[X4LAN] NATIVE_GATE BODY_CLOCK_ROW index=2 tick=4841 id=8010eb836266bcde ask=active motion=b4000030 value=1',
    '[X4LAN] NATIVE_GATE DESYNC_RENDER first=4842 fps=240 eff_fps=30 x4_limit=0 pacing=front refresh=60 focused=0 background=30',
]


class ExplainTests(unittest.TestCase):
    def test_the_playtest_split_is_named(self):
        with tempfile.TemporaryDirectory() as d:
            for name, rows in (('pc1', PC1), ('pc2', PC2)):
                (Path(d) / name).mkdir()
                (Path(d) / name / 'engine-output.log').write_text('\n'.join(rows) + '\n', encoding='utf-8')
            text = desync_explain.explain(Path(d) / 'pc1', Path(d) / 'pc2')
        self.assertIn("the relay's first differing step: 4842", text)
        self.assertIn('first step with a differing digest in both logs: 4842; parts: rid', text)
        self.assertIn('step 4841: only PC 1 made PerformPath_Pod_Arrival x1', text)
        self.assertIn('8010eb836266bcde at 4841: PC 1 (4841, 1) PC 2 (4842, 1)', text)
        self.assertIn('4786 8010eb836266bcde motion 000030: PC 1 clock, PC 2 X4', text)   # the motion's own byte is left out
        self.assertIn('PC 2: 240 fps (effective 30), window in the background', text)
        self.assertIn("likely cause: person 8010eb836266bcde's animation (motion 000030) was answered by X4's own camera-dependent "
                      'control on PC 2 from step 4786', text)

    def test_hash_only_then_parts(self):
        # dr1/dr2's forced desync (native_gate_test_desync): the first step differs in the hash alone (the test's tag), the
        # parts a step later (the world change it signals on PC 2)
        rows = lambda rid, h1, h2: [
            '[X4LAN] NATIVE_GATE SYNCVIEW_OUT first=1500 compared=1525 mismatches=26 diverged=true digests=1:aa,2:bb',
            '[X4LAN] NATIVE_GATE DIGEST_PARTS tick=1500 sample=11 pilot=22 rid=44 hash=%s' % h1,
            '[X4LAN] NATIVE_GATE DIGEST_PARTS tick=1501 sample=11 pilot=22 rid=%s hash=%s' % (rid, h2)]
        with tempfile.TemporaryDirectory() as d:
            for name, lines in (('pc1', rows('44', 'a1', 'a2')), ('pc2', rows('45', 'b1', 'b2'))):
                (Path(d) / name).mkdir()
                (Path(d) / name / 'engine-output.log').write_text('\n'.join(lines) + '\n', encoding='utf-8')
            text = desync_explain.explain(Path(d) / 'pc1', Path(d) / 'pc2')
        self.assertIn('first step with a differing digest in both logs: 1500; parts: (the hash only)', text)
        self.assertIn('first step whose parts differ: 1501; parts: rid', text)
        self.assertIn('shared runtime IDs:', text)

    def test_same_work_later_on_the_other_pc(self):
        # shaped as the elevator take d7b (9 Dec): PC 2 started an NPC ship's default orders at 4322/4323, PC 1 the same
        # at 4324/4325; the rid part parted at 4323 and was equal again at 4352
        caller = '[X4LAN] NATIVE_GATE RUNTIME_IDS_CALLER tick=50 phase=play thread=moveworker route=shared count=1 frames=caab18 cue=%s key=%s'
        row = '[X4LAN] NATIVE_GATE RUNTIME_IDS_ROW index=%d tick=%d next=0 count=1 first=0 last=0 threads=1/0/0 seq=0 sum=0 keys=%s'
        parts = '[X4LAN] NATIVE_GATE DIGEST_PARTS tick=%d sample=11 rid=%s hash=%s'
        common = [caller % ('ai.order.restock.subordinates', 'c4c16ed3'), caller % ('ai.order.trade.routine', '151f638d'),
                  parts % (4322, '44', '01'), parts % (4352, '99', '02')]
        early = common + [row % (1, 4322, 'c4c16ed3:1'), row % (2, 4323, '151f638d:1'), parts % (4323, '55', 'a3')]
        late = common + [row % (1, 4324, 'c4c16ed3:1'), row % (2, 4325, '151f638d:1'), parts % (4323, '66', 'b3')]
        with tempfile.TemporaryDirectory() as d:
            for name, lines in (('pc1', late), ('pc2', early)):
                (Path(d) / name).mkdir()
                (Path(d) / name / 'engine-output.log').write_text('\n'.join(lines) + '\n', encoding='utf-8')
            text = desync_explain.explain(Path(d) / 'pc1', Path(d) / 'pc2')
        self.assertIn('first step with a differing digest in both logs: 4323; parts: rid', text)
        self.assertIn('step 4322: only PC 1 made -; only PC 2 made ai.order.restock.subordinates x1', text)
        self.assertIn('the same on PC 1 2 steps later: ai.order.restock.subordinates', text)
        self.assertIn('rid part equal again at step 4352', text)
        self.assertIn('likely cause: the same shared work ran on both PCs, on PC 1 2 step(s) later', text)
        self.assertNotIn('not on PC 1 within 60 steps', text)

    def test_one_sided_work_is_not_a_shift(self):
        caller = '[X4LAN] NATIVE_GATE RUNTIME_IDS_CALLER tick=50 phase=play thread=moveworker route=shared count=1 frames=caab18 cue=LastSpeak_Update key=0badf00d'
        lines = lambda keys, rid: [caller, f'[X4LAN] NATIVE_GATE RUNTIME_IDS_ROW index=1 tick=100 next=0 count=1 first=0 last=0 threads=1/0/0 seq=0 sum=0 keys={keys}',
                                   f'[X4LAN] NATIVE_GATE DIGEST_PARTS tick=100 sample=11 rid={rid} hash={rid}']
        with tempfile.TemporaryDirectory() as d:
            for name, rows in (('pc1', lines('0badf00d:2', '44')), ('pc2', lines('', '45'))):
                (Path(d) / name).mkdir()
                (Path(d) / name / 'engine-output.log').write_text('\n'.join(rows) + '\n', encoding='utf-8')
            text = desync_explain.explain(Path(d) / 'pc1', Path(d) / 'pc2')
        self.assertIn('not on PC 2 within 60 steps: LastSpeak_Update', text)
        self.assertIn('likely cause: not named by these rows', text)

    def test_no_rows(self):
        with tempfile.TemporaryDirectory() as d:
            for name in ('pc1', 'pc2'):
                (Path(d) / name).mkdir()
                (Path(d) / name / 'engine-output.log').write_text('nothing\n', encoding='utf-8')
            text = desync_explain.explain(Path(d) / 'pc1', Path(d) / 'pc2')
        self.assertIn('not in these logs', text)
        self.assertIn('likely cause: not named by these rows', text)


if __name__ == '__main__':
    unittest.main()
