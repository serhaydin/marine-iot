import os
for k in ('OMP_NUM_THREADS','OPENBLAS_NUM_THREADS','MKL_NUM_THREADS'):os.environ[k]='2'
import argparse,json,platform
from pathlib import Path
from collections import deque
import numpy as np,pandas as pd,sklearn,joblib
from marine.data import load,C
from marine.features import phase,cadence,features,valid_history,target
from marine.quality import replay
from marine.forecast import fit_one
ROOT=Path(__file__).parent
MODELS=['E3','E1','E2_w24','E2_w24']; FLOORS=[.1,.2,.05,1.]
def finite(x):return float(x) if np.isfinite(x) else None
def predictions(o,safe,models):
    x=features(o,safe,30); hist=valid_history(safe,30); p=safe.copy()
    for j,m in enumerate(MODELS):
        if m!='E1':
            ok=hist[:,j];p[:,j]=np.nan;p[ok,j]=models[j].predict(x[m][ok])
    return p

def make_rows(o,qr,p3,cut):
    raw=o[C].to_numpy(float);safe=qr[:,:,2].astype(float);rows=[]; err=[[deque(maxlen=336) for j in C] for h in (1,6)]; res=[deque(maxlen=48) for j in C]; active={}; events=[]
    for i in range(cut,len(o)):
        n=i-cut;t=o.time_utc.iloc[i].isoformat();channels=[]; changes=[]
        for j,c in enumerate(C):
            st,reason,v,age=qr[i,j]; display=None if st in ('INVALID','MISSING') else finite(raw[i,j])
            previous=rows[n-6]['channels'][j]['p3'] if n>=6 else None
            exp=previous['value'] if previous else None; delta=display-exp if display is not None and exp is not None else None
            while res[j] and res[j][0][0]<n-48:res[j].popleft()
            hist=np.asarray([v for _,v in res[j]]); z=None
            if delta is not None and len(hist)>=12:
                med=np.median(hist);z=float((delta-med)/max(FLOORS[j],1.4826*np.median(np.abs(hist-med))))
            outside=bool(previous and previous['lo'] is not None and display is not None and (display<previous['lo'] or display>previous['hi']))
            anomaly=delta is not None and outside and z is not None and abs(z)>=6
            signals={}
            if st!='VALID':signals['quality']=(reason,'Sensor reliability','Measurement flagged by causal quality checks; cause is not established.')
            if anomaly and (st=='VALID' or (st=='SUSPECT' and reason in ('rate','extreme_rate'))):
                direction='up' if delta>0 else 'down';signals['change']=(direction,'Review candidate','Outside the earlier 3-hour forecast band and robust residual threshold. Cause unknown.')
            for kind in ('quality','change'):
                key=(j,kind);old=active.get(key);sig=signals.get(kind)
                if old and (sig is None or sig[0]!=old['direction']):
                    changes.append(dict(old,state='CLOSED',at=n,title='Review closed' if kind=='change' else 'Quality flag cleared'));active.pop(key);old=None
                if sig:
                    direction,title,why=sig
                    if old is None:
                        ev=dict(id=f'{n}-{j}-{kind}',channel=j,kind=kind,direction=direction,title=title,why=why,state='OPEN',at=n,start=n,actual=display,expected=exp,delta=delta,reason=reason)
                        active[key]=ev;changes.append(ev.copy())
                    elif kind=='change' and st=='VALID' and old['state']=='OPEN':
                        ev=dict(old,state='PERSISTENT',at=n,title='Persistent change candidate',why='Consecutive same-direction deviation; latest observation passes causal quality checks. Cause not confirmed.');active[key]=ev;changes.append(ev.copy())
            if st=='VALID' and display is not None:
                for k,h in enumerate((1,6)):
                    if n>=h:
                        prior=rows[n-h]['channels'][j]['p30' if h==1 else 'p3']['value']
                        if prior is not None:err[k][j].append(abs(display-prior))
                if delta is not None:res[j].append((n,delta))
            def forecast(k,value):
                value=finite(value);e=err[k][j];w=float(np.quantile(e,.9)) if len(e)>=48 else None
                return dict(value=value,lo=value-w if value is not None and w is not None else None,hi=value+w if value is not None and w is not None else None,n=len(e))
            channels.append(dict(actual=display,status=st,reason=reason,age=finite(age),safe=finite(v),p30=forecast(0,safe[i,j]),p3=forecast(1,p3[i,j]),expected=exp,delta=delta,band=[previous['lo'],previous['hi']] if previous else [None,None],z=z,review=anomaly))
        rows.append(dict(i=n,t=t,channels=channels,events=changes));events.extend(changes)
    return rows,events

