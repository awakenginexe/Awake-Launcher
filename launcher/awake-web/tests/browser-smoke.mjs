// Drives the built page in a real browser against the mock host in fixture.mjs: npm run build && npm run test:browser [name pattern]
import assert from 'node:assert/strict';
import { catalogs } from '../src/i18n/catalogs.ts';
import { start } from './fixture.mjs';

const pattern = new RegExp(process.argv[2] ?? '');
const checks = [];
/** Options: query for the fixture, width, height, reducedMotion, init (window properties set before the page loads), alone (not beside other checks, for timings). */
const check = (name, options, run) => { if (pattern.test(name)) checks.push({ name, run, ...options }); };
const locales = [['en_US', 'en'], ['th', 'th'], ['zh_CN', 'zh-CN'], ['zh_TW', 'zh-TW']];

const calls = (page, name) => page.evaluate(name => window.__nativeTest.calls.filter(call => !name || call[0] === name), name);
const last = async (page, name) => (await calls(page, name)).at(-1);
/** Changes the mock and, for a function that touches the snapshot, pushes it like the native side does. */
const change = (page, edit, argument) => page.evaluate(`(${edit})(window.__nativeTest, ${JSON.stringify(argument)}); window.__nativeTest.host.stateChanged.emit(structuredClone(window.__nativeTest.state));`);
const focused = (page, selector) => page.waitForFunction(selector => document.activeElement?.matches(selector), selector);
const gone = (page, selector) => page.locator(selector).waitFor({ state: 'detached' });
const pageIs = (page, name) => page.locator(`.launcher[data-page=${name}]`).waitFor();
const inert = (page, selector) => page.locator(selector).first().evaluate(element => Boolean(element.closest('[inert]')));
const frames = page => page.evaluate(() => new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done))));
const go = (page, place) => page.locator(`.rail [data-page=${place}]`).click();
async function pick(page, id, value) {
  await page.locator(`#${id}`).click();
  await page.locator(`#${id}-listbox [data-value="${value}"]`).click();
}
async function open(page, id = 'fixture-0', section = '') {
  await page.locator(`.instance-item[data-id="${id}"] .instance-select`).click();
  await page.locator('.editor-content[aria-busy=false]').waitFor();
  if (section) await show(page, section);
}
async function show(page, section) {
  await page.locator(`.editor-tab[data-section=${section}]`).click();
  await page.locator(`.editor-content[data-active-section=${section}][aria-busy=false]`).waitFor();
}
async function settings(page, tab) {
  await go(page, 'settings');
  await page.locator(`.settings-tab-btn[data-tab=${tab}]`).click();
}
const cards = page => page.locator('.instance-item:visible').evaluateAll(items => items.map(item => item.dataset.id));
const activeCard = page => page.evaluate(() => document.activeElement?.closest('.instance-item')?.dataset.id);
const instance = (id, extra = {}) => ({ id, name: id, group: '', minecraftVersion: '1.21.1', loader: 'Fabric', loaderVersion: '0.16.9', iconUrl: '', pinned: false, canLaunch: true, running: false, broken: false, lastLaunch: 0, lastTimePlayed: 0, totalTimePlayed: 0, coverUrl: '', customCover: false, ...extra });
const coverUrl = seed => `awake://ui/covers/${String(seed).padStart(32, '0')}-1`;

/** Text that is cut off, wraps inside a button, runs past the window, is set too tight for Thai marks, or was left in English. */
function layoutProblems([english, translated]) {
  const problems = new Set();
  const name = element => `${element.tagName.toLowerCase()}.${[...element.classList].join('.')} "${element.textContent.trim().slice(0, 40)}"`;
  if (document.documentElement.scrollWidth > innerWidth) problems.add('the window scrolls sideways');
  for (const element of document.querySelectorAll('body *')) {
    if (!(element instanceof HTMLElement) || !element.checkVisibility({ visibilityProperty: true }) || element.closest('.visually-hidden, .skip-link')) continue;
    const style = getComputedStyle(element);
    if (element.matches('.page-scroll, .dialog, .dialog-body, .action-menu, .select-menu, .editor-content, .settings-content') && element.scrollWidth > element.clientWidth + 1) problems.add(`scrolls sideways: ${name(element)}`);
    for (const value of [element.getAttribute('aria-label'), element.title, element.placeholder]) if (english.includes(value) && !translated.includes(value)) problems.add(`not translated: ${value}`);
    const texts = [...element.childNodes].filter(node => node.nodeType === Node.TEXT_NODE && node.data.trim());
    if (!texts.length) continue;
    for (const { data } of texts) if (english.includes(data.trim()) && !translated.includes(data.trim())) problems.add(`not translated: ${data.trim()}`);
    const ellipsis = style.textOverflow === 'ellipsis', clamped = style.webkitLineClamp !== 'none';
    const tag = element.matches('button, .tag');
    const range = document.createRange();
    range.selectNodeContents(element);
    const text = range.getBoundingClientRect(), box = element.getBoundingClientRect();
    if ((tag || style.overflowX === 'hidden') && !ellipsis && (text.left < box.left - 1 || text.right > box.right + 1)) problems.add(`cut off: ${name(element)}`);
    if (element.matches('.button, .tag, .tab, .rail-item, .hero-button') && parseFloat(style.fontSize) && text.height > 1.9 * parseFloat(style.lineHeight)) problems.add(`label wraps: ${name(element)}`);
    if ((tag || style.overflowY === 'hidden') && !clamped && (text.top < box.top - 1 || text.bottom > box.bottom + 1)) problems.add(`cut off above or below: ${name(element)}`);
    if (parseFloat(style.lineHeight) / parseFloat(style.fontSize) < (element.matches('p, dd, textarea') ? 1.45 : 1.3)) problems.add(`line height ${style.lineHeight} for ${style.fontSize}: ${name(element)}`);
    if (!ellipsis && !clamped && !element.closest('.tab-strip-items, pre') && text.right > innerWidth + 1) problems.add(`past the window edge: ${name(element)}`);
  }
  return [...problems];
}

// Library

check('five hundred instances render, search and scroll quickly', { query: 'count=500', alone: true }, async page => {
  assert.equal(await page.locator('.instance-card').count(), 500);
  const heights = await page.locator('.page-scroll').first().evaluate(async element => {
    const seen = new Set([element.scrollHeight]);
    for (const part of [.3, .6, 1, 0]) {
      element.scrollTop = part * element.scrollHeight;
      await new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done)));
      seen.add(element.scrollHeight);
    }
    return [...seen];
  });
  assert.equal(heights.length, 1, `The page height changed while scrolling: ${heights}`);
  const milliseconds = await page.evaluate(async () => {
    const input = document.querySelector('#instance-search');
    const time = async value => {
      const start = performance.now();
      input.value = value; input.dispatchEvent(new Event('input'));
      await new Promise(done => setTimeout(done));
      document.querySelector('.page-scroll').getBoundingClientRect();
      return performance.now() - start;
    };
    const result = [];
    for (const value of ['f', 'fi', 'fixture 4', 'fixture 49', 'fixture 499', '']) result.push(await time(value));
    return result;
  });
  assert.ok(Math.max(...milliseconds) < 400, `Search took ${milliseconds.map(Math.round)} ms`);
  assert.equal(await page.locator('.instance-card').count(), 500);
  await page.evaluate(() => new Promise(done => {
    let quiet = 0;
    const observer = new MutationObserver(() => { quiet = 0; });
    observer.observe(document.querySelector('#library-items'), { subtree: true, childList: true, attributes: true });
    const frame = () => { if (++quiet >= 3) { observer.disconnect(); done(); } else requestAnimationFrame(frame); };
    requestAnimationFrame(frame);
  }));
  const push = await page.evaluate(() => {
    const { host, state } = window.__nativeTest;
    const changed = new Set(), observer = new MutationObserver(records => records.forEach(record => changed.add(record.target.parentElement?.closest('.instance-item')?.dataset.id ?? record.target.dataset?.id)));
    observer.observe(document.querySelector('#library-items'), { subtree: true, childList: true, attributes: true });
    state.instances[7].broken = true;
    host.stateChanged.emit(structuredClone(state));
    return new Promise(done => setTimeout(() => { observer.disconnect(); done([...changed]); }, 50));
  });
  assert.deepEqual(push, ['fixture-7'], 'A push touches only the card that changed');
  const runningPush = await page.evaluate(async () => {
    const { host, state } = window.__nativeTest;
    state.instances[7].running = true;
    host.stateChanged.emit(structuredClone(state));
    await new Promise(done => setTimeout(done, 50));
    return {
      bandName: document.querySelector('.continue')?.textContent ?? '',
      cardText: document.querySelector('.instance-item[data-id="fixture-7"]')?.textContent ?? '',
    };
  });
  assert.ok(runningPush.bandName.includes('Test fixture 07'), `Expected continue band for fixture-7, got: ${runningPush.bandName}`);
  assert.ok(runningPush.cardText.length > 0, 'Expected fixture-7 card to stay rendered while running');
});

check('groups are sections, and tabs and the search narrow them', {}, async page => {
  const headings = () => page.locator('.library-section h2').allTextContents();
  assert.deepEqual(await headings(), ['Test group25', 'No group25']);
  assert.deepEqual((await cards(page)).slice(0, 2), ['fixture-1', 'fixture-3']);
  await page.locator('.library-scopes [data-tab="group:Test group"]').click();
  assert.equal(await page.locator('.instance-item:visible').count(), 25);
  assert.deepEqual(await headings(), []);
  await page.locator('.library-scopes [data-tab="all"]').click();
  await page.keyboard.press('Control+f');
  await focused(page, '#instance-search');
  await page.keyboard.type('fixture 4');
  assert.equal(await page.locator('.instance-item:visible').count(), 10);
  assert.deepEqual(await page.locator('.library-scopes .tab-count').allTextContents(), ['10', '5']);
  await page.keyboard.type('zzz');
  await page.locator('.library-no-results .clear-filters').click();
  assert.equal(await page.locator('.instance-item').count(), 50);
  await page.locator('#instance-search').fill('fixture 49');
  await page.keyboard.press('Enter');
  await pageIs(page, 'instance');
  assert.equal(await page.locator('.instance-page').getAttribute('data-id'), 'fixture-49');
  await page.locator('#play').click();
  assert.deepEqual(await last(page), ['launch', 'fixture-49']);
  await page.keyboard.press('Control+f');
  await pageIs(page, 'library');
  await focused(page, '#instance-search');
});

