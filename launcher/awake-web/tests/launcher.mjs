// Drives an installed launcher on a disposable data folder: a walk through every page, then rounds of stress that must not leak.
//   node tests/launcher.mjs <awakelauncher.exe> <data folder> <screenshot folder> [rounds]
// The debugging port exists only because this script asks the WebView2 runtime for it.
import assert from 'node:assert/strict';
import { execFile, spawn } from 'node:child_process';
import { mkdirSync } from 'node:fs';
import { createRequire } from 'node:module';
import { promisify } from 'node:util';

const { chromium } = createRequire(import.meta.url)(process.env.AWAKE_TEST_PLAYWRIGHT ?? 'playwright');
const [exe, data, shots, rounds = '3'] = process.argv.slice(2);
const port = 9500 + Math.floor(Math.random() * 400);
const wait = ms => new Promise(done => setTimeout(done, ms));
mkdirSync(shots, { recursive: true });

const launcher = spawn(exe, ['--dir', data], { cwd: data, stdio: 'ignore', env: { ...process.env, WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS: `--remote-debugging-port=${port}` } });
let exited; const exit = new Promise(done => launcher.on('exit', code => { exited = true; done(code); }));

const shell = async script => (await promisify(execFile)('pwsh', ['-NoProfile', '-Command', script])).stdout.trim();
const native = `Add-Type -Namespace N -Name W -MemberDefinition '[DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr w, int c); [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr w, IntPtr a, int x, int y, int cx, int cy, uint f);'; $w = (Get-Process -Id ${launcher.pid}).MainWindowHandle;`;
/** Private memory and handles of the launcher and every process below it. */
const usage = async () => JSON.parse(await shell(`$all = Get-CimInstance Win32_Process; $ids = @(${launcher.pid}); do { $n = $ids.Count; $ids = @($ids + ($all | ? { $ids -contains $_.ParentProcessId }).ProcessId | sort -Unique) } while ($ids.Count -gt $n);
  $p = Get-Process -Id $ids; [ordered]@{ processes = $p.Count; privateMiB = [int](($p | measure PrivateMemorySize64 -Sum).Sum / 1MB); handles = ($p | measure HandleCount -Sum).Sum; launcherMiB = [int]((Get-Process -Id ${launcher.pid}).PrivateMemorySize64 / 1MB); launcherHandles = (Get-Process -Id ${launcher.pid}).HandleCount } | ConvertTo-Json -Compress`));

const problems = [];
let browser, page;
async function connect() {
  browser = undefined;
  for (let attempt = 0; !browser; ++attempt) {
    try { browser = await chromium.connectOverCDP(`http://127.0.0.1:${port}`); }
    catch (error) { if (attempt > 60 || exited) throw error; await wait(250); }
  }
  page = browser.contexts()[0].pages()[0];
  page.setDefaultTimeout(8000);
  page.on('pageerror', error => problems.push(error.message));
  page.on('console', message => { if (['error', 'warning'].includes(message.type())) problems.push(message.text()); });
}
await connect();
const ready = () => page.locator('.launcher[data-status=ready]').waitFor({ timeout: 20000 });
const go = async name => { await page.locator(`.rail [data-page=${name}]`).click(); await page.locator(`.launcher[data-page=${name}]`).waitFor(); };
const shot = async name => { await wait(350); await page.screenshot({ path: `${shots}/${name}.png` }); };
await ready();

async function walk() {
  assert.equal(await page.evaluate(() => location.href), 'awake://ui/');
  await page.waitForFunction(() => [...document.querySelectorAll('.cover-image')].slice(0, 4).every(image => image.complete && image.naturalWidth));
  await shot('library');
  await page.locator('#view-list').click(); await shot('library-list'); await page.locator('#view-grid').click();
  await page.locator('#instance-search').fill('00'); await shot('library-search'); await page.locator('#instance-search').fill('');
  await page.locator('.card-more').first().click(); await page.locator('.action-menu').waitFor(); await shot('library-menu'); await page.keyboard.press('Escape');
  await page.locator('.instance-select').first().click();
  await page.locator('.instance-page').waitFor();
  for (const section of await page.locator('.editor-tab').evaluateAll(tabs => tabs.map(tab => tab.dataset.section))) {
    await page.locator(`.editor-tab[data-section=${section}]`).click();
    await page.locator(`.editor-content[data-active-section=${section}][aria-busy=false]`).waitFor();
    await shot(`instance-${section}`);
  }
  await page.locator('.back-button').click();
  for (const place of ['discover', 'skins']) { await go(place); await shot(place); }
  await go('settings');
  for (const tab of await page.locator('.settings-tab-btn').evaluateAll(tabs => tabs.map(tab => tab.dataset.tab))) {
    await page.locator(`.settings-tab-btn[data-tab=${tab}]`).click(); await shot(`settings-${tab}`);
  }
  await go('library');
  await page.locator('.account-button').click(); await page.locator('.accounts-dialog').waitFor(); await shot('accounts'); await page.locator('.dialog-close').click();
}

