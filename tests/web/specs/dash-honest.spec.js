// Phase 166.3: Browser mode shows only what the app knows (the owner's rule,
// 2026-11-21: the app is the instrument, Browser mode a remote). Browser mode once carried
// fixed lists made up in the page (an ISS pass "tonight", "no active TFRs",
// a nearby airfield's strobes), status lights for sources nothing asked,
// and a wind score with deductions written for one telescope. None of that
// may come back. Needs no RadukCapture running.
const { test, expect } = require('@playwright/test');
const { dashUrl, blockInternet } = require('./dash');

test.describe('Browser mode: nothing made up in the page', () => {
  test('no invented panels, status lights or one-telescope wording', async ({ page }) => {
    const errors = [];
    page.on('pageerror', e => errors.push(String(e)));
    await blockInternet(page);
    await page.goto(dashUrl(''));
    await expect(page.locator('#rcHeaderStatus')).toHaveText('DISCONNECTED');
    const text = await page.locator('body').innerText();
    for (const made of ['NASA DONKI', 'FAA NOTAM', 'STELLARIUM', 'ISS Pass', 'TFR', 'DEER VALLEY', '8SE', 'f/10',
                        'STAR MACHINE PROTOCOL', 'CELESTRON'])
      expect(text, `"${made}" is in the page`).not.toContain(made);
    expect(await page.locator('#nasaEvents, #faaNotices').count()).toBe(0);
    expect(errors, 'script errors').toEqual([]);
  });

  // Roadmap C.0: Browser mode opens with no console errors, and the made-up parts
  // it took out stay out (the 10-day forecast, the sky map, the deep-sky
  // list, the Bortle panel, the four frame-bar buttons the app refused).
  test('opens with no console errors and none of the removed parts', async ({ page }) => {
    const errors = [];
    page.on('console', m => { if (m.type() === 'error') errors.push(m.text()); });
    page.on('pageerror', e => errors.push(String(e)));
    const tried = await blockInternet(page);
    await page.goto(dashUrl(''));
    await expect(page.locator('#rcHeaderStatus')).toHaveText('DISCONNECTED');
    for (const tab of ['fc', 'cmd']) await page.evaluate(t => switchTab(t), tab);
    await page.waitForTimeout(1500);
    expect(errors, 'console errors').toEqual([]);
    expect(tried, 'nothing asked of the internet with no location set').toEqual([]);
    for (const gone of ['#content-fcast', '#skyCanvas', '#targetList', '#bortleScale', '#rcFbDebayer',
                        '#rcFbMap', '#rcFbGoTo', '#rcFbReticle', '#wsBridgeStatus', '#syncStatusDot'])
      expect(await page.locator(gone).count(), `${gone} is back`).toBe(0);
    // No reading means no score, not a made-up 50.
    await expect(page.locator('#overallScore')).toHaveText('--');
  });

  test('the wind score has no focal-length or payload deduction, and no reading means no score', async ({ page }) => {
    await blockInternet(page);
    await page.goto(dashUrl(''));
    const calm = await page.evaluate(() => computeWindStabilityScore(3, 5));
    expect(calm.score).toBe(100);   // it used to be 75: -15 for f/10 and -10 for the payload
    expect(calm.focalDeduct).toBeUndefined();
    expect(calm.payloadDeduct).toBeUndefined();
    const gusty = await page.evaluate(() => computeWindStabilityScore(8, 20));
    expect(gusty.gustGapDeduct).toBe(15);
  });
});