check('search keeps cards and keyboard navigation correct across filters', { query: 'count=50' }, async page => {
  await page.evaluate(() => { window.__firstCard = document.querySelector('.instance-item[data-id="fixture-1"]'); });
  await page.locator('#instance-search').fill('fixture 4');
  assert.deepEqual(await cards(page), Array.from({ length: 10 }, (_, i) => `fixture-${40 + i}`));
  await page.locator('.instance-item:visible .instance-select').first().focus();
  await page.keyboard.press('End');
  assert.equal(await activeCard(page), 'fixture-49');
  await page.locator('#instance-search').fill('');
  assert.equal(await page.evaluate(() => window.__firstCard === document.querySelector('.instance-item[data-id="fixture-1"]')), true);
  await page.locator('.library-scopes [data-tab="group:Test group"]').click();
  await page.locator('#instance-search').fill('fixture 4');
  assert.deepEqual(await cards(page), ['fixture-41', 'fixture-43', 'fixture-45', 'fixture-47', 'fixture-49']);
  await page.locator('#instance-search').fill('no match');
  assert.equal(await cards(page).then(items => items.length), 0);
  await page.locator('.clear-filters').click();
  assert.equal(await cards(page).then(items => items.length), 50);
  await page.locator('#instance-search').fill('fixture 4');
  await page.locator('.instance-item:visible .instance-select').first().focus();
  await page.keyboard.press('End');
  assert.equal(await activeCard(page), 'fixture-49');
  await page.locator('#instance-search').fill('fixture 10');
  await page.locator('.rail-item[data-page="settings"]').click();
  await pageIs(page, 'settings');
  await page.locator('.rail-item[data-page="library"]').click();
  await pageIs(page, 'library');
  await focused(page, '.instance-item[data-id="fixture-10"] .instance-select');
  await page.locator('#instance-search').fill('');
});

check('Thai search and pinned groups follow live updates', { init: { __state: { locale: 'th', instances: [
  instance('one', { name: 'บ้านต้นไม้', group: 'เพื่อน', pinned: true }),
  instance('two', { name: 'บ้านริมทะเล', group: 'เพื่อน' }),
  instance('three', { name: 'บ้านภูเขา', group: 'อื่น' }),
] } } }, async page => {
  await page.locator('#instance-search').fill('บ้าน');
  await page.locator('.library-scopes [data-tab=pinned]').click();
  assert.deepEqual(await cards(page), ['one']);
  await change(page, ({ state }) => { state.instances[1].pinned = true; });
  assert.deepEqual(await cards(page), ['one', 'two']);
  await page.locator('.library-scopes [data-tab="group:เพื่อน"]').click();
  await page.locator('#instance-search').fill('ทะเล');
  assert.deepEqual(await cards(page), ['two']);
  await page.locator('.instance-item:visible .instance-select').focus();
  await page.keyboard.press('Shift+F10');
  await page.locator('.action-menu').waitFor();
  await page.keyboard.press('Escape');
  assert.equal(await activeCard(page), 'two');
});

check('large grid keeps offscreen cards lightweight and reveals keyboard targets', { query: 'count=500', alone: true }, async page => {
  await page.waitForFunction(() => document.querySelectorAll('.instance-card .cover-fallback').length < 100);
  const offscreenId = await page.locator('.instance-card:not(:has(.cover-fallback))').last().getAttribute('data-id');
  const offscreen = page.locator(`.instance-card[data-id="${offscreenId}"]`);
  const offscreenMenu = offscreen.locator('.card-more');
  assert.ok(await offscreenMenu.getAttribute('aria-label'));
  await offscreenMenu.focus();
  await offscreen.locator('.cover-fallback').waitFor();
  assert.equal(await offscreenMenu.evaluate(button => button === document.activeElement), true);
  const blanks = await page.evaluate(async () => {
    const scroller = document.querySelector('.page-scroll');
    const result = [];
    for (const part of [.25, .6, 1, 0]) {
      scroller.scrollTop = scroller.scrollHeight * part;
      await new Promise(done => requestAnimationFrame(done));
      const viewport = scroller.getBoundingClientRect();
      result.push([...document.querySelectorAll('.instance-card')].filter(item => {
        const box = item.getBoundingClientRect();
        return box.bottom > viewport.top && box.top < viewport.bottom && !item.querySelector('.cover-fallback');
      }).length);
    }
    return result;
  });
  assert.deepEqual(blanks, [0, 0, 0, 0], 'Fast scrolls reveal artwork before the next frame');
  const first = page.locator('.instance-item:visible .instance-select').first();
  await first.focus();
  const lastId = (await cards(page)).at(-1);
  await page.keyboard.press('End');
  assert.equal(await activeCard(page), lastId);
  const last = page.locator(`.instance-item[data-id="${lastId}"]`);
  await last.locator('.cover-fallback').waitFor();
  await page.keyboard.press('Tab');
  assert.equal(await activeCard(page), lastId);
  assert.equal(await page.evaluate(() => document.activeElement.classList.contains('card-more')), true);
  await page.keyboard.press('Shift+Tab');
  await page.keyboard.press('Shift+F10');
  await page.locator('.action-menu').waitFor();
  await page.keyboard.press('Escape');
  assert.equal(await activeCard(page), lastId);
  await page.locator('#instance-search').fill('fixture 499');
  assert.deepEqual(await cards(page), ['fixture-499']);
  await page.locator('.instance-item:visible .cover-fallback').waitFor();
  await page.locator('#instance-search').fill('');
  await page.waitForFunction(() => {
    const scroll = document.querySelector('.page-scroll').getBoundingClientRect();
    return [...document.querySelectorAll('.instance-card')].filter(item => {
      const box = item.getBoundingClientRect();
      return box.bottom > scroll.top && box.top < scroll.bottom;
    }).every(item => item.querySelector('.cover-fallback'));
  });
});

check('arrow keys walk the grid in two dimensions', { query: 'count=14' }, async page => {
  const position = () => page.evaluate(() => { const { left, top } = document.activeElement.closest('.instance-item').getBoundingClientRect(); return { left, top: top + document.querySelector('.page-scroll').scrollTop }; });
  const order = await cards(page);
  assert.equal(await page.locator('.instance-select[tabindex="0"]').count(), 1);
  await page.locator('.instance-select').first().focus();
  await page.keyboard.press('ArrowRight');
  assert.equal(await activeCard(page), order[1]);
  const from = await position();
  await page.keyboard.press('ArrowDown');
  const below = await position();
  assert.ok(Math.abs(below.left - from.left) < 2 && below.top > from.top, 'Down keeps the column');
  await page.keyboard.press('ArrowDown');
  assert.ok((await position()).top > below.top, 'Down crosses the group heading');
  await page.keyboard.press('End');
  assert.equal(await activeCard(page), order.at(-1));
  await page.keyboard.press('ArrowRight');
  assert.equal(await activeCard(page), order.at(-1));
  await page.keyboard.press('Home');
  assert.equal(await activeCard(page), order[0]);
  await page.keyboard.press('ArrowLeft');
  assert.equal(await activeCard(page), order[0]);
  await page.keyboard.press('ArrowRight');
  assert.equal(await page.locator('.instance-select[tabindex="0"]').count(), 1);
  await page.keyboard.press('Tab');
  assert.equal(await activeCard(page), order[1], 'The card tools follow the card in the tab order');
  await page.keyboard.press('Shift+Tab');
  assert.notEqual(await page.evaluate(() => getComputedStyle(document.activeElement.closest('.instance-item').querySelector('.instance-select'), '::after').outlineStyle), 'none', 'The focused card has a ring');
  await page.keyboard.press('Enter');
  await pageIs(page, 'instance');
  assert.equal(await page.locator('.instance-page').getAttribute('data-id'), order[1]);
});

check('the buttons on a card never open its page', { query: 'count=4' }, async page => {
  const card = page.locator('.instance-item[data-id="fixture-2"]');
  await card.hover();
  await card.locator('.card-play').click();
  assert.deepEqual(await last(page), ['launch', 'fixture-2']);
  await change(page, ({ state }) => { state.instances[2].running = true; });
  await card.locator('.card-play.is-stop').click();
  assert.deepEqual(await last(page), ['kill', 'fixture-2']);
  await card.locator('.pin-toggle').click();
  assert.deepEqual(await last(page), ['preference', 'pin', { id: 'fixture-2', pinned: true }]);
  assert.equal(await card.locator('.pin-toggle').getAttribute('aria-pressed'), 'true');
  assert.equal((await cards(page)).indexOf('fixture-2'), 2, 'A pinned card leads its group');
  await page.locator('.library-scopes [data-tab=pinned]').click();
  assert.deepEqual(await cards(page), ['fixture-2']);
  await card.locator('.card-more').click();
  await page.locator('.action-menu').waitFor();
  assert.equal(await page.locator('.launcher').getAttribute('data-page'), 'library');
});

check('the context menu runs every command and gives the focus back', { query: 'count=6' }, async page => {
  const select = page.locator('.instance-item[data-id="fixture-1"] .instance-select');
  for (const command of ['launch', 'folder', 'rename', 'changeGroup', 'copy', 'export', 'delete']) {
    await select.click({ button: 'right' });
    await page.locator(`.action-menu [data-action=${command}]`).click();
    await gone(page, '.action-menu');
    assert.deepEqual(await last(page), [command, 'fixture-1']);
  }
  await select.click({ button: 'right' });
  await page.locator('.action-menu [data-action=pin]').click();
  assert.deepEqual(await last(page), ['preference', 'pin', { id: 'fixture-1', pinned: true }]);
  await change(page, ({ state }) => { state.instances[1].running = true; });
  await select.click({ button: 'right' });
  assert.deepEqual(await page.locator('.action-menu button:disabled').evaluateAll(items => items.map(item => item.dataset.action)), ['copy', 'export', 'delete']);
  await page.locator('.action-menu [data-action=kill]').click();
  assert.deepEqual(await last(page), ['kill', 'fixture-1']);
  await select.focus();
  await page.keyboard.press('Shift+F10');
  await focused(page, '.action-menu [data-action=kill]');
  await page.keyboard.press('ArrowDown');
  await focused(page, '.action-menu [data-action=edit]');
  await page.keyboard.press('Escape');
  await gone(page, '.action-menu');
  assert.equal(await activeCard(page), 'fixture-1');
  await page.setViewportSize({ width: 960, height: 600 });
  await page.locator('.instance-item').last().locator('.instance-select').click({ button: 'right' });
  const box = await page.locator('.action-menu').boundingBox();
  assert.ok(box.x >= 0 && box.y >= 0 && box.x + box.width <= 960 && box.y + box.height <= 600, 'The menu stays inside the window');
  await page.locator('.action-menu [data-action=log]').click();
  await page.locator('.editor-content[data-active-section=log]').waitFor();
});

