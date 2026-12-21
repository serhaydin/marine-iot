"""Checks for the replay's event stream. Uses no training dependencies."""
import json
from pathlib import Path
import unittest

from app import Replay
from marine.bandwatch import project_band_watches
from marine.lifecycle import project


def sample(value, *, valid=True, strong=False):
    return dict(actual=value, expected=0, band=[-1, 1], delta=value,
                status='VALID' if valid else 'SUSPECT',
                reason='observed' if valid else 'rate', review=strong)


class EventPolicy(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = json.loads((Path(__file__).resolve().parents[1] /
                               'data/replay.json').read_text(encoding='utf-8'))
        cls.replay = Replay(cls.data)

    def test_recovery_requires_a_new_run(self):
        rows = [dict(i=i, channels=[sample(a, strong=a > 5)])
                for i, a in enumerate([8, 9, 0, 7, 8, 0, 0])]
        events = project(rows)
        self.assertEqual([e['state'] for e in events],
                         ['OPEN', 'PERSISTENT', 'RECOVERING', 'OPEN',
                          'PERSISTENT', 'RECOVERING', 'RESOLVED'])
        self.assertEqual(len({e['id'] for e in events}), 1)
        self.assertTrue(events[3]['ever_persistent'])

    def test_every_persistent_label_has_two_consecutive_strong_samples(self):
        previous = {}
        for e in self.replay.events:
            if e['state'] == 'PERSISTENT':
                first = previous[e['id']]
                self.assertEqual(first['last_strong'], e['at'] - 1)
                c = self.replay.rows[e['at']]['channels'][e['channel']]
                self.assertTrue(c['review'])
                self.assertEqual(c['status'], 'VALID')
            previous[e['id']] = e

    def test_watch_visibility_is_never_backdated(self):
        rows = [dict(i=i, channels=[sample(a), sample(1.1, valid=False)])
                for i, a in enumerate([1.1, 1.2, 1.3, 0])]
        events = project_band_watches(rows, [])
        self.assertEqual([e.get('priority_at') for e in events], [None, None, 2, 2])
        self.assertEqual(events[-1]['priority_reason'], 'sustained')
        rows = [dict(i=0, channels=[sample(2)]), dict(i=1, channels=[sample(0)]),
                dict(i=2, channels=[sample(-1.2), sample(1.2)])]
        events = project_band_watches(rows, [])
        self.assertEqual([e['priority_reason'] for e in events],
                         ['large', 'large', 'concurrent', 'concurrent'])

    def test_real_ph_scene_and_prefix(self):
        for i in (6374, 6375):
            full = self.replay.frame(i, archive_kind='priority')
            partial = Replay(dict(self.data, rows=self.data['rows'][:i+1]))
            self.assertEqual(full['archive'], partial.frame(i, archive_kind='priority')['archive'])
            in_stream = [e['id'] for e in full['archive']['items']]
            self.assertEqual('6374-2-band' in in_stream, i == 6375)
            self.assertIn('6374-2-band', [e['id'] for e in full['events']])
            self.assertIn('6374-2-band', [e['id'] for e in self.replay.frame(i)['archive']['items']])

    def test_preserve_all_reviews_and_quality_flags(self):
        def archive(kind):
            return self.replay.frame(17519, archive_limit=10000, archive_kind=kind)['archive']
        all_, focus = archive('all'), archive('priority')
        self.assertEqual(all_['counts'], dict(band=2813, quality=52, change=202))
        self.assertLess(focus['total'], all_['total'])
        self.assertEqual({e['id'] for e in all_['items'] if e['kind'] != 'band'},
                         {e['id'] for e in focus['items'] if e['kind'] != 'band'})
        self.assertTrue(all(e['kind'] != 'band' or e['priority_at'] <= e['at']
                            for e in focus['items']))

    def test_next_invalid_cursor(self):
        for i in (-1, 17520):
            with self.assertRaises(ValueError):
                self.replay.next_event(i)
