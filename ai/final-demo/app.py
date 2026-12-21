"""Offline, single-process historical replay. Runtime needs only Python stdlib."""
import argparse,json,webbrowser,threading
from pathlib import Path
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from urllib.parse import urlsplit,parse_qs
from marine.lifecycle import project,is_active
from marine.analytics import summarize
from marine.bandwatch import project_band_watches
ROOT=Path(__file__).resolve().parent
class Replay:
    def __init__(self,payload):
        self.rows=payload['rows'];self.scenes=dict(payload['scenes'],band={'i':6373,'channel':2});self.metrics=payload['metrics'];self.events=project(self.rows)
        self.band_events=project_band_watches(self.rows,self.events)
        self.timeline=[]
        for e in sorted(self.events+self.band_events,key=lambda e:e['at']):
            c=self.rows[e['start']]['channels'][e['channel']]
            self.timeline.append(dict(e,onset_band=c['band'],onset_z=c.get('z')))
        # Replace legacy event transitions in frame rows without modifying the source artifact.
        by_index={}
        for e in self.timeline:by_index.setdefault(e['at'],[]).append(e)
        self.rows=[dict(r,events=by_index.get(r['i'],[])) for r in self.rows]
    def frame(self,i,span=48,analytics=False,archive_limit=40,archive_kind="all",inspect_id=None):
        if not 0<=i<len(self.rows) or span not in (48,336) or archive_limit<1 or archive_kind not in ('priority','all','band','change','quality','active'):raise ValueError('invalid cursor, span or archive filter')
        start=max(0,i-span+1);rows=self.rows[start:i+1]
        # Forecasts are issued at or before cursor. Never read future actuals.
        future=[]
        for k in range(max(0,i-5),i+1):
            future.append(dict(issued=k,target=k+6,channels=[c['p3'] for c in self.rows[k]['channels']]))
        # Merge latest event states causally across the full observed archive.
        ev={}
        for e in self.timeline:
            if e['at']>i:break
            ev[e['id']]=e
        visible=sorted(ev.values(),key=lambda e:(e['start'],e['id']),reverse=True)
        active_counts={kind:sum(e['kind']==kind and is_active(e) for e in visible) for kind in ('band','change','quality')}
        archive_counts={kind:sum(e['kind']==kind for e in visible) for kind in ('band','change','quality')}
        if archive_kind == 'priority':
            filtered = [e for e in visible if e['kind'] != 'band' or 'priority_at' in e]
            filtered.sort(key=lambda e: e.get('priority_at', e['start']), reverse=True)
        else:
            filtered=[e for e in visible if archive_kind=='all' or (archive_kind=='active' and is_active(e)) or e['kind']==archive_kind]
        chart_events=[e for e in visible if e['start']>=start or is_active(e) or e['id']==inspect_id]
        result=dict(i=i,total=len(self.rows),current=self.rows[i],history=rows,future=future,events=chart_events,active=sum(active_counts.values()),active_counts=active_counts,archive=dict(items=filtered[:archive_limit],total=len(filtered),counts=archive_counts,kind=archive_kind))
        result['archive']['active'] = sum(is_active(e) for e in filtered)
        if analytics:result['analytics']=summarize(self.rows,i,span)
        return result
    def next_event(self,i):
        if not 0 <= i < len(self.rows):
            raise ValueError('invalid cursor')
        return next((e['at'] for e in self.events if e['at']>i and e['at']==e['start'] and e['state']=='OPEN'),i)

def handler(replay):
    class Handler(BaseHTTPRequestHandler):
        def send_json(self,obj,status=200):self.send_bytes(json.dumps(obj,allow_nan=False,separators=(',',':')).encode(),'application/json',status)
        def send_bytes(self,body,mime,status=200):
            self.send_response(status);self.send_header('Content-Type',mime);self.send_header('Content-Length',str(len(body)));self.send_header('Cache-Control','no-store');self.send_header('X-Content-Type-Options','nosniff');self.send_header('Content-Security-Policy',"default-src 'self'; style-src 'self' 'unsafe-inline'; script-src 'self'; img-src 'self' data:; font-src 'self' data:; connect-src 'self'; object-src 'none'; frame-ancestors 'none'");self.end_headers();self.wfile.write(body)
        def do_GET(self):
            u=urlsplit(self.path);q=parse_qs(u.query)
            try:
                if u.path=='/api/meta':return self.send_json(dict(scenes=replay.scenes,total=len(replay.rows),station='APAESWQ',mode='Historical Replay'))
                if u.path=='/api/frame':return self.send_json(replay.frame(int(q.get('i',['0'])[0]),int(q.get('span',['48'])[0]),q.get('analytics',['0'])[0]=='1',int(q.get('limit',['40'])[0]),q.get('kind',['all'])[0],q.get('inspect',[None])[0]))
                if u.path=='/api/next':return self.send_json(dict(i=replay.next_event(int(q.get('i',['0'])[0]))))
                if u.path=='/api/offline':return self.send_json(dict(label='Offline validation — full 2023, paired QC0 targets',metrics=replay.metrics))
                files={'/':('index.html','text/html; charset=utf-8'),'/style.css':('style.css','text/css'),'/dashboard.js':('dashboard.js','text/javascript')}
                if u.path in files:
                    name,mime=files[u.path];return self.send_bytes((ROOT/'static'/name).read_bytes(),mime)
                self.send_json({'error':'not found'},404)
            except (ValueError,KeyError):self.send_json({'error':'invalid request'},400)
        def log_message(self,*args):pass
    return Handler

def main():
    p=argparse.ArgumentParser();p.add_argument('--port',type=int,default=8765);p.add_argument('--no-browser',action='store_true');a=p.parse_args()
    r=Replay(json.loads((ROOT/'data/replay.json').read_text(encoding='utf-8')));server=ThreadingHTTPServer(('127.0.0.1',a.port),handler(r));url=f'http://127.0.0.1:{a.port}/';print('Marine IoT • Historical Replay\n'+url+'\nCtrl+C to stop.',flush=True)
    if not a.no_browser:threading.Timer(.4,lambda:webbrowser.open(url)).start()
    try:server.serve_forever()
    except KeyboardInterrupt:pass
    finally:server.server_close()
if __name__=='__main__':main()