check('the list view is a preference with its own rows', { query: 'count=8' }, async page => {
  assert.equal(await page.locator('#view-grid').getAttribute('aria-pressed'), 'true');
  await page.locator('#view-list').click();
  assert.deepEqual(await last(page), ['preference', 'compact', true]);
  assert.equal(await page.locator('.instance-row').count(), 8);
  assert.equal(await page.locator('.instance-card, .library-section h2').count(), 0);
  assert.equal(await page.locator('#view-list').getAttribute('aria-pressed'), 'true');
  await page.locator('.instance-select').first().focus();
  await page.keyboard.press('ArrowDown');
  assert.equal(await activeCard(page), (await cards(page))[1]);
  await page.locator('.instance-item[data-id="fixture-3"] .card-play').click();
  assert.deepEqual(await last(page), ['launch', 'fixture-3']);
  await pick(page, 'sort-mode', 'TotalTimePlayed');
  assert.deepEqual(await last(page), ['preference', 'sortMode', 'TotalTimePlayed']);
  await page.locator('#view-grid').click();
  assert.equal(await page.locator('.instance-card').count(), 8);
});

check('playtime, sorting and the continue band follow the snapshot', { query: 'count=2' }, async page => {
  assert.equal(await page.locator('.continue').count(), 0, 'Nothing was played yet');
  const expected = await page.evaluate(() => new Intl.DateTimeFormat('en', { dateStyle: 'medium', timeStyle: 'short' }).format(Date.UTC(2026, 9, 9, 12, 30)));
  await change(page, ({ state }) => {
    Object.assign(state.instances[0], { lastLaunch: Date.UTC(2026, 9, 9, 12, 30), lastTimePlayed: 61, totalTimePlayed: 1800 });
    Object.assign(state.instances[1], { lastLaunch: Date.UTC(2026, 9, 8, 8), lastTimePlayed: 120, totalTimePlayed: 3600 });
  });
  assert.equal(await page.locator('.library-playtime strong').textContent(), '1h 30m');
  assert.equal(await page.locator('.continue h2').textContent(), 'Test fixture 00');
  await page.locator('.continue-play').click();
  assert.deepEqual(await last(page), ['launch', 'fixture-0']);
  await page.locator('#instance-search').fill('fixture 01');
  assert.equal(await page.locator('.continue').count(), 0);
  await page.locator('#instance-search').fill('');
  await page.locator('.continue-open').click();
  await page.locator('.facts').waitFor();
  assert.deepEqual((await page.locator('.facts dd').allTextContents()).slice(-3), [expected, '1m 1s', '30m']);
  await change(page, ({ state }) => { state.instances[1].running = true; });
  await page.keyboard.press('Escape');
  assert.equal(await page.locator('.continue h2').textContent(), 'Test fixture 01', 'A running game comes first');
  assert.equal(await page.locator('.continue-play.is-stop').count(), 1);
});

check('an empty library offers every way to start', { query: 'count=0' }, async page => {
  await page.locator('.library-empty .button').nth(1).click();
  await pageIs(page, 'discover');
  await go(page, 'library');
  await page.locator('.library-empty .button').nth(2).click();
  await page.locator('.create-dialog #import-url').waitFor();
  await page.keyboard.press('Escape');
  await page.locator('.library-empty .button').first().click();
  await page.locator('.create-dialog .version-choice').waitFor();
});

check('leaving an instance restores the scroll position and the focused card', {}, async page => {
  const target = page.locator('.instance-item[data-id="fixture-40"] .instance-select');
  await target.scrollIntoViewIfNeeded();
  const offset = () => page.locator('.page-scroll').first().evaluate(element => element.scrollTop);
  const before = await offset();
  assert.ok(before > 200);
  for (const leave of [() => page.keyboard.press('Escape'), () => page.keyboard.press('Alt+ArrowLeft'), () => page.locator('.back-button').click()]) {
    await target.click();
    await pageIs(page, 'instance');
    await page.locator('.editor-content[aria-busy=false]').waitFor();
    await leave();
    await pageIs(page, 'library');
    await focused(page, '.instance-item[data-id="fixture-40"] .instance-select');
    assert.equal(await offset(), before);
  }
});

check('a cover that cannot be loaded falls back to the icon', { init: { __state: { instances: [instance('good', { coverUrl: coverUrl(3) }), instance('missing', { coverUrl: 'awake://ui/covers/ffffffffffffffffffffffffffffffff-1' }), instance('outside', { coverUrl: 'https://example.com/cover' })], selectedId: 'good' } }, expected: /404/ }, async page => {
  const art = id => page.locator(`.instance-item[data-id=${id}]`);
  await art('missing').locator('.cover-fallback').waitFor();
  assert.equal(await art('missing').locator('.cover-image').count(), 0);
  assert.equal(await art('outside').locator('.cover-fallback').count(), 1);
  await page.waitForFunction(() => document.querySelector('[data-id=good] .cover-image')?.naturalWidth > 0);
  const box = await art('missing').locator('.card-art').boundingBox();
  assert.ok(Math.abs(box.width / box.height - 16 / 9) < 0.05, 'The card keeps its shape');
  await change(page, ({ state }, url) => { state.instances[1].coverUrl = url; }, coverUrl(5));
  await art('missing').locator('.cover-image').waitFor();
  await art('missing').locator('.instance-select').click();
  assert.equal(await page.locator('.reset-cover').count(), 0);
  await page.locator('.change-cover').click();
  await page.locator('.reset-cover').click();
  await gone(page, '.reset-cover');
  assert.deepEqual(await calls(page, 'coverCommand'), [['coverCommand', 'missing', 'browse'], ['coverCommand', 'missing', 'reset']]);
});

// Instance page

check('the editor keeps its content mounted and ignores late answers', { query: 'count=2' }, async page => {
  await open(page);
  await page.evaluate(() => { window.__nativeTest.editor.holdSection = 'log'; });
  await page.locator('.editor-tab[data-section=log]').click();
  await page.locator('.editor-content > .loading-skeleton').waitFor();
  const deliver = text => page.evaluate(text => { const { editor } = window.__nativeTest; editor.holdSection = ''; if (text) editor.log = text; editor.pending.splice(0).forEach(send => send()); }, text);
  await deliver();
  await page.locator('.editor-console').waitFor();
  await page.evaluate(() => { window.__console = document.querySelector('.editor-console'); });
  const reads = (await calls(page, 'instanceDetails')).length;
  await page.evaluate(() => window.__nativeTest.host.editorChanged.emit('other-instance', 'log'));
  await frames(page);
  assert.equal((await calls(page, 'instanceDetails')).length, reads);
  await page.evaluate(() => { window.__nativeTest.editor.holdSection = 'log'; window.__nativeTest.host.editorChanged.emit('fixture-0', 'log'); });
  await frames(page);
  assert.equal(await page.evaluate(() => document.querySelector('.editor-console') === window.__console), true);
  await show(page, 'notes');
  await deliver('Late console refresh');
  assert.equal(await page.locator('#editor-notes').inputValue(), 'Existing notes');
  await page.evaluate(() => { window.__nativeTest.editor.failSection = 'worlds'; });
  await page.locator('.editor-tab[data-section=worlds]').click();
  await page.locator('.editor-error').filter({ hasText: 'Fixture editor read failed' }).waitFor();
  await page.evaluate(() => { window.__nativeTest.editor.failSection = ''; });
  await page.locator('.editor-error button').click();
  await gone(page, '.editor-error');
});

check('the console refreshes only while it is on screen', { query: 'count=2' }, async page => {
  await open(page, 'fixture-0', 'log');
  const reads = async () => (await calls(page, 'instanceDetails')).length;
  const pause = () => page.waitForTimeout(2800);
  const first = await reads();
  await pause();
  assert.ok(await reads() > first, 'An open console refreshes');
  await page.evaluate(() => { window.__hasFocus = document.hasFocus; document.hasFocus = () => false; window.dispatchEvent(new Event('blur')); });
  const paused = await reads();
  await pause();
  assert.equal(await reads(), paused, 'An unfocused console waits');
  await page.evaluate(() => { document.hasFocus = window.__hasFocus; window.dispatchEvent(new Event('focus')); });
  assert.equal(await page.locator('.editor-console.wrap-lines').count(), 1);
  await page.locator('.editor-toolbar input[type=checkbox]').uncheck();
  assert.equal(await page.locator('.editor-console.wrap-lines').count(), 0);
  await page.locator('.editor-copy-log').click();
  await page.waitForFunction(() => window.__nativeTest.calls.some(call => call[2] === 'copyLog'));
  await page.locator('.editor-clear-log').click();
  await page.waitForFunction(() => window.__nativeTest.editor.log === '');
  await page.keyboard.press('Escape');
  await pageIs(page, 'library');
  const left = await reads();
  await pause();
  assert.equal(await reads(), left, 'A closed console stops');
});

