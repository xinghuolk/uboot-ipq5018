// SPDX-License-Identifier: GPL-2.0+
const { chromium } = require('playwright');
const { spawn } = require('node:child_process');
const { once } = require('node:events');
const assert = require('node:assert/strict');
const path = require('node:path');

// Include errors that the successful browser flows never display.
const fs = require('node:fs');
const web = path.resolve(__dirname, '../../net/webrecovery');
for (const name of fs.readdirSync(web).filter(n => /\.(html|c|h)$/.test(n)))
  assert.doesNotMatch(fs.readFileSync(path.join(web, name), 'utf8'), /\p{Script=Han}/u, name);

async function exercise(browser, kind, width, slot) {
  const url = 'http://127.0.0.1:18081/';
  const server = spawn(path.join(__dirname, 'build/preview'), [], {
    env: { ...process.env, WR_PREVIEW_SLOT: slot },
    stdio: ['ignore', 'ignore', 'pipe']
  });
  try {
    const [message] = await once(server.stderr, 'data');
    assert(String(message).includes(url), String(message));
    const page = await browser.newPage({ viewport: { width, height: 850 } });
    page.setDefaultTimeout(15000);
    await page.goto(url, { waitUntil: 'networkidle' });
    assert.equal(await page.locator('html').getAttribute('lang'), 'en');
    const file = page.locator('#file');
    await file.setInputFiles({
      name: 'invalid.img', mimeType: 'application/octet-stream', buffer: Buffer.from('invalid')
    });
    await page.locator('#fault').waitFor({ state: 'visible' });
    assert.match(await page.locator('#fault').textContent(), /Invalid image structure or CRC32 mismatch/);
    await file.setInputFiles(process.env[kind.toUpperCase()]);
    await page.locator('#plan').waitFor({ state: 'visible' });
    if (kind === 'single') {
      assert(await page.locator('#apps').isHidden());
      assert(await page.locator('#overwrite').isHidden());
      await page.click('#arm');
      await page.locator('#overwrite').waitFor({ state: 'visible' });
    }
    const info = await page.evaluate(async () => (await fetch('/status')).json());
    assert.equal(info.kind.toLowerCase(), kind);
    assert.equal(info.phase, 'preview');
    const target = kind === 'single' ? 'A' : slot;
    assert.equal(info.slots, slot + ' → ' + target);
    assert(info.targets.startsWith(target === 'A' ? 'rootfs @0x00900000' : 'rootfs_1 @0x04300000'));
    if (kind === 'single')
      assert.match(await page.locator('#warning').textContent(), /slot A/);
    assert.equal(info.targets.includes('APPSBL'), kind === 'single');
    await page.screenshot({ path: path.join(__dirname, 'build', kind + '.png'), fullPage: true });
    assert(await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth));
    await page.click(kind === 'single' ? '#overwrite' : '#apps');
    await page.waitForFunction(() => document.getElementById('state').textContent.includes('Recovery complete'));
    console.log(kind, info.slots, 'browser recovery OK');
    await page.close();
  } finally {
    if (server.exitCode === null && server.signalCode === null) {
      const stopped = once(server, 'exit');
      server.kill();
      await stopped;
    }
  }
}

(async () => {
  const browser = await chromium.launch({ headless: true });
  try {
    await exercise(browser, 'apps', 1100, 'B');
    await exercise(browser, 'single', 1100, 'A');
    await exercise(browser, 'single', 390, 'B');
  } finally {
    await browser.close();
  }
})().catch(error => {
  console.error(error);
  process.exitCode = 1;
});
