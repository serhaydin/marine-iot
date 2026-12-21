"""Deterministic Chromium pixel comparison for the pointer ripple renderer.
Only the animation clock is controlled; production water code is unmodified.
Requires Playwright and installed Chromium. No external data or API.
"""
from pathlib import Path
import os
from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / 'static/dashboard.js').read_text()
engine = source[source.index('window.waterFx=(()=>{'):]

with sync_playwright() as pw:
    browser = pw.chromium.launch(executable_path=os.environ.get('CHROMIUM', '/usr/bin/chromium'), headless=True, args=['--no-sandbox'])
    def simulate(action=None, *, detail=False, reduced=False):
        page = browser.new_page(viewport={'width': 900, 'height': 600}, reduced_motion='reduce' if reduced else 'no-preference')
        errors = []
        page.on('pageerror', lambda err: errors.append(str(err)))
        page.on('console', lambda msg: print(msg.type, msg.text) if msg.type in ('warning','error') else None)
        page.set_content('''<style>canvas{display:block;width:220px;height:140px}.map-trigger,.map-stage{width:220px;height:140px;margin:8px}</style>
        <div class="map-trigger"><canvas data-water="thumb"></canvas></div><div class="map-stage"><canvas data-water="detail"></canvas></div>''')
        page.evaluate('''() => { let t=0, next=0; const jobs=new Map();
          Object.defineProperty(performance,'now',{value:()=>t});
          window.IntersectionObserver=class { observe(){} };
          window.requestAnimationFrame=f=>{jobs.set(++next,f);return next};
          window.cancelAnimationFrame=id=>jobs.delete(id);
          window.tick=()=>{t+=50;const callbacks=[...jobs.values()];jobs.clear();callbacks.forEach(f=>f(t))}; }''')
        page.add_script_tag(content=engine)
        if detail:
            page.evaluate('waterFx.setDetail(true)')
        key = 'detail' if detail else 'thumb'
        canvas = page.locator(f'[data-water={key}]')
        assert canvas.evaluate('(e)=>e.parentElement.classList.contains("has-water")')
        if action:
            kind, x, y = action
            canvas.evaluate('''(c,[kind,x,y])=>{const b=c.getBoundingClientRect();c.parentElement.dispatchEvent(new PointerEvent(kind,{clientX:b.left+x*b.width/220,clientY:b.top+y*b.height/140,pointerType:'mouse',bubbles:true}))}''', [kind,x,y])
        page.evaluate('for(let i=0;i<10;i++)tick()')
        first = canvas.evaluate('(e)=>e.toDataURL()')
        land = canvas.evaluate('(e)=>Array.from(e.getContext("2d").getImageData(20,10,1,1).data)')
        page.evaluate('for(let i=0;i<50;i++)tick()')
        last = canvas.evaluate('(e)=>e.toDataURL()')
        assert not errors, errors
        page.close()
        return first, last, land
    base = simulate()
    move = simulate(('pointermove', 100, 115))
    click = simulate(('pointerdown', 100, 115))
    assert move[0] != base[0] and click[0] != base[0] and click[0] != move[0]
    assert move[1] == click[1] == base[1], 'ripple must expire'
    assert move[2] == click[2] == base[2], 'land pixels must remain unchanged'
    assert simulate(('pointermove', 100, 10)) == base, 'land cannot emit ripple'
    detail_base = simulate(detail=True)
    detail_move = simulate(('pointermove', 100, 115), detail=True)
    assert detail_move[0] != detail_base[0] and detail_move[1:] == detail_base[1:]
    reduced_base = simulate(reduced=True)
    assert simulate(('pointerdown', 100, 115), reduced=True) == reduced_base
    assert reduced_base[0] == reduced_base[1]
    browser.close()
print('PASS: pointer movement, stronger click ripple, expiration, land mask/origin, expanded map, reduced motion (deterministic Chromium pixels).')