check('unsaved work is never lost without a question', { query: 'count=2' }, async page => {
  await open(page, 'fixture-0', 'notes');
  const notes = page.locator('#editor-notes'), confirm = page.locator('.editor-discard-confirm');
  await notes.fill('Saved notes from the editor');
  await page.locator('.editor-save').click();
  await gone(page, '.editor-save-bar');
  assert.equal(await page.evaluate(() => window.__nativeTest.editor.notes), 'Saved notes from the editor');
  await notes.fill('Unsaved notes');
  await page.keyboard.press('Escape');
  await page.keyboard.press('Escape');
  await confirm.waitFor();
  assert.equal(await confirm.getAttribute('role'), 'alertdialog');
  await focused(page, '.editor-keep-editing');
  assert.equal(await inert(page, '#editor-notes'), true);
  await page.keyboard.press('Tab');
  await page.keyboard.press('Tab');
  await focused(page, '.dialog-close');
  await page.keyboard.press('Shift+Tab');
  await focused(page, '.editor-save-continue');
  await page.locator('.editor-keep-editing').click();
  assert.equal(await notes.inputValue(), 'Unsaved notes');
  await page.evaluate(() => window.__nativeTest.host.editorRequested.emit('fixture-1', 'log'));
  await frames(page);
  assert.equal(await notes.inputValue(), 'Unsaved notes', 'A native request does not replace unsaved work');
  for (const way of ['.rail [data-page=settings]', '.back-button', '.editor-tab[data-section=log]']) {
    await page.locator(way).click();
    await confirm.waitFor();
    await page.keyboard.press('Escape');
    await gone(page, '.editor-discard-confirm');
  }
  await page.locator('.back-button').click();
  await page.locator('.editor-save-continue').click();
  await pageIs(page, 'library');
  assert.equal(await page.evaluate(() => window.__nativeTest.editor.notes), 'Unsaved notes');
  await open(page, 'fixture-0', 'notes');
  await notes.fill('Thrown away');
  await page.locator('.back-button').click();
  await page.locator('.editor-discard-button').click();
  await pageIs(page, 'library');
  assert.equal(await page.evaluate(() => window.__nativeTest.editor.notes), 'Unsaved notes');
});

check('the native side opens the console, and a removed instance closes its page', { query: 'count=3' }, async page => {
  await page.evaluate(() => window.__nativeTest.host.editorRequested.emit('fixture-1', 'log'));
  await page.locator('.instance-page[data-id="fixture-1"] .editor-console').waitFor();
  await page.evaluate(() => window.__nativeTest.host.editorRequested.emit('fixture-1', 'notes'));
  await page.locator('#editor-notes').waitFor();
  await change(page, ({ state }) => { state.instances.splice(1, 1); });
  await pageIs(page, 'library');
  assert.equal(await page.locator('.instance-item').count(), 2);
});

check('instance memory and window settings are validated and saved', { query: 'count=2' }, async page => {
  await open(page, 'fixture-0', 'memory');
  const maximum = page.locator('[data-setting=maxMemory] input'), save = page.locator('.editor-save');
  assert.equal(await page.locator('.ram-preset').count(), 16);
  for (const gb of [10, 30]) {
    await page.getByRole('button', { name: `${gb} GB`, exact: true }).click();
    assert.equal(await maximum.inputValue(), String(gb * 1024));
  }
  await maximum.fill('127');
  await save.click();
  assert.equal(await maximum.getAttribute('aria-invalid'), 'true');
  assert.equal(await maximum.evaluate(element => element === document.activeElement), true);
  assert.equal(await page.evaluate(() => window.__nativeTest.editor.settings.maxMemory), 4096);
  await maximum.fill('12000');
  await page.evaluate(() => { window.__nativeTest.editor.saveFailure = { ok: false, error: 'Fixture JVM argument rejected', field: 'jvmArgs' }; });
  await save.click();
  await page.locator('[data-setting=jvmArgs] .error-text').filter({ hasText: 'Fixture JVM argument rejected' }).waitFor();
  await page.evaluate(() => { delete window.__nativeTest.editor.saveFailure; });
  await save.click();
  await page.waitForFunction(() => window.__nativeTest.editor.settings.maxMemory === 12000);
  await show(page, 'memory');
  await maximum.fill('12500');
  await change(page, ({ state }) => { state.instances[0].running = true; });
  assert.equal(await maximum.isDisabled(), true);
  assert.equal(await save.isDisabled(), true);
  await change(page, ({ state }) => { state.instances[0].running = false; });
  assert.equal(await maximum.inputValue(), '12500', 'A running game keeps the typed value');
  await page.locator('.editor-revert').click();
  assert.equal(await maximum.inputValue(), '12000');
  await page.locator('[data-setting=overrideMemory] input').uncheck();
  assert.equal(await page.locator('.ram-preset:disabled').count(), 16);
  await page.locator('.editor-revert').click();
  await change(page, ({ state }) => { state.totalMemoryMb = 16384; });
  assert.equal(await page.getByRole('button', { name: '18 GB', exact: true }).isDisabled(), true);
  assert.equal(await page.getByRole('button', { name: '14 GB', exact: true }).isEnabled(), true);
  await show(page, 'settings');
  await page.locator('[data-setting=width] input').fill('1600');
  await save.click();
  await page.waitForFunction(() => window.__nativeTest.editor.settings.width === 1600);
});

check('instance Java settings inherit, override and keep their own arguments', { query: 'count=2' }, async page => {
  await change(page, ({ state }) => { Object.assign(state.launcherSettings, { jvmPreset: 'custom', jvmArgs: '-Dawake.global=true' }); });
  await open(page, 'fixture-1', 'java');
  await page.locator('.java-options').waitFor();
  assert.equal(await page.locator('.java-option').count(), 8);
  assert.equal(await page.locator('.java-option:disabled').count(), 8);
  await page.locator('.java-inherit input').uncheck();
  await page.locator('[data-java-profile=microsoft]').click();
  assert.deepEqual(await last(page), ['setJavaProfile', 'fixture-1', 'microsoft']);
  await page.locator('[data-java-profile=custom]').click();
  await page.locator('.java-path output').filter({ hasText: 'C:/fixture-java/bin/javaw.exe' }).waitFor();
  assert.deepEqual(await last(page), ['browseJava', 'fixture-1']);
  await page.locator('.java-inherit input').check();
  const inherit = page.locator('[data-setting=useGlobalJvmArgs] input'), args = page.locator('#instance-jvm-args'), preset = page.locator('#instance-jvm-preset');
  const saved = async test => { await page.locator('.editor-save').click(); await page.waitForFunction(test); };
  assert.equal(await args.isDisabled() && await preset.isDisabled(), true);
  await inherit.uncheck();
  await pick(page, 'instance-jvm-preset', 'custom');
  await args.fill('-Dawake.instance=true');
  await saved(() => window.__nativeTest.editor.settings.jvmArgs === '-Dawake.instance=true' && !window.__nativeTest.editor.settings.useGlobalJvmArgs);
  for (const name of ['compatible', 'balanced', 'performance']) {
    await pick(page, 'instance-jvm-preset', name);
    assert.equal(await args.isDisabled(), true);
    assert.equal(await args.inputValue(), '-Dawake.instance=true');
  }
  await pick(page, 'instance-jvm-preset', 'custom');
  await inherit.check();
  await saved(() => window.__nativeTest.editor.settings.useGlobalJvmArgs);
  assert.equal(await args.inputValue(), '-Dawake.global=true');
  await inherit.uncheck();
  assert.equal(await preset.getAttribute('value'), 'custom');
  assert.equal(await args.inputValue(), '-Dawake.instance=true');
  assert.equal(await page.evaluate(() => window.__nativeTest.state.launcherSettings.jvmArgs), '-Dawake.global=true');
});

check('mods are switched, removed after a question and downloaded through a reviewed queue', { query: 'count=2', width: 1100, height: 750 }, async page => {
  await open(page, 'fixture-1', 'mods');
  await page.locator('.editor-file-row input[type=checkbox]').uncheck();
  await page.waitForFunction(() => !window.__nativeTest.editor.mods[0].enabled);
  await page.locator('.editor-remove').click();
  await page.locator('.editor-remove-confirm button').first().click();
  assert.equal(await page.evaluate(() => window.__nativeTest.editor.mods.length), 1);
  await page.locator('.editor-remove').click();
  await page.locator('.editor-remove-confirm button').last().click();
  await page.waitForFunction(() => !window.__nativeTest.editor.mods.length);
  await page.locator('.editor-add-files').click();
  await page.waitForFunction(() => window.__nativeTest.calls.some(call => call[2] === 'addFiles'));
  await page.locator('.editor-download-mods').click();
  await focused(page, '#mod-browser-search');
  assert.equal(await inert(page, '.instance-page'), true);
  for (const provider of ['modrinth', 'curseforge']) {
    await page.locator(`[data-mod-provider=${provider}]`).click();
    await page.locator('.mod-result:not(:disabled)').filter({ hasText: `${provider} fixture mod` }).click();
    await page.locator('#mod-browser-version').filter({ hasText: `1.0 ${provider}` }).waitFor();
    await page.locator('.mod-add-button').click();
  }
  assert.equal(await page.locator('.mod-queue li').count(), 2);
  await page.locator('.mod-browser .dialog-close').focus();
  await page.keyboard.press('Shift+Tab');
  await focused(page, '.mod-review-button');
  await page.keyboard.press('Tab');
  await focused(page, '.dialog-close');
  await page.locator('.mod-review-button').click();
  assert.equal(await page.locator('.mod-review-list li').count(), 3);
  assert.equal(await page.locator('.mod-review-list .tag').count(), 1, 'The added dependency is marked');
  await page.evaluate(() => { window.__nativeTest.earlyInstallFailure = true; });
  await page.locator('.mod-install').click();
  await page.locator('.mod-review .error-text').filter({ hasText: 'Review again' }).waitFor();
  assert.equal(await page.locator('.mod-failed-list li').count(), 0);
  const prepared = async () => (await calls(page, 'modPrepare')).map(call => call[3].length);
  await page.locator('.mod-retry').click();
  await page.locator('.mod-install').click();
  await page.locator('.mod-progress-status').filter({ hasText: 'Downloading fixture mod' }).waitFor();
  assert.equal(await page.locator('.mod-review progress').evaluate(element => Math.round(element.value)), 33);
  assert.equal(await page.locator('.mod-browser .dialog-close').isDisabled(), true);
  await page.locator('.mod-cancel').click();
  await page.locator('.mod-failed-list li').waitFor();
  assert.match(await page.locator('.mod-success').textContent(), /\(1\)/);
  await page.locator('.mod-retry').click();
  await page.locator('.mod-install').waitFor();
  assert.deepEqual(await prepared(), [2, 2, 1], 'Retry reviews only what is missing');
  assert.equal(await page.locator('.mod-review-list li').count(), 1);
  await page.keyboard.press('Escape');
  await gone(page, '.mod-browser');
  assert.equal(await inert(page, '.instance-page'), false);
  await focused(page, '.editor-download-mods');
});