async function stress() {
  for (let i = 0; i < 12; ++i) {
    await page.locator('.instance-select').nth(i % 8).click(); await page.locator('.instance-page').waitFor();
    await page.locator('.back-button').click(); await page.locator('.launcher[data-page=library]').waitFor();
    for (const place of ['discover', 'skins', 'settings', 'library']) await go(place);
    await page.locator('.account-button').click(); await page.locator('.dialog-close').click(); await page.locator('.accounts-dialog').waitFor({ state: 'detached' });
  }
  await page.locator('#instance-search').pressSequentially('fixture pack 00 '.repeat(3)); await page.locator('#instance-search').fill('');
  for (let i = 0; i < 20; ++i) await page.locator('.page-scroll').first().evaluate((element, down) => { element.scrollTop = down ? element.scrollHeight : 0; }, i % 2 === 0);
  await wait(1500);
}
async function resizeAndMinimize() {
  // Freezing a page drops its debugging connection, so that is given up first. The page itself must live on.
  await page.evaluate(() => { window.__same = true; });
  await browser.close();
  await shell(`${native} 1..20 | % { [void][N.W]::SetWindowPos($w, 0, 0, 0, 960 + 40 * ($_ % 9), 600 + 20 * ($_ % 9), 0x16); sleep -m 40 }; 1..20 | % { [void][N.W]::ShowWindow($w, 6); sleep -m 120; [void][N.W]::ShowWindow($w, 9); sleep -m 120 }; [void][N.W]::SetWindowPos($w, 0, 0, 0, 1320, 820, 0x16)`);
  await connect();
  await ready();
  assert.ok(await page.evaluate(() => window.__same), 'Minimizing reloaded the page');
  await wait(2500);
}
const heap = async () => { const cdp = await page.context().newCDPSession(page); await cdp.send('HeapProfiler.collectGarbage'); const { usedSize } = await cdp.send('Runtime.getHeapUsage'); const { nodes, jsEventListeners } = await cdp.send('Memory.getDOMCounters'); await cdp.detach(); return { heapMiB: +(usedSize / 2 ** 20).toFixed(1), nodes, jsEventListeners }; };

let failed = 0;
try {
  await walk();
  console.log('ok     every page opens');
  const history = [{ ...await usage(), ...await heap() }];
  for (let round = 0; round < Number(rounds); ++round) { await stress(); history.push({ ...await usage(), ...await heap() }); }
  history.forEach((entry, round) => console.log(`round ${round}`, JSON.stringify(entry)));
  // The first round fills caches, so growth is judged from there on.
  const [, first] = history, last = history.at(-1);
  if (history.length > 2) {
    assert.ok(last.nodes <= first.nodes * 1.15, 'The page keeps old DOM nodes');
    assert.ok(last.heapMiB <= first.heapMiB * 1.25 + 1, 'The page heap keeps growing');
    assert.ok(last.launcherHandles <= first.launcherHandles + 40, 'The launcher keeps handles');
    assert.ok(last.launcherMiB <= first.launcherMiB + 20, 'The launcher keeps memory');
  }
  await resizeAndMinimize();
  const after = await usage();
  console.log('minimized', JSON.stringify(after));
  assert.ok(after.launcherHandles <= last.launcherHandles + 40 && after.launcherMiB <= last.launcherMiB + 20, 'Minimizing leaks');
  assert.deepEqual(problems, []);
  console.log('ok     no leaks, errors, or warnings');
} catch (error) {
  failed = 1;
  console.error(`FAILED ${error.stack}\n${problems.join('\n')}`);
  await page.screenshot({ path: `${shots}/failure.png` }).catch(() => {});
}
await browser.close().catch(() => {});
await shell(`(Get-Process -Id ${launcher.pid}).CloseMainWindow()`).catch(() => {});
const code = await Promise.race([exit, wait(10000).then(() => 'still running')]);
console.log(`${code === 0 ? 'ok    ' : 'FAILED'} the launcher closes: ${code}`);
if (code === 'still running') launcher.kill();
process.exit(failed || (code === 0 ? 0 : 1));
