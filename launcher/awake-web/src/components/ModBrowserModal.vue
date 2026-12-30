<script setup lang="ts">
import AppDialog from './AppDialog.vue';
import BusyBar from './BusyBar.vue';
import Icon from './Icon.vue';
import InstanceIcon from './InstanceIcon.vue';
import LoadingSkeleton from './LoadingSkeleton.vue';
import ThemedSelect from './ThemedSelect.vue';
import { computed, nextTick, onMounted, onUnmounted, ref, watch } from 'vue';
import type { MessageKey } from '../i18n/catalogs.ts';
import type { Instance } from '../features/library/model.ts';
import type { ModEntry, ModProgress, ModProvider, ModResult, ModReview, ModService, ModVersion, QueuedMod } from '../bridge/mods.ts';
import modrinthIcon from '../assets/icons/modrinth.svg';
import curseforgeIcon from '../assets/icons/curseforge.svg';

const props = defineProps<{ instance: Instance; service: ModService; t: (key: MessageKey) => string }>();
const emit = defineEmits<{ (event: 'close'): void }>();
const reviewHeading = ref<HTMLElement>();
const searchInput = ref<HTMLInputElement>();
const provider = ref<ModProvider>('modrinth');
const query = ref('');
const sort = ref('');
const sorts = ref<{ id: string; name: string }[]>([]);
const mods = ref<ModEntry[]>([]);
const selected = ref<ModEntry | null>(null);
const versions = ref<ModVersion[]>([]);
const versionId = ref('');
const queue = ref<QueuedMod[]>([]);
const review = ref<ModReview | null>(null);
const result = ref<ModResult | null>(null);
const progress = ref<ModProgress>({ current: 0, total: 0, status: '' });
const phase = ref<'browse' | 'review' | 'install' | 'done'>('browse');
const loading = ref(false);
const versionsLoading = ref(false);
const preparing = ref(false);
const hasMore = ref(false);
const error = ref('');
const versionError = ref('');
let searchRevision = 0;
let versionRevision = 0;
let timer: ReturnType<typeof setTimeout> | undefined;
let searchController: AbortController | undefined;
let versionController: AbortController | undefined;
let operationController: AbortController | undefined;
let disposed = false;
const locked = computed(() => preparing.value || phase.value === 'install');
const compatibility = computed(() => [props.instance.minecraftVersion, props.instance.loader].filter(Boolean).join(' · '));
const chosenVersion = computed(() => versions.value.find(version => version.id === versionId.value));
const queued = computed(() => queue.value.some(item => item.provider === provider.value && item.projectId === selected.value?.id && item.versionId === versionId.value));
const percent = computed(() => progress.value.total > 0 ? Math.max(0, Math.min(100, progress.value.current / progress.value.total * 100)) : undefined);
const website = computed(() => {
  try { const url = new URL(selected.value?.website || ''); return url.protocol === 'https:' && ['modrinth.com', 'curseforge.com', 'www.curseforge.com'].includes(url.hostname) ? url.href : ''; }
  catch { return ''; }
});
const sortOptions = computed(() => [{ value: '', label: props.t('modRecommended') }, ...sorts.value.map(item => ({ value: item.id, label: item.name }))]);
const versionOptions = computed(() => versions.value.map(item => ({ value: item.id, label: item.name + (item.type !== 'release' ? ` · ${item.type}` : '') })));
const warnings = computed(() => (phase.value === 'done' ? result.value?.warnings : review.value?.warnings) ?? []);
const isQueued = (mod: ModEntry) => queue.value.some(item => item.provider === mod.provider && item.projectId === mod.id);
const reviewTitle = computed(() => props.t(phase.value === 'review' ? 'modReviewTitle' : phase.value === 'install' ? 'modDownloading' : result.value?.canceled ? 'modCanceled' : result.value?.ok ? 'modInstalled' : 'modPartialFailure'));
const message = (problem: unknown) => problem instanceof Error ? problem.message : String(problem);