check('a pack is linked, updated from its page and offered before a launch', { query: 'count=1' }, async page => {
  const confirmation = page.locator('.pack-version-confirmation'), decisions = async () => (await calls(page, 'confirmInstancePackUpdate')).map(call => call[1]);
  await open(page, 'fixture-0', 'versions');
  await page.locator('#pack-link-query').fill('Imported pack');
  await page.keyboard.press('Tab');
  await focused(page, '.pack-link-search');
  assert.equal(await page.evaluate(() => getComputedStyle(document.activeElement).outlineStyle), 'solid');
  await page.keyboard.press('Enter');
  await page.locator('.pack-link-results button').first().click();
  assert.equal(await page.locator('.pack-link-confirm').isDisabled(), true);
  await pick(page, 'pack-link-release', 'release-123');
  await page.evaluate(() => { window.__nativeTest.failPackLink = true; });
  await page.locator('.pack-link-confirm').click();
  await page.getByText('Wrong installed release fixture', { exact: true }).waitFor();
  await page.evaluate(() => { window.__nativeTest.failPackLink = false; });
  await page.locator('.pack-link-confirm').click();
  await page.getByText('Linked pack fixture', { exact: true }).waitFor();
  assert.deepEqual(await last(page, 'linkInstancePack'), ['linkInstancePack', 'fixture-0', 'curseforge', 'curseforge-0', 'release-123']);
  assert.equal(await page.locator('.pack-link-section').count(), 0);
  await page.locator('.pack-change').click();
  await confirmation.waitFor();
  assert.deepEqual(await last(page, 'updateInstancePack'), ['updateInstancePack', 'fixture-0', 'release-456']);
  assert.match(await confirmation.textContent(), /Create a backup/);
  await focused(page, '.pack-cancel');
  assert.equal(await inert(page, '.instance-page'), true);
  await page.keyboard.press('Escape');
  await gone(page, '.pack-version-confirmation');
  assert.deepEqual(await decisions(), [false]);
  await page.locator('.pack-change').click();
  await page.locator('.pack-confirm').click();
  await gone(page, '.pack-version-confirmation');
  assert.equal(await page.evaluate(() => window.__nativeTest.editor.pack.versionId), 'release-456');
  await page.evaluate(() => { window.__nativeTest.editor.pack.versionId = 'release-123'; });
  await page.locator('#play').click();
  await page.locator('.pack-update').click();
  await confirmation.waitFor();
  await gone(page, '.pack-update-dialog');
  await confirmation.locator('.dialog-close').click();
  await gone(page, '.pack-version-confirmation');
  assert.equal(await inert(page, '.rail'), false);
  await focused(page, '#play');
  assert.deepEqual(await calls(page, 'launch'), []);
  assert.deepEqual(await decisions(), [false, true, false]);
});

check('the pack link search pages, resets and switches providers', { query: 'count=1', width: 1024, height: 640 }, async page => {
  await open(page, 'fixture-0', 'versions');
  await pick(page, 'pack-link-provider', 'modrinth');
  await page.locator('.pack-link-search').click();
  await page.locator('.pack-link-more').click();
  assert.deepEqual(await last(page, 'searchPacks'), ['searchPacks', 'modrinth', '', 25]);
  await page.locator('#pack-link-query').fill('Exact imported pack');
  assert.equal(await page.locator('.pack-link-results').count(), 0);
  await page.locator('#pack-link-query').press('Enter');
  assert.deepEqual(await last(page, 'searchPacks'), ['searchPacks', 'modrinth', 'Exact imported pack', 0]);
  await page.locator('.pack-link-results button').first().click();
  assert.equal(await page.locator('#pack-link-release').getAttribute('value'), '');
});

// Launching

check('the GPU question hides names, survives a failed save and launches once', { query: 'count=2&gpuPrompt=1&gpuDiscovery=1' }, async page => {
  await open(page);
  const names = () => page.locator('.gpu-devices li').first().textContent();
  const relevant = async () => (await calls(page)).filter(call => ['launch', 'setGpuPreference'].includes(call[0]));
  await page.locator('#play').click();
  await page.locator('.gpu-launch-dialog #gpu-preference').waitFor();
  assert.equal(await names(), 'NVIDIA GeForce -----');
  assert.doesNotMatch(await page.locator('#gpu-preference').textContent(), /3070/);
  await focused(page, '.gpu-launch-dialog .dialog-close');
  await page.keyboard.press('Shift+Tab');
  await focused(page, '.gpu-launch-dialog .button-primary');
  await pick(page, 'gpu-preference', 'highPerformance');
  assert.deepEqual(await relevant(), []);
  await page.keyboard.press('Escape');
  await gone(page, '.gpu-launch-dialog');
  await focused(page, '#play');
  await page.locator('#play').click();
  await page.locator('.gpu-launch-dialog #gpu-preference[value=automatic]').waitFor();
  await page.locator('.gpu-launch-dialog .hardware-visibility').click();
  assert.equal(await names(), 'NVIDIA GeForce RTX 3070 Ti');
  await page.locator('#gpu-preference').click();
  assert.match(await page.locator('#gpu-preference-listbox').textContent(), /3070/);
  await page.keyboard.press('Escape');
  await page.locator('.gpu-launch-dialog').waitFor();
  await pick(page, 'gpu-preference', 'highPerformance');
  await page.evaluate(() => { window.__nativeTest.state.failGpuSave = true; });
  await page.locator('.gpu-launch-dialog .button-primary').click();
  await page.locator('.gpu-launch-error').waitFor();
  assert.deepEqual(await relevant(), []);
  await page.evaluate(() => { window.__nativeTest.state.failGpuSave = false; });
  await page.locator('.gpu-launch-dialog .button-primary').click();
  await gone(page, '.gpu-launch-dialog');
  await page.waitForFunction(() => window.__nativeTest.calls.some(call => call[0] === 'launch'));
  assert.deepEqual(await relevant(), [['setGpuPreference', 'highPerformance'], ['launch', 'fixture-0']]);
});

check('a failed launch explains itself and can be retried or dismissed', { query: 'count=2' }, async page => {
  await page.evaluate(() => { const { host } = window.__nativeTest; window.__launch = host.launchInstance; host.launchInstance = (_, reply) => reply({ ok: false, error: 'Fixture launch failed' }); });
  await open(page);
  const notice = page.locator('.operation-error');
  await page.locator('#play').click();
  await notice.waitFor();
  assert.match(await notice.locator('pre').textContent(), /Fixture launch failed/);
  await notice.locator('.dismiss-error').click();
  await gone(page, '.operation-error');
  await page.locator('#play').click();
  await page.evaluate(() => { window.__nativeTest.host.launchInstance = window.__launch; });
  await notice.locator('.retry-error').click();
  await gone(page, '.operation-error');
  assert.deepEqual(await last(page, 'launch'), ['launch', 'fixture-0']);
});

check('a running deletion is announced and blocks other work', { query: 'count=3&deleting' }, async page => {
  assert.equal(await page.locator('.deletion-status p').textContent(), 'Deleting fixture instance');
  assert.equal(await page.locator('.library-create').isDisabled(), true);
  await open(page, 'fixture-1');
  assert.equal(await page.locator('#play').isDisabled(), true);
  await change(page, ({ state }) => { state.deletion.active = false; });
  await gone(page, '.deletion-status');
  assert.equal(await page.locator('#play').isEnabled(), true);
});

// Creating and discovering

check('an instance is created, or imported from an archive', { query: 'count=2' }, async page => {
  await page.locator('.library-create').click();
  await page.locator('.version-choice').first().waitFor();
  await page.locator('.version-search').fill('1.2');
  await page.keyboard.press('Enter');
  assert.equal((await calls(page, 'createQuick')).length, 0, 'Enter in the version search creates nothing');
  await page.locator('.create-submit').click();
  const [name, payload] = await last(page);
  assert.equal(name, 'createQuick');
  assert.equal(JSON.parse(payload).version, '1.21.1');
  await gone(page, '.create-dialog');
  await page.locator('.library-import').click();
  await page.locator('.browse-archive').click();
  await page.waitForFunction(() => document.querySelector('#import-url').value.startsWith('file:'));
  await page.locator('.create-submit').click();
  const [action, archive] = await last(page);
  assert.equal(action, 'importArchive');
  assert.equal(JSON.parse(archive).url, 'file:///C:/test/fixture.mrpack');
  await page.locator('.library-create').click();
  await page.locator('.create-dialog').waitFor();
  await page.keyboard.press('Escape');
  await gone(page, '.create-dialog');
  await focused(page, '.library-create');
});

