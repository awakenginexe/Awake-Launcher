export type ErrorCode = 'disconnected' | 'timeout' | 'protocol' | 'operation' | 'transport';
export class BridgeError extends Error {
  readonly code: ErrorCode;
  readonly detail: string;
  readonly field?: string;
  constructor(code: ErrorCode, detail: string, field?: string) {
    super(detail);
    this.name = 'BridgeError';
    this.code = code;
    this.detail = detail;
    this.field = field;
  }
}

export type NativeObject = Record<string, unknown>;
export interface NativeSignal {
  connect: (listener: (...args: unknown[]) => void) => void;
  disconnect: (listener: (...args: unknown[]) => void) => void;
}
interface MessageHost {
  postMessage: (message: unknown) => void;
  addEventListener: (type: 'message', listener: (event: { data: unknown }) => void) => void;
}
interface ChannelEnvironment {
  chrome?: { webview?: MessageHost };
  qt?: { webChannelTransport?: unknown };
  QWebChannel?: new (transport: unknown, callback: (channel: { objects: Record<string, NativeObject> }) => void) => unknown;
}
declare global {
  interface Window extends ChannelEnvironment {}
}

export function callNative(native: NativeObject, method: string, args: unknown[] = [], timeoutMs = 30_000): Promise<unknown> {
  return new Promise((resolve, reject) => {
    const fn = native[method];
    if (typeof fn !== 'function') {
      reject(new BridgeError('protocol', `Missing native method: ${method}`));
      return;
    }
    let finished = false;
    const finish = (error?: BridgeError, value?: unknown) => {
      if (finished) return;
      finished = true;
      clearTimeout(timer);
      if (error) reject(error); else resolve(value);
    };
    const timer = setTimeout(() => finish(new BridgeError('timeout', `${method}: no reply within ${timeoutMs} ms`)), timeoutMs);
    try {
      fn.apply(native, [...args, (value: unknown) => {
        if (value instanceof BridgeError) { finish(value); return; }
        if (method === 'snapshot' || method === 'frontendReady') { finish(undefined, value); return; }
        if (!value || typeof value !== 'object' || !('ok' in value) || typeof value.ok !== 'boolean') {
          finish(new BridgeError('protocol', `${method}: invalid operation result`));
        } else if (!value.ok) {
          finish(new BridgeError('operation', 'error' in value && typeof value.error === 'string' ? value.error : `${method}: operation rejected`, 'field' in value && typeof value.field === 'string' ? value.field : undefined));
        } else finish(undefined, value);
      }]);
    } catch (error) {
      finish(new BridgeError('transport', `${method}: ${error instanceof Error ? error.message : String(error)}`));
    }
  });
}

export const protocolVersion = 1;

/** Speaks the message protocol described in AwakeWebTransport.h and presents it as the object QWebChannel would provide. */
function connectMessages(host: MessageHost, timeoutMs: number): Promise<NativeObject> {
  return new Promise((resolve, reject) => {
    const pending = new Map<number, (value: unknown) => void>();
    const listeners = new Map<string, Set<(...args: unknown[]) => void>>();
    // Tells the answer to this greeting from a late answer to an earlier one, whose session has already ended.
    const greeting = Math.floor(Math.random() * 2 ** 32);
    let session = '';
    let lastId = 0;
    const timer = setTimeout(() => reject(new BridgeError('timeout', 'The launcher did not answer the page')), timeoutMs);
    const settle = (id: unknown, value: unknown) => {
      const callback = pending.get(id as number);
      pending.delete(id as number);
      callback?.(value);
    };
    const welcome = (message: Record<string, unknown>) => {
      clearTimeout(timer);
      session = String(message.session);
      const native: NativeObject = {};
      for (const method of message.methods as string[]) {
        native[method] = (...values: unknown[]) => {
          const callback = values.pop() as (value: unknown) => void;
          const id = ++lastId;
          pending.set(id, callback);
          host.postMessage({ type: 'call', session, id, method, args: values });
        };
      }
      for (const name of message.signals as string[]) {
        const set = new Set<(...args: unknown[]) => void>();
        listeners.set(name, set);
        // A signal and a method never share a name on the native side.
        native[name] = { connect: (listener) => set.add(listener), disconnect: (listener) => set.delete(listener) } as NativeSignal;
      }
      resolve(native);
    };
    host.addEventListener('message', ({ data }) => {
      if (!data || typeof data !== 'object') return;
      const message = data as Record<string, unknown>;
      if (message.type === 'welcome' && !session && message.id === greeting && message.v === protocolVersion) welcome(message);
      else if (message.type === 'error' && !session) {
        clearTimeout(timer);
        reject(new BridgeError('protocol', `The launcher refused the page: ${String(message.code)}`));
      } else if (!session || message.session !== session) return;
      else if (message.type === 'result') settle(message.id, message.value);
      else if (message.type === 'error') settle(message.id, new BridgeError('protocol', `The launcher rejected the request: ${String(message.code)}`));
      else if (message.type === 'event') for (const listener of [...listeners.get(String(message.name)) ?? []]) listener(...message.args as unknown[]);
    });
    host.postMessage({ v: protocolVersion, type: 'hello', id: greeting });
  });
}

export function connectChannel(environment: ChannelEnvironment, timeoutMs = 8_000): Promise<NativeObject> {
  if (environment.chrome?.webview) return connectMessages(environment.chrome.webview, timeoutMs);
  return new Promise((resolve, reject) => {
    if (!environment.qt?.webChannelTransport || !environment.QWebChannel) {
      reject(new BridgeError('disconnected', 'No launcher connection is available in this page'));
      return;
    }
    let finished = false;
    const timer = setTimeout(() => {
      finished = true;
      reject(new BridgeError('timeout', 'QWebChannel initialization timed out'));
    }, timeoutMs);
    try {
      new environment.QWebChannel(environment.qt.webChannelTransport, (channel) => {
        if (finished) return;
        finished = true;
        clearTimeout(timer);
        if (!channel.objects.awake) reject(new BridgeError('protocol', 'QWebChannel object awake is unavailable'));
        else resolve(channel.objects.awake);
      });
    } catch (error) {
      clearTimeout(timer);
      finished = true;
      reject(new BridgeError('transport', String(error)));
    }
  });
}

export function subscribe(native: NativeObject, name: string, listener: (...args: unknown[]) => void): () => void {
  const signal = native[name] as NativeSignal | undefined;
  if (!signal || typeof signal.connect !== 'function' || typeof signal.disconnect !== 'function') throw new BridgeError('protocol', `Missing native signal: ${name}`);
  signal.connect(listener);
  return () => signal.disconnect(listener);
}