async function search(append = false) {
  clearTimeout(timer);
  searchController?.abort(); searchController = new AbortController();
  const revision = ++searchRevision;
  const offset = append ? mods.value.length : 0;
  loading.value = true; error.value = '';
  if (!append) { mods.value = []; hasMore.value = false; }
  try {
    const response = await props.service.search(props.instance.id, provider.value, query.value.trim(), sort.value, offset, searchController.signal);
    if (disposed || revision !== searchRevision) return;
    const existing = append ? mods.value : [];
    const ids = new Set(existing.map(item => item.id));
    mods.value = [...existing, ...response.mods.filter(item => !ids.has(item.id))];
    hasMore.value = response.hasMore; sorts.value = response.sorts;
  } catch (problem) { if (!disposed && revision === searchRevision) error.value = message(problem); }
  finally { if (!disposed && revision === searchRevision) loading.value = false; }
}
function queueSearch() {
  clearTimeout(timer); searchController?.abort(); ++searchRevision;
  versionController?.abort(); ++versionRevision;
  selected.value = null; versions.value = []; versionId.value = ''; versionError.value = ''; versionsLoading.value = false;
  loading.value = true;
  timer = setTimeout(() => void search(), 250);
}
async function choose(mod: ModEntry) {
  versionController?.abort(); versionController = new AbortController();
  const revision = ++versionRevision;
  selected.value = mod; versions.value = []; versionId.value = ''; versionError.value = ''; versionsLoading.value = true;
  try {
    const response = await props.service.versions(props.instance.id, provider.value, mod.id, versionController.signal);
    if (disposed || revision !== versionRevision) return;
    selected.value = response.project; versions.value = response.versions;
    versionId.value = response.versions[0]?.id || '';
    versionError.value = response.notice || '';
  } catch (problem) { if (!disposed && revision === versionRevision) versionError.value = message(problem); }
  finally { if (!disposed && revision === versionRevision) versionsLoading.value = false; }
}
function add() {
  if (!selected.value || !chosenVersion.value || props.instance.running || locked.value) return;
  queue.value = queue.value.filter(item => item.provider !== provider.value || item.projectId !== selected.value!.id);
  queue.value.push({ provider: provider.value, projectId: selected.value.id, versionId: versionId.value, name: selected.value.name, version: chosenVersion.value.name, icon: selected.value.icon });
}
async function prepare() {
  if (locked.value || !queue.value.length || props.instance.running) return;
  preparing.value = true; error.value = ''; operationController = new AbortController();
  try {
    review.value = await props.service.prepare(props.instance.id, queue.value.map(({ provider, projectId, versionId }) => ({ provider, projectId, versionId })), operationController.signal);
    if (!disposed) { phase.value = 'review'; await nextTick(); reviewHeading.value?.focus(); }
  } catch (problem) { if (!disposed) error.value = message(problem); }
  finally { preparing.value = false; }
}
async function install() {
  if (!review.value || locked.value || props.instance.running) return;
  phase.value = 'install'; error.value = ''; operationController = new AbortController();
  progress.value = { current: 0, total: 0, status: props.t('modDownloading') };
  try {
    const response = await props.service.install(props.instance.id, review.value.reviewId, value => { if (!disposed) progress.value = value; }, operationController.signal);
    if (disposed) return;
    result.value = { ...response, installed: response.installed || [], failed: response.failed || [], warnings: response.warnings || [] };
    const completed = new Set((result.value.installed || []).map(item => `${item.provider}/${item.projectId}`));
    queue.value = queue.value.filter(item => !completed.has(`${item.provider}/${item.projectId}`));
    phase.value = 'done';
  } catch (problem) { if (!disposed) { error.value = message(problem); review.value = null; phase.value = 'browse'; } }
}
function cancel() { operationController?.abort(); }
watch(provider, () => { sort.value = ''; sorts.value = []; queueSearch(); });
watch(query, queueSearch);
watch(sort, queueSearch);
onMounted(() => void search());
onUnmounted(() => {
  disposed = true; ++searchRevision; ++versionRevision; clearTimeout(timer);
  searchController?.abort(); versionController?.abort(); operationController?.abort();
});
</script>

