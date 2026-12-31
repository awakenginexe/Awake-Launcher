<script setup lang="ts">
import { computed, onScopeDispose, ref, watch } from 'vue';
import type { MessageKey } from '../i18n/catalogs.ts';
import type { CatalogResult, LocalInstance, MinecraftVersion } from '../bridge/catalog.ts';
import AppDialog from './AppDialog.vue';
import Icon from './Icon.vue';
import LoadingSkeleton from './LoadingSkeleton.vue';
import TabStrip from './TabStrip.vue';
import ThemedSelect from './ThemedSelect.vue';

const props = defineProps<{
  initialTab: 'custom' | 'import'; groups: string[]; busy: boolean; t: (key: MessageKey) => string;
  minecraftVersions: () => Promise<CatalogResult>;
  browseArchive: () => Promise<CatalogResult>;
  localInstances: (source: string, browse: boolean) => Promise<CatalogResult>;
}>();
const emit = defineEmits<{
  (e: 'close'): void;
  (e: 'create-quick', payload: { name: string; version: string; loader: string; group: string }): void;
  (e: 'import-archive', payload: { url: string; name: string; group: string }): void;
  (e: 'import-local', payload: { id: string; name: string; group: string }): void;
  (e: 'link-workspace'): void;
}>();
const loaders = ['Vanilla', 'Fabric', 'NeoForge', 'Forge', 'Quilt'];
const loaderNames: [string, string][] = [['net.fabricmc.fabric-loader', 'Fabric'], ['org.quiltmc.quilt-loader', 'Quilt'], ['net.neoforged', 'NeoForge'], ['net.minecraftforge', 'Forge']];
const tab = ref<string>(props.initialTab);
const tabs = computed(() => [{ id: 'custom', label: props.t('custom') }, { id: 'import', label: props.t('importArchive') }, { id: 'local', label: props.t('localImport') }]);
const name = ref('');
const group = ref('');
const error = ref('');

const versions = ref<MinecraftVersion[]>([]);
const versionsLoading = ref(false);
const version = ref('');
const loader = ref('Fabric');
const versionQuery = ref('');
const releases = ref(true);
const snapshots = ref(false);
const shownVersions = computed(() => versions.value.filter(item =>
  item.version.toLowerCase().includes(versionQuery.value.trim().toLowerCase()) && (item.type === 'release' ? releases.value : snapshots.value)));

const archiveUrl = ref('');
const archiveName = ref('');

const source = ref('auto');
const sources = computed(() => [
  { value: 'auto', label: props.t('localAutoDetect') }, { value: 'curseforge', label: 'CurseForge' }, { value: 'atlauncher', label: 'ATLauncher' },
  { value: 'prism', label: 'Prism Launcher' }, { value: 'multimc', label: 'MultiMC' }, { value: 'ftb', label: 'FTB App' }, { value: 'custom', label: props.t('localCustomLocation') },
]);
const entries = ref<LocalInstance[]>([]);
const entry = ref<LocalInstance | null>(null);
const scanning = ref(false);
const sourceHelp = computed<MessageKey>(() => ({ curseforge: 'localCurseForgeHelp', atlauncher: 'localATLauncherHelp', prism: 'localPrismHelp', multimc: 'localMultiMCHelp', ftb: 'localFTBHelp' } as Record<string, MessageKey>)[source.value] || 'localCustomHelp');
let versionRevision = 0;
let scanRevision = 0;

const suggestedName = computed(() => tab.value === 'local' ? entry.value?.name || ''
  : tab.value === 'import' ? archiveName.value.replace(/\.[^.]+$/, '')
  : version.value ? `${version.value}${loader.value === 'Vanilla' ? '' : ` ${loader.value}`}` : '');
