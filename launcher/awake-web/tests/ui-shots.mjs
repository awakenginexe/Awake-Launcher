// Writes a PNG of every page with invented content: node tests/ui-shots.mjs <directory> [name pattern]
import { mkdir } from 'node:fs/promises';
import { resolve } from 'node:path';
import { start } from './fixture.mjs';

const [directory, pattern = ''] = process.argv.slice(2);
if (!directory) throw new Error('Usage: node tests/ui-shots.mjs <directory> [name pattern]');
await mkdir(directory, { recursive: true });

const now = Date.now(), hour = 3600_000, day = 24 * hour;
const id = seed => String(seed).padStart(32, '0');
const packs = [
  // name, group, minecraft, loader, loader version, last played (hours ago), minutes played, cover
  ['Ashen Hollow', 'Adventure', '1.20.1', 'Forge', '47.3.0', 3, 6420, 3, { pinned: true }],
  ['Skyward Foundry', 'Tech', '1.21.1', 'NeoForge', '21.1.95', 20, 14230, 0, { pinned: true, running: true }],
  ['Frostbound Survival', 'Survival', '1.21.4', 'Fabric', '0.16.9', 28, 880, 4, {}],
  ['สวนลอยฟ้าของปู่', 'เล่นกับเพื่อน', '1.20.1', 'Fabric', '0.15.11', 49, 2310, 7, {}],
  ['Deep Meridian', 'Adventure', '1.19.2', 'Forge', '43.4.2', 76, 5020, 6, {}],
  ['Cogwork & Copper: The Complete Industrial Revolution (Community Edition)', 'Tech', '1.18.2', 'Forge', '40.2.21', 130, 19010, 11, {}],
  ['Emberfall Nether Expedition', 'Adventure', '1.20.4', 'Quilt', '0.26.3', 200, 312, 5, { broken: true, canLaunch: false }],
  ['Tidal Reach', 'Survival', '1.21.1', 'Fabric', '0.16.9', 260, 1210, 9, {}],
  ['Vanilla snapshots', '', '26w03a', '', '', 400, 95, 10, {}],
  ['Pinewood Homestead', 'Survival', '1.20.1', 'Forge', '47.2.0', 510, 7630, 1, {}],
  ['เซิร์ฟเวอร์หมู่บ้านริมน้ำ', 'เล่นกับเพื่อน', '1.19.4', 'Fabric', '0.14.25', 700, 460, 17, {}],
  ['Sunscar Mesa', 'Adventure', '1.16.5', 'Forge', '36.2.39', 1300, 3340, 2, {}],
  ['Void Orchard', '', '1.21.1', 'NeoForge', '21.1.90', 0, 0, 8, {}],
  ['Lanternlight', '', '1.21.1', 'Fabric', '0.16.9', 0, 0, 16, { noCover: true }],
];
const instance = ([name, group, minecraftVersion, loader, loaderVersion, ago, minutes, seed, { noCover, ...flags }], index) => ({
  id: 'pack-' + index, name, group, minecraftVersion, loader, loaderVersion, iconUrl: `awake://ui/images/icon-${seed}.png`, pinned: false, canLaunch: true, running: false, broken: false,
  lastLaunch: ago ? now - ago * hour : 0, lastTimePlayed: ago ? 5460 : 0, totalTimePlayed: minutes * 60, coverUrl: noCover ? '' : `awake://ui/covers/${id(seed)}-1`, customCover: seed === 0, ...flags,
});
const accounts = [{ id: 'a1', name: 'Mossbeard', active: true, valid: true, type: 'microsoft', headUrl: 'awake://ui/images/icon-31.png' }, { id: 'a2', name: 'QuietCreeper', active: false, valid: true, type: 'offline', headUrl: 'awake://ui/images/icon-44.png' }];
const settings = { maxMem: 8192, minMem: 1024, jvmPreset: 'balanced', jvmArgs: '', version: '4.0.0', gameWidth: 1280, gameHeight: 720, closeOnLaunch: false, maximizeGame: false };
const library = (list = packs.map(instance), extra = {}) => ({ instances: list, selectedId: list[0]?.id ?? '', accounts, accountName: 'Mossbeard', launcherSettings: settings, sortMode: 'LastLaunch', ...extra });
const many = Array.from({ length: 500 }, (_, i) => instance([['Ashen', 'Skyward', 'Frostbound', 'Deep', 'Tidal', 'Copper', 'Lantern', 'Hollow'][i % 8] + ' ' + ['Foundry', 'Reach', 'Orchard', 'Meridian', 'Survival', 'Vale', 'Expedition'][i % 7] + ' ' + (i + 1), ['Adventure', 'Tech', 'Survival', ''][i % 4], ['1.21.1', '1.20.1', '1.19.2'][i % 3], ['Fabric', 'Forge', 'NeoForge'][i % 3], '1.0', i + 1, i * 7, i % 30, {}], i));
const mod = (name, file, enabled = true) => ({ id: file, name, detail: file, enabled });
const editor = {
  mods: [mod('Better Lanterns', 'better-lanterns-2.4.1.jar'), mod('Cogwork Core', 'cogwork-core-1.20.1-6.0.3.jar'), mod('Distant Peaks', 'distant-peaks-0.9.jar', false), mod('Fern & Fallow', 'fern-and-fallow-3.1.0.jar'), mod('Hearth API', 'hearth-api-11.0.2.jar'), mod('Mossy Paths', 'mossy-paths-1.2.jar'), mod('Quiet Doors', 'quiet-doors-2.0.jar'), mod('Tidewater Biomes', 'tidewater-biomes-1.8.4.jar'), mod('Waystones Lite', 'waystones-lite-4.4.jar')],
  notes: 'Base is at -340, 72, 1180, north of the ravine.\n\nTo do\n- finish the copper roof\n- move the villagers before the next raid\n- ask Mossbeard for the shulker boxes',
  log: Array.from({ length: 60 }, (_, i) => `[19:0${i / 10 | 0}:${String(i % 60).padStart(2, '0')}] [${i % 9 ? 'Render thread' : 'Worker-Main-3'}/${i % 13 ? 'INFO' : 'WARN'}]: ${['Loaded 1482 recipes', 'Reloading ResourceManager: vanilla, cogwork, tidewater', 'Created: 1024x512x4 minecraft:textures/atlas/blocks.png-atlas', 'Saving chunks for level \'ServerLevel[Northshore]\'/minecraft:overworld', 'Missing sound for event: tidewater:ambient.reef'][i % 5]}`).join('\n'),
  sections: {
    overview: { rows: [{ id: 'mc', name: 'Minecraft', detail: '1.20.1' }, { id: 'forge', name: 'Forge', detail: '47.3.0' }, { id: 'lwjgl', name: 'LWJGL 3', detail: '3.3.1' }], pack: { provider: 'modrinth', name: 'Ashen Hollow', versionId: 'v3', versionName: '3.2.0', reminders: true, skippedVersion: '', requiresLink: false } },
    worlds: { rows: [{ id: 'w1', name: 'Northshore', detail: 'Survival · 2 days ago' }, { id: 'w2', name: 'Creative tests', detail: 'Creative · 3 weeks ago' }] },
  },
};
const catalog = ['Verdant Frontier|Kestrel Works|A long exploration pack with rebuilt biomes, slow travel and a village economy.|1204331|1.21.1|NeoForge', 'Iron & Ivory|Studio Halden|Automation from hand cranks to orbital elevators, with a guided quest book.|842000|1.20.1|Forge', 'Little Lights|mirepoix|Quality of life and shaders for people who like vanilla.|96100|1.21.4|Fabric', 'The Sunken Library|Tidewright|Underwater dungeons, lost books and a very large squid.|51200|1.20.1|Forge', 'Harvest Moonrise|Pell & Co|Farming, cooking and seasons.|402200|1.20.1|Fabric', 'Basalt Reign|Emberline|Hard mode Nether start with five new bosses.|18950|1.19.2|Forge', 'Cloudbreak Isles|Aurel|Skyblock without the grind.|230400|1.21.1|NeoForge', 'Pocket Factory|smol|A tiny tech pack for low-end computers.|7720|1.21.1|Fabric']
  .map((row, i) => { const [name, author, description, downloads, minecraft, loader] = row.split('|'); return { id: 'p' + i, name, author, description, downloads, icon: `awake://ui/images/icon-${i + 20}.png`, minecraft, loader }; });
