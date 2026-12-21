"""Informational forecast-band episodes; independent of the strong review detector.
Only uses values already present in each replay row and causal review transitions.
"""
from marine.lifecycle import is_active


def outside_direction(c):
    a = c['actual']
    lo, hi = c['band']
    if c['status'] != 'VALID' or None in (a, c['expected'], c['delta'], lo, hi):
        return None
    return 'down' if a < lo else 'up' if a > hi else 'inside'


def priority_reason(samples, channel, outside_count):
    """Display policy only. Never changes a prediction, review or quality flag."""
    lo, hi = channel['band']
    if hi > lo and abs(channel['delta']) >= hi - lo:
        return 'large'  # twice the empirical half-width
    if samples >= 3:  # 00, 30, 60 minutes on the 30A grid
        return 'sustained'
    if outside_count >= 2:
        return 'concurrent'
    return None


def project_band_watches(rows, review_events):
    by_step = {}
    for event in review_events:
        if event['kind'] == 'change':
            by_step.setdefault(event['at'], []).append(event)
    reviews, active, out = {}, {}, []
    prev = None
    for row in rows:
        n = row['i']
        for event in by_step.get(n, ()):
            j = event['channel']
            if is_active(event):
                reviews[j] = event
            else:
                reviews.pop(j, None)
        gap = prev is not None and n != prev + 1
        prev = n
        directions = [outside_direction(c) for c in row['channels']]
        outside_count = sum(d in ('up', 'down') for d in directions)
        for j, c in enumerate(row['channels']):
            a, p, d = c['actual'], c['expected'], c['delta']
            lo, hi = c['band']
            comparable = directions[j] is not None
            direction = None if directions[j] == 'inside' else directions[j]
            old = active.get(j)
            linked = reviews.get(j)
            if old and (gap or linked or not comparable or direction != old['direction']):
                if gap or not comparable:
                    state,title,why = 'INCONCLUSIVE','Band watch inconclusive','Reliable consecutive evidence unavailable; return to expected behaviour cannot be established.'
                elif linked:
                    state,title,why = 'CLOSED','Band watch escalated','A stronger review now covers this channel. The watch is not a separate confirmed anomaly.'
                elif direction is None:
                    state,title,why = 'CLOSED','Back inside band','Current reliable observation is inside its expected band; not a water-safety conclusion.'
                else:
                    state,title,why = 'INCONCLUSIVE','Band direction changed','The deviation changed direction without an observed in-band return.'
                out.append(dict(old, state=state, title=title, why=why, at=n,
                                duration_min=(n-old['start'])*30, latest_actual=a,
                                latest_expected=p, latest_delta=d, review_id=linked['id'] if linked else None))
                active.pop(j); old = None
            if not direction or linked:
                continue
            if old is None:
                ev = dict(id=f'{n}-{j}-band', channel=j, kind='band', direction=direction,
                          state='WATCH', title='Outside forecast band',
                          why='Reliable observation outside the empirical 3-hour forecast interval. Strong review criteria not met; cause unknown.',
                          start=n, at=n, actual=a, expected=p, delta=d, reason=c['reason'],
                          onset_band=[lo,hi], onset_z=c.get('z'), duration_min=0, peak_delta=d,
                          latest_actual=a, latest_expected=p, latest_delta=d, samples=1)
            else:
                peak = d if abs(d)>abs(old['peak_delta']) else old['peak_delta']
                ev = dict(old, state='CONTINUING', title='Continuing band deviation',
                          why='Consecutive reliable observations outside the band in the same direction. This is a statistical watch, not a confirmed environmental event.',
                          at=n, duration_min=(n-old['start'])*30, peak_delta=peak,
                          latest_actual=a, latest_expected=p, latest_delta=d, samples=old['samples']+1)
            # Keep the first promotion through closure, without editing older frames.
            if 'priority_at' not in ev:
                reason = priority_reason(ev['samples'], c, outside_count)
                if reason:
                    ev.update(priority_at=n, priority_reason=reason)
            out.append(ev); active[j] = ev
    return out
