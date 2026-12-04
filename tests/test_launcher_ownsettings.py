"""The player's own X4 settings copied into the multiplayer profile (ownsettings.py, profile.prepare(own=...)).
Synthetic profiles only: no real user file is read."""
import json
import os
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock
from xml.etree import ElementTree

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'src'))

from lockstep.launcher import lobby, ownsettings, profile  # noqa: E402

OWN_CONFIG = '''<?xml version="1.0" encoding="UTF-8"?>
<root>
  <fullscreen>true</fullscreen>
  <borderless>false</borderless>
  <res_width>2560</res_width>
  <res_height>1440</res_height>
  <vsync>true</vsync>
  <frameratetarget>144</frameratetarget>
  <gamma>1.2</gamma>
  <fov>1.1</fov>
  <hudscale>1.25</hudscale>
  <volumemusic>0.3</volumemusic>
  <subtitles>true</subtitles>
  <persistentmousesteering>true</persistentmousesteering>
  <autosave>true</autosave>
  <uisafemode>true</uisafemode>
  <lodfactor>0.25</lodfactor>
  <effectdistance>0.3</effectdistance>
  <trafficdensity>0.1</trafficdensity>
  <autoroll>false</autoroll>
  <aimassist>0</aimassist>
  <nosound>true</nosound>
  <gamespeed>3</gamespeed>
  <configversion>4</configversion>
</root>
'''
OWN_INPUTMAP = '''<?xml version="1.0" encoding="UTF-8"?>
<inputmap version="196">
  <config>
    <param name="invert_steering_pitch" value="true"/>
    <param name="sensitivity_fp_mouse_yaw" value="0.80"/>
    <param name="deadzone" value="20"/>
  </config>
  <action id="INPUT_ACTION_TOGGLEMOUSESTEERING" source="INPUT_SOURCE_KEYBOARD" code="INPUT_KEYCODE_F9"/>
  <range id="INPUT_RANGE_STEERING_PITCH" source="INPUT_SOURCE_JOYAXES" code="INPUT_JOYAXIS_Y_NEG" sgn="1"/>
</inputmap>
'''


def values(path):
    return {el.tag: el.text for el in ElementTree.parse(path).getroot()}


class OwnSettingsTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.own = self.tmp / 'own' / '987654321'
        self.own.mkdir(parents=True)
        (self.own / 'config.xml').write_text(OWN_CONFIG, encoding='utf-8')
        (self.own / 'inputmap.xml').write_text(OWN_INPUTMAP, encoding='utf-8')
        (self.own / 'userdata.xml').write_text('<root><unlock>1</unlock></root>', encoding='utf-8')
        self.root = self.tmp / 'profiles'
        self.root.mkdir()
        env = mock.patch.dict(os.environ, {}, clear=False)
        env.start()
        self.addCleanup(env.stop)
        for key in ('X4LS_OWN_SETTINGS', 'X4LS_OWN_PROFILE'):
            os.environ.pop(key, None)

    def tearDown(self):
        profile.remove_tree(self.tmp)

    def prepare(self, **kw):
        return profile.prepare(profile.PROFILES[0], ['x4_lan_lab'], 1280, 720, root=self.root, own=self.own, **kw)

    def snapshot(self):
        return {p.name: p.read_bytes() for p in self.own.iterdir()}, {p.name: p.stat().st_mtime for p in self.own.iterdir()}

    def test_display_graphics_sound_and_controls_come_over(self):
        path = self.prepare()
        got = values(path / 'config.xml')
        for key, value in (('fullscreen', 'true'), ('res_width', '2560'), ('res_height', '1440'), ('vsync', 'true'),
                           ('frameratetarget', '144'), ('gamma', '1.2'), ('fov', '1.1'), ('hudscale', '1.25'),
                           ('volumemusic', '0.3'), ('subtitles', 'true'), ('persistentmousesteering', 'true')):
            self.assertEqual(got[key], value, key)
        self.assertEqual((path / 'inputmap.xml').read_bytes(), (self.own / 'inputmap.xml').read_bytes())
        self.assertFalse((path / 'userdata.xml').exists())          # unlocks and progress stay the player's
        self.assertIn('config.xml', profile.last_note)
        self.assertIn('inputmap.xml (own profile)', profile.last_note)
        self.assertNotIn('987654321', profile.last_note)            # the lobby log reaches the server: no profile id
        self.assertNotIn(str(self.tmp), profile.last_note)

    def test_session_settings_stay_the_sessions(self):
        got = values(self.prepare() / 'config.xml')
        self.assertEqual(got['autosave'], 'false')
        self.assertEqual(got['uisafemode'], 'false')
        self.assertEqual(got['lodfactor'], '0.25')                 # drawn detail only: the player's own
        for key in ('effectdistance', 'trafficdensity', 'autoroll', 'aimassist', 'nosound', 'gamespeed', 'configversion'):
            self.assertNotIn(key, got, key)
        self.assertTrue(ownsettings.SESSION_CONFIG.isdisjoint({'res_width', 'fullscreen', 'fov', 'hudscale'}))

    def test_client_config_still_wins(self):
        path = profile.prepare(profile.PROFILES[0], ['x'], root=self.root, own=self.own, settings=[('gamma', '0.9')])
        self.assertEqual(values(path / 'config.xml')['gamma'], '0.9')

    def test_own_profile_is_only_read(self):
        before = self.snapshot()
        self.prepare()
        self.prepare()
        self.assertEqual(self.snapshot(), before)

    def play_and_change(self, path, config_edits=(), inputmap=None, extra=''):
        """What a multiplayer game leaves: X4 rewrites config.xml (numbers as X4 writes them, settings the import did
        not write filled in), the player's edits in X4's options."""
        config = (path / 'config.xml').read_text(encoding='utf-8').replace('<volumemusic>0.3<', '<volumemusic>0.30<')
        for old, new in config_edits:
            assert old in config, old
            config = config.replace(old, new)
        config = config.replace('</root>', '<globallightscale>1.0</globallightscale>' + extra + '</root>')
        (path / 'config.xml').write_text(config, encoding='utf-8')
        if inputmap is not None:
            (path / 'inputmap.xml').write_text(inputmap, encoding='utf-8')

    def test_settings_changed_in_multiplayer_stay(self):
        path = self.prepare()
        self.play_and_change(path, [('<res_width>2560<', '<res_width>1920<'), ('<volumemusic>0.30<', '<volumemusic>0.75<')],
                             OWN_INPUTMAP.replace('F9', 'F10'), '<stardustintensity>0.2</stardustintensity>')
        path = self.prepare()
        got = values(path / 'config.xml')
        self.assertEqual(got['res_width'], '1920')               # changed in multiplayer: kept
        self.assertEqual(got['volumemusic'], '0.75')
        self.assertEqual(got['gamma'], '1.2')                    # not changed there: the own profile's
        self.assertEqual(got['stardustintensity'], '0.2')        # only the multiplayer config has it: it stays
        self.assertIn('F10', (path / 'inputmap.xml').read_text(encoding='utf-8'))
        self.assertIn('2 changed in multiplayer', profile.last_note)
        self.assertIn('inputmap.xml (changed in multiplayer)', profile.last_note)
        # the next game changes nothing: the overrides stay (X4 rewrote the file again)
        self.play_and_change(path)
        path = self.prepare()
        got = values(path / 'config.xml')
        self.assertEqual((got['res_width'], got['volumemusic']), ('1920', '0.75'))
        self.assertIn('F10', (path / 'inputmap.xml').read_text(encoding='utf-8'))
        overrides = json.loads((path / ownsettings.OVERRIDES).read_text(encoding='utf-8'))
        self.assertEqual(sorted(overrides['config']), ['res_width', 'volumemusic'])

    def test_a_newer_single_player_change_wins_and_ends_the_override(self):
        path = self.prepare()
        self.play_and_change(path, [('<res_width>2560<', '<res_width>1920<'), ('<volumemusic>0.30<', '<volumemusic>0.75<')],
                             OWN_INPUTMAP.replace('F9', 'F10'))
        # then the player changes the resolution and a key in single player (the music volume stays as it was there)
        (self.own / 'config.xml').write_text(OWN_CONFIG.replace('<res_width>2560<', '<res_width>3440<'), encoding='utf-8')
        (self.own / 'inputmap.xml').write_text(OWN_INPUTMAP.replace('F9', 'F11'), encoding='utf-8')
        path = self.prepare()
        got = values(path / 'config.xml')
        self.assertEqual(got['res_width'], '3440')               # single player's newer change
        self.assertEqual(got['volumemusic'], '0.75')             # still the multiplayer change
        self.assertIn('F11', (path / 'inputmap.xml').read_text(encoding='utf-8'))
        self.assertIn('single player changed since: res_width', profile.last_note)
        path = self.prepare()                                     # the ended override does not come back
        self.assertEqual(values(path / 'config.xml')['res_width'], '3440')

    def test_x4s_own_rewrite_is_no_change(self):
        path = self.prepare()
        self.play_and_change(path)                               # 0.3 written back as 0.30, globallightscale filled in
        path = self.prepare()
        self.assertNotIn('changed in multiplayer', profile.last_note)
        self.assertEqual(json.loads((path / ownsettings.OVERRIDES).read_text(encoding='utf-8'))['config'], {})
        (self.own / 'config.xml').write_text(OWN_CONFIG.replace('<volumemusic>0.3<', '<volumemusic>0.1<'), encoding='utf-8')
        self.assertEqual(values(self.prepare() / 'config.xml')['volumemusic'], '0.1')

    def test_enforced_settings_stay_the_sessions(self):
        path = self.prepare()
        self.play_and_change(path, [('<autosave>false<', '<autosave>true<'), ('<stopshipinmenu>false<', '<stopshipinmenu>true<')],
                             extra='<autoroll>true</autoroll><gamespeed>4</gamespeed>')
        path = self.prepare()
        got = values(path / 'config.xml')
        self.assertEqual((got['autosave'], got['stopshipinmenu']), ('false', 'false'))
        self.assertNotIn('autoroll', got)
        self.assertNotIn('gamespeed', got)
        self.assertIn('kept the same for every player (not changed): autosave, stopshipinmenu', profile.last_note)
        self.assertEqual(ownsettings.last_held, ['autosave', 'stopshipinmenu'])

    def test_held_notice_names_x4s_options(self):
        self.assertIsNone(ownsettings.held_notice([]))
        text = ownsettings.held_notice(['autoroll', 'gamespeed'])
        self.assertIn('Auto roll, Game speed', text)
        self.assertIn('the same for every player', text)
        profile.prepare(profile.PROFILES[0], ['x'], root=self.root)      # a start without the import clears it
        self.assertEqual(ownsettings.last_held, [])

    def test_overrides_belong_to_their_own_profile(self):
        path = self.prepare()
        self.play_and_change(path, [('<res_width>2560<', '<res_width>1920<')])
        other = self.tmp / 'own' / '555'
        other.mkdir()
        (other / 'config.xml').write_text(OWN_CONFIG, encoding='utf-8')
        path = profile.prepare(profile.PROFILES[0], ['x'], root=self.root, own=other)
        self.assertEqual(values(path / 'config.xml')['res_width'], '2560')

    def test_an_inputmap_only_the_multiplayer_profile_has_stays(self):
        path = self.prepare()
        (path / 'inputmap.xml').write_text(OWN_INPUTMAP.replace('F9', 'F10'), encoding='utf-8')
        (self.own / 'inputmap.xml').unlink()
        path = self.prepare()
        self.assertIn('F10', (path / 'inputmap.xml').read_text(encoding='utf-8'))

    def test_a_test_lanes_profile_is_not_carried(self):
        path = profile.prepare(profile.PROFILES[0], ['x'], root=self.root)        # a test client's start: no import
        self.assertFalse((path / ownsettings.STAMP).exists())
        (path / 'config.xml').write_text('<root><res_width>960</res_width></root>', encoding='utf-8')
        future = time.time() + 3600
        os.utime(path / 'config.xml', (future, future))
        self.assertEqual(values(self.prepare() / 'config.xml')['res_width'], '2560')

    def test_another_own_profile_is_not_carried(self):
        path = self.prepare()
        future = time.time() + 3600
        os.utime(path / 'config.xml', (future, future))          # X4 wrote it after the import...
        other = self.tmp / 'own' / '555'
        other.mkdir()
        (other / 'config.xml').write_text('<root><res_width>1024</res_width></root>', encoding='utf-8')
        path = profile.prepare(profile.PROFILES[0], ['x'], root=self.root, own=other)   # ...but this start's source differs
        self.assertEqual(values(path / 'config.xml')['res_width'], '1024')
        self.assertNotIn(str(other), (path / ownsettings.STAMP).read_text(encoding='utf-8'))

    def test_broken_own_config_keeps_the_launchers(self):
        (self.own / 'config.xml').write_text('<root><res_width>1', encoding='utf-8')
        path = self.prepare()
        self.assertEqual(values(path / 'config.xml')['res_width'], '1280')
        self.assertIn('config.xml skipped', profile.last_note)
        self.assertTrue((path / 'inputmap.xml').is_file())

    def test_switched_off(self):
        with mock.patch.dict(os.environ, {'X4LS_OWN_SETTINGS': '0'}):
            path = self.prepare()
        self.assertEqual(values(path / 'config.xml')['res_width'], '1280')
        self.assertFalse((path / 'inputmap.xml').exists())

    def test_find_only_for_the_real_profiles(self):
        with mock.patch.object(ownsettings, 'own_profile', side_effect=AssertionError('searched')):
            path = profile.prepare(profile.PROFILES[0], ['x'], root=self.root, own=profile.FIND_OWN)
        self.assertFalse((path / 'inputmap.xml').exists())

    def test_own_profile_choice(self):
        docs = self.tmp / 'docs'
        for name, age in (('111', 50), ('222', 10), ('45850', 0), ('45841', 0), ('notes', 0), ('333', 100)):
            folder = docs / name
            folder.mkdir(parents=True)
            (folder / 'config.xml').write_text('<root/>', encoding='utf-8')
            stamp = time.time() - age
            os.utime(folder / 'config.xml', (stamp, stamp))
        (docs / '444').mkdir()                                                # no settings file
        self.assertEqual(ownsettings.own_profile([docs], user='').name, '222')   # newest, never ours
        self.assertEqual(ownsettings.own_profile([docs], user='333').name, '333')  # the Steam user's folder first
        self.assertEqual(ownsettings.own_profile([docs], user='999').name, '222')
        self.assertIsNone(ownsettings.own_profile([self.tmp / 'none'], user=''))
        with mock.patch.dict(os.environ, {'X4LS_OWN_PROFILE': str(docs / '111')}):
            self.assertEqual(ownsettings.own_profile([docs], user='333').name, '111')

    def test_inputmap_session_params_are_taken_out(self):
        with mock.patch.object(ownsettings, 'SESSION_PARAMS', frozenset({'deadzone'})):
            data = ownsettings.merge_inputmap(OWN_INPUTMAP.encode())
        root = ElementTree.fromstring(data)
        self.assertEqual([p.get('name') for p in root.find('config')], ['invert_steering_pitch', 'sensitivity_fp_mouse_yaw'])
        self.assertEqual(len(root.findall('action')), 1)
        with self.assertRaises(ValueError):
            ownsettings.merge_inputmap(b'<root/>')

    def test_steering_shape_params_stay_x4s_default(self):
        deadzone = '    <param name="deadzone" value="20"/>\n'
        text = OWN_INPUTMAP.replace(deadzone, deadzone + '    <param name="stick_steering_adaptive" value="true"/>\n'
                                    '    <param name="yaw_into_roll" value="2"/>\n')
        self.assertNotEqual(text, OWN_INPUTMAP)
        (self.own / 'inputmap.xml').write_text(text, encoding='utf-8')
        got = (self.prepare() / 'inputmap.xml').read_text(encoding='utf-8')
        self.assertEqual(got, OWN_INPUTMAP)      # those two lines out, the rest byte for byte the player's
        self.assertEqual(ownsettings.SESSION_PARAMS, {'stick_steering_adaptive', 'mouse_steering_adaptive', 'yaw_into_roll',
                                                      'invert_steering_roll', 'invert_mouse_roll',
                                                      'invert_direct_mouse_steering_roll'})
        self.assertIn('invert_steering_pitch', got)              # yaw and pitch inversion come over

    def test_lobby_test_windows_import_nothing(self):
        self.assertEqual(lobby.own_settings(lobby.LobbyOptions()), profile.FIND_OWN)
        self.assertIsNone(lobby.own_settings(lobby.LobbyOptions(display=3)))
        with mock.patch.dict(os.environ, {'X4LS_OWN_PROFILE': str(self.own)}):
            self.assertEqual(lobby.own_settings(lobby.LobbyOptions(display=3)), profile.FIND_OWN)

    def test_test_own_profile_spec(self):
        self.assertIsNone(profile.test_own_profile(None, 1))
        self.assertEqual(profile.test_own_profile(r'C:\own', 2), r'C:\own')
        self.assertEqual(profile.test_own_profile(r'1=C:\a;2=C:\b', 2), r'C:\b')
        self.assertIsNone(profile.test_own_profile(r'1=C:\a', 2))