const versions = [['4.1.0', '1.21.1', 'NeoForge'], ['4.0.2', '1.21.1', 'NeoForge'], ['3.9.0', '1.20.1', 'Forge']].map(([name, minecraft, loader]) => ({ id: name, name, minecraft, loader }));
const minecraft = ['1.21.11', '1.21.10', '1.21.4', '1.21.1', '1.20.6', '1.20.4', '1.20.1', '1.19.4', '1.19.2', '1.18.2', '1.16.5', '1.12.2'].map((version, i) => ({ version, released: `202${5 - (i / 3 | 0)}-0${1 + i % 9}-14`, type: 'release', recommended: i === 0 }));
const entry = (seed, name, variant = 'CLASSIC', prefix = 'default') => ({ id: `${prefix}/${seed}`, name, variant, textureHash: String(seed).padStart(64, 'a'), textureUrl: `awake://ui/images/skin-${seed}.png`, previewUrl: '' });
const skins = { ok: true, accountId: 'a1', editable: true, current: entry(1, 'Mossbeard', 'CLASSIC', 'current'), minecraftDefault: entry(2, 'Steve'), defaults: ['Steve', 'Alex', 'Ari', 'Efe', 'Kai', 'Makena', 'Noor', 'Sunny', 'Zuri'].map((name, i) => entry(i + 2, name, i % 2 ? 'SLIM' : 'CLASSIC')), saved: [entry(14, 'Copper diver', 'SLIM', 'local'), entry(18, 'Winter coat', 'CLASSIC', 'local')], capes: [{ id: 'c1', name: 'Migrator', textureUrl: '' }, { id: 'c2', name: 'Vanilla', textureUrl: '' }], capeId: '' };

