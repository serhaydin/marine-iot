import math
import numpy as np
import pandas as pd
from .data import C

class Quality:
    """Per station and channel; no labels, no lookahead. Safe value expires."""
    def __init__(self,cfg): self.cfg=cfg['quality']; self.step_min=cfg['step_min']; self.states={}
    def step(self,station,t,values):
        t=pd.Timestamp(t); out=[]
        for j,(c,v) in enumerate(zip(C,values)):
            key=(station,c); old=self.states.get(key,(None,None,0,None,None))
            prev_t,prev,run,safe_t,safe=old
            if prev_t is not None and t<=prev_t: raise ValueError('non-increasing observation')
            consecutive=prev_t is not None and t-prev_t==pd.Timedelta(minutes=self.step_min)
            status='VALID'; reason='observed'; high=False
            if v is None or (isinstance(v,str) and not v.strip()): status,reason,high='MISSING','missing',True; x=np.nan
            else:
                try: x=float(v)
                except (ValueError,TypeError): x=np.nan; status,reason,high='INVALID','non_numeric',True
                else:
                    if np.isnan(x): status,reason,high='MISSING','missing',True
                    elif not np.isfinite(x): status,reason,high='INVALID','nonfinite',True
                    elif c=='ph' and x in self.cfg['invalid_ph_codes']: status,reason,high='INVALID','ph_sentinel',True
            valid_number=status=='VALID'
            run=(run+1 if consecutive and prev is not None and x==prev else 1) if valid_number else 0
            if valid_number:
                if run>=self.cfg['flat_steps'][j]: status,reason,high='SUSPECT','flatline',True
                elif consecutive and prev is not None:
                    d=abs(x-prev)
                    if d>self.cfg['rate_high'][j]: status,reason,high='SUSPECT','extreme_rate',True
                    elif d>self.cfg['rate_suspect'][j]: status,reason='SUSPECT','rate'
                elif prev_t is not None and (not consecutive or prev is None): reason='after_gap'
            if valid_number and not high: safe_t,safe=t,x
            age=(t-safe_t).total_seconds()/60 if safe_t is not None else np.inf
            usable=float(safe) if safe is not None and age<=self.cfg['max_age_min'] else np.nan
            self.states[key]=(t,x if valid_number else None,run,safe_t,safe)
            out.append((status,reason,usable,age))
        return out

def replay(o,cfg):
    q=Quality(cfg); out=[]
    for row in o[['station','time_utc']+C].itertuples(index=False,name=None): out.append(q.step(row[0],row[1],row[2:]))
    return np.array(out,dtype=object)
