import { test } from 'node:test';
import assert from 'node:assert/strict';
import { effectScope } from 'vue';
import { useLauncher } from '../src/composables/useLauncher.ts';
import { emptySnapshot } from '../src/features/library/model.ts';

class Signal {
  listeners = new Set<(...args: unknown[]) => void>();
  connect(listener: (...args: unknown[]) => void) { this.listeners.add(listener); }
  disconnect(listener: (...args: unknown[]) => void) { this.listeners.delete(listener); }
  emit(...args: unknown[]) { for (const listener of this.listeners) listener(...args); }
}
const instance = { id: 'one', name: 'One', group: '', minecraftVersion: '', loader: '', loaderVersion: '', iconUrl: '', pinned: false, canLaunch: true, running: false, broken: false, lastLaunch: 0, lastTimePlayed: 0, totalTimePlayed: 0 };
function environment(overrides: Record<string, unknown> = {}) {
  const calls: string[] = [];
  const stateChanged = new Signal();
  const operationFailed = new Signal();
  const snapshot = { ...emptySnapshot(), instances: [instance], selectedId: 'one' };
  const native = {
    snapshot: (callback: (value: unknown) => void) => { calls.push('snapshot'); callback(snapshot); },
    frontendReady: (callback: (value: unknown) => void) => { calls.push('ready'); callback(undefined); },
    selectInstance: (_id: string, callback: (value: unknown) => void) => callback({ ok: true }),
    launchInstance: (_id: string, callback: (value: unknown) => void) => callback({ ok: true }),
    instanceDetails: (_id: string, _section: string, callback: (value: unknown) => void) => callback({ ok: true }),
    setPreference: (_key: string, _value: unknown, callback: (value: unknown) => void) => callback({ ok: true }),
    stateChanged, operationFailed, catalogFinished: new Signal(), editorChanged: new Signal(), editorRequested: new Signal(), accountsRequested: new Signal(), ...overrides,
  };
  Object.defineProperty(globalThis, 'window', { configurable: true, value: { qt: { webChannelTransport: {} }, QWebChannel: class { constructor(_transport: unknown, callback: (channel: unknown) => void) { callback({ objects: { awake: native } }); } } } });
  Object.defineProperty(globalThis, 'matchMedia', { configurable: true, value: () => ({ matches: false, addEventListener() {}, removeEventListener() {} }) });
  const scope = effectScope();
  const launcher = scope.run(() => useLauncher())!;
  return { launcher, scope, native, calls, snapshot, stateChanged, operationFailed };
}
test('signals are connected before frontendReady; disposal disconnects every listener', async () => {
  const fixture = environment({ frontendReady: (callback: (value: unknown) => void) => { assert.equal(fixture.stateChanged.listeners.size, 1); callback(undefined); } });
  await fixture.launcher.connect();
  assert.equal(fixture.launcher.status.value, 'ready');
  assert.equal(fixture.launcher.state.value.selectedId, 'one');
  fixture.scope.stop();
  assert.equal(fixture.stateChanged.listeners.size + fixture.operationFailed.listeners.size, 0);
});
test('new state signal wins over initial snapshot and preference callback never mutates state', async () => {
  const fixture = environment();
  fixture.native.snapshot = (callback: (value: unknown) => void) => { fixture.stateChanged.emit({ ...fixture.snapshot, locale: 'th_TH', accountName: 'Native account' }); callback(fixture.snapshot); };
  await fixture.launcher.connect();
  assert.equal(fixture.launcher.state.value.accountName, 'Native account');
  assert.equal(fixture.launcher.state.value.locale, 'th');
  await fixture.launcher.preference('compact', true);
  assert.equal(fixture.launcher.state.value.compact, false);
  fixture.stateChanged.emit({ ...fixture.snapshot, compact: true });
  assert.equal(fixture.launcher.state.value.compact, true);
  fixture.scope.stop();
});

