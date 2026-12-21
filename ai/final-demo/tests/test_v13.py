import json,sys,unittest,copy,hashlib
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT))
from app import Replay
from marine.lifecycle import project,is_active
from marine.analytics import summarize

class LifecycleAnalytics(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.payload=json.loads((ROOT/'data/replay.json').read_text());cls.r=Replay(cls.payload)
    def test_original_artifacts(self):
        for name,h in [('replay.json','8e40df8e4079bec03090ecf641c335176aa2bc20626ba60a430c3d892318f5ab'),('models.joblib','34961383b6ad729e6e93033ffc6e2611c77d74bc12ff17b9645513b2f165a2d7')]:
            self.assertEqual(hashlib.sha256((ROOT/'data'/name).read_bytes()).hexdigest(),h)
    def test_actual_recovery(self):
        i=self.r.scenes['change']['i']+2;eid=f'{i}-3-change'
        states=[]
        for k in range(i,i+6):
            e=next(e for e in self.r.frame(k)['events'] if e['id']==eid)
            states.append(e['state']);self.assertEqual(e['duration_min'],(k-i)*30)
            self.assertAlmostEqual(e['peak_delta'],13.940469854836564)
        self.assertEqual(states,['OPEN','PERSISTENT','RECOVERING','RECOVERING','RECOVERING','RESOLVED'])
        self.assertEqual(self.r.next_event(i),next(e['at'] for e in self.r.events if e['at']>i and e['at']==e['start']))
    def test_prefix(self):
        for i in [0,574,577,1752,8000]:
            partial=Replay(dict(self.payload,rows=self.payload['rows'][:i+1]))
            a=self.r.frame(i,336,True);b=partial.frame(i,336,True)
            for k in ['history','current','future','events','active','analytics']:
                self.assertEqual(a[k],b[k],(i,k))
    def test_analytics_exact(self):
        a=self.r.frame(623,48,True)['analytics'];self.assertEqual(a['through'],623);self.assertEqual(a['first'],576)
        self.assertEqual(a['previous_n'],48)
        for j,c in enumerate(a['channels']):
            rows=self.r.rows[576:624];v=[r['channels'][j]['actual'] for r in rows if r['channels'][j]['status']=='VALID']
            self.assertEqual(c['current']['n'],len(v));self.assertAlmostEqual(c['current']['mean'],sum(v)/len(v));self.assertEqual(c['day']['n']+c['night']['n'],len(v))
            pairs=[]
            for r in rows:
                q=r['channels'][j];base=self.r.rows[r['i']-6]['channels'][j]['p30']['value']
                if q['status']=='VALID' and q['expected'] is not None and base is not None:pairs.append((abs(q['actual']-q['expected']),abs(q['actual']-base)))
            self.assertEqual(c['paired_n'],len(pairs));self.assertAlmostEqual(c['mae'],sum(x[0] for x in pairs)/len(pairs));self.assertAlmostEqual(c['baseline_mae'],sum(x[1] for x in pairs)/len(pairs))
    def test_empty_analytics(self):
        a=self.r.frame(0,336,True)['analytics'];self.assertEqual(a['previous_n'],0)
        for c in a['channels']:self.assertIsNone(c['previous']['mean']);self.assertIsNone(c['mae']);self.assertEqual(c['paired_n'],0)
    def test_inconclusive(self):
        rows=copy.deepcopy(self.payload['rows'][572:575]);rows[-1]['channels'][3].update(status='MISSING',actual=None,delta=None,review=False,reason='missing')
        e=[e for e in project(rows) if e['kind']=='change' and e['channel']==3];self.assertEqual(e[-1]['state'],'INCONCLUSIVE');self.assertFalse(is_active(e[-1]));self.assertEqual(len({x['id'] for x in e}),1)
    def test_recovery_reset(self):
        rows=copy.deepcopy(self.payload['rows'][572:578]);c=rows[2]['channels'][3];c.update(actual=c['expected'],delta=0,review=False)
        e=[e for e in project(rows) if e['kind']=='change' and e['channel']==3];self.assertEqual([x['in_band_count'] for x in e],[0,0,1,0,1,2]);self.assertEqual(e[-1]['state'],'RESOLVED')
    def test_unreliable_no_confirm(self):
        rows=copy.deepcopy(self.payload['rows'][572:574]);rows[1]['channels'][3].update(status='SUSPECT',reason='rate')
        e=[e for e in project(rows) if e['kind']=='change' and e['channel']==3];self.assertEqual(e[-1]['state'],'OPEN');self.assertFalse(e[-1]['ever_persistent'])
