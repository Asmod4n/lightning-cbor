const {chromium, devices} = require('playwright');
(async () => {
  const b = await chromium.launch();
  const {defaultBrowserType, ...phone} = devices['iPhone 13'];
  const p = await (await b.newContext({...phone, javaScriptEnabled: false})).newPage();
  await p.goto('file://' + __dirname + '/out/site/index.html');
  await p.screenshot({path: __dirname + '/out/shots/index-now.png', fullPage: true});
  await b.close();
})();
