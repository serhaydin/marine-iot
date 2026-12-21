// Optional. Start app.py first, then node tests/replay_smoke.cjs PORT [screenshot directory].
const assert = require('node:assert/strict');
const {chromium} = require('playwright');
const path = require('node:path');
const url = 'http://127.0.0.1:' + Number(process.argv[2] || 8765);

async function run() {
  const browser = await chromium.launch({channel:'chrome', headless:true, chromiumSandbox:true});
  try {
    const page = await browser.newPage({viewport:{width:1366,height:768}});
    page.setDefaultTimeout(5500);
    const errors = [];
    page.on('pageerror', e => errors.push(e.message));
    page.on('request', r => { if (new URL(r.url()).origin !== url) errors.push(r.url()); });
    const at = i => page.waitForFunction(k => window.document.querySelector('#clock') && typeof idx !== 'undefined' && idx===k, i);
    const step = async i => {await page.click('#step'); await at(i)};
    const credits = /Yiğit Önlü|Serhat Aydın|Utku Taha Polat/;
    const checkPageBrand = async () => {
      assert.equal(await page.innerText('.brand .eyebrow'),'Marine IoT');
      assert.doesNotMatch(await page.innerText('body'),credits);
    };
    const shot = async name => {
      if (!process.argv[3]) return;
      await page.waitForTimeout(550);
      await page.screenshot({path:path.join(process.argv[3],name+'.png')});
    };
    await page.goto(url);
    await page.waitForSelector('#boot-intro[open]');
    assert.equal(await page.innerText('#boot-title'),'Marine IoT');
    assert.deepEqual(await page.locator('.boot-sequence b').allInnerTexts(),['Sensors','LoRa','Forecasting']);
    assert.match(await page.innerText('.boot-bottom'),credits);
    await page.click('#boot-skip');
    await page.waitForSelector('#boot-intro',{state:'hidden'});
    await page.waitForSelector('.chart-card');
    await at(336);
    await checkPageBrand();
    assert.equal(await page.inputValue('#event-filter'),'priority');
    assert.equal(await page.locator('.chart-card.tone-normal').count(),4);
    await shot('monitor');
    await page.hover('#map-trigger');
    await page.waitForSelector('.station.map-open');
    await page.hover('#clock');
    await page.click('#next'); await at(468);
    await page.click('[data-scene=change]'); await at(570);
    await page.click('#next'); await at(572);
    await page.click('.chart-card[data-channel="3"] .select-channel');
    assert.match(await page.innerText('#assessment-content'),/19\.0/);
    await shot('review');
    for (const [i,state] of [[573,'PERSISTENT'],[574,'RECOVERING'],[575,'RECOVERING'],[576,'RECOVERING'],[577,'RESOLVED']]) {
      await step(i);
      assert.equal(await page.evaluate(()=>frame.events.find(e=>e.id==='572-3-change').state),state);
    }
    await page.click('[data-scene=sensor]'); await at(1749);
    await step(1750); await step(1751);
    assert.equal(await page.locator('.tone-quality').count(),4);
    assert.match(await page.innerText('#charts'),/Held value/);
    await step(1752);
    assert.equal(await page.locator('.tone-quality').count(),0);
    await page.click('[data-scene=band]'); await at(6373);
    await step(6374);
    const ph = '.event[data-id="6374-2-band"]';
    assert.equal(await page.locator(ph).count(),0);
    assert.ok(await page.locator('#plot2 .excursion-dot').count());
    await page.selectOption('#event-filter','all');
    await page.waitForSelector(ph);
    await page.selectOption('#event-filter','priority');
    await page.waitForSelector(ph,{state:'detached'});
    await step(6375);
    await page.click(ph);
    assert.match(await page.innerText('#assessment-content'),/Priority · Large deviation · 05-13 19:30/);
    await page.click('#event-more'); await page.waitForFunction(()=>frame.archive.items.length===80);
    await page.click('#stats'); await page.click('#range7');
    await page.waitForFunction(()=>frame.history.length===336 && document.querySelector('#offline-stats table'));
    await checkPageBrand();
    assert.match(await page.innerText('#analytics-performance'),/E1 is the selected model/);
    await page.selectOption('#speed','120'); await page.click('#play');
    await page.waitForFunction(()=>idx>=6378); await page.click('#play');
    await page.click('#monitor'); await page.click('#reset'); await at(336);
    // Delay Next alert, then supersede it with a scene selection.
    let release;
    const gate = new Promise(resolve => release=resolve);
    await page.route('**/api/next?*',async route => {await gate; await route.continue()}, {times:1});
    const requested = page.waitForRequest('**/api/next?*');
    await page.click('#next'); await requested;
    await page.click('[data-scene=sensor]'); await at(1749);
    const returned = page.waitForResponse('**/api/next?*');
    release(); await returned; await page.waitForTimeout(250);
    assert.equal(await page.evaluate(()=>idx),1749);
    await page.route('**/api/frame?*',route=>route.fulfill({status:503}),{times:1});
    await page.click('#step'); await page.waitForSelector('#retry');
    await page.click('#retry'); await at(1750); assert.ok(await page.isHidden('#error'));
    await page.evaluate(()=>{selected=2;return seek(399)});
    assert.match(await page.innerText('#assessment-content'),/<0.01 pH/);
    assert.match(await page.innerText('#assessment-content'),/7.3021/);
    await page.evaluate(()=>seek(17500));
    await page.click('#next');
    await page.waitForFunction(()=>document.querySelector('#next').disabled);
    assert.equal(await page.innerText('#next'),'No later alerts');
    await page.evaluate(()=>seek(meta.total-1));
    assert.ok(await page.isDisabled('#step'));
    await page.click('#reset'); await at(336);
    assert.ok(await page.isEnabled('#step'));
    for (const [width,height] of [[1280,720],[390,844]]) {
      await page.setViewportSize({width,height});
      await shot('screen-'+width);
      const overflow = await page.evaluate(()=>document.documentElement.scrollWidth-innerWidth);
      assert.ok(overflow<=1, 'Horizontal overflow at '+width+': '+overflow);
    }
    assert.deepEqual(errors,[]);
    console.log('PASS local Chrome: scenes, events, recovery, analytics, playback, stale response, retry, reset, widths, offline requests');
  } finally {await browser.close()}
}
run().catch(e=>{console.error(e);process.exitCode=1});