check('instances of other launchers are found, chosen and imported', { query: 'count=2' }, async page => {
  await page.locator('.library-create').click();
  await page.locator('.create-dialog [data-tab=local]').click();
  await page.locator('.local-instance').first().waitFor();
  assert.deepEqual(await last(page), ['localInstances', 'auto', false]);
  // The native side runs one scan at a time, so another source has to wait.
  await page.evaluate(() => { const { host } = window.__nativeTest; window.__scan = host.localInstances; host.localInstances = function (...args) { window.__finishScan = () => window.__scan.apply(this, args); }; });
  await pick(page, 'local-source', 'prism');
  await page.waitForFunction(() => window.__finishScan);
  assert.equal(await page.locator('#local-source').isDisabled(), true);
  await page.evaluate(() => { window.__nativeTest.host.localInstances = window.__scan; window.__finishScan(); });
  await page.locator('.local-instance').first().waitFor();
  await pick(page, 'local-source', 'auto');
  await page.locator('.local-instance').first().waitFor();
  await page.locator('#local-source').focus();
  await page.keyboard.press('Tab');
  await focused(page, '#browse-local-folder');
  await page.evaluate(() => { window.__nativeTest.failLocalScan = true; });
  await page.keyboard.press('Enter');
  await page.locator('.create-error').filter({ hasText: 'Local scan failure fixture' }).waitFor();
  assert.deepEqual(await last(page), ['localInstances', 'auto', true]);
  await page.evaluate(() => { window.__nativeTest.failLocalScan = false; });
  await page.locator('.create-error button').click();
  await gone(page, '.create-error');
  for (const source of ['curseforge', 'atlauncher', 'prism', 'multimc', 'ftb', 'custom']) {
    await pick(page, 'local-source', source);
    assert.match(await page.locator('#local-folder-help').textContent(), /instance|folder/i);
    await page.locator('#browse-local-folder').click();
    await page.locator('.local-instance').first().click();
    assert.equal(await page.locator('.local-instance').nth(1).isDisabled(), true, 'A broken instance cannot be chosen');
    await page.evaluate(() => { window.__nativeTest.cancelLocalBrowse = true; });
    await page.locator('#browse-local-folder').click();
    assert.equal(await page.locator('.create-submit').isEnabled(), true, 'Canceling keeps the choice');
    await page.evaluate(() => { window.__nativeTest.cancelLocalBrowse = false; });
  }
  await page.locator('#new-inst-name').fill('Migrated fixture');
  await page.locator('#new-inst-group').fill('Imported');
  await page.locator('.create-submit').click();
  const [action, payload] = await last(page);
  assert.equal(action, 'importLocal');
  assert.deepEqual(JSON.parse(payload), { id: 'local-fixture', name: 'Migrated fixture', group: 'Imported' });
  await page.locator('.library-create').click();
  await page.locator('.create-dialog [data-tab=local]').click();
  await page.locator('.link-workspace').click();
  assert.equal((await last(page))[0], 'linkManagerWorkspace');
});

check('packs are found, paged and installed from every source', { query: 'count=2' }, async page => {
  await go(page, 'discover');
  const card = page.locator('.modpack-card');
  for (const provider of ['curseforge', 'modrinth', 'atlauncher', 'ftb', 'ftb-legacy', 'ftb-app', 'technic']) {
    await page.locator(`.discover-providers [data-tab="${provider}"]`).click();
    await card.filter({ hasText: `${provider} API fixture 0` }).click();
    await page.locator('.pack-modal').waitFor();
    await page.locator('.pack-version-row.is-selected[data-version="release-123"]').waitFor();
    assert.equal(await page.locator('#pack-version').inputValue(), 'release-123');
    await page.keyboard.press('Escape');
    await page.locator('.pack-modal').waitFor({ state: 'detached' });
  }
  await page.locator('.catalog-more').click();
  await card.nth(1).waitFor();
  await card.filter({ hasText: 'technic API fixture 0' }).click();
  await page.locator('.pack-modal').waitFor();
  await page.locator('.pack-media-stage').waitFor();
  await page.locator('.pack-thumb').nth(1).click();
  await page.locator('.pack-video-cta').waitFor();
  assert.equal(await page.locator('.pack-video-cta').getAttribute('href'), 'https://www.youtube.com/watch?v=dQw4w9WgXcQ');
  await page.locator('.pack-version-row[data-version="beta-124"]').click();
  await page.locator('.pack-version-row.is-selected[data-version="beta-124"]').waitFor();
  assert.equal(await page.locator('#pack-version').inputValue(), 'beta-124');
  await page.locator('.pack-version-row[data-version="release-123"]').click();
  await page.locator('.pack-version-row.is-selected[data-version="release-123"]').waitFor();
  assert.equal(await page.locator('#pack-version').inputValue(), 'release-123');
  await page.locator('#pack-name').fill('My pack');
  await page.locator('.pack-install').click();
  await page.locator('.pack-modal').waitFor({ state: 'detached' });
  const [action, payload] = await last(page);
  assert.equal(action, 'installPack');
  const install = JSON.parse(payload);
  assert.deepEqual([install.provider, install.versionId, install.name], ['technic', 'release-123', 'My pack']);
  await page.locator('.discover-providers [data-tab=modrinth]').click();
  await page.locator('#pack-search').fill('fail');
  await page.locator('.catalog-status').filter({ hasText: 'Test provider unavailable' }).waitFor();
  assert.equal(await card.count(), 0);
  await page.locator('#pack-search').fill('empty');
  await page.locator('.catalog-status').filter({ hasText: 'empty' }).waitFor();
  await page.locator('#pack-search').fill('slow');
  await page.waitForFunction(() => window.__nativeTest.calls.some(call => call[2] === 'slow'));
  await page.locator('.discover-providers [data-tab=curseforge]').click();
  await page.waitForTimeout(1200);
  assert.match((await card.allTextContents()).join(), /^curseforge API fixture 0/, 'A late answer does not replace the current source');
});

// Settings, accounts, updates and skins

check('global Java and memory settings are saved without moving the page', { query: 'count=2', height: 750 }, async page => {
  await settings(page, 'java');
  await page.locator('.java-options').waitFor();
  assert.equal(await page.locator('#global-jvm-args').isDisabled(), true);
  await page.locator('#global-jvm-preset').click();
  const menu = page.locator('#global-jvm-preset-listbox');
  assert.equal(await menu.locator('[role=option]').count(), 4);
  assert.equal(await menu.locator('[aria-selected=true]').getAttribute('data-value'), 'balanced');
  const box = await menu.boundingBox();
  assert.ok(box.y >= 0 && box.y + box.height <= 750, 'The menu fits the window');
  await page.keyboard.press('ArrowDown');
  await page.keyboard.press('Enter');
  await page.waitForFunction(() => window.__nativeTest.state.launcherSettings.jvmPreset === 'performance');
  await page.locator('#global-jvm-preset').click();
  await page.keyboard.press('Escape');
  await focused(page, '#global-jvm-preset');
  await pageIs(page, 'settings');
  await pick(page, 'global-jvm-preset', 'custom');
  await page.locator('#global-jvm-args').fill('-Dawake.global=true');
  await page.locator('#global-jvm-args').press('Tab');
  await page.waitForFunction(() => window.__nativeTest.state.launcherSettings.jvmArgs === '-Dawake.global=true');
  await page.evaluate(() => {
    const { host } = window.__nativeTest, select = host.setJavaProfile.bind(host);
    host.setJavaProfile = (id, profile, reply) => select(id, profile, result => setTimeout(() => reply(result), 120));
  });
  for (const profile of ['minecraft', 'graalvm', 'zulu']) {
    const moved = await page.evaluate(profile => new Promise(done => {
      const boxes = () => ['.java-options', '.java-descriptions', '#global-jvm-args'].map(selector => { const { y, height } = document.querySelector(selector).getBoundingClientRect(); return `${y}/${height}`; }).join();
      const seen = new Set(), start = performance.now();
      const sample = () => { seen.add(boxes()); if (performance.now() - start < 250) requestAnimationFrame(sample); else done(seen.size); };
      sample();
      document.querySelector(`[data-java-profile="${profile}"]`).click();
    }), profile);
    assert.equal(moved, 1, `Choosing ${profile} moves the page`);
  }
  assert.deepEqual(await last(page), ['setJavaProfile', '', 'zulu']);
  await settings(page, 'memory');
  const risk = name => page.locator(`.ram-preset.${name}`).count();
  assert.deepEqual([await risk('safe'), await risk('caution'), await risk('danger')], [8, 6, 2]);
  await page.locator('.ram-preset').last().click();
  assert.equal(await page.evaluate(() => window.__nativeTest.state.launcherSettings.maxMem), 32768);
  assert.match(await page.locator('.installed-ram').textContent(), /----- GB/);
  await page.locator('.ram-installed .hardware-visibility').click();
  assert.match(await page.locator('.installed-ram').textContent(), /32 GB/);
  await change(page, ({ state }) => { state.totalMemoryMb = 16384; });
  assert.equal(await page.locator('.ram-preset:disabled').count(), 8);
  await page.locator('#max-memory').fill('12288');
  await page.locator('#max-memory').press('Tab');
  assert.deepEqual(await last(page), ['preference', 'maxMem', 12288]);
});

check('settings are saved while something runs, and a refused one is not shown as saved', { query: 'count=2' }, async page => {
  await page.evaluate(() => { window.__nativeTest.host.launchInstance = (_, reply) => { window.__finishLaunch = () => reply({ ok: true }); }; });
  await open(page);
  await page.locator('#play').click();
  await page.waitForFunction(() => window.__finishLaunch);
  const saved = () => page.evaluate(() => window.__nativeTest.state.launcherSettings);
  await settings(page, 'general');
  await page.locator('#close-on-launch').check();
  assert.equal((await saved()).closeOnLaunch, true);
  await settings(page, 'window');
  await page.locator('.window-sizes button').nth(3).click();
  await page.locator('.window-sizes button').nth(3).and(page.locator('[aria-pressed=true]')).waitFor();
  assert.deepEqual([(await saved()).gameWidth, (await saved()).gameHeight], [1920, 1080]);
  await page.evaluate(() => {
    window.__finishLaunch();
    const { host } = window.__nativeTest;
    window.__setPreference = host.setPreference;
    host.setPreference = (key, value, reply) => reply({ ok: false, error: 'Refused by the fixture' });
  });
  await page.locator('#maximize-game').click();
  await page.locator('.operation-error').filter({ hasText: 'Refused by the fixture' }).waitFor();
  assert.equal(await page.locator('#maximize-game').isChecked(), false);
  await page.evaluate(() => { window.__nativeTest.host.setPreference = window.__setPreference; });
  await page.locator('.retry-error').click();
  await gone(page, '.operation-error');
  assert.equal(await page.locator('#maximize-game').isChecked(), true);
});