if __name__ == '__main__':
    unittest.main()


class PrivacyNoticeTests(OwnSettingsTest):
    """X4's privacy-policy notice (the 2 Dec 2026 hotfix): once per player in the multiplayer profile, then kept."""

    def setUp(self):
        super().setUp()
        from lockstep.launcher import game
        verified = mock.patch.dict(game.VERIFIED, {'X4': game.BUILDS[1]}, clear=True)   # the hotfix runs
        verified.start()
        self.addCleanup(verified.stop)

    def press_ok(self, path):
        """What X4's OK does: the flag leaves the config (and X4 writes its configversion)."""
        text = (path / 'config.xml').read_text(encoding='utf-8').replace('<privacypolicychanged>true</privacypolicychanged>', '')
        (path / 'config.xml').write_text(text.replace('</root>', '<configversion>5</configversion></root>'), encoding='utf-8')

    def stamp(self, path):
        return json.loads((path / ownsettings.STAMP).read_text(encoding='utf-8'))

    def test_shown_once_then_kept_acknowledged(self):
        first = self.prepare()
        self.assertEqual(values(first / 'config.xml').get('privacypolicychanged'), 'true')   # due: X4 shows it
        self.assertEqual(self.stamp(first)['privacy'], 'shown')
        self.assertNotIn('configversion', values(first / 'config.xml'))   # X4's upgrades stay as on every client
        second = self.prepare()                                         # started again without OK: due again
        self.assertEqual(values(second / 'config.xml').get('privacypolicychanged'), 'true')
        self.press_ok(second)
        third = self.prepare()
        self.assertNotIn('privacypolicychanged', values(third / 'config.xml'))
        # X4 upgrades a config without configversion at every start, and its last step sets the flag again: named now,
        # with the session value the upgrade gives a fresh profile (every player's the same, the upgrade run or not)
        self.assertEqual(values(third / 'config.xml').get('configversion'), '5')
        self.assertEqual(values(third / 'config.xml').get('effectdistance'), '0.50')   # X4's own (not the 0.30 of 0.25.1)
        self.assertEqual(self.stamp(third)['privacy'], 'acknowledged')
        self.assertIn('privacy notice acknowledged before', profile.last_note)
        fourth = self.prepare()                                         # and from then on
        self.assertNotIn('privacypolicychanged', values(fourth / 'config.xml'))
        self.assertEqual(values(fourth / 'config.xml').get('configversion'), '5')

    def test_the_own_x4s_acknowledgement_counts_its_open_notice_does_not(self):
        own = (self.own / 'config.xml').read_text(encoding='utf-8').replace('<configversion>4</configversion>', '')
        self.assertEqual(values(self.prepare() / 'config.xml').get('privacypolicychanged'), 'true')   # 9.00's own config: due
        profile.remove_tree(self.root / str(profile.PROFILES[0]))
        (self.own / 'config.xml').write_text(own.replace('</root>', '<configversion>5</configversion></root>'), encoding='utf-8')
        self.assertNotIn('privacypolicychanged', values(self.prepare() / 'config.xml'))
        profile.remove_tree(self.root / str(profile.PROFILES[0]))
        (self.own / 'config.xml').write_text(own.replace('</root>', '<configversion>5</configversion>'
                                                         '<privacypolicychanged>true</privacypolicychanged></root>'), encoding='utf-8')
        self.assertEqual(values(self.prepare() / 'config.xml').get('privacypolicychanged'), 'true')

    def test_an_older_build_has_no_notice(self):
        from lockstep.launcher import game
        with mock.patch.dict(game.VERIFIED, {'X4': game.BUILDS[0]}, clear=True):
            path = self.prepare()
        self.assertNotIn('privacypolicychanged', values(path / 'config.xml'))
        self.assertNotIn('configversion', values(path / 'config.xml'))   # 9.00: its upgrade runs as it always did

    def test_test_clients_get_no_flag(self):
        path = profile.prepare(profile.PROFILES[0], ['x'], root=self.root)    # a test client: no import, no flag
        self.assertNotIn('privacypolicychanged', values(path / 'config.xml'))


class StopShipInMenuTests(unittest.TestCase):
    def test_every_session_profile_keeps_ships_flying_in_menus(self):
        """0.24 report: X4's default (on) stopped the ship and its travel drive whenever a player opened the map; the
        session's value is off on every client, own settings or not (it is in the control path's settings fingerprint)."""
        root = ElementTree.fromstring(profile.config_xml(1280, 720))
        self.assertEqual(root.findtext('stopshipinmenu'), 'false')
        self.assertIn('stopshipinmenu', ownsettings.SESSION_CONFIG)
        self.assertEqual(ownsettings.FORCED['stopshipinmenu'], 'false')
