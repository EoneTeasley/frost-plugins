// Renders concept/concept.html?v=a|b to PNG with Playwright's headless Chromium (no sound: the page has none).
const { chromium } = require('~/RiderProjects/FrostMilano/elgin-astra/node_modules/playwright');
(async () => {
  const b = await chromium.launch();
  const p = await b.newPage({ viewport: { width: 1240, height: 800 }, deviceScaleFactor: 2 });
  for (const v of process.argv.slice(2)) {
    await p.goto('file://~/RiderProjects/LookAtMe/concept/concept.html?v=' + v);
    await p.waitForFunction('window.done === true');
    await p.screenshot({ path: `~/RiderProjects/LookAtMe/concept/look-at-me-concept-${v}.png` });
  }
  await b.close();
})();
