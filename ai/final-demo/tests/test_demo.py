import json,sys,unittest,math
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT))
from app import Replay
class ReplayTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.payload=json.loads((ROOT/'data/replay.json').read_text());cls.r=Replay(cls.payload)
    def test_counts(self):
        self.assertEqual(len(self.r.rows),17520)
        self.assertEqual(self.r.rows[0]['t'],'2023-01-01T05:00:00+00:00')
        self.assertEqual(self.r.rows[-1]['t'],'2024-01-01T04:30:00+00:00') # Dec 31 23:30 EST
    def test_matured_prediction(self):
        for i in range(6,len(self.r.rows)):
            for j,c in enumerate(self.r.rows[i]['channels']):
                p=self.r.rows[i-6]['channels'][j]['p3']
                self.assertEqual(c['expected'],p['value']);self.assertEqual(c['band'],[p['lo'],p['hi']])
                if c['actual'] is not None and c['expected'] is not None:self.assertAlmostEqual(c['delta'],c['actual']-c['expected'])
    def test_prefix_and_forecast_contract(self):
        for i in (0,466,468,469,17519):
            f=self.r.frame(i,336);self.assertEqual(f['history'][-1]['i'],i);self.assertTrue(all(x['i']<=i for x in f['history']));self.assertTrue(all(e['at']<=i for e in f['events']))
            for p in f['future']:
                self.assertLessEqual(p['issued'],i);self.assertGreater(p['target'],i);self.assertEqual(p['target']-p['issued'],6)
                self.assertEqual(p['channels'],[c['p3'] for c in self.r.rows[p['issued']]['channels']]);self.assertNotIn('actual',str(p))
    def test_event_transitions(self):
        n=self.r.scenes['change']['i'];j=self.r.scenes['change']['channel'];a=self.r.frame(n);self.assertFalse(any(e['start']>n for e in a['events']));b=self.r.frame(n+2);e=next(e for e in b['events'] if e['start']==n+2 and e['channel']==j and e['kind']=='change');self.assertEqual(e['state'],'OPEN');e2=next(x for x in self.r.frame(n+3)['events'] if x['id']==e['id']);self.assertEqual(e2['state'],'PERSISTENT')
    def test_real_missing_and_fallback(self):
        n=self.r.scenes['sensor']['i']+2;j=self.r.scenes['sensor']['channel'];c=self.r.rows[n]['channels'][j];self.assertIsNone(c['actual']);self.assertEqual(c['status'],'MISSING');self.assertEqual(c['age'],30);self.assertIsNotNone(c['safe']);self.assertTrue(all(x['actual']!=-99 for r in self.r.rows for x in r['channels']))
    def test_band_warmup(self):
        for r in self.r.rows:
            for c in r['channels']:
                for key in ('p30','p3'):
                    p=c[key]
                    if p['n']<48:self.assertIsNone(p['lo']);self.assertIsNone(p['hi'])
                    if p['lo'] is not None:self.assertLessEqual(p['lo'],p['value']);self.assertGreaterEqual(p['hi'],p['value'])
    def test_api_cursor(self):
        for i,s in ((-1,48),(17520,48),(1,30)):
            with self.assertRaises(ValueError):self.r.frame(i,s)
if __name__=='__main__':unittest.main()
