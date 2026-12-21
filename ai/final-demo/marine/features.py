import numpy as np
import pandas as pd
from .data import C,W

def phase(o, name):
    if name=='15':return o.copy().reset_index(drop=True)
    return o[o.time_utc.dt.minute.mod(30).eq(0 if name=='30A' else 15)].copy().reset_index(drop=True)

def cadence(cfg,name):
    import copy
    c=copy.deepcopy(cfg); step=15 if name=='15' else 30; c['step_min']=step;c['phase']=name
    q=c['quality']; q['flat_steps']=[int(np.ceil((n-1)*15/step))+1 for n in q['flat_steps']]; q['history_min_steps']=int(np.ceil(45/step))+1
    for k in ('rate_suspect','rate_high'):q[k]=[v*step/15 for v in q[k]]
    e=c['events'];e['window_steps']=1440//step;e['min_history']=360//step;e['close_steps']=60//step;e['ewma_alpha']=1-(1-e['ewma_alpha'])**(step/15)
    return c

def weather_features(met,issues,delay):
    # Complete original 15-minute measurement grid, fixed scenario availability.
    raw=met.set_index('time_utc')[W].astype(float).replace([np.inf,-np.inf],np.nan)
    raw=raw.reindex(pd.date_range(raw.index.min(),raw.index.max(),freq='15min'))
    raw.loc[raw.air_temp_c.eq(-99),'air_temp_c']=np.nan;raw.loc[~raw.rh_pct.between(0,100),'rh_pct']=np.nan
    raw.loc[raw.rain_mm_15min.lt(0),'rain_mm_15min']=np.nan
    wind=raw.pop('wind_deg')*np.pi/180;raw['wind_sin']=np.sin(wind);raw['wind_cos']=np.cos(wind)
    r=raw.rain_mm_15min
    a=pd.concat([raw,raw.rolling(13,min_periods=7).mean(),r.rolling(96,min_periods=96).sum(),r.rolling(288,min_periods=288).sum()],axis=1)
    return a.reindex(pd.DatetimeIndex(issues)-pd.Timedelta(minutes=delay)).to_numpy(np.float32)

def features(o,safe,step=15,met=None):
    if o.station.nunique()!=1 or not o.time_utc.diff().dropna().eq(pd.Timedelta(minutes=step)).all():raise ValueError('station/grid')
    s=pd.DataFrame(safe,columns=C);base=s.to_numpy(np.float32);blocks={}
    for h in (1,3,6,24):
        n=h*60//step;roll=s.rolling(n+1,min_periods=max(2,n//2));lag=s.shift(n)
        blocks[h]=np.concatenate([lag,s-lag,roll.mean(),roll.std(),roll.count()/(n+1)],axis=1).astype('float32')
    times=o.time_utc-pd.Timedelta(hours=5);hour=times.dt.hour.to_numpy()+times.dt.minute.to_numpy()/60;day=times.dt.dayofyear.to_numpy()+hour/24
    cal=np.stack([np.sin(hour*2*np.pi/24),np.cos(hour*2*np.pi/24),np.sin(day*2*np.pi/365.2425),np.cos(day*2*np.pi/365.2425)],axis=1).astype('float32')
    d={f'E2_w{h}':np.concatenate([base]+[blocks[k] for k in blocks if k<=h],axis=1) for h in blocks};d['E3']=np.concatenate([d['E2_w6'],cal],axis=1)
    if met is not None:
        for delay in (15,60):d[f'E4_d{delay}']=np.concatenate([d['E3'],weather_features(met,o.time_utc,delay)],axis=1)
    return d

def valid_history(safe,step=15):
    n=int(np.ceil(45/step))+1
    return pd.DataFrame(np.isfinite(safe)).rolling(n,min_periods=n).sum().eq(n).to_numpy()
def seasonal(raw,h,step=15):return pd.DataFrame(raw).shift((1440-h)//step).to_numpy()
def target(r,h,step=15):return pd.DataFrame(r).shift(-h//step).to_numpy()