check('every settings page works and reads the hardware once', { query: 'count=2' }, async page => {
  await settings(page, 'graphics');
  await page.locator('#gpu-preference').waitFor();
  assert.equal(await page.locator('.gpu-devices li').count(), 2);
  assert.equal(await page.locator('.gpu-devices li').first().textContent(), 'NVIDIA GeForce -----');
  await pick(page, 'gpu-preference', 'highPerformance');
  await page.waitForFunction(() => window.__nativeTest.state.gpuMode === 'highPerformance');
  await settings(page, 'java');
  await page.locator('.java-options').waitFor();
  const reads = async () => (await calls(page)).filter(call => ['gpuSettings', 'javaSettings'].includes(call[0])).length;
  const before = await reads();
  const tabs = await page.locator('.settings-tab-btn').evaluateAll(items => items.map(item => item.dataset.tab));
  assert.deepEqual(tabs, ['general', 'appearance', 'java', 'memory', 'graphics', 'window', 'updates', 'folders']);
  for (const tab of [...tabs, ...tabs]) await page.locator(`.settings-tab-btn[data-tab=${tab}]`).click();
  assert.equal(await reads(), before);
  for (const action of ['logs', 'clearMetadata']) {
    await page.locator(`.settings-content [data-action=${action}]`).click();
    assert.equal((await last(page))[0], action);
  }
  for (const button of await page.locator('.folder-button').all()) {
    const action = await button.getAttribute('data-action');
    await button.click();
    assert.equal((await last(page))[0], action);
  }
  for (const [tab, id, key] of [['general', 'close-on-launch', 'closeOnLaunch'], ['appearance', 'compact-view', 'compact'], ['appearance', 'reduce-motion', 'reducedMotion'], ['window', 'maximize-game', 'maximizeGame']]) {
    await settings(page, tab);
    await page.locator(`#${id}`).click();
    assert.deepEqual(await last(page), ['preference', key, true]);
  }
  assert.equal(await page.locator('.launcher.reduced-motion').count(), 1);
  await settings(page, 'updates');
  await page.locator('.report-bug').click();
  assert.equal((await last(page))[0], 'reportBug');
  assert.deepEqual(await page.locator('.update-versions dd').allTextContents(), ['4.0.0', '4.1.0']);
  await page.locator('.update-check').click();
  assert.equal((await last(page, 'checkForUpdates'))[0], 'checkForUpdates');
  await page.locator('.update-heading').filter({ hasText: catalogs.en.updateCurrent }).waitFor();
  assert.equal(await page.locator('.update-dialog').count(), 0, 'The update page needs no dialog on top');
  await settings(page, 'general');
  for (const code of ['zh-CN', 'zh-TW', 'th', 'en']) {
    await pick(page, 'settings-lang', code);
    await page.waitForFunction(code => document.documentElement.lang === code, code);
    assert.equal(await page.locator('.settings-page h1').textContent(), catalogs[code].settings);
  }
});

check('accounts open on request and lead to their skins', { query: 'count=2' }, async page => {
  await page.evaluate(() => window.__nativeTest.host.accountsRequested.emit());
  await page.locator('.accounts-empty').waitFor();
  await focused(page, '.add-microsoft');
  await page.locator('.add-microsoft').click();
  assert.equal((await last(page))[0], 'addMicrosoft');
  await page.locator('.add-offline').click();
  await focused(page, '.offline-name');
  await page.keyboard.type('Offline_1');
  await page.keyboard.press('Enter');
  assert.equal((await last(page))[0], 'addOffline');
  await change(page, ({ state }) => { state.accounts = [{ id: 'a', name: 'Fixture', active: true, valid: true, type: 'microsoft' }, { id: 'b', name: 'Second', active: false, valid: true, type: 'offline' }]; });
  await page.locator('.account-use').click();
  assert.deepEqual(await last(page), ['setDefaultAccount', 'b']);
  await page.locator('.account-remove').nth(1).click();
  assert.equal((await calls(page, 'removeAccount')).length, 0, 'Removing asks first');
  await page.locator('.account-remove-confirm').click();
  assert.deepEqual(await last(page), ['removeAccount', 'b']);
  await page.keyboard.press('Escape');
  await gone(page, '.accounts-dialog');
  assert.match(await page.locator('.account-button').textContent(), /Fixture/);
});

check('the update dialog appears once, shows notes as text and traps the focus', { query: 'count=2&updates&updateStatus=available' }, async page => {
  const dialog = page.locator('.update-dialog');
  await dialog.waitFor();
  assert.equal(await inert(page, '.instance-select'), true);
  assert.match(await page.locator('.update-notes p').textContent(), /<script>/);
  assert.equal(await page.evaluate(() => window.__unsafeNotes), undefined);
  await page.waitForFunction(() => window.__nativeTest.calls.some(call => call[0] === 'acknowledgeUpdateNotification'));
  await page.locator('.update-automatic input').uncheck();
  assert.equal(await page.evaluate(() => window.__nativeTest.state.updates.automatic), false);
  await page.locator('.update-download').click();
  assert.deepEqual(await last(page), ['openUpdateDownload', 'setup']);
  await dialog.locator('.dialog-close').focus();
  await page.keyboard.press('Shift+Tab');
  await focused(page, '.update-download');
  await page.keyboard.press('Tab');
  await focused(page, '.dialog-close');
  await page.setViewportSize({ width: 960, height: 540 });
  const box = await dialog.boundingBox();
  assert.ok(box.x >= 0 && box.y >= 0 && box.x + box.width <= 960 && box.y + box.height <= 540);
  await page.keyboard.press('Escape');
  await gone(page, '.update-dialog');
  await page.locator('.update-shortcut').click();
  await dialog.waitFor();
});

for (const status of ['checking', 'upToDate', 'error', 'downloading', 'installing']) {
  check(`update state ${status}`, { query: `count=2&updates&updateStatus=${status}`, reducedMotion: 'reduce' }, async page => {
    await page.locator('.update-dialog').waitFor();
    const button = page.locator('.update-dialog .update-check');
    assert.equal(await button.isDisabled(), ['checking', 'downloading', 'installing'].includes(status));
    if (status === 'downloading') assert.equal(await page.locator('.update-progress progress').getAttribute('value'), '43');
    if (status === 'error') { await button.click(); assert.equal((await calls(page, 'checkForUpdates')).length, 1); }
  });
}
check('a portable copy downloads the portable release', { query: 'count=2&updates&updateStatus=available&portable' }, async page => {
  await page.locator('.update-download').click();
  assert.deepEqual(await last(page), ['openUpdateDownload', 'portable']);
});