const finalName = computed(() => name.value.trim() || suggestedName.value);
const canSubmit = computed(() => !props.busy && Boolean(finalName.value) && (tab.value === 'custom' ? Boolean(version.value) && !versionsLoading.value
  : tab.value === 'import' ? Boolean(archiveUrl.value.trim()) : Boolean(entry.value && !entry.value.error) && !scanning.value));
const message = (problem: unknown, fallback: MessageKey) => problem instanceof Error && problem.message ? problem.message : props.t(fallback);

async function loadVersions() {
  const revision = ++versionRevision;
  versionsLoading.value = true; error.value = '';
  try {
    const result = await props.minecraftVersions();
    if (revision !== versionRevision) return;
    versions.value = result.minecraftVersions;
    if (!version.value) version.value = (versions.value.find(item => item.recommended && item.type === 'release') ?? versions.value.find(item => item.type === 'release'))?.version ?? '';
  } catch (problem) { if (revision === versionRevision) error.value = message(problem, 'catalogLoadError'); }
  finally { if (revision === versionRevision) versionsLoading.value = false; }
}
async function browseArchive() {
  error.value = '';
  try {
    const result = await props.browseArchive();
    if (result.archiveUrl) { archiveUrl.value = result.archiveUrl; archiveName.value = result.fileName || ''; }
  } catch (problem) { error.value = message(problem, 'archiveBrowseError'); }
}
async function scan(browse: boolean) {
  const revision = ++scanRevision;
  scanning.value = true; error.value = '';
  try {
    const result = await props.localInstances(source.value, browse);
    if (revision !== scanRevision || result.canceled) return;
    entries.value = result.localInstances || [];
    entry.value = null;
  } catch (problem) { if (revision === scanRevision) error.value = message(problem, 'localScanError'); }
  finally { if (revision === scanRevision) scanning.value = false; }
}
function describe(item: LocalInstance) {
  const known = loaderNames.find(([id]) => item.loader.includes(id));
  return [item.source, item.minecraft, known ? item.loader.replace(...known) : item.loader, item.loaderVersion].filter(Boolean).join(' · ');
}
function retry() { if (tab.value === 'custom') void loadVersions(); else if (tab.value === 'local') void scan(source.value === 'custom'); else void browseArchive(); }
function submit() {
  if (!canSubmit.value) return;
  const shared = { name: finalName.value, group: group.value.trim() };
  if (tab.value === 'custom') emit('create-quick', { ...shared, version: version.value, loader: loader.value });
  else if (tab.value === 'import') emit('import-archive', { ...shared, url: archiveUrl.value.trim() });
  else if (entry.value) emit('import-local', { ...shared, id: entry.value.id });
}
watch(tab, value => {
  error.value = '';
  if (value === 'custom' && !versions.value.length) void loadVersions();
  if (value === 'local' && !entries.value.length && source.value !== 'custom' && !scanning.value) void scan(false);
}, { immediate: true });
watch(source, value => {
  ++scanRevision; scanning.value = false;
  entries.value = []; entry.value = null; error.value = '';
  if (value !== 'custom') void scan(false);
});
onScopeDispose(() => { ++versionRevision; ++scanRevision; });
</script>

