import copy, json, sys, unittest
from pathlib import Path
from collections import Counter
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT))
from app import Replay
from marine.lifecycle import project
from marine.bandwatch import project_band_watches

class BandArchive(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.payload=json.loads((ROOT/'data/replay.json').read_text());cls.r=Replay(cls.payload)
    def test_archive_is_complete_and_independent_of_chart_range(self):
        i=17519; all_=self.r.frame(i,48,archive_limit=10000)['archive']
        self.assertEqual(all_,self.r.frame(i,336,archive_limit=10000)['archive'])
        self.assertEqual(all_['total'],len(all_['items']))
        self.assertGreater(all_['total'],100)
        self.assertLess(min(e['start'] for e in all_['items']),i-336)
        self.assertEqual(len({e['id'] for e in all_['items']}),all_['total'])
        self.assertEqual(all_['counts'],Counter(e['kind'] for e in all_['items']))
        filtered=self.r.frame(i,48,archive_limit=10000,archive_kind='change')['archive']
        self.assertEqual(filtered['total'],202)
        self.assertEqual(filtered['items'],[e for e in all_['items'] if e['kind']=='change'])
        first=self.r.frame(i,48,archive_limit=40)['archive']; more=self.r.frame(i,48,archive_limit=80)['archive']
        self.assertEqual(first['items'],more['items'][:40]);self.assertEqual(more['items'],all_['items'][:80])
    def test_real_ph_band_watch_not_strong(self):
        f=self.r.frame(6375); c=f['current']['channels'][2]
        self.assertEqual(c['status'],'VALID');self.assertEqual(c['actual'],7.1);self.assertLess(c['actual'],c['band'][0]);self.assertFalse(c['review']);self.assertLess(abs(c['z']),6)
        e=next(e for e in f['events'] if e['kind']=='band' and e['channel']==2 and e['state']=='CONTINUING')
        self.assertEqual(e['samples'],2);self.assertEqual(e['start'],6374);self.assertEqual(e['direction'],'down')
        self.assertTrue(any(x['id']==e['id'] for x in f['archive']['items']))
    def test_archive_prefix_and_selected_id(self):
        for i in (0,356,572,6375,17519):
            p=Replay(dict(self.payload,rows=self.payload['rows'][:i+1]));a=self.r.frame(i,archive_limit=10000);b=p.frame(i,archive_limit=10000)
            self.assertEqual(a['archive'],b['archive']);self.assertEqual(a['active_counts'],b['active_counts'])
            self.assertTrue(all(e['at']<=i and e['start']<=i for e in a['archive']['items']))
        old=self.r.frame(10000,archive_limit=10000)['archive']['items'][-1]
        self.assertIn(old,self.r.frame(10000,inspect_id=old['id'])['events'])
        future=self.r.frame(10000,archive_limit=10000)['archive']['items'][0]
        self.assertNotIn(future['id'],[e['id'] for e in self.r.frame(0,inspect_id=future['id'])['events']])
    def test_original_strong_review_unchanged(self):
        self.assertEqual(self.r.events,project(self.payload['rows']))
        self.assertTrue(all(e['kind'] in ('change','quality') for e in self.r.events))
        self.assertEqual(self.r.next_event(570),572)
    def test_all_uncovered_outside_samples_visible(self):
        active={}; by={}
        for e in self.r.timeline:by.setdefault(e['at'],[]).append(e)
        for row in self.r.rows:
            for e in by.get(row['i'],[]):
                key=(e['channel'],e['kind'])
                if e['state'] in ('CLOSED','RESOLVED','INCONCLUSIVE'):active.pop(key,None)
                else:active[key]=e
            for j,c in enumerate(row['channels']):
                lo,hi=c['band'];a=c['actual']
                if c['status']=='VALID' and a is not None and lo is not None and hi is not None and (a<lo or a>hi):
                    self.assertTrue((j,'band') in active or (j,'change') in active,(row['i'],j))
    @staticmethod
    def sample(i,a=0,valid=True):
        c=dict(actual=a,expected=0,delta=a,band=[-1,1],status='VALID' if valid else 'MISSING',reason='observed' if valid else 'missing',z=2,review=False)
        if not valid:c.update(actual=None,delta=None)
        return dict(i=i,channels=[c])
    def test_dedup_close_direction_and_gap(self):
        rows=[self.sample(0,2),self.sample(1,3),self.sample(2,-2),self.sample(3,0),self.sample(4,2),self.sample(6,2),self.sample(7,valid=False)]
        es=project_band_watches(rows,[])
        self.assertEqual([e['state'] for e in es],['WATCH','CONTINUING','INCONCLUSIVE','WATCH','CLOSED','WATCH','INCONCLUSIVE','WATCH','INCONCLUSIVE'])
        self.assertEqual(es[0]['id'],es[1]['id']);self.assertEqual(es[1]['samples'],2)
        self.assertEqual(es[1]['peak_delta'],3);self.assertEqual(len({e['id'] for e in es}),4)
    def test_escalation_has_link_not_second_watch(self):
        rows=[self.sample(0,2),self.sample(1,10),self.sample(2,11),self.sample(3,0),self.sample(4,0)]
        rows[1]['channels'][0].update(review=True,z=10);rows[2]['channels'][0].update(review=True,z=11)
        strong=project(rows);es=project_band_watches(rows,strong)
        self.assertEqual(len(es),2);self.assertEqual(es[1]['title'],'Band watch escalated');self.assertEqual(es[1]['review_id'],strong[0]['id']);self.assertEqual(es[0]['id'],es[1]['id'])