<template>
  <AppDialog class="mod-browser" size="large" :title="t('editorDownloadMods')" :busy="locked" :t="t" @close="emit('close')">
    <template #header><p class="secondary truncate mod-target">{{ instance.name }} · {{ compatibility }}</p></template>
    <p v-if="instance.running" class="mod-notice" role="status">{{ t('modStopGame') }}</p>
    <div v-if="phase === 'browse'" class="mod-browse">
      <div class="mod-tools">
        <div class="segmented mod-provider-tabs" role="group" :aria-label="t('sources')"><button v-for="source in (['modrinth', 'curseforge'] as const)" :key="source" type="button" :data-mod-provider="source" :aria-pressed="provider === source" :disabled="locked" @click="provider = source"><img :src="source === 'modrinth' ? modrinthIcon : curseforgeIcon" width="16" height="16" alt="" />{{ source === 'modrinth' ? 'Modrinth' : 'CurseForge' }}</button></div>
        <label class="search-field"><span class="visually-hidden">{{ t('modSearch') }}</span><Icon name="search" :size="16" /><input id="mod-browser-search" v-model="query" data-autofocus class="field" type="search" :placeholder="t('modSearch')" :disabled="locked" autocomplete="off" spellcheck="false" /></label>
        <ThemedSelect id="mod-browser-sort" v-model="sort" :label="t('sort')" :options="sortOptions" :disabled="locked" />
      </div>
      <div class="mod-results" :aria-busy="loading">
        <LoadingSkeleton v-if="loading && !mods.length" :label="t('modSearching')" :rows="6" />
        <ul v-else><li v-for="mod in mods" :key="`${mod.provider}/${mod.id}`"><button type="button" class="mod-result" :aria-pressed="selected?.id === mod.id" :disabled="locked || loading" @click="choose(mod)"><InstanceIcon :url="mod.icon" :name="mod.name" :size="44" /><span class="mod-result-copy"><strong>{{ mod.name }}</strong><span class="mod-summary">{{ mod.description }}</span><span class="mod-author">{{ mod.author }}</span></span><Icon v-if="isQueued(mod)" class="mod-row-queued" name="check" :size="16" /><span v-if="isQueued(mod)" class="visually-hidden">{{ t('modQueued') }}</span></button></li></ul>
        <p v-if="!loading && !error && !mods.length" class="secondary mod-empty">{{ t('modNoResults') }}</p>
        <button v-if="hasMore" type="button" class="button mod-load-more" :disabled="loading || locked" @click="search(true)">{{ t('loadMore') }}</button>
      </div>
      <aside class="mod-side">
        <div class="mod-detail">
          <template v-if="selected">
            <div class="mod-detail-heading"><InstanceIcon :url="selected.icon" :name="selected.name" :size="48" /><div class="row-copy"><h3>{{ selected.name }}</h3><p>{{ selected.author }}</p></div></div>
            <p>{{ selected.description }}</p>
            <a v-if="website" :href="website" target="_blank" rel="noopener noreferrer" class="mod-website"><Icon name="external" :size="14" />{{ t('modProjectPage') }}</a>
            <LoadingSkeleton v-if="versionsLoading" :label="t('working')" :rows="1" />
            <div v-else class="field-label"><label for="mod-browser-version">{{ t('modCompatibleVersion') }}</label><ThemedSelect id="mod-browser-version" v-model="versionId" :label="t('modCompatibleVersion')" :placeholder="t('modNoVersions')" :options="versionOptions" :disabled="locked || !versions.length" /></div>
            <p v-if="versionError" class="mod-notice" role="alert">{{ versionError }}</p>
            <p v-if="chosenVersion" class="hint mod-version-detail">{{ [chosenVersion.minecraft, chosenVersion.loader].filter(Boolean).join(' · ') }}<br />{{ chosenVersion.filename }}</p>
            <button type="button" class="button mod-add-button" :disabled="!chosenVersion || queued || locked || instance.running" @click="add"><Icon :name="queued ? 'check' : 'plus'" :size="15" />{{ t(queued ? 'modQueued' : 'modAddQueue') }}</button>
          </template>
          <p v-else class="secondary">{{ t('modSelectHint') }}</p>
        </div>
        <div class="mod-queue"><h3>{{ t('modQueue') }}<span v-if="queue.length" class="secondary">{{ queue.length }}</span></h3>
          <p v-if="!queue.length" class="hint">{{ t('modQueueEmpty') }}</p>
          <ul v-else><li v-for="item in queue" :key="`${item.provider}/${item.projectId}`"><div class="row-copy"><strong>{{ item.name }}</strong><p>{{ item.version }}</p></div><button type="button" class="icon-button" :disabled="locked" :aria-label="t('modRemoveQueue').replace('{name}', item.name)" @click="queue = queue.filter(row => row !== item)"><Icon name="close" :size="14" /></button></li></ul>
        </div>
      </aside>
    </div>
    <div v-else class="mod-review">
      <h3 ref="reviewHeading" class="mod-review-heading" tabindex="-1">{{ reviewTitle }}</h3>
      <p v-if="phase === 'review'" class="secondary">{{ t('modReviewHint') }}</p>
      <template v-if="phase === 'install'"><p class="secondary mod-progress-status" role="status">{{ progress.status }}</p><progress v-if="percent !== undefined" :value="percent" max="100" :aria-label="t('modDownloading')"></progress><BusyBar v-else :label="t('modDownloading')" /></template>
      <ul v-if="phase !== 'done'" class="rows mod-review-list"><li v-for="item in review?.items" :key="`${item.provider}/${item.projectId}`" class="row"><div class="row-copy"><strong>{{ item.name }}</strong><p>{{ item.version }} · {{ item.filename }}</p><p v-if="item.requiredBy.length">{{ t('modRequiredBy').replace('{names}', item.requiredBy.join(', ')) }}</p></div><span v-if="item.dependency || item.maybeInstalled" class="tag">{{ t(item.dependency ? 'modDependency' : 'modExistingFile') }}</span></li></ul>
      <template v-else>
        <p v-if="result?.installed.length" class="mod-success" role="status">{{ t('modInstalledCount').replace('{count}', String(result.installed.length)) }}</p>
        <ul v-if="result?.failed.length" class="rows mod-failed-list"><li v-for="item in result.failed" :key="`${item.provider}/${item.projectId}`" class="row"><div class="row-copy"><strong>{{ item.name }}</strong><p class="error-text">{{ item.error }}</p></div></li></ul>
        <p v-if="result?.error" class="error-text">{{ result.error }}</p>
      </template>
      <ul v-if="warnings.length" class="mod-warnings"><li v-for="warning in warnings" :key="warning"><Icon name="alert" :size="15" />{{ warning }}</li></ul>
    </div>
    <template #footer>
      <p v-if="error" class="error-text mod-error" role="alert">{{ error }}</p>
      <button v-if="error && phase === 'browse' && !queue.length" type="button" class="button" @click="search()">{{ t('retry') }}</button>
      <button v-if="locked" type="button" class="button mod-cancel" @click="cancel">{{ t('cancel') }}</button>
      <template v-else>
        <button v-if="phase === 'review' || (phase === 'done' && queue.length)" type="button" class="button button-quiet mod-back" @click="phase = 'browse'; review = null">{{ t('modBack') }}</button>
        <button v-if="phase === 'browse'" type="button" class="button button-primary mod-review-button" :disabled="!queue.length || instance.running" @click="prepare">{{ queue.length ? t('modReviewQueue').replace('{count}', String(queue.length)) : t('modReviewTitle') }}</button>
        <button v-else-if="phase === 'review'" type="button" class="button button-primary mod-install" :disabled="instance.running" @click="install">{{ t('modInstallCount').replace('{count}', String(review?.items.length || 0)) }}</button>
        <button v-else-if="queue.length" type="button" class="button button-primary mod-retry" :disabled="instance.running" @click="prepare">{{ t('retry') }}</button>
        <button v-else type="button" class="button button-primary mod-close" @click="emit('close')">{{ t('close') }}</button>
      </template>
    </template>
  </AppDialog>
