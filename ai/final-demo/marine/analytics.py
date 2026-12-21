"""Windowed analytics computed only from already available replay rows."""
from collections import defaultdict
from statistics import mean
from datetime import date,timedelta


def summarize(rows, i, span):
    first=max(0,i-span+1)
    window=rows[first:i+1]
    previous=rows[max(0,first-span):first]
    def avg(rs,j):
        vals=[r['channels'][j]['actual'] for r in rs if r['channels'][j]['status']=='VALID' and r['channels'][j]['actual'] is not None]
        return {'mean':mean(vals) if vals else None,'n':len(vals),'total':len(rs)}
    groups=defaultdict(list)
    blocks=defaultdict(list)
    for r in window:
        groups[r['i']//48].append(r)
        blocks[r['i']//6].append(r)
    channels=[]
    for j in range(4):
        day=[r for r in window if 12<=r['i']%48<36];night=[r for r in window if not 12<=r['i']%48<36]
        paired=[]
        for r in window:
            k=r['i'];c=r['channels'][j]
            if k<6 or c['status']!='VALID' or c['actual'] is None or c['expected'] is None:continue
            e1=rows[k-6]['channels'][j]['p30']['value']
            if e1 is not None:paired.append((abs(c['actual']-c['expected']),abs(c['actual']-e1)))
        channels.append(dict(current=avg(window,j),previous=avg(previous,j),day=avg(day,j),night=avg(night,j),
          observed=sum(r['channels'][j]['actual'] is not None for r in window),
          daily=[dict(date=str(date(2023,1,1)+timedelta(days=d)),**avg(rs,j)) for d,rs in groups.items()],
          blocks=[dict(date=f'{date(2023,1,1)+timedelta(days=b//8)} {b%8*3:02d}:00',**avg(rs,j)) for b,rs in blocks.items()],
          paired_n=len(paired),mae=mean(x[0] for x in paired) if paired else None,baseline_mae=mean(x[1] for x in paired) if paired else None))
    return dict(first=first,through=i,span=span,previous_n=len(previous),channels=channels)