test('editor changes retain instance and section and disconnect on disposal', async () => {
  const fixture = environment();
  await fixture.launcher.connect();
  fixture.native.editorChanged.emit('one', 'log');
  assert.deepEqual(fixture.launcher.editorChange.value, { id: 'one', section: 'log' });
  fixture.native.editorChanged.emit('one', undefined);
  assert.deepEqual(fixture.launcher.editorChange.value, { id: 'one', section: 'log' });
  fixture.scope.stop();
  fixture.native.editorChanged.emit('two', 'mods');
  assert.deepEqual(fixture.launcher.editorChange.value, { id: 'one', section: 'log' });
});
test('combined playtime includes every instance, regardless of selection, pins or group', async () => {
  const fixture = environment();
  await fixture.launcher.connect();
  const instances = [
    { ...instance, totalTimePlayed: 120, lastTimePlayed: 60, group: 'Mods', pinned: true },
    { ...instance, id: 'two', totalTimePlayed: 3600, lastTimePlayed: 300, group: 'Other' },
  ];
  fixture.stateChanged.emit({ ...fixture.snapshot, instances, selectedId: 'one' });
  assert.equal(fixture.launcher.totalPlaytime.value, 3720);
  fixture.stateChanged.emit({ ...fixture.snapshot, instances, selectedId: 'two' });
  assert.equal(fixture.launcher.totalPlaytime.value, 3720);
  fixture.stateChanged.emit({ ...fixture.snapshot, instances: [instances[1]], selectedId: 'two' });
  assert.equal(fixture.launcher.totalPlaytime.value, 3600);
  fixture.stateChanged.emit({ ...fixture.snapshot, instances: [] });
  assert.equal(fixture.launcher.totalPlaytime.value, 0);
  fixture.scope.stop();
});
test('failed launch shows detail and retry repeats the real operation', async () => {
  let count = 0;
  const fixture = environment({ launchInstance: (_id: string, callback: (value: unknown) => void) => { count++; callback(count === 1 ? { ok: false, error: 'Java runtime missing' } : { ok: true }); } });
  await fixture.launcher.connect();
  await fixture.launcher.launch();
  assert.equal(fixture.launcher.failure.value?.detail, 'Java runtime missing');
  assert.equal(fixture.launcher.state.value.selectedId, 'one');
  await fixture.launcher.failure.value?.retry();
  assert.equal(count, 2);
  assert.equal(fixture.launcher.failure.value, null);
  fixture.scope.stop();
});
test('selecting runs beside other work and offers a retry only when it fails', async () => {
  let count = 0;
  const fixture = environment({ selectInstance: (_id: string, callback: (value: unknown) => void) => { count++; callback(count === 1 ? { ok: false, error: 'Instance disappeared' } : { ok: true }); } });
  await fixture.launcher.connect();
  const selecting = fixture.launcher.select('one');
  assert.equal(fixture.launcher.busy.value, false);
  await selecting;
  assert.equal(fixture.launcher.failure.value?.detail, 'Instance disappeared');
  await fixture.launcher.failure.value?.retry();
  assert.equal(count, 2);
  assert.equal(fixture.launcher.failure.value, null);
  fixture.scope.stop();
});
test('an unchanged push keeps the instance objects and a removed selection is dropped', async () => {
  const fixture = environment();
  await fixture.launcher.connect();
  const before = fixture.launcher.state.value;
  fixture.stateChanged.emit({ ...fixture.snapshot, modalActive: true });
  assert.notEqual(fixture.launcher.state.value, before);
  assert.equal(fixture.launcher.state.value.instances, before.instances);
  fixture.stateChanged.emit({ ...emptySnapshot(), selectedId: 'one' });
  assert.equal(fixture.launcher.state.value.selectedId, '');
  fixture.scope.stop();
});
test('cover commands name the instance, wait for the native result and surface its error', async () => {
  const commands: unknown[][] = [];
  const fixture = environment();
  Object.assign(fixture.native, { coverCommand: (request: string, id: string, command: string, callback: (value: unknown) => void) => {
    commands.push([id, command]);
    callback({ ok: true });
    fixture.native.catalogFinished.emit(request, command === 'browse' ? { ok: true, canceled: true } : { ok: false, error: 'Cover is locked' });
  } });
  await fixture.launcher.connect();
  assert.equal((await fixture.launcher.coverService.browse('one') as { canceled?: boolean }).canceled, true);
  await assert.rejects(fixture.launcher.coverService.reset('one'), /Cover is locked/);
  assert.deepEqual(commands, [['one', 'browse'], ['one', 'reset']]);
  fixture.scope.stop();
});