<template>
  <AppDialog class="create-dialog" :title="t('createInstanceTitle')" :t="t" @close="emit('close')">
    <TabStrip v-model="tab" class="create-tabs" :items="tabs" :label="t('sources')" panel="create-panel" :t="t" />
    <form id="create-form" class="create-form" @submit.prevent="submit">
      <div id="create-panel" class="create-panel" role="tabpanel" :aria-label="tabs.find(item => item.id === tab)?.label">
        <div v-if="error" class="create-error" role="alert"><p class="error-text">{{ error }}</p><button type="button" class="button" @click="retry">{{ t('retry') }}</button></div>
        <template v-if="tab === 'custom'">
          <div class="field-label"><span id="loader-label">{{ t('loaderLabel') }}</span>
            <div class="segmented loader-options" role="group" aria-labelledby="loader-label"><button v-for="item in loaders" :key="item" type="button" :aria-pressed="loader === item" @click="loader = item">{{ item }}</button></div>
          </div>
          <div class="field-label"><span id="version-label">{{ t('versionLabel') }}</span>
            <div class="version-tools">
              <label class="search-field"><span class="visually-hidden">{{ t('searchVersions') }}</span><Icon name="search" :size="16" /><input v-model="versionQuery" class="field version-search" type="search" @keydown.enter.prevent :placeholder="t('searchVersions')" autocomplete="off" /></label>
              <label class="check"><input v-model="releases" type="checkbox" />{{ t('releases') }}</label>
              <label class="check"><input v-model="snapshots" type="checkbox" />{{ t('snapshots') }}</label>
              <button type="button" class="icon-button" :disabled="versionsLoading" :aria-label="t('refresh')" :title="t('refresh')" @click="loadVersions"><Icon name="refresh" :size="16" /></button>
            </div>
            <LoadingSkeleton v-if="versionsLoading && !versions.length" :label="t('working')" :rows="4" />
            <ul v-else class="version-list" aria-labelledby="version-label" tabindex="-1">
              <li v-for="item in shownVersions" :key="item.version"><button type="button" class="version-choice" :aria-pressed="version === item.version" @click="version = item.version"><strong>{{ item.version }}</strong><span>{{ item.type === 'release' ? '' : item.type }}</span><span>{{ item.released }}</span></button></li>
              <li v-if="!shownVersions.length" class="secondary version-none">{{ t('editorNoMatchingItems') }}</li>
            </ul>
          </div>
        </template>
        <template v-else-if="tab === 'import'">
          <p class="secondary">{{ t('importExplanation') }}</p>
          <div class="archive-file"><button type="button" class="button browse-archive" @click="browseArchive"><Icon name="folder" :size="16" />{{ t('browseLocalArchive') }}</button><span v-if="archiveName" class="archive-name">{{ archiveName }}</span></div>
          <label class="field-label">{{ t('archiveUrl') }}<input id="import-url" v-model="archiveUrl" class="field" type="text" :placeholder="t('archiveUrlPlaceholder')" autocomplete="off" spellcheck="false" /></label>
        </template>
        <template v-else>
          <p class="secondary">{{ t('localImportExplanation') }}</p>
          <div class="local-tools">
            <div class="field-label"><label for="local-source">{{ t('localSource') }}</label><ThemedSelect id="local-source" v-model="source" :label="t('localSource')" :options="sources" :disabled="scanning" /></div>
            <button id="browse-local-folder" type="button" class="button" :disabled="scanning" @click="scan(true)"><Icon name="folder" :size="16" />{{ t('localBrowseFolder') }}</button>
            <button type="button" class="icon-button" :disabled="scanning || source === 'custom'" :aria-label="t('localDetect')" :title="t('localDetect')" @click="scan(false)"><Icon name="refresh" :size="16" /></button>
          </div>
          <p v-if="source !== 'auto'" id="local-folder-help" class="hint">{{ t(sourceHelp) }}</p>
          <div class="local-list" :aria-busy="scanning">
            <LoadingSkeleton v-if="scanning" :label="t('working')" />
            <p v-else-if="!entries.length" class="secondary local-none">{{ t('localNoInstances') }}</p>
            <ul v-else><li v-for="item in entries" :key="item.id"><button type="button" class="local-instance" :disabled="Boolean(item.error)" :aria-pressed="entry?.id === item.id" @click="entry = item"><strong>{{ item.name }}</strong><span class="secondary">{{ describe(item) }}</span><span class="hint">{{ item.path }}</span><span v-if="item.error" class="error-text">{{ item.error }}</span></button></li></ul>
          </div>
          <button type="button" class="button button-quiet link-workspace" :disabled="busy" @click="emit('link-workspace')"><Icon name="link" :size="16" />{{ t('linkManagerWorkspace') }}</button>
        </template>
      </div>
      <div class="create-identity">
        <label class="field-label">{{ t('name') }}<input id="new-inst-name" v-model="name" class="field" :placeholder="suggestedName" autocomplete="off" /></label>
        <label class="field-label">{{ t('group') }}<input id="new-inst-group" v-model="group" class="field" list="new-inst-groups" :placeholder="t('noGroup')" autocomplete="off" /></label>
        <datalist id="new-inst-groups"><option v-for="item in groups" :key="item" :value="item"></option></datalist>
      </div>
    </form>
    <template #footer>
      <button type="button" class="button button-quiet" @click="emit('close')">{{ t('cancel') }}</button>
      <button type="submit" form="create-form" class="button button-primary create-submit" :disabled="!canSubmit">{{ t(tab === 'custom' ? 'create' : 'import') }}</button>
    </template>
  </AppDialog>