</template>

<style>
.mod-browser > .dialog-header > h2 { flex: none; }
.mod-target { flex: 1; min-width: 0; }
.mod-browser > .dialog-body { display: flex; flex-direction: column; gap: 14px; padding-bottom: 0; }
.mod-browse { display: grid; flex: 1; grid-template: auto minmax(0, 1fr) / minmax(0, 1fr) 320px; gap: 12px 24px; min-height: 0; }
.mod-tools { display: flex; gap: 10px; }
.mod-tools > .search-field { flex: 1; }
.mod-tools > .select-trigger { width: 150px; }
.mod-results { grid-row: 2; min-height: 0; margin-left: -10px; padding-bottom: 20px; overflow-y: auto; overscroll-behavior: contain; }
.mod-result { display: flex; align-items: center; gap: 14px; width: 100%; padding: 10px; border-radius: var(--radius-control); text-align: left; content-visibility: auto; contain-intrinsic-size: auto 82px; }
.mod-result:hover:not(:disabled) { background: var(--raised); }
.mod-result[aria-pressed='true'] { background: var(--hover); }
.mod-result:focus-visible { outline-offset: -2px; }
.mod-result-copy { flex: 1; min-width: 0; }
.mod-result-copy > * { display: block; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.mod-result-copy > strong { font-weight: 500; }
.mod-summary { color: var(--text-secondary); font-size: 13px; }
.mod-author { color: var(--text-muted); font-size: 12px; }
.mod-row-queued { color: var(--running); }
.mod-empty { padding: 24px 10px; }
.mod-load-more { display: flex; margin: 12px auto 0; }
.mod-side { display: flex; flex-direction: column; grid-area: 1 / 2 / span 2; min-height: 0; margin-bottom: 20px; border-radius: var(--radius-card); background: var(--raised); }
.mod-detail { display: grid; flex: 1; align-content: start; gap: 12px; min-height: 0; padding: 18px; overflow-y: auto; overflow-wrap: anywhere; }
.mod-detail-heading { display: flex; align-items: center; gap: 14px; }
.mod-detail-heading p { color: var(--text-secondary); font-size: 13px; }
.mod-website { display: inline-flex; align-items: center; gap: 8px; justify-self: start; color: var(--accent); text-decoration: none; }
.mod-website:hover { text-decoration: underline; }
.mod-side .field { background: var(--surface); }
.mod-side .button { background: var(--hover); }
.mod-queue { display: flex; flex-direction: column; flex-shrink: 0; gap: 8px; max-height: 45%; padding: 14px 18px; border-top: 1px solid var(--hairline); }
.mod-queue > h3 { display: flex; gap: 10px; font-size: 14px; }
.mod-queue > ul { overflow-y: auto; }
.mod-queue li { display: flex; align-items: center; gap: 8px; padding: 4px 0; }
.mod-review { display: grid; align-content: start; gap: 12px; padding-bottom: 20px; }
.mod-success { color: var(--running); }
.mod-notice { color: var(--warning); }
.mod-warnings { display: grid; gap: 8px; color: var(--warning); }
.mod-warnings > li { display: flex; gap: 10px; overflow-wrap: anywhere; }
.mod-warnings svg { margin-top: 3px; }
.mod-error { flex: 1; min-width: 200px; }
@media (max-width: 1100px) { .mod-browse { grid-template-columns: minmax(0, 1fr) 272px; column-gap: 16px; } .mod-tools > .select-trigger { width: 128px; } }
</style>
