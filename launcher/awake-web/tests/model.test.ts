import { test } from 'node:test';
import assert from 'node:assert/strict';
import { normalizeLocale, catalogs } from '../src/i18n/catalogs.ts';
import { sortInstances, filterInstances, groupNames, groupSections, parseSnapshot, emptySnapshot, acceptSnapshot, isLocalImage } from '../src/features/library/model.ts';

const make = (id: string, name: string, extra = {}) => ({ id, name, group: '', minecraftVersion: '', loader: '', loaderVersion: '', iconUrl: '', pinned: false, canLaunch: true, running: false, broken: false, lastLaunch: 0, lastTimePlayed: null, totalTimePlayed: 0, ...extra });
test('snapshot retains deletion status even after the instance disappears from the library', () => {
  const deletion = { active: true, id: 'removed', name: 'Removing instance' };
  assert.deepEqual(parseSnapshot({ ...emptySnapshot(), deletion }).deletion, deletion);
  assert.deepEqual(parseSnapshot({ ...emptySnapshot(), deletion: undefined }).deletion, { active: false, id: '', name: '' });
});
test('account heads accept only native local images', () => {
  const account = { id: 'skin-account', name: 'Player', type: 'microsoft', active: true, valid: true };
  const headUrl = 'awake://ui/images/0123456789abcdef.png';
  const head = (url: string) => (parseSnapshot({ ...emptySnapshot(), accounts: [{ ...account, headUrl: url }] }).accounts[0] as unknown as { headUrl: string }).headUrl;
  assert.equal(head(headUrl), headUrl);
  assert.equal(head('file:///C:/private.png'), '');
  assert.equal(head('https://example.com/tracking.png'), '');
});
test('locale conventions and four complete independent catalogs', () => {
  for (const [input, expected] of [['en_US', 'en'], ['th_TH', 'th'], ['zh_CN', 'zh-CN'], ['zh-Hans', 'zh-CN'], ['zh_TW', 'zh-TW'], ['zh_Hant_HK', 'zh-TW'], ['fr_FR', 'en']]) assert.equal(normalizeLocale(input), expected);
  for (const catalog of Object.values(catalogs)) assert.deepEqual(Object.keys(catalog).sort(), Object.keys(catalogs.en).sort());
  assert.notEqual(catalogs['zh-CN'].settings, catalogs['zh-TW'].settings);
  assert.deepEqual(['emptyTitle', 'emptyBody', 'create', 'library', 'search', 'manage', 'copy', 'delete', 'pin', 'noResults', 'createInstanceTitle', 'editorSidebarLabel'].map(key => catalogs['zh-CN'][key as keyof typeof catalogs.en]), ['暂无版本', '创建或导入版本以开始游戏', '创建版本', '游戏库', '搜索版本', '管理版本', '复制版本', '删除版本', '置顶版本', '没有匹配的版本', '创建版本', '版本编辑器']);
});

