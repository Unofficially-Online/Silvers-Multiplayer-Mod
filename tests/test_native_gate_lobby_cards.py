"""The players' own custom starts on the Multiplayer page (tools/dev/native_gate_lobby.lua; customstarts.py): "Your
custom start" (this profile's editor saves: CARD|<name>, none: the host's start), the Host form's "Own starts" rules
(CARDRULES|off|budget|creative|<budget>) and a lobby row's own start. Both forms of the page: the views X4 draws
(x4_widget_fake.py) and the rows of the options menu. Under LuaJIT (lupa); no X4 runs here."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_lobby_page as page  # noqa: E402
import test_native_gate_lobby_views as views  # noqa: E402
import x4_widget_fake as fake  # noqa: E402

LuaRuntime = views.LuaRuntime
CARDS = {'items': [{'name': 'Paranid fighter', 'chosen': False, 'ship': 'ship_par_s_fighter_01_a_macro', 'money': 123456,
                    'base': 'budget'},
                   {'name': 'Broken', 'chosen': False, 'refused': 'not an editor save'},
                   {'name': 'Rich', 'chosen': True, 'ship': 'ship_arg_m_frigate_01_a_macro', 'money': 5000000,
                    'base': 'creative'}],
         'chosen': True, 'rules': {'rule': 'budget', 'budget': 0}}


def state(my_cards=CARDS, **more):
    return views.state_of(dict({'name': 'cards', 'phase': 'idle', 'lines': ['Ready.'], 'my_cards': my_cards,
                                'player_name': {'name': 'Me', 'source': 'page', 'from': ''}}, **more))


@unittest.skipUnless(LuaRuntime, 'needs lupa (LuaJIT)')
class RowsForm(page.Page):
    """The rows of the options menu (the page's form when the views cannot be drawn)."""

    def show_rows(self, lua, g, text):
        self.state(lua, text)
        return self.open(g)

    def test_your_custom_start_lists_the_saves_and_sends_the_choice(self):
        lua, g = self.start()
        self.show_rows(lua, g, state())
        row = self.row(g, 'x4lan_lobby_mycard')
        choices, current = row.value()
        options = list(fake.lua_list(choices))
        self.assertEqual([o.text for o in options], ["None: the host's start",
                                                     'Paranid fighter (ship_par_s_fighter_01_a, 123,456 Cr)',
                                                     'Broken: cannot be brought',
                                                     'Rich (ship_arg_m_frigate_01_a, 5,000,000 Cr, creative)'])
        self.assertEqual(current, 'card3')
        self.assertEqual([o.active for o in options][2], False)
        row.callback('x4lan_lobby_mycard', 'card1')
        self.assertEqual(self.requests(g)[-1], 'CARD|Paranid fighter')
        row.callback('x4lan_lobby_mycard', 'card2')        # one that cannot be brought is never sent
        self.assertEqual(self.requests(g)[-1], 'CARD|Paranid fighter')
        row.callback('x4lan_lobby_mycard', 'none')
        self.assertEqual(self.requests(g)[-1], 'CARD|')

    def test_the_host_forms_rules(self):
        lua, g = self.start()
        self.show_rows(lua, g, state())
        ids = self.ids(g)
        self.assertEqual(ids[ids.index('x4lan_lobby_seta') + 1:ids.index('x4lan_lobby_seta') + 4],
                         ['x4lan_lobby_cardrules', 'x4lan_lobby_cardbudget', 'x4lan_lobby_cardrelations'])
        self.assertEqual(self.row(g, 'x4lan_lobby_cardrules').value()[1], 'budget')
        self.row(g, 'x4lan_lobby_cardrules').callback('x4lan_lobby_cardrules', 'creative')
        self.assertEqual(self.requests(g)[-1], 'CARDRULES|creative||on')   # the relations rule as it is
        self.row(g, 'x4lan_lobby_cardbudget').callback('x4lan_lobby_cardbudget', '1000000')
        self.assertEqual(self.requests(g)[-1], 'CARDRULES|budget|1000000')
        relations = self.row(g, 'x4lan_lobby_cardrelations')   # own companies: a player's own faction relations
        self.assertEqual(relations.value()[1], 'on')
        relations.callback('x4lan_lobby_cardrelations', 'off')
        self.assertEqual(self.requests(g)[-1], 'CARDRULES|budget||off')
        relations.callback('x4lan_lobby_cardrelations', 'maybe')   # not a choice: nothing sent
        self.assertEqual(self.requests(g)[-1], 'CARDRULES|budget||off')

    def test_without_the_field_no_rows(self):
        lua, g = self.start()
        self.show_rows(lua, g, state(my_cards=None))
        self.assertFalse(any('card' in i for i in self.ids(g)))


@unittest.skipUnless(LuaRuntime, 'needs lupa (LuaJIT)')
class NativeForm(views.Views):
    """The views X4 draws."""

    def test_the_rows_are_drawn_and_send_their_requests(self):
        lua, g = self.start()
        drawn = self.show(lua, g, state())
        self.clean(g)
        texts = drawn.texts()
        self.assertIn('Your custom start', texts)
        self.assertIn('Own starts', texts)
        self.assertIn('Own start relations', texts)
        mine = next(c for c in drawn.of_type('dropdown') if [o.id for o in fake.lua_list(c.options)][:2] == ['none', 'card1'])
        self.assertEqual(g.props_of(mine.properties).startOption, 'card3')

    def test_a_tests_page_picks_go_through_the_dropdowns_own_handlers_once(self):
        # X4LS_TEST_PAGE_PICKS (lobby.py test_page_picks): the custom start by its name and the host's rule, once each
        lua, g = self.start(lobby="{netplay = true, picks = {'card=Paranid fighter', 'rule=creative', 'card=Broken'}}")
        self.show(lua, g, state())
        requests = list(self.requests(g))
        self.assertIn('CARD|Paranid fighter', requests)
        self.assertIn('CARDRULES|creative||on', requests)
        self.assertFalse(any(r == 'CARD|Broken' for r in requests))   # one that cannot be brought is never picked
        self.show(lua, g, state())   # drawn again: nothing more
        self.assertEqual(sum(1 for r in self.requests(g) if r.startswith('CARD|')), 1)


for _name in [n for n in dir(page.Page) if n.startswith('test_')]:
    setattr(RowsForm, _name, None)
for _name in [n for n in dir(views.Views) if n.startswith('test_')]:
    setattr(NativeForm, _name, None)


if __name__ == '__main__':
    unittest.main()