</template>

<style scoped>
/* Fixed to the top edge its tallest tab needs, so the tabs stay under the pointer when their content changes height. */
:global(.create-dialog) { align-self: start; margin-top: max(0px, 50vh - 370px); }
.create-tabs { margin-bottom: 18px; border-bottom: 1px solid var(--hairline); }
.create-form { display: grid; gap: 20px; }
.create-panel { display: grid; align-content: start; gap: 16px; }
.create-error { display: flex; align-items: center; justify-content: space-between; gap: 12px; }
.create-identity { display: grid; grid-template-columns: 3fr 2fr; gap: 14px; }
.loader-options { display: flex; }
.loader-options > button { flex: 1; padding: 4px 6px; }
.version-tools { display: flex; align-items: center; gap: 14px; }
.version-tools > .search-field { flex: 1; }
.version-list { height: 208px; margin-top: 2px; padding: 4px; overflow-y: auto; border-radius: var(--radius-control); background: var(--rail); overscroll-behavior: contain; }
.version-choice { display: grid; grid-template-columns: 1fr auto 92px; align-items: center; gap: 12px; width: 100%; min-height: 34px; padding: 4px 12px; border-radius: 4px; color: var(--text-secondary); text-align: left; content-visibility: auto; contain-intrinsic-size: auto 34px; }
.version-choice > strong { color: var(--text); font-weight: 500; }
.version-choice > span { font-size: 13px; text-align: right; }
.version-choice:hover, .local-instance:hover:not(:disabled) { background: var(--surface); }
.version-choice[aria-pressed='true'], .local-instance[aria-pressed='true'] { background: var(--accent); color: var(--accent-ink); }
.version-choice[aria-pressed='true'] > strong { color: inherit; font-weight: 600; }
.version-choice:focus-visible, .local-instance:focus-visible { outline-offset: -2px; }
.version-choice[aria-pressed='true']:focus-visible, .local-instance[aria-pressed='true']:focus-visible { outline-color: var(--accent-ink); }
.version-none { padding: 12px; }
.archive-file { display: flex; align-items: center; flex-wrap: wrap; gap: 14px; }
.archive-name { overflow-wrap: anywhere; }
.local-tools { display: flex; align-items: flex-end; gap: 10px; }
.local-tools > .field-label { flex: 1; }
.local-list { min-height: 120px; max-height: 260px; overflow-y: auto; border-radius: var(--radius-control); background: var(--rail); }
.local-list > ul, .local-list > .loading-skeleton { padding: 4px; }
.local-none { padding: 14px 16px; }
.local-instance { display: grid; gap: 1px; width: 100%; padding: 9px 12px; border-radius: 4px; text-align: left; overflow-wrap: anywhere; }
.local-instance > strong { font-weight: 500; }
.local-instance[aria-pressed='true'] > * { color: inherit; }
.local-instance:disabled > strong { color: var(--text-secondary); }
.link-workspace { justify-self: start; margin-left: -14px; }
@media (max-height: 640px) { .version-list { height: 148px; } }
</style>
