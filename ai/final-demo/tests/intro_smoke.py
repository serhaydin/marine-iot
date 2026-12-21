"""Real backend API bridge, visual intro/ambient-only regression. Playwright optional."""
import sys, subprocess, time, urllib.request, json, os
from pathlib import Path
from playwright.sync_api import sync_playwright
ROOT=Path(__file__).resolve().parents[1]
OUT=Path(sys.argv[1]) if len(sys.argv)>1 else ROOT/'screenshots';OUT.mkdir(parents=True,exist_ok=True)
port=18766;base=f'http://127.0.0.1:{port}'
p=subprocess.Popen([sys.executable,'app.py','--no-browser','--port',str(port)],cwd=ROOT,stdout=subprocess.DEVNULL,stderr=subprocess.STDOUT)
try:
    for _ in range(60):
        try:
            with urllib.request.urlopen(base+'/api/meta',timeout=1): pass
            break
        except OSError: time.sleep(.2)
    else: raise RuntimeError('backend unavailable')
    def get(path):
        assert path.startswith('/api/')
        with urllib.request.urlopen(base+path,timeout=10) as r:return json.load(r)
    with sync_playwright() as pw:
        b=pw.chromium.launch(executable_path=os.getenv('CHROMIUM','/usr/bin/chromium'),headless=True,args=['--no-sandbox'])
        def open_page(reduced=False):
            page=b.new_page(viewport={'width':1366,'height':768},reduced_motion='reduce' if reduced else 'no-preference')
            errors=[];page.on('pageerror',lambda e:errors.append(str(e)))
            page.expose_function('fixture',get)
            html=(ROOT/'static/index.html').read_text().replace('<link rel="stylesheet" href="/style.css">','').replace('<script src="/dashboard.js"></script>','')
            page.set_content(html);page.add_style_tag(content=(ROOT/'static/style.css').read_text());page.evaluate('window.fetch=async(path)=>({ok:true,json:()=>window.fixture(path)})');page.add_script_tag(content=(ROOT/'static/dashboard.js').read_text());page.wait_for_selector('#boot-intro[open]');return page,errors
        page,errors=open_page();page.wait_for_selector('.chart-card');page.evaluate('document.fonts.ready');page.wait_for_timeout(700)
        assert page.evaluate('idx===336 && !playing && selected===null && frame.active===0')
        assert page.locator('#boot-intro').evaluate('(d)=>d.matches(":modal")')
        assert page.locator('.boot-radio-travel').evaluate('(e)=>getComputedStyle(e).animationName')=='boot-packet'
        before=page.locator('.boot-radio-travel').evaluate('(e)=>getComputedStyle(e).strokeDashoffset');page.wait_for_timeout(250);assert page.locator('.boot-radio-travel').evaluate('(e)=>getComputedStyle(e).strokeDashoffset')!=before
        assert page.locator('#boot-title').inner_text()=='Marine IoT'
        assert page.locator('.boot-bottom').inner_text()=='by Yiğit Önlü · Serhat Aydın · Utku Taha Polat'
        assert page.locator('.boot-sequence b').all_inner_texts()==['Sensors','LoRa','Forecasting']
        assert page.locator('.boot-sequence span').all_inner_texts()==['01\nSensors','02\nLoRa','03\nForecasting']
        assert page.locator('.boot-kicker').inner_text()=='Basics of IoT Final Demo'
        assert page.locator('.boot-sequence b').evaluate_all('(els)=>els.map(e=>getComputedStyle(e).animationDelay)')==['0s','0.8s','1.7s']
        assert page.locator('.boot-caption').count()==0
        assert page.locator('.boot-sequence b').first.evaluate('(e)=>getComputedStyle(e).animationName')=='boot-stage'
        assert all(name not in page.locator('footer').inner_text() for name in ('Yiğit Önlü','Serhat Aydın','Utku Taha Polat'))
        page.screenshot(path=str(OUT/'10_intro.png'))
        page.wait_for_selector('#boot-intro',state='hidden',timeout=7500);assert page.evaluate('idx===336 && !playing && selected===null')
        assert page.locator('.chart-card.tone-normal').count()==4
        a=page.evaluate("getComputedStyle(document.body,'::before').transform");page.wait_for_timeout(450);assert page.evaluate("getComputedStyle(document.body,'::before').transform")!=a
        assert all(name not in page.locator('body').inner_text() for name in ('Yiğit Önlü','Serhat Aydın','Utku Taha Polat'));page.screenshot(path=str(OUT/'01_dashboard.png'))
        # Smoke the main paths on the new layout after the modal disappears.
        page.locator('#step').click();page.wait_for_function('idx===337');assert not page.evaluate('playing')
        page.locator('#stats').click();page.wait_for_selector('#analytics-page:not([hidden])');page.wait_for_selector('.summary-card');assert page.locator('.summary-card').count()==4
        page.locator('#monitor').click();page.wait_for_selector('#monitor-page:not([hidden])');page.locator('#map-trigger').hover();page.wait_for_selector('.station.map-open');page.wait_for_selector('.map-stage.has-water');page.locator('#clock').hover();page.wait_for_function("document.querySelector('#map-preview').getAttribute('aria-hidden')==='true'")
        page.locator('#reset').click();page.wait_for_function('idx===336');assert page.locator('.chart-card.selected').count()==0
        assert not errors,errors;page.close()
        page,errors=open_page();page.locator('#boot-skip').click();page.wait_for_selector('#boot-intro',state='hidden',timeout=1500);page.wait_for_selector('.chart-card');assert page.evaluate('idx===336 && !playing');assert not errors;page.close()
        page,errors=open_page();page.keyboard.press('Escape');page.wait_for_selector('#boot-intro',state='hidden',timeout=1500);assert not errors;page.close()
        page,errors=open_page(True);assert page.locator('.boot-radio-travel').evaluate('(e)=>getComputedStyle(e).animationName')=='none';assert page.locator('.boot-sequence b').first.evaluate('(e)=>getComputedStyle(e).animationName')=='none';assert page.evaluate("getComputedStyle(document.body,'::before').animationName")=='none';page.wait_for_selector('#boot-intro',state='hidden',timeout=3000);assert not errors;page.close()
        b.close()
    print('PASS: modal intro, signal animation, auto-dismiss, skip, Escape, reduced motion, animated ambient background, neutral paused replay, credits, post-intro Step, Analytics, expanded map, Reset, no JS errors; real backend via HTTP bridge.')
finally:p.terminate();p.wait(timeout=10)