test('native account requests open once per signal and disconnect on disposal', async () => {
  const fixture = environment();
  await fixture.launcher.connect();
  fixture.native.accountsRequested.emit();
  assert.equal(fixture.launcher.accountsRequest.value, 1);
  fixture.scope.stop();
  fixture.native.accountsRequested.emit();
  assert.equal(fixture.launcher.accountsRequest.value, 1);
});

test('native editor requests carry the instance and section and ignore malformed payloads', async () => {
  const fixture = environment();
  await fixture.launcher.connect();
  fixture.native.editorRequested.emit('two', 'log');
  assert.deepEqual(fixture.launcher.editorRequest.value, { id: 'two', section: 'log' });
  fixture.native.editorRequested.emit(2, 'log');
  assert.deepEqual(fixture.launcher.editorRequest.value, { id: 'two', section: 'log' });
  fixture.scope.stop();
});

test('pack launch choices persist only the requested reminder and skip this time checks again', async () => {
  for (const choice of ['skip', 'skipVersion', 'disable', 'update'] as const) {
    let launches = 0, checks = 0, updates = 0;
    const saved: unknown[] = [];
    const pack = { provider: 'curseforge', name: 'Pack', versionId: '1', versionName: 'Old', reminders: true, skippedVersion: '' };
    const fixture = environment({
      instanceDetails: (_id: string, _section: string, callback: (value: unknown) => void) => callback({ ok: true, pack }),
      launchInstance: (_id: string, callback: (value: unknown) => void) => { launches++; callback({ ok: true }); },
      instanceCommand: (id: string, command: string, payload: { choice: string; version: string }, callback: (value: unknown) => void) => {
        assert.equal(id, 'one'); assert.equal(command, 'packReminder'); saved.push(payload);
        if (payload.choice === 'skipVersion') pack.skippedVersion = payload.version;
        if (payload.choice === 'disable') pack.reminders = false;
        callback({ ok: true });
      },
      updateInstancePack: (id: string, version: string, callback: (value: unknown) => void) => {
        assert.equal(id, 'one'); assert.equal(version, '2'); updates++; callback({ ok: true });
      },
    });
    fixture.native.instancePackVersions = (request: string, id: string, callback: (value: unknown) => void) => {
      assert.equal(id, 'one'); checks++;
      fixture.native.catalogFinished.emit(request, { ok: true, versions: [{ id: '2', name: 'New' }, { id: '1', name: 'Old' }] });
      callback({ ok: true });
    };
    await fixture.launcher.connect();
    await fixture.launcher.launch();
    assert.equal(launches, 0);
    assert.equal(fixture.launcher.packChoice.value?.version.id, '2');
    await fixture.launcher.decidePackUpdate(choice);
    assert.equal(fixture.launcher.packChoice.value, null);
    assert.equal(launches, choice === 'update' ? 0 : 1);
    assert.equal(updates, choice === 'update' ? 1 : 0);
    assert.equal(saved.length, choice === 'disable' || choice === 'skipVersion' ? 1 : 0);
    if (choice !== 'update') {
      await fixture.launcher.launch();
      assert.equal(Boolean(fixture.launcher.packChoice.value), choice === 'skip');
      assert.equal(checks, choice === 'disable' ? 1 : 2);
    }
    fixture.scope.stop();
  }
});

test('failed pack checks allow an offline launch and retain the provider error', async () => {
  let launches = 0;
  const fixture = environment({
    instanceDetails: (_id: string, _section: string, callback: (value: unknown) => void) => callback({ ok: true, pack: { reminders: true } }),
    instancePackVersions: (_request: string, _id: string, callback: (value: unknown) => void) => callback({ ok: false, error: 'Provider offline' }),
    launchInstance: (_id: string, callback: (value: unknown) => void) => { launches++; callback({ ok: true }); },
  });
  await fixture.launcher.connect();
  await fixture.launcher.launch();
  assert.equal(launches, 1);
  assert.equal(fixture.launcher.failure.value?.detail, 'Provider offline');
  assert.equal(fixture.launcher.packChoice.value, null);
  fixture.scope.stop();
});
