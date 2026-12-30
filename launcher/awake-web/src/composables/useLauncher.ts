import { computed, onScopeDispose, ref, shallowRef } from 'vue';
import { BridgeError, callNative, connectChannel, subscribe } from '../bridge/client.ts';
import type { NativeObject, ErrorCode } from '../bridge/client.ts';
import { acceptSnapshot, emptySnapshot, parseSnapshot } from '../features/library/model.ts';
import type { Action, PreferenceKey } from '../features/library/model.ts';
import { catalogs, normalizeLocale } from '../i18n/catalogs.ts';
import type { MessageKey } from '../i18n/catalogs.ts';
import { CatalogClient } from '../bridge/catalog.ts';
import type { CatalogResult, RequestOptions } from '../bridge/catalog.ts';
import { createModService } from '../bridge/mods.ts';
import type { GpuSettings } from '../features/library/hardware.ts';
import { availablePackUpdate, type InstalledPack } from '../features/library/packUpdates.ts';
import type { PackVersion } from '../bridge/catalog.ts';

interface Failure { code: ErrorCode; detail: string; retry: () => Promise<void> }

export function useLauncher() {
  const editorChange = shallowRef<{ id: string; section: string } | null>(null);
  const editorRequest = shallowRef<{ id: string; section: string } | null>(null);
  const accountsRequest = ref(0);
  const gpuChoice = shallowRef<{ id: string; settings: GpuSettings } | null>(null);
  const packChoice = shallowRef<{ id: string; pack: InstalledPack; version: PackVersion } | null>(null);
  const packConfirmation = shallowRef<{ instanceName: string; versionName: string; warning: string } | null>(null);
  const state = shallowRef({ ...emptySnapshot(), locale: normalizeLocale(navigator.language) });
  const status = ref<'loading' | 'ready' | 'error'>('loading');
  const busy = ref(false);
  const failure = shallowRef<Failure | null>(null);
  const systemMotion = ref(matchMedia('(prefers-reduced-motion: reduce)').matches);
  const reducedMotion = computed(() => systemMotion.value || state.value.reducedMotion);
  const totalPlaytime = computed(() => state.value.instances.reduce((total, instance) => total + instance.totalTimePlayed, 0));
  // Reading the locale through a computed keeps every translated component from re-rendering on each native push.
  const locale = computed(() => state.value.locale);
  const t = (key: MessageKey): string => catalogs[locale.value][key] || catalogs.en[key];
  let native: NativeObject | null = null;
  let catalog: CatalogClient | null = null;
  let disposeSignals: (() => void)[] = [];
  let connectionRevision = 0;
  let stateRevision = 0;
  let lastRetry: (() => Promise<void>) | null = null;
  const motionQuery = matchMedia('(prefers-reduced-motion: reduce)');
  const motionChanged = () => { systemMotion.value = motionQuery.matches; };
  motionQuery.addEventListener('change', motionChanged);

  function showFailure(error: unknown, retry: () => Promise<void>) {
    const problem = error instanceof BridgeError ? error : new BridgeError('transport', error instanceof Error ? error.message : String(error));
    failure.value = { code: problem.code, detail: problem.detail, retry };
  }
  async function connect() {
    const revision = ++connectionRevision;
    catalog?.dispose();
    catalog = null;
    disposeSignals.forEach(dispose => dispose());
    disposeSignals = [];
    native = null;
    stateRevision = 0;
    status.value = 'loading';
    failure.value = null;
    try {
      const connection = await connectChannel(window);
      if (revision !== connectionRevision) return;
      native = connection;
      catalog = new CatalogClient(connection);
      disposeSignals.push(subscribe(connection, 'accountsRequested', () => {
        if (revision === connectionRevision) accountsRequest.value++;
      }));
      disposeSignals.push(subscribe(connection, 'editorChanged', (id, section) => {
        if (revision === connectionRevision && typeof id === 'string' && typeof section === 'string') {
          editorChange.value = { id, section };
        }
      }));
      disposeSignals.push(subscribe(connection, 'editorRequested', (id, section) => {
        if (revision === connectionRevision && typeof id === 'string' && typeof section === 'string') {
          editorRequest.value = { id, section };
        }
      }));
      disposeSignals.push(subscribe(connection, 'stateChanged', (raw) => {
        if (revision !== connectionRevision) return;
        try {
          state.value = parseSnapshot(raw, state.value);
          stateRevision++;
        } catch (error) { status.value = 'error'; showFailure(error, connect); }
      }));
      disposeSignals.push(subscribe(connection, 'operationFailed', (operation, detail) => {
        if (revision !== connectionRevision) return;
        showFailure(new BridgeError('operation', `${String(operation)}: ${String(detail)}`), lastRetry || connect);
      }));
      const requestedRevision = stateRevision;
      const response = parseSnapshot(await callNative(connection, 'snapshot'), state.value);
      if (revision !== connectionRevision) return;
      state.value = acceptSnapshot(state.value, response, stateRevision, requestedRevision);
      await callNative(connection, 'frontendReady');
      if (revision === connectionRevision) status.value = 'ready';
    } catch (error) {
      if (revision === connectionRevision) { status.value = 'error'; showFailure(error, connect); }
    }
  }
  async function run(method: string, args: unknown[], timeout = 30_000) {
    if (busy.value) return;
    busy.value = true;
    failure.value = null;
    lastRetry = () => run(method, args, timeout);
    try {
      if (!native || status.value !== 'ready') throw new BridgeError('disconnected', 'The native bridge is not ready');
      let result = await callNative(native, method, args, timeout) as { gpuDiscoveryRequired?: boolean; gpuChoiceRequired?: boolean; gpuSettings?: GpuSettings };
      if (method === 'launchInstance' && result.gpuDiscoveryRequired) {
        await queryCatalog('gpuSettings', []);
        result = await callNative(native, method, args, timeout) as typeof result;
      }
      if (method === 'launchInstance' && result.gpuChoiceRequired && result.gpuSettings) {
        gpuChoice.value = { id: String(args[0]), settings: result.gpuSettings };
      }
    } catch (error) { showFailure(error, () => run(method, args, timeout)); }
    finally { busy.value = false; }
  }
  // Only remembers the choice for the next start, so it neither blocks the interface nor waits for a running action.
  const select = (id: string) => javaCall('selectInstance', [id]).then(() => {}, error => showFailure(error, async () => { failure.value = null; await select(id); }));
  async function launch(id = state.value.selectedId) {
    if (busy.value || packChoice.value || packConfirmation.value) return;
    busy.value = true;
    failure.value = null;
    let checkError: unknown;
    try {
      const details = await instanceDetails(id, 'versions') as { pack?: InstalledPack };
      if (details.pack?.reminders && !details.pack.requiresLink) {
        const result = await queryCatalog('instancePackVersions', [id]);
        const version = availablePackUpdate(details.pack, result.versions);
        if (version) { packChoice.value = { id, pack: details.pack, version }; return; }
      }
    } catch (error) { checkError = error; }
    finally { busy.value = false; }
    await run('launchInstance', [id]);
    if (checkError && !failure.value) showFailure(checkError, () => launch(id));
  }
  async function decidePackUpdate(choice: 'update' | 'skip' | 'skipVersion' | 'disable') {
    const pending = packChoice.value;
    if (!pending) return;
    if (choice === 'update') {
      await updatePack(pending.id, pending.version.id);
      packChoice.value = null;
      return;
    }
    if (choice !== 'skip') await instanceCommand(pending.id, 'packReminder', { choice, version: pending.version.id });
    packChoice.value = null;
    await run('launchInstance', [pending.id]);
  }
  function continueGpuLaunch() {
    const id = gpuChoice.value?.id;
    gpuChoice.value = null;
    if (id) void run('launchInstance', [id]);
  }
  const action = (name: Action, id = '') => name === 'launch' ? launch(id) : run('invokeAction', [name, id], 120_000);
  // Not a blocking action: a setting changed while something else runs must be saved, not dropped.
  const preference = (key: PreferenceKey | string, value: unknown): Promise<void> => javaCall('setPreference', [key, value])
    .then(() => {}, error => showFailure(error, async () => { failure.value = null; await preference(key, value); }));
  async function queryCatalog<T = CatalogResult>(method: string, args: unknown[], options?: RequestOptions): Promise<T> {
    if (!catalog || status.value !== 'ready') throw new BridgeError('disconnected', 'The native bridge is not ready');
    return catalog.request<T>(method, args, options);
  }
  const modService = createModService(queryCatalog);
  const searchPacks = (provider: string, query: string, offset: number) => queryCatalog('searchPacks', [provider, query, offset]);
  const packVersions = (provider: string, id: string) => queryCatalog('packVersions', [provider, id]);
  const packDetails = (provider: string, id: string) => queryCatalog('packDetails', [provider, id]);
  async function updatePack(id: string, version: string) {
    const result = await javaCall('updateInstancePack', [id, version]) as { confirmation: NonNullable<typeof packConfirmation.value> };
    packConfirmation.value = result.confirmation;
  }
  async function confirmPackUpdate(confirmed: boolean) {
    await javaCall('confirmInstancePackUpdate', [confirmed]);
    packConfirmation.value = null;
  }
  const packService = {
    search: searchPacks,
    releases: packVersions,
    link: (id: string, provider: string, packId: string, versionId: string) => queryCatalog('linkInstancePack', [id, provider, packId, versionId], { timeoutMs: 600_000 }),
    versions: (id: string) => queryCatalog('instancePackVersions', [id]),
    update: updatePack,
    reminder: (id: string, enabled: boolean) => instanceCommand(id, 'packReminder', { choice: enabled ? 'reset' : 'disable' }),
  };
  const minecraftVersions = () => queryCatalog('minecraftVersions', []);
  const browseArchive = () => queryCatalog('browseArchive', []);
  const localInstances = (source: string, browse: boolean) => queryCatalog('localInstances', [source, browse], { timeoutMs: 600_000 });
  const javaService = {
    settings: (id: string) => javaCall('javaSettings', [id]),
    select: (id: string, profile: string) => javaCall('setJavaProfile', [id, profile]),
    browse: (id: string) => queryCatalog('browseJava', [id]),
  };
  const skinService = {
    state: (id: string) => javaCall('skinState', [id]),
    command: (id: string, command: string, payload: Record<string, unknown> = {}) => queryCatalog('skinCommand', [id, command, payload]),
  };
  const coverService = {
    browse: (id: string) => queryCatalog('coverCommand', [id, 'browse'], { timeoutMs: 600_000 }),
    reset: (id: string) => queryCatalog('coverCommand', [id, 'reset']),
  };
  async function javaCall(method: string, args: unknown[]): Promise<unknown> {
    if (!native || status.value !== 'ready') throw new BridgeError('disconnected', 'The native bridge is not ready');
    return callNative(native, method, args);
  }
  async function instanceDetails(id: string, section: string): Promise<unknown> {
    if (!native || status.value !== 'ready') throw new BridgeError('disconnected', 'The native bridge is not ready');
    return callNative(native, 'instanceDetails', [id, section]);
  }
  async function instanceCommand(id: string, command: string, payload: unknown = null): Promise<unknown> {
    if (!native || status.value !== 'ready') throw new BridgeError('disconnected', 'The native bridge is not ready');
    return callNative(native, 'instanceCommand', [id, command, payload]);
  }
  const gpuService = {
    settings: () => queryCatalog('gpuSettings', []),
    select: (mode: string) => javaCall('setGpuPreference', [mode]),
    openWindows: () => javaCall('openGpuSettings', []),
  };
  const updateService = {
    acknowledge: () => javaCall('acknowledgeUpdateNotification', []),
    openDownload: (kind: 'setup' | 'portable' | 'release') => run('openUpdateDownload', [kind]),
    setAutomatic: (enabled: boolean) => run('setAutomaticUpdates', [enabled]),
  };
  onScopeDispose(() => {
    connectionRevision++;
    catalog?.dispose();
    disposeSignals.forEach(dispose => dispose());
    motionQuery.removeEventListener('change', motionChanged);
  });
  return { state, status, totalPlaytime, busy, failure, showFailure, reducedMotion, systemMotion, t, connect, select, launch, action, preference, searchPacks, packVersions, packDetails, minecraftVersions, browseArchive, localInstances, editorChange, editorRequest, accountsRequest, instanceDetails, instanceCommand, javaService, modService, skinService, coverService, gpuService, gpuChoice, continueGpuLaunch, updateService, packService, packChoice, decidePackUpdate, packConfirmation, confirmPackUpdate };
}
