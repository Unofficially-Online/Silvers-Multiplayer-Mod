"""The Host form's mods and a game mod's own starts on the Multiplayer page (tools/dev/native_gate_lobby.lua; docs/MODS.md):
the short list (only the mods that are On, then "Add a mod ..."), the full list with its filter, MODS|..., a galaxy start's
Other players row and HOST's others=<start>. Both forms of the page: the views X4 draws (x4_widget_fake.py) and the
rows of the options menu. Under LuaJIT (lupa); no X4 runs here."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_lobby_page as page  # noqa: E402
import test_native_gate_lobby_views as views  # noqa: E402
import x4_widget_fake as fake  # noqa: E402

LuaRuntime = views.LuaRuntime
FIFTY = [{'folder': f'ws_{100 + i}', 'label': f'Mod number {i:02d} (version 1)', 'on': i in (3, 7), 'workshop': str(100 + i)}
         for i in range(50)] + [{'folder': 'after_the_fall', 'label': 'After the Fall (version 315)', 'on': False, 'workshop': ''}]
STARTS = [{'id': 'x4ep1_gamestart_discover', 'label': 'Discover', 'story': False, 'default': True},
          {'id': 'x4ep1_gamestart_terran1', 'label': 'Terran Cadet', 'story': True},
          {'id': 'eod_lostfish', 'label': 'Lost Fish', 'story': False, 'galaxy': True, 'mod': 'ws_3306781107'}]


GREYED = [{'id': 'x4ep1_gamestart_boron1', 'label': 'Emergence', 'why': 'fullscreen plot cutscene at start'},
          {'id': 'mod_odd_start', 'label': 'A mod start', 'why': 'its definition could not be read'}]


def state(host_mods=None, host_starts=None, greyed=None):
    return views.state_of({'name': 'mods', 'phase': 'idle', 'lines': ['Ready.'], 'host_mods': host_mods,
                           'host_starts': host_starts, 'host_starts_greyed': greyed})


@unittest.skipUnless(LuaRuntime, 'needs lupa (LuaJIT)')
class NativeForm(views.Views):
    """The views X4 draws (the Views harness; its own tests are not run again here)."""
    def mod_labels(self, drawn):
        return [t for t in drawn.texts() if t.startswith('Mod: ')]

    def mod_dropdowns(self, drawn):
        return [c for c in drawn.of_type('dropdown') if [o.id for o in fake.lua_list(c.options)] == ['off', 'on']]

    def find_box(self, g, drawn):
        return next(c for c in drawn.of_type('editbox') if str(g.props_of(c.properties).defaultText).startswith('All '))

    def test_the_short_list_and_the_full_list_with_its_filter(self):
        lua, g = self.start()
        drawn = self.show(lua, g, state(FIFTY))
        self.clean(g)
        self.assertEqual(self.mod_labels(drawn), ['Mod: Mod number 03 (version 1)', 'Mod: Mod number 07 (version 1)'])
        self.assertIn('Add a mod ...', drawn.buttons())
        self.assertNotIn('Done', drawn.buttons())
        drawn.press('Add a mod ...')
        self.assertTrue(g.X4LAN_LOBBY.redraw_next)
        drawn = self.show(lua, g, state(FIFTY))
        self.clean(g)
        self.assertEqual(len(self.mod_labels(drawn)), 20)                       # at most 20 rows; the filter finds the others
        self.assertIn('31 more: type a part of a name in Find a mod, then Enter', drawn.texts())
        box = self.find_box(g, drawn)
        self.assertEqual(g.props_of(box.properties).defaultText, 'All 51 mods')
        box.handlers.onEditBoxActivated()
        box.handlers.onTextChanged(None, 'after')
        box.handlers.onEditBoxDeactivated(None, 'AFTER', None, True, False)    # Enter: case does not matter
        self.assertTrue(g.X4LAN_LOBBY.redraw_next)
        drawn = self.show(lua, g, state(FIFTY))
        self.clean(g)
        self.assertEqual(self.mod_labels(drawn), ['Mod: After the Fall (version 315)'])
        dropdown = self.mod_dropdowns(drawn)[-1]
        self.assertEqual(g.props_of(dropdown.properties).startOption, 'off')
        dropdown.handlers.onDropDownConfirmed(None, 'on')
        self.assertEqual(self.requests(g)[-1], 'MOD|after_the_fall|on')
        box = self.find_box(g, drawn)
        box.handlers.onEditBoxDeactivated(None, 'no such mod', None, True, False)
        drawn = self.show(lua, g, state(FIFTY))
        self.assertIn('No mod has this in its name.', drawn.texts())
        drawn.press('Done')                                                     # closed: the filter goes, the short list again
        on = [dict(row, on=row['on'] or row['folder'] == 'after_the_fall') for row in FIFTY]
        drawn = self.show(lua, g, state(on))
        self.clean(g)
        self.assertEqual(self.mod_labels(drawn), ['Mod: Mod number 03 (version 1)', 'Mod: Mod number 07 (version 1)',
                                                  'Mod: After the Fall (version 315)'])
        self.mod_dropdowns(drawn)[-1].handlers.onDropDownConfirmed(None, 'off')   # off: it leaves the short list
        self.assertEqual(self.requests(g)[-1], 'MOD|after_the_fall|off')

    def test_no_mods_no_rows_and_none_on_says_so(self):
        lua, g = self.start()
        drawn = self.show(lua, g, state())
        self.clean(g)
        self.assertNotIn('Add a mod ...', drawn.buttons())
        self.assertNotIn('No mods', drawn.texts())
        drawn = self.show(lua, g, state([dict(row, on=False) for row in FIFTY[:3]]))
        self.clean(g)
        self.assertEqual(self.mod_labels(drawn), [])
        self.assertIn('No mods', drawn.texts())
        self.assertIn('Add a mod ...', drawn.buttons())

    def test_a_galaxy_start_has_the_other_players_row(self):
        lua, g = self.start()
        drawn = self.show(lua, g, state(host_starts=STARTS))
        self.clean(g)
        self.assertNotIn('Other players', drawn.texts())
        start = drawn.of_type('dropdown')[0]
        self.assertEqual([o.text for o in fake.lua_list(start.options)], ['Discover', 'Terran Cadet', 'Lost Fish'])
        self.assertIn("The mod's own start, made by X4 for you",
                      fake.lua_list(start.options)[2].mouseovertext)
        drawn.press('Host the game')
        self.assertEqual(self.requests(g)[-1], 'HOST|0|2|X4 game|x4ep1_gamestart_discover')
        start.handlers.onDropDownConfirmed(None, 'eod_lostfish')
        self.assertTrue(g.X4LAN_LOBBY.redraw_next)                             # the Other players row comes
        drawn = self.show(lua, g, state(host_starts=STARTS))
        self.clean(g)
        self.assertIn('Other players', drawn.texts())
        others = drawn.of_type('dropdown')[1]
        self.assertEqual([o.id for o in fake.lua_list(others.options)], ['x4ep1_gamestart_discover', 'x4ep1_gamestart_terran1'])
        self.assertEqual(g.props_of(others.properties).startOption, 'x4ep1_gamestart_discover')
        drawn.press('Host the game')
        self.assertEqual(self.requests(g)[-1], 'HOST|0|2|X4 game|eod_lostfish|others=x4ep1_gamestart_discover')
        others.handlers.onDropDownConfirmed(None, 'x4ep1_gamestart_terran1')
        others.handlers.onDropDownConfirmed(None, 'eod_lostfish')              # a galaxy start is the host's alone: unchanged
        drawn.press('Host the game')
        self.assertEqual(self.requests(g)[-1], 'HOST|0|2|X4 game|eod_lostfish|others=x4ep1_gamestart_terran1')

    def test_every_player_may_take_a_mods_start_with_a_copy_each(self):
        # starts-mod (owner, 18 Dec: 'lets have it make copies per player'): a mod's start marked players (hoststarts
        # players_refusal None) is on the Other players row too, its copies named in its tooltip; one whose copy cannot
        # be made is greyed there with its reason; with a base start as the host's the row is there for them as well
        copy = 'Every player who takes this start gets their own copy: its ship and crew, 1 station, its money and kit.'
        starts = [dict(row, players=True, copies=copy) if row.get('galaxy') else row for row in STARTS] + [
            {'id': 'eod_odd', 'label': 'Odd', 'story': False, 'galaxy': True, 'mod': 'ws_3306781107',
             'players_why': 'its copy for another player cannot be made: station x'}]
        lua, g = self.start()
        drawn = self.show(lua, g, state(host_starts=starts))
        self.clean(g)
        others = drawn.of_type('dropdown')[1]   # Discover (a base start) is the host's: the row is there, its default the host's
        self.assertEqual(g.props_of(others.properties).startOption, 'x4ep1_gamestart_discover')
        options = fake.lua_list(others.options)
        self.assertEqual([o.id for o in options], ['x4ep1_gamestart_discover', 'x4ep1_gamestart_terran1', 'eod_lostfish', 'eod_odd'])
        self.assertEqual(options[2].mouseovertext, copy)
        self.assertEqual((options[3].active, options[3].mouseovertext), (False, 'its copy for another player cannot be made: station x'))
        drawn.press('Host the game')
        self.assertEqual(self.requests(g)[-1], 'HOST|0|2|X4 game|x4ep1_gamestart_discover')   # as before: no others field
        others.handlers.onDropDownConfirmed(None, 'eod_lostfish')
        drawn.press('Host the game')
        self.assertEqual(self.requests(g)[-1], 'HOST|0|2|X4 game|x4ep1_gamestart_discover|others=eod_lostfish')
        others.handlers.onDropDownConfirmed(None, 'eod_odd')   # greyed: unchanged
        drawn.press('Host the game')
        self.assertEqual(self.requests(g)[-1], 'HOST|0|2|X4 game|x4ep1_gamestart_discover|others=eod_lostfish')
        drawn.of_type('dropdown')[0].handlers.onDropDownConfirmed(None, 'eod_lostfish')   # the host on the mod's start too
        drawn = self.show(lua, g, state(host_starts=starts))
        self.clean(g)
        drawn.press('Host the game')
        self.assertEqual(self.requests(g)[-1], 'HOST|0|2|X4 game|eod_lostfish|others=eod_lostfish')

    def test_one_start_row_per_player_slot(self):
        # starts-mod (owner, 18 Dec: 'only 1 even if the mod had multiple starts could be given out'): a 'Player k' row
        # for every slot 2..players: as the other players (default), the host's own start, or any start of their list
        starts = [dict(row, players=True) if row.get('galaxy') else row for row in STARTS] + [
            {'id': 'eod_businessman', 'label': 'Businessman', 'story': False, 'galaxy': True, 'players': True, 'mod': 'ws_3306781107'}]
        lua, g = self.start()
        drawn = self.show(lua, g, state(host_starts=starts))
        self.clean(g)
        drawn.of_type('dropdown')[0].handlers.onDropDownConfirmed(None, 'eod_lostfish')
        count = next(c for c in drawn.of_type('dropdown')
                     if {str(o.id) for o in fake.lua_list(c.options)} >= {'3', '4'})
        count.handlers.onDropDownConfirmed(None, '3')
        drawn = self.show(lua, g, state(host_starts=starts))
        self.clean(g)
        slots = [c for c in drawn.of_type('dropdown') if [o.id for o in fake.lua_list(c.options)][:2] == ['same', 'host']]
        self.assertEqual(len(slots), 2)   # players 2 and 3
        self.assertEqual([o.id for o in fake.lua_list(slots[0].options)][2:],
                         ['x4ep1_gamestart_discover', 'x4ep1_gamestart_terran1', 'eod_lostfish', 'eod_businessman'])
        self.assertIn('Player 3', drawn.texts())
        drawn.press('Host the game')
        self.assertNotIn('slots=', self.requests(g)[-1])   # as before: no row set
        slots[0].handlers.onDropDownConfirmed(None, 'eod_businessman')
        slots[1].handlers.onDropDownConfirmed(None, 'host')
        drawn.press('Host the game')
        self.assertTrue(self.requests(g)[-1].endswith('|slots=2:eod_businessman,3:host'), self.requests(g)[-1])
        slots[0].handlers.onDropDownConfirmed(None, 'same')
        drawn.press('Host the game')
        self.assertTrue(self.requests(g)[-1].endswith('|slots=3:host'), self.requests(g)[-1])

    def test_a_mods_galaxy_start_offers_its_near_start_first(self):
        # atf-combo (18 Dec): After the Fall's galaxy holds Discover's sector for the Xenon; the start's near list (a
        # start in its own sector or known space, hoststarts.near_rows) is the Other players row's first pick
        near = [dict(row, near=['x4ep1_gamestart_terran1']) if row.get('galaxy') else row for row in STARTS]
        lua, g = self.start()
        drawn = self.show(lua, g, state(host_starts=near))
        self.clean(g)
        drawn.of_type('dropdown')[0].handlers.onDropDownConfirmed(None, 'eod_lostfish')
        drawn = self.show(lua, g, state(host_starts=near))
        self.clean(g)
        others = drawn.of_type('dropdown')[1]
        self.assertEqual(g.props_of(others.properties).startOption, 'x4ep1_gamestart_terran1')
        drawn.press('Host the game')
        self.assertEqual(self.requests(g)[-1], 'HOST|0|2|X4 game|eod_lostfish|others=x4ep1_gamestart_terran1')
        others.handlers.onDropDownConfirmed(None, 'x4ep1_gamestart_discover')   # the host's own pick stands
        drawn.press('Host the game')
        self.assertEqual(self.requests(g)[-1], 'HOST|0|2|X4 game|eod_lostfish|others=x4ep1_gamestart_discover')

    def test_a_start_of_another_galaxy_offers_only_that_galaxys_starts_to_the_others(self):
        # a total conversion's starts (the shape of SW Interworlds: its own galaxy macros): the game's galaxy follows the
        # host's start, the other players take a start of that galaxy; every other start is greyed in that row
        starts = STARTS + [
            {'id': 'tc_trader', 'label': 'Trader', 'story': False, 'galaxy': True, 'mod': 'ws_777', 'universe': 'tc_galaxy_macro', 'others': True},
            {'id': 'tc_pilot', 'label': 'Pilot', 'story': False, 'galaxy': True, 'mod': 'ws_777', 'universe': 'tc_galaxy_macro', 'others': True},
            {'id': 'tc_cap', 'label': 'Captain', 'story': False, 'galaxy': True, 'mod': 'ws_777', 'universe': 'tc_galaxy_macro', 'others': False}]
        lua, g = self.start()
        drawn = self.show(lua, g, state(host_starts=starts))
        start = drawn.of_type('dropdown')[0]
        self.assertIn('the whole game plays in that galaxy', fake.lua_list(start.options)[5].mouseovertext)
        start.handlers.onDropDownConfirmed(None, 'tc_cap')
        self.assertTrue(g.X4LAN_LOBBY.redraw_next)
        drawn = self.show(lua, g, state(host_starts=starts))
        self.clean(g)
        others = fake.lua_list(drawn.of_type('dropdown')[1].options)
        self.assertEqual([o.id for o in others], ['tc_trader', 'tc_pilot', 'x4ep1_gamestart_discover', 'x4ep1_gamestart_terran1'])
        self.assertEqual([o.active for o in others], [None, None, False, False])
        self.assertEqual(others[2].mouseovertext, "Another galaxy than the host's")
        drawn.press('Host the game')
        self.assertEqual(self.requests(g)[-1], 'HOST|0|2|X4 game|tc_cap|others=tc_trader')
        drawn.of_type('dropdown')[1].handlers.onDropDownConfirmed(None, 'x4ep1_gamestart_discover')   # greyed: unchanged
        drawn.of_type('dropdown')[1].handlers.onDropDownConfirmed(None, 'tc_pilot')
        drawn.press('Host the game')
        self.assertEqual(self.requests(g)[-1], 'HOST|0|2|X4 game|tc_cap|others=tc_pilot')
        start.handlers.onDropDownConfirmed(None, 'eod_lostfish')     # back to the default galaxy: its own list again
        drawn = self.show(lua, g, state(host_starts=starts))
        self.clean(g)
        others = fake.lua_list(drawn.of_type('dropdown')[1].options)
        self.assertEqual([o.id for o in others], ['x4ep1_gamestart_discover', 'x4ep1_gamestart_terran1', 'tc_trader', 'tc_pilot'])
        self.assertEqual([o.active for o in others], [None, None, False, False])


# The Views harness's own tests run in their module; this class runs only the tests above.
for _name in [n for n in dir(views.Views) if n.startswith('test_')]:
    setattr(NativeForm, _name, None)


@unittest.skipUnless(LuaRuntime, 'needs lupa (LuaJIT)')
class RowsForm(page.Page):
    """The rows of the options menu (the page's form when the views cannot be drawn)."""

    def show_rows(self, lua, g, text):
        self.state(lua, text)
        return self.open(g)

    def test_the_short_list_and_the_full_list_with_its_filter(self):
        lua, g = self.start()
        self.show_rows(lua, g, state(FIFTY))
        ids = self.ids(g)
        self.assertEqual([i for i in ids if i.startswith('x4lan_lobby_mod')], ['x4lan_lobby_mod_1', 'x4lan_lobby_mod_2',
                                                                               'x4lan_lobby_modsadd'])
        self.assertEqual(self.row(g, 'x4lan_lobby_mod_2').name, 'Mod: Mod number 07 (version 1)')
        self.row(g, 'x4lan_lobby_modsadd').callback()
        self.show_rows(lua, g, state(FIFTY))
        ids = self.ids(g)
        self.assertEqual(len([i for i in ids if i.startswith('x4lan_lobby_mod_')]), 20)
        self.assertIn('x4lan_lobby_modmore', ids)
        self.assertIn('x4lan_lobby_modsdone', ids)
        find = self.row(g, 'x4lan_lobby_modfilter')
        find.edit.handlers.onEditBoxDeactivated(None, 'number 4', True, True)
        self.show_rows(lua, g, state(FIFTY))
        self.assertEqual([self.row(g, i).name for i in self.ids(g) if i.startswith('x4lan_lobby_mod_')],
                         [f'Mod: Mod number {i} (version 1)' for i in range(40, 50)])
        self.row(g, 'x4lan_lobby_mod_1').callback('x4lan_lobby_mod_1', 'on')
        self.assertEqual(self.requests(g)[-1], 'MOD|ws_140|on')
        self.row(g, 'x4lan_lobby_modsdone').callback()
        self.show_rows(lua, g, state(FIFTY))
        self.assertNotIn('x4lan_lobby_modfilter', self.ids(g))

    def test_without_mods_the_rows_are_as_before(self):
        lua, g = self.start()
        self.frames(g, 40)
        rows = self.show_rows(lua, g, "{stamp = 1, phase = 'idle', lines = {'2 players'}}")
        self.assertEqual([r.id for r in rows], page.LINES + page.START_ROWS + page.REPORT_ROWS)

    def test_a_galaxy_start_has_the_other_players_row(self):
        lua, g = self.start()
        self.show_rows(lua, g, state(host_starts=STARTS))
        self.assertNotIn('x4lan_lobby_others', self.ids(g))
        self.row(g, 'x4lan_lobby_start').callback('x4lan_lobby_start', 'eod_lostfish')
        self.show_rows(lua, g, state(host_starts=STARTS))
        ids = self.ids(g)
        self.assertEqual(ids[ids.index('x4lan_lobby_start') + 1], 'x4lan_lobby_others')
        self.assertIn("The mod's own start", self.row(g, 'x4lan_lobby_start').mouseOverText)
        self.row(g, 'x4lan_lobby_others').callback('x4lan_lobby_others', 'x4ep1_gamestart_terran1')
        self.row(g, 'x4lan_lobby_host').callback()
        self.assertEqual(self.requests(g)[-1], 'HOST|0|2|X4 game|eod_lostfish|others=x4ep1_gamestart_terran1')


    def test_the_starts_not_hostable_yet_are_listed_greyed_with_the_reason(self):
        lua, g = self.start()
        self.show_rows(lua, g, state(host_starts=STARTS, greyed=GREYED))
        start = self.row(g, 'x4lan_lobby_start')
        choices, current = start.value()
        options = list(fake.lua_list(choices))
        self.assertEqual([o.id for o in options][:3], [s['id'] for s in STARTS])
        greyed = options[3:]
        self.assertEqual([o.text for o in greyed], ['Emergence', 'A mod start'])
        self.assertEqual([o.active for o in greyed], [False, False])
        self.assertIn('fullscreen plot cutscene at start', greyed[0].mouseovertext)
        self.assertEqual(current, 'x4ep1_gamestart_discover')
        start.callback('x4lan_lobby_start', greyed[0].id)                     # a greyed start is never chosen
        self.row(g, 'x4lan_lobby_host').callback()
        self.assertEqual(self.requests(g)[-1], 'HOST|0|2|X4 game|x4ep1_gamestart_discover')


for _name in [n for n in dir(page.Page) if n.startswith('test_')]:
    setattr(RowsForm, _name, None)


if __name__ == '__main__':
    unittest.main()