def build(path):
    cfg=json.loads((ROOT/'config.json').read_text());o,r,q,checks=load(path,cfg);o,r=[phase(d,'30A') for d in (o,r)];cfg=cadence(cfg,'30A');cut=35040;assert len(o)==52560 and o.time_utc.iloc[cut]==pd.Timestamp('2023-01-01T05:00Z');assert r.iloc[cut:][C].notna().all(axis=1).sum()==16391
    qr=replay(o,cfg);safe=qr[:,:,2].astype(float);x=features(o,safe,30);hist=valid_history(safe,30);y=target(r[C],180,30);models={}
    for j,m in enumerate(MODELS):
        if m!='E1':
            idx=np.flatnonzero(hist[:cut-6,j]);models[j]=fit_one(x[m],y[:,j],idx,cfg)
    joblib.dump(dict(models=models,step=30,model_ids=MODELS,train_end='2022-12-31 EST',data_sha256=cfg['data_sha256']),ROOT/'data/models.joblib')
    p3=predictions(o,safe,models);rows,events=make_rows(o,qr,p3,cut)
    metrics=[]
    for h in (30,180):
        step=h//30;truth=target(r[C],h,30);p=safe if h==30 else p3
        for j,c in enumerate(C):
            a=truth[cut:-step,j];b=p[cut:-step,j];e=safe[cut:-step,j];ok=np.isfinite(a)&np.isfinite(b)&np.isfinite(e);eligible=np.isfinite(a)
            metrics.append(dict(channel=j,horizon=h,model='E1' if h==30 else MODELS[j],mae=float(np.mean(abs(a[ok]-b[ok]))),baseline=float(np.mean(abs(a[ok]-e[ok]))),n=int(ok.sum()),coverage=float(ok.sum()/eligible.sum())))
    normal=next(i for i in range(336,len(rows)) if all(not z['events'] and all(c['status']=='VALID' for c in z['channels']) for z in rows[i-24:i+1]))
    sensor_candidates=[e for e in events if e['kind']=='quality' and e['state']=='OPEN' and e['at']>336]
    sensor=next((e for e in sensor_candidates if e['reason']=='ph_sentinel'),None) or next((e for e in sensor_candidates if e['reason'] in ('missing','non_numeric','nonfinite','flatline')),None) or sensor_candidates[0]
    change=next(e for e in events if e['kind']=='change' and e['state']=='PERSISTENT' and e['start']>336 and MODELS[e['channel']]!='E1')
    scenes=dict(normal=dict(i=normal,channel=0),sensor=dict(i=sensor['at']-2,channel=sensor['channel']),change=dict(i=change['start']-2,channel=change['channel']))
    payload=dict(rows=rows,metrics=metrics,scenes=scenes,events=events,source_sha256=cfg['data_sha256'])
    (ROOT/'data/replay.json').write_text(json.dumps(payload,allow_nan=False,separators=(',',':')))
    (ROOT/'data/build_verification.json').write_text(json.dumps(dict(source_checks=checks,train_rows=cut,replay_rows=len(rows),scenes=scenes,scene_dates={k:rows[v['i']]['t'] for k,v in scenes.items()},events=len(events),metrics=metrics,versions=dict(python=platform.python_version(),numpy=np.__version__,pandas=pd.__version__,sklearn=sklearn.__version__,joblib=joblib.__version__)),indent=2))
    print('PASS',len(rows),len(events),scenes,metrics);print('Scenes:',sensor,change)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('source');build(p.parse_args().source)
