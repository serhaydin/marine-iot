"""Causal presentation event lifecycle. No reference/QC labels or future rows.
The existing strong review threshold is supplied by the frozen replay builder.
"""
TERMINAL = frozenset({'CLOSED', 'RESOLVED', 'INCONCLUSIVE'})


def is_active(event):
    return event['state'] not in TERMINAL


def project(rows):
    active, output = {}, []
    for row in rows:
        n = row['i']
        for j, c in enumerate(row['channels']):
            status, reason = c['status'], c['reason']
            a, p, d = c['actual'], c['expected'], c['delta']
            lo, hi = c['band']
            valid = status == 'VALID' and a is not None
            assessable = a is not None and p is not None and lo is not None and hi is not None
            inband = assessable and lo <= a <= hi
            direction = 'up' if d is not None and d > 0 else 'down'
            strong = bool(c['review'] and assessable and (valid or (status == 'SUSPECT' and reason in ('rate', 'extreme_rate'))))
            def update(old, state, title, why, **extra):
                e = dict(old, state=state, title=title, why=why, at=n,
                         duration_min=(n-old['start'])*30, latest_actual=a,
                         latest_expected=p, latest_delta=d, **extra)
                output.append(e)
                return e
            def new(kind, direction, title, why):
                e = dict(id=f'{n}-{j}-{kind}', channel=j, kind=kind, direction=direction,
                         title=title, why=why, state='OPEN', at=n, start=n, actual=a,
                         expected=p, delta=d, reason=reason, duration_min=0,
                         latest_actual=a, latest_expected=p, latest_delta=d,
                         peak_delta=d, in_band_count=0, ever_persistent=False,
                         last_strong=n if kind=='change' else None)
                output.append(e)
                return e
            qkey = (j,'quality'); old = active.get(qkey)
            if old and (status == 'VALID' or reason != old['direction']):
                cleared = status == 'VALID'
                update(old, 'CLOSED' if cleared else 'INCONCLUSIVE', 'Quality flag cleared' if cleared else 'Quality flag changed',
                       'Current observation passes causal quality checks; this does not establish water safety.' if cleared else 'A different quality condition prevents confirming recovery.')
                active.pop(qkey); old = None
            if status != 'VALID' and old is None:
                active[qkey] = new('quality',reason,'Sensor reliability','Measurement flagged by causal quality checks; cause is not established.')
            elif old:
                active[qkey] = update(old,old['state'],old['title'],old['why'])
            key=(j,'change'); old=active.get(key)
            if old and ((not valid and not strong) or not assessable or (strong and direction != old['direction'])):
                why = 'Reliable comparable evidence unavailable; recovery cannot be established.' if not (strong and direction != old['direction']) else 'Strong deviation reversed direction; previous episode cannot be resolved as normal.'
                update(old,'INCONCLUSIVE','Review inconclusive',why)
                active.pop(key); old=None
            if old is None:
                if strong:
                    active[key]=new('change',direction,'Review candidate','Outside the earlier 3-hour forecast band and robust residual threshold. Cause unknown.')
                continue
            peak=old['peak_delta']
            if d is not None and (peak is None or abs(d)>abs(peak)):peak=d
            count=old['in_band_count']+1 if valid and inband else 0
            # An earlier persistent run is history, not evidence for a new run.
            persistent=strong and valid and old['last_strong']==n-1
            if strong:
                state='PERSISTENT' if persistent else 'OPEN'
                title='Persistent change candidate' if persistent else 'Review candidate'
                why='Consecutive strong same-direction observations; cause not confirmed.' if persistent else 'Strong deviation requires additional reliable evidence; cause unknown.'
            elif count>=2:
                state,title,why='RESOLVED','Review resolved','Two consecutive reliable observations returned inside their expected bands. Statistical recovery only; not a water-safety conclusion.'
            else:
                state,title,why='RECOVERING','Recovery watch','Strong review threshold no longer met. Awaiting two consecutive reliable in-band observations; recovery is not yet established.'
            ev=update(old,state,title,why,peak_delta=peak,in_band_count=count,ever_persistent=old['ever_persistent'] or persistent,last_strong=n if strong else old['last_strong'])
            if is_active(ev):active[key]=ev
            else:active.pop(key)
    return output