/** A CSS background keeps its awake: address, which a normal browser cannot load. */
const noAwakeScheme = /ERR_UNKNOWN_URL_SCHEME/;
function installSkins() {
  const { host, state } = window.__nativeTest;
  const entry = { id: 'current/skin-fixture', name: 'Saved skin', variant: 'SLIM', textureHash: 'a'.repeat(64), textureUrl: 'awake://ui/images/skin-1.png', previewUrl: '' };
  const minecraftDefault = { ...entry, id: 'default/steve/CLASSIC', name: 'Steve', variant: 'CLASSIC', textureHash: 'b'.repeat(64) };
  const skin = { ok: true, accountId: 'skin-fixture', editable: true, current: entry, minecraftDefault, defaults: [minecraftDefault], saved: [], capes: [{ id: 'pan', name: 'Pan', textureUrl: entry.textureUrl }], capeId: 'pan' };
  window.__skinCalls = [];
  host.skinState = (_, reply) => reply(structuredClone(skin));
  host.skinCommand = (request, _, command, payload, reply) => {
    window.__skinCalls.push(command);
    if (command === 'saveLocal') skin.saved.push({ ...skin.current, id: 'local/fixture', name: payload.name, variant: payload.variant });
    else if (command === 'reset') { skin.current = { ...minecraftDefault, id: entry.id, name: 'Saved Minecraft default' }; skin.capeId = payload.capeId; skin.capes[0].textureUrl = ''; }
    else if (command === 'capes') skin.capes[0].textureUrl = entry.textureUrl;
    reply({ ok: true });
    host.catalogFinished.emit(request, structuredClone(skin));
  };
  state.accounts = [{ id: 'skin-fixture', name: 'Fixture', active: true, valid: true, type: 'microsoft' }];
  state.accountName = 'Fixture';
  host.stateChanged.emit(structuredClone(state));
}
check('a skin is previewed, saved, applied and reset', { query: 'count=2', expected: noAwakeScheme }, async page => {
  await page.evaluate(installSkins);
  await go(page, 'skins');
  await page.waitForFunction(() => document.querySelector('.skin-canvas')?.dataset.layers);
  const apply = page.locator('.skin-apply'), name = page.locator('.skin-selected-name'), sent = () => page.evaluate(() => window.__skinCalls.splice(0));
  assert.equal(await page.locator('[data-skin-part]').count(), 7);
  for (const part of ['cape', 'body-overlay', 'left-arm-overlay', 'right-arm-overlay', 'left-leg-overlay', 'right-leg-overlay', 'head-overlay']) {
    const control = page.locator(`[data-skin-part="${part}"]`);
    await control.click();
    assert.equal(await control.getAttribute('aria-pressed'), 'false');
    await page.waitForFunction(part => JSON.parse(document.querySelector('.skin-canvas').dataset.layers)[part] === false, part);
    await control.click();
  }
  assert.deepEqual(await sent(), [], 'Hiding a part is only a preview');
  assert.equal(await apply.isDisabled(), true);
  await page.locator('.skin-model-options button').first().click();
  assert.equal(await page.locator('.skin-canvas').getAttribute('data-variant'), 'CLASSIC');
  assert.equal(await apply.isEnabled(), true);
  await page.locator('.skin-local-save input').fill('My local skin');
  await page.locator('.skin-local-save button').click();
  await page.locator('.skin-library-grid button').filter({ hasText: 'My local skin' }).click();
  assert.deepEqual(await sent(), ['saveLocal']);
  assert.equal(await name.textContent(), 'My local skin');
  await page.waitForFunction(() => [...document.querySelectorAll('.skin-thumbnail-canvas')].every(image => image.complete && image.naturalWidth > 0));
  await page.locator('.skin-reset-current').click();
  assert.equal(await name.textContent(), 'Saved skin');
  assert.equal(await apply.isDisabled(), true);
  await page.locator('.skin-reset-minecraft').click();
  assert.deepEqual(await sent(), [], 'The default skin waits for Apply');
  await apply.click();
  await page.locator('.skin-feedback').filter({ hasText: catalogs.en.skinSaved }).waitFor();
  assert.deepEqual(await sent(), ['reset', 'capes']);
  assert.match(await page.locator('.skin-cape-image').evaluate(element => element.style.backgroundImage), /awake:\/\/ui\/images\//);
  await page.locator('.skin-cape-choice').first().click();
  assert.equal(await apply.isEnabled(), true);
  await page.locator('.skin-reset-current').click();
  assert.equal(await name.textContent(), 'Saved Minecraft default');
  assert.equal(await page.locator('.skin-cape-choice').nth(1).getAttribute('aria-pressed'), 'true');
  assert.equal(await apply.isDisabled(), true);
});

check('skins follow the first account, and a change that fails after leaving is reported', { query: 'count=2', expected: noAwakeScheme }, async page => {
  await go(page, 'skins');
  await page.locator('.skins-page .empty-state').waitFor();
  await page.evaluate(installSkins);
  await page.waitForFunction(() => document.querySelector('.skin-canvas')?.dataset.layers);
  await page.evaluate(() => {
    const { host } = window.__nativeTest;
    host.skinCommand = (request, _, command, payload, reply) => { reply({ ok: true }); window.__failSkin = () => host.catalogFinished.emit(request, { ok: false, error: 'Fixture upload failed' }); };
  });
  await page.locator('.skin-model-options button').first().click();
  await page.locator('.skin-apply').click();
  await page.waitForFunction(() => window.__failSkin);
  await go(page, 'library');
  await page.evaluate(() => window.__failSkin());
  await page.locator('.operation-error').filter({ hasText: 'Fixture upload failed' }).waitFor();
  await page.locator('.retry-error').click();
  await page.locator('.skins-page').waitFor();
});

check('without the native side the page says so', { query: 'disconnected', status: 'error' }, async page => {
  await page.locator('.connection-error').waitFor();
  assert.equal(await page.locator('.instance-select').count(), 0);
});

// Look, layout and motion

const varied = [
  instance('long', { name: 'Cogwork & Copper: The Complete Industrial Revolution (Community Edition)', group: 'Tech', coverUrl: coverUrl(11), lastLaunch: Date.now() - 3600_000, totalTimePlayed: 19010 * 60, pinned: true }),
  instance('thai', { name: 'เซิร์ฟเวอร์หมู่บ้านริมน้ำของปู่กับผู้ใหญ่ที่อยู่ใกล้ๆ', group: 'เล่นกับเพื่อน', coverUrl: coverUrl(17), lastLaunch: Date.now() - 90 * 3600_000, totalTimePlayed: 27600, customCover: true }),
  instance('running', { name: 'Skyward Foundry', group: 'Tech', loader: 'NeoForge', coverUrl: coverUrl(0), running: true, lastLaunch: Date.now() - 7200_000, totalTimePlayed: 5000 }),
  instance('broken', { name: 'Emberfall Nether Expedition', group: 'Adventure with a rather long group name', broken: true, canLaunch: false, coverUrl: coverUrl(5) }),
  ...Array.from({ length: 8 }, (_, i) => instance(`plain-${i}`, { name: `Tidal Reach ${i}`, group: i % 2 ? 'Survival' : '', coverUrl: coverUrl(i + 20), lastLaunch: Date.now() - i * 1e9 })),
];
for (const [locale, code] of locales) {
  check(`nothing is cut off or untranslated in ${code}`, { query: `locale=${locale}`, reducedMotion: 'reduce', expected: noAwakeScheme, init: { __state: { instances: varied, selectedId: 'long', accounts: [{ id: 'skin-fixture', name: 'Mossbeard', active: true, valid: true, type: 'microsoft' }], accountName: 'Mossbeard', gameWidth: 1280 } } }, async page => {
    await page.evaluate(() => document.fonts.ready);
    const words = [code === 'en' ? [] : Object.entries(catalogs.en).filter(([key, value]) => /[A-Za-z]{3}/.test(value) && catalogs[code][key] !== value).map(([, value]) => value), Object.values(catalogs[code])];
    const found = new Map();
    const look = async view => {
      for (const [width, height] of [[960, 600], [960, 540], [1320, 780], [2560, 1400]]) {
        await page.setViewportSize({ width, height });
        for (const problem of await page.evaluate(layoutProblems, words)) if (!found.has(problem)) found.set(problem, `${view} at ${width}x${height}`);
      }
      await page.setViewportSize({ width: 1320, height: 780 });
    };
    await look('library');
    await page.locator('#view-list').click();
    await look('list');
    await page.locator('.instance-select').nth(1).click({ button: 'right' });
    await look('menu');
    await page.keyboard.press('Escape');
    await page.locator('#view-grid').click();
    await page.locator('#instance-search').fill('zzz');
    await look('no results');
    await page.locator('.clear-filters').click();
    for (const tab of ['custom', 'import', 'local']) {
      if (tab === 'custom') await page.locator('.library-create').click();
      await page.locator(`.create-dialog [data-tab=${tab}]`).click();
      await look(`create ${tab}`);
    }
    await page.keyboard.press('Escape');
    await open(page, 'long');
    for (const section of await page.locator('.editor-tab').evaluateAll(items => items.map(item => item.dataset.section))) {
      await show(page, section);
      if (section === 'java') await page.locator('.java-options').waitFor();
      if (section === 'notes') await page.locator('#editor-notes').fill('Unsaved');
      await look(`instance ${section}`);
      if (section === 'notes') await page.locator('.editor-revert').click();
    }
    await show(page, 'mods');
    await page.locator('.editor-download-mods').click();
    await page.locator('.mod-result:not(:disabled)').first().click();
    await page.locator('.mod-add-button:not(:disabled)').click();
    await look('mod browser');
    await page.keyboard.press('Escape');
    await page.evaluate(installSkins);
    for (const place of ['discover', 'skins', 'settings']) {
      await go(page, place);
      if (place === 'discover') { await page.locator('.modpack-card').first().click(); await page.locator('.pack-version-row.is-selected').waitFor(); await page.locator('.pack-media-stage').waitFor(); }
      if (place === 'skins') await page.waitForFunction(() => document.querySelector('.skin-canvas')?.dataset.layers);
      await look(place);
      if (place === 'discover') { await page.keyboard.press('Escape'); await page.locator('.pack-modal').waitFor({ state: 'detached' }); }
    }
    for (const tab of ['appearance', 'java', 'memory', 'graphics', 'window', 'updates', 'folders']) {
      await page.locator(`.settings-tab-btn[data-tab=${tab}]`).click();
      if (tab === 'java') await page.locator('.settings-content .java-options').waitFor();
      if (tab === 'graphics') await page.locator('#gpu-preference').waitFor();
      await look(`settings ${tab}`);
    }
    await page.locator('.account-button').click();
    await look('accounts');
    assert.equal([...found].map(([problem, view]) => `${view}: ${problem}`).join('\n'), '');
  });
}

check('text uses the bundled font with real weights', { query: 'count=2&locale=th' }, async page => {
  await open(page);
  await page.evaluate(() => document.fonts.ready);
  const session = await page.context().newCDPSession(page);
  await session.send('DOM.enable');
  await session.send('CSS.enable');
  const { root } = await session.send('DOM.getDocument');
  for (const [selector, font] of [['.editor-header h2', 'K2D-SemiBold'], ['.facts dd', 'K2D-Regular']]) {
    const { nodeId } = await session.send('DOM.querySelector', { nodeId: root.nodeId, selector });
    const { fonts } = await session.send('CSS.getPlatformFontsForNode', { nodeId });
    assert.ok(fonts.some(item => item.isCustomFont && item.postScriptName === font), `${selector}: ${JSON.stringify(fonts)}`);
  }
});

check('nothing moves or repaints while the page is idle', { query: 'count=20', expected: noAwakeScheme }, async page => {
  await page.evaluate(installSkins);
  await page.evaluate(() => { const request = window.requestAnimationFrame; window.__frames = 0; window.requestAnimationFrame = callback => { window.__frames++; return request.call(window, callback); }; });
  for (const place of ['skins', 'settings', 'discover', 'library']) {
    await go(page, place);
    await page.waitForTimeout(500);
    await page.evaluate(() => { window.__frames = 0; });
    await page.waitForTimeout(400);
    assert.deepEqual(await page.evaluate(() => [window.__frames, document.getAnimations().filter(item => item.playState === 'running').length]), [0, 0], place);
  }
});

check('reduced motion switches every transition and animation off', { query: 'count=4', reducedMotion: 'reduce' }, async page => {
  await page.locator('.library-create').click();
  await page.locator('.create-dialog').waitFor();
  assert.deepEqual(await page.evaluate(() => [...document.querySelectorAll('*')].filter(element => { const style = getComputedStyle(element); return [...style.animationDuration.split(', '), ...style.transitionDuration.split(', ')].some(value => parseFloat(value) > 0.01); }).map(element => element.className).slice(0, 5)), []);
});

const { browser, origin, close } = await start();
const failures = [];
async function perform({ name, run, query = '', width = 1320, height = 780, reducedMotion, init, status = 'ready', expected }) {
  const context = await browser.newContext({ viewport: { width, height }, reducedMotion });
  const page = await context.newPage(), problems = [];
  page.setDefaultTimeout(6000);
  page.on('pageerror', error => problems.push(error.message));
  page.on('console', message => { if (['error', 'warning'].includes(message.type()) && !expected?.test(message.text())) problems.push(message.text()); });
  page.on('request', request => { if (!/^(data|blob|awake):/.test(request.url()) && !request.url().startsWith(origin)) problems.push(`Request to ${request.url()}`); });
  if (init) await page.addInitScript(data => Object.assign(window, data), init);
  const start = performance.now();
  try {
    await page.goto(`${origin}/?${query}`);
    await page.locator(`.launcher[data-status=${status}]`).waitFor();
    await run(page);
    assert.deepEqual(problems, []);
    console.log(`ok ${name} (${Math.round(performance.now() - start)} ms)`);
  } catch (error) {
    failures.push(name);
    console.error(`FAILED ${name}\n${error.stack}\n${problems.join('\n')}`);
  }
  await context.close();
}
const started = performance.now();
for (const item of checks.filter(item => item.alone)) await perform(item);
const queue = checks.filter(item => !item.alone);
await Promise.all(Array.from({ length: 6 }, async () => { for (let item; (item = queue.shift());) await perform(item); }));
await close();
console.log(`${checks.length - failures.length} of ${checks.length} browser checks passed in ${Math.round((performance.now() - started) / 1000)} s`);
if (failures.length) process.exitCode = 1;