test('every translated message preserves placeholders and has no English prose fallback', () => {
  const placeholders = (text: string) => [...text.matchAll(/\{[a-zA-Z]+\}/g)].map(match => match[0]).sort();
  for (const [locale, catalog] of Object.entries(catalogs)) {
    for (const key of Object.keys(catalogs.en) as (keyof typeof catalogs.en)[]) {
      assert.ok(catalog[key].trim(), `${locale}/${key} is empty`);
      assert.deepEqual(placeholders(catalog[key]), placeholders(catalogs.en[key]), `${locale}/${key}`);
      if (locale !== 'en' && !['minecraft', 'archiveUrlPlaceholder'].includes(key)) {
        assert.notEqual(catalog[key], catalogs.en[key], `${locale}/${key} still uses English`);
      }
    }
  }
});
test('pins sort first in every order and the native list is never reordered in place', () => {
  const items = [make('b', 'Beta', { lastLaunch: 100, totalTimePlayed: 9 }), make('a', 'Pack 10', { pinned: true }), make('c', 'Charlie', { lastLaunch: 200, totalTimePlayed: 5 }), make('d', 'Pack 9')];
  const ids = (sort: 'Name' | 'LastLaunch' | 'TotalTimePlayed') => sortInstances(items, sort, 'en').map(item => item.id);
  assert.deepEqual(ids('Name'), ['a', 'b', 'c', 'd']);
  assert.deepEqual(ids('LastLaunch'), ['a', 'c', 'b', 'd']);
  assert.deepEqual(ids('TotalTimePlayed'), ['a', 'b', 'c', 'd']);
  assert.deepEqual(items.map(item => item.id), ['b', 'a', 'c', 'd']);
  assert.deepEqual(sortInstances([make('x', 'Pack 10'), make('y', 'Pack 9')], 'Name', 'en').map(item => item.id), ['y', 'x']);
});
test('search covers name, version, loader and group inside the chosen scope', () => {
  const items = [make('a', 'Alpha', { minecraftVersion: '1.21', pinned: true }), make('b', 'Beta', { group: 'Mods', loader: 'Fabric' }), make('c', 'Charlie', { group: 'Mods' })];
  const ids = (query: string, scope: Parameters<typeof filterInstances>[2] = { kind: 'all' }) => filterInstances(items, query, scope).map(item => item.id);
  assert.deepEqual(ids(''), ['a', 'b', 'c']);
  assert.deepEqual(ids(' 1.21 '), ['a']);
  assert.deepEqual(ids('FABRIC'), ['b']);
  assert.deepEqual(ids('mods'), ['b', 'c']);
  assert.deepEqual(ids('', { kind: 'pinned' }), ['a']);
  assert.deepEqual(ids('beta', { kind: 'pinned' }), []);
  assert.deepEqual(ids('char', { kind: 'group', group: 'Mods' }), ['c']);
});
test('groups are listed by name and ungrouped instances form the last section', () => {
  const items = [make('a', 'A'), make('b', 'B', { group: 'Tech' }), make('c', 'C', { group: 'Adventure' }), make('d', 'D', { group: 'Tech' })];
  assert.deepEqual(groupNames(items, 'en'), ['Adventure', 'Tech']);
  assert.deepEqual(groupSections(items, 'en').map(section => [section.group, section.items.map(item => item.id)]), [['Adventure', ['c']], ['Tech', ['b', 'd']], ['', ['a']]]);
  assert.deepEqual(groupSections([], 'en'), []);
});
test('a push reuses every object that did not change, so only changed cards render again', () => {
  const raw = () => ({ ...emptySnapshot(), instances: [make('one', 'One'), make('two', 'Two')], accounts: [{ id: 'account', name: 'Player', type: 'offline', active: true, valid: true, headUrl: '' }] });
  const first = parseSnapshot(raw());
  const same = parseSnapshot(raw(), first);
  for (const key of ['instances', 'accounts', 'launcherSettings', 'updates', 'deletion'] as const) assert.equal(same[key], first[key], key);
  const running = parseSnapshot({ ...raw(), instances: [make('one', 'One'), make('two', 'Two', { running: true })] }, first);
  assert.notEqual(running.instances, first.instances);
  assert.equal(running.instances[0], first.instances[0]);
  assert.notEqual(running.instances[1], first.instances[1]);
  assert.equal(running.instances[1].running, true);
  assert.equal(running.accounts, first.accounts);
  const reordered = parseSnapshot({ ...raw(), instances: raw().instances.reverse() }, first);
  assert.deepEqual(reordered.instances.map(item => item.id), ['two', 'one']);
  assert.equal(reordered.instances[1], first.instances[0]);
  assert.deepEqual(parseSnapshot({ ...raw(), instances: [make('two', 'Two')] }, first).instances, [first.instances[1]]);
});
test('covers are optional and accept only native local URLs', () => {
  const read = (extra: Record<string, unknown>) => parseSnapshot({ ...emptySnapshot(), instances: [make('one', 'One', extra)] }).instances[0];
  const coverUrl = 'awake://ui/covers/0123456789abcdef0123456789abcdef-4';
  assert.equal(read({ coverUrl, customCover: true }).coverUrl, coverUrl);
  assert.equal(read({ coverUrl, customCover: true }).customCover, true);
  assert.equal(read({}).coverUrl, '');
  assert.equal(read({}).customCover, false);
  for (const value of ['https://example.com/a', 'file:///C:/cover', 'awake://ui/covers/../../secret', 7]) assert.equal(read({ coverUrl: value }).coverUrl, '', String(value));
});
test('snapshots are validated and selection never invents a missing instance', () => {
  const snapshot = parseSnapshot({ ...emptySnapshot(), instances: [make('one', 'One')], selectedId: 'deleted', locale: 'th_TH' });
  assert.equal(snapshot.selectedId, '');
  assert.equal(snapshot.locale, 'th');
  assert.throws(() => parseSnapshot({ instances: 'bad' }));
  assert.throws(() => parseSnapshot({ ...emptySnapshot(), instances: [make('one', 'One'), make('one', 'Duplicate')] }));
  assert.throws(() => parseSnapshot({ ...emptySnapshot(), instances: [make('one', 'One', { running: 'false' })] }));
});
test('state signal wins over an older initial snapshot response', () => {
  const original = emptySnapshot();
  const signaled = { ...original, accountName: 'From signal' };
  assert.equal(acceptSnapshot(signaled, original, 1, 0), signaled);
  assert.equal(acceptSnapshot(original, signaled, 0, 0), signaled);
});
test('last session time comes from the native snapshot and missing history stays unknown', () => {
  const read = (extra: Record<string, unknown>) => parseSnapshot({ ...emptySnapshot(), instances: [make('one', 'One', extra)] }).instances[0];
  assert.equal(read({ lastTimePlayed: 3661 }).lastTimePlayed, 3661);
  assert.equal(read({ lastTimePlayed: undefined }).lastTimePlayed, null);
  assert.equal(read({ lastTimePlayed: null }).lastTimePlayed, null);
  for (const value of [-1, Infinity, '60', false]) assert.throws(() => read({ lastTimePlayed: value }));
});
test('images load only from host-authorized local URLs', () => {
  assert.equal(isLocalImage('awake://ui/covers/123'), true);
  for (const url of ['', 'file:///C:/secret.png', 'https://example.com/a.png', 'data:image/png;base64,AA', 'awake://elsewhere/a.png', 'awake://ui/../secret', 'awake://ui/%2e%2e/secret', 'awake://ui/a?path=C:/secret']) assert.equal(isLocalImage(url), false, url);
});
