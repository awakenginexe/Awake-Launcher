import assert from 'node:assert/strict';
import test from 'node:test';
import { BridgeError, callNative, connectChannel, subscribe } from '../src/bridge/client.ts';

/** Stands in for window.chrome.webview and records what the page sends. */
function fakeHost(methods = ['snapshot', 'selectInstance'], signals = ['stateChanged']) {
  let deliver: (event: { data: unknown }) => void = () => {};
  const sent: Record<string, unknown>[] = [];
  const host = {
    postMessage: (message: unknown) => { sent.push(message as Record<string, unknown>); },
    addEventListener: (_type: 'message', listener: (event: { data: unknown }) => void) => { deliver = listener; },
  };
  const send = (data: unknown) => deliver({ data });
  const connected = () => {
    const native = connectChannel({ chrome: { webview: host } }, 200);
    send({ v: 1, type: 'welcome', id: sent.at(-1)?.id, session: 's1', methods, signals });
    return native;
  };
  return { host, sent, send, connected };
}

test('the page introduces itself and calls carry the session and an increasing id', async () => {
  const { sent, send, connected } = fakeHost();
  const native = await connected();
  assert.deepEqual(sent[0], { v: 1, type: 'hello', id: sent[0].id });
  const first = callNative(native, 'selectInstance', ['one']);
  const second = callNative(native, 'snapshot');
  assert.deepEqual(sent[1], { type: 'call', session: 's1', id: 1, method: 'selectInstance', args: ['one'] });
  assert.equal(sent[2].id, 2);
  // Replies may arrive in any order.
  send({ type: 'result', session: 's1', id: 2, value: { instances: [] } });
  send({ type: 'result', session: 's1', id: 1, value: { ok: true } });
  assert.deepEqual(await second, { instances: [] });
  assert.deepEqual(await first, { ok: true });
});

test('a retry waits for its own answer, not for the late answer to the first greeting', async () => {
  const { host, sent, send } = fakeHost();
  await assert.rejects(connectChannel({ chrome: { webview: host } }, 10), (error: BridgeError) => error.code === 'timeout');
  const retry = connectChannel({ chrome: { webview: host } }, 200);
  assert.notEqual(sent[0].id, sent[1].id);
  for (const [index, session] of ['ended', 'current'].entries()) send({ v: 1, type: 'welcome', id: sent[index].id, session, methods: ['snapshot'], signals: [] });
  void callNative(await retry, 'snapshot', [], 10).catch(() => {});
  assert.equal(sent[2].session, 'current');
});

test('replies and events from another session are ignored', async () => {
  const { send, connected } = fakeHost();
  const native = await connected();
  const seen: unknown[] = [];
  subscribe(native, 'stateChanged', (state) => seen.push(state));
  const call = callNative(native, 'selectInstance', ['one'], 50);
  send({ type: 'result', session: 'old', id: 1, value: { ok: true } });
  send({ type: 'event', session: 'old', name: 'stateChanged', args: ['stale'] });
  send({ type: 'event', session: 's1', name: 'stateChanged', args: ['fresh'] });
  await assert.rejects(call, (error: BridgeError) => error.code === 'timeout');
  assert.deepEqual(seen, ['fresh']);
});

test('a refused call and a method the launcher does not offer both reject', async () => {
  const { send, connected } = fakeHost();
  const native = await connected();
  const call = callNative(native, 'snapshot');
  send({ type: 'error', session: 's1', id: 1, code: 'arguments' });
  await assert.rejects(call, (error: BridgeError) => error.code === 'protocol' && error.detail.includes('arguments'));
  await assert.rejects(callNative(native, 'deleteLater'), (error: BridgeError) => error.code === 'protocol');
});

test('an unsubscribed listener stays silent', async () => {
  const { send, connected } = fakeHost();
  const native = await connected();
  let count = 0;
  const stop = subscribe(native, 'stateChanged', () => { count += 1; stop(); });
  send({ type: 'event', session: 's1', name: 'stateChanged', args: [{}] });
  send({ type: 'event', session: 's1', name: 'stateChanged', args: [{}] });
  assert.equal(count, 1);
});

test('a version refusal and a silent launcher both end the connection attempt', async () => {
  const refused = fakeHost();
  const attempt = connectChannel({ chrome: { webview: refused.host } }, 200);
  refused.send({ v: 2, type: 'error', code: 'version' });
  await assert.rejects(attempt, (error: BridgeError) => error.code === 'protocol' && error.detail.includes('version'));
  await assert.rejects(connectChannel({ chrome: { webview: fakeHost().host } }, 20), (error: BridgeError) => error.code === 'timeout');
});
