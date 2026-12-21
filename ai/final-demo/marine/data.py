import hashlib, json, zipfile, io
import numpy as np
import pandas as pd
C=['temp_c','sal_psu','ph','turb_native']
W=['air_temp_c','rh_pct','wind_ms','wind_deg','rain_mm_15min']
FLAGS=['F_Temp','F_Sal','F_pH','F_Turb','F_ATemp','F_RH','F_WSpd','F_Wdir','F_TotPrcp']

def sha(b): return hashlib.sha256(b).hexdigest()
def load(path,cfg):
    assert sha(open(path,'rb').read())==cfg['data_sha256'], 'ZIP hash mismatch'
    parts={k:[] for k in ['observations','reference','qc']}; checks=[]
    with zipfile.ZipFile(path) as z:
        m=json.loads(z.read('manifest.json')); assert len(m['sha256'])==6
        expected={f'development/{s}/{k}.csv' for s in ('train','validation') for k in parts}
        assert set(m['sha256'])==expected
        assert m['calendar']=='UTC-05:00' and m['step_minutes']==15
        for s,n in [('train',70080),('validation',35040)]:
            frames={}
            for k in parts:
                p=f'development/{s}/{k}.csv'; b=z.read(p); assert sha(b)==m['sha256'][p],p
                checks.append({'file':p,'sha256':sha(b),'status':'PASS'})
                d=pd.read_csv(io.BytesIO(b),low_memory=False); assert len(d)==n
                d['time_utc']=pd.to_datetime(d.time_utc,utc=True); assert d.station.eq(cfg['station']).all()
                assert not d.duplicated(['station','time_utc']).any() and d.time_utc.is_monotonic_increasing
                assert d.time_utc.diff().dropna().eq(pd.Timedelta(minutes=15)).all()
                assert list(d.columns)==(['time_utc','station']+ (FLAGS+['F_Record_water','F_Record_met'] if k=='qc' else C+W))
                frames[k]=d; parts[k].append(d)
            o,r,q=[frames[k] for k in parts]
            assert o[['station','time_utc']].equals(r[['station','time_utc']]) and o[['station','time_utc']].equals(q[['station','time_utc']])
            for c,f in zip(C+W,FLAGS):
                # flag may include explanatory text after numeric code
                ok=q[f].astype(str).str.extract(r'<(-?\d+)>')[0].eq('0') & pd.to_numeric(o[c],errors='coerce').notna()
                assert r[c].notna().equals(ok),(s,c)
                assert np.array_equal(r.loc[ok,c].to_numpy(),o.loc[ok,c].to_numpy()),(s,c)
    o,r,q=[pd.concat(parts[k],ignore_index=True) for k in parts]
    assert o.time_utc.iloc[0]==pd.Timestamp('2021-01-01T05:00Z') and o.time_utc.iloc[-1]==pd.Timestamp('2024-01-01T04:45Z')
    assert o.time_utc.diff().dropna().eq(pd.Timedelta(minutes=15)).all()
    return o,r,q,checks