const { browser, origin, close } = await start();
const failures = [], jobs = [];
const shot = (...job) => { if (new RegExp(pattern).test(job[0])) jobs.push(job); };
async function take(name, { width = 1320, height = 780, scale = 1, state = library(), query = '' } = {}, act = async () => {}) {
  const page = await browser.newPage({ viewport: { width, height }, deviceScaleFactor: scale, reducedMotion: 'reduce' });
  page.setDefaultTimeout(5000);
  page.on('pageerror', error => failures.push(`${name}: ${error.message}`));
  await page.addInitScript(data => {
    Object.assign(window, data);
    addEventListener('DOMContentLoaded', () => {
      const { host } = window.__nativeTest;
      host.skinState = (_, reply) => reply(structuredClone(data.__skins));
      host.skinCommand = (request, _, __, ___, reply) => { reply({ ok: true }); host.catalogFinished.emit(request, structuredClone(data.__skins)); };
    });
  }, { __state: state, __editor: editor, __packs: catalog, __versions: versions, __minecraft: minecraft, __skins: skins });
  await page.goto(`${origin}/?${query}`);
  await page.locator('.launcher[data-status=ready]').waitFor();
  try { await act(page); } catch (error) { failures.push(`${name}: ${error.message.split('\n')[0]}`); }
  await page.evaluate(() => document.fonts.ready);
  await page.waitForLoadState('networkidle');
  await page.screenshot({ path: resolve(directory, name + '.png') });
  await page.close();
}
const go = target => page => page.locator(`.rail [data-page=${target}]`).click();
const open = (section, index = 0) => async page => { await page.locator('.instance-select').nth(index).click(); await page.locator('.instance-page').waitFor(); if (section) await page.locator(`.editor-tab[data-section=${section}]`).click(); };
const tab = name => async page => { await go('settings')(page); await page.locator(`.settings-tab-btn[data-tab=${name}]`).click(); };
shot('library');
shot('library-1920', { width: 1920, height: 1080 });
shot('library-2560', { width: 2560, height: 1400 });
shot('library-960', { width: 960, height: 600 });
shot('library-960x540-2x', { width: 960, height: 540, scale: 2 });
shot('library-1.5x', { scale: 1.5 });
shot('library-scrolled', {}, page => page.locator('.page-scroll').first().evaluate(element => { element.scrollTop = 620; }));
shot('library-hover', {}, async page => { await page.locator('.instance-card').nth(3).hover(); await page.locator('.instance-select').nth(1).focus(); });
shot('library-group', {}, page => page.locator('.library-scopes [data-tab]').filter({ hasText: 'Adventure' }).click());
shot('library-list', { state: library(undefined, { compact: true }) });
shot('library-list-960', { width: 960, height: 600, state: library(undefined, { compact: true }) });
shot('library-search', {}, page => page.locator('#instance-search').fill('forge'));
shot('library-no-results', {}, page => page.locator('#instance-search').fill('atlantis'));
shot('library-empty', { state: library([]) });
shot('library-single', { state: library(packs.slice(2, 3).map(instance)) });
shot('library-five', { state: library(packs.slice(0, 5).map(row => instance([row[0], '', ...row.slice(2)])).map((item, i) => ({ ...item, id: 'five-' + i }))) });
shot('library-500', { state: library(many) });
shot('library-thai', { state: library(undefined, { locale: 'th' }) });
shot('library-thai-list', { state: library(undefined, { locale: 'th', compact: true }) });
shot('library-chinese', { state: library(undefined, { locale: 'zh-CN' }) });
shot('library-error', {}, async page => { await page.evaluate(() => window.__nativeTest.host.operationFailed.emit('launch', 'Java 21 was not found.\nC:/fixture/java/bin/javaw.exe')); });
shot('context-menu', {}, page => page.locator('.instance-card').nth(1).click({ button: 'right' }));
shot('instance-overview', {}, open());
shot('instance-overview-1920', { width: 1920, height: 1080 }, open());
shot('instance-overview-960', { width: 960, height: 600 }, open());
shot('instance-mods', {}, open('mods'));
shot('instance-java', {}, open('java'));
shot('instance-memory', {}, open('memory'));
shot('instance-window', {}, async page => { await open('settings')(page); await page.locator('[data-setting=width] input').fill('1600'); });
shot('instance-versions', {}, open('versions'));
shot('instance-log', {}, open('log'));
shot('instance-notes', {}, open('notes'));
shot('instance-worlds', {}, open('worlds'));
shot('instance-running', {}, async page => { await page.locator('.is-running .instance-select').click(); await page.locator('.instance-page').waitFor(); });
shot('instance-thai', { state: library(undefined, { locale: 'th' }) }, open('mods', 3));
shot('unsaved', {}, async page => { await open('notes')(page); await page.locator('#editor-notes').fill('Changed'); await page.keyboard.press('Alt+ArrowLeft'); await page.locator('.editor-discard-confirm').waitFor(); });
shot('mod-browser', {}, async page => { await open('mods')(page); await page.locator('.editor-download-mods').click(); await page.locator('.mod-result').first().click(); await page.locator('.mod-add-button:enabled').click(); });
shot('discover', {}, async page => { await go('discover')(page); await page.locator('.modpack-card').first().waitFor(); });
shot('discover-detail', {}, async page => { await go('discover')(page); await page.locator('.modpack-card').nth(1).click(); await page.locator('.pack-install:enabled').waitFor(); });
shot('discover-1920', { width: 1920, height: 1080 }, async page => { await go('discover')(page); await page.locator('.modpack-card').first().click(); await page.locator('.pack-install:enabled').waitFor(); });
shot('discover-960', { width: 960, height: 600 }, async page => { await go('discover')(page); await page.locator('.modpack-card').first().click(); await page.locator('.pack-install:enabled').waitFor(); });
for (const name of ['general', 'appearance', 'java', 'memory', 'graphics', 'window', 'updates', 'folders']) shot('settings-' + name, {}, tab(name));
shot('settings-java-960', { width: 960, height: 600 }, tab('java'));
shot('settings-thai', { state: library(undefined, { locale: 'th' }) }, tab('memory'));
shot('settings-select', {}, async page => { await tab('general')(page); await page.locator('#settings-lang').click(); });
shot('skins', {}, async page => { await go('skins')(page); await page.locator('.skin-canvas[data-layers]').waitFor(); });
shot('skins-960', { width: 960, height: 600 }, async page => { await go('skins')(page); await page.locator('.skin-canvas[data-layers]').waitFor(); });
shot('skins-no-account', { state: library(undefined, { accounts: [], accountName: '' }) }, go('skins'));
shot('accounts', {}, page => page.locator('.account-button').click());
shot('accounts-empty', { state: library(undefined, { accounts: [], accountName: '' }) }, page => page.locator('.account-button').click());
shot('create', {}, async page => { await page.locator('.library-create').first().click(); await page.locator('.version-choice').first().waitFor(); });
shot('create-960', { width: 960, height: 540 }, async page => { await page.locator('.library-create').first().click(); await page.locator('.version-choice').first().waitFor(); });
shot('create-import', {}, page => page.locator('.library-import').first().click());
shot('create-local', {}, async page => { await page.locator('.library-create').first().click(); await page.locator('.create-dialog [data-tab=local]').click(); await page.locator('#browse-local-folder').click(); await page.locator('.local-instance').first().waitFor(); });
shot('update', { query: 'updates&updateStatus=available' }, page => page.locator('.update-dialog').waitFor());
shot('update-downloading', { query: 'updateStatus=downloading' });
shot('gpu-launch', { query: 'gpuPrompt=1' }, async page => { await page.locator('.card-play:not(.is-stop)').first().click(); await page.locator('.gpu-launch-dialog').waitFor(); });

try { await Promise.all(Array.from({ length: 6 }, async () => { for (let job; (job = jobs.shift());) await take(...job); })); }
finally { await close(); }
if (failures.length) { console.error(failures.join('\n')); process.exitCode = 1; }
