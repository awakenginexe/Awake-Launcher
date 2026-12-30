<script setup lang="ts">
import { computed, nextTick, onMounted, onUnmounted, ref, watch } from 'vue';
import type { CatalogResult, PackEntry, PackVersion } from '../bridge/catalog.ts';
import type { Locale, MessageKey } from '../i18n/catalogs.ts';
import EmptyState from '../components/EmptyState.vue';
import Icon from '../components/Icon.vue';
import LoadingSkeleton from '../components/LoadingSkeleton.vue';
import TabStrip from '../components/TabStrip.vue';
import ThemedSelect from '../components/ThemedSelect.vue';
import atlauncherIcon from '../assets/icons/atlauncher.svg';
import curseforgeIcon from '../assets/icons/curseforge.svg';
import ftbIcon from '../assets/icons/ftb.svg';
import modrinthIcon from '../assets/icons/modrinth.svg';
import technicIcon from '../assets/icons/technic.svg';

const props = defineProps<{
  groups: string[]; enabled: boolean; locale: Locale; t: (key: MessageKey) => string;
  searchPacks: (provider: string, query: string, offset: number) => Promise<CatalogResult>;
  packVersions: (provider: string, id: string) => Promise<CatalogResult>;
}>();
const emit = defineEmits<{ (event: 'install', payload: { provider: string; packId: string; versionId: string; name: string; group: string }): void }>();

const providers = computed(() => [
  { id: 'modrinth', label: 'Modrinth', image: modrinthIcon }, { id: 'curseforge', label: 'CurseForge', image: curseforgeIcon },
  { id: 'atlauncher', label: 'ATLauncher', image: atlauncherIcon }, { id: 'technic', label: 'Technic', image: technicIcon },
  { id: 'ftb', label: 'FTB', image: ftbIcon }, { id: 'ftb-legacy', label: 'FTB Legacy', image: ftbIcon }, { id: 'ftb-app', label: props.t('ftbAppImport'), image: ftbIcon },
]);
const provider = ref('modrinth');
const providerIcon = computed(() => providers.value.find(item => item.id === provider.value)!.image);
const query = ref('');
const packs = ref<PackEntry[]>([]);
const hasMore = ref(false);
const loading = ref(false);
const error = ref('');
const selected = ref<PackEntry | null>(null);
const versions = ref<PackVersion[]>([]);
const versionId = ref('');
const versionsLoading = ref(false);
const versionError = ref('');
const name = ref('');
const group = ref('');
const failedIcons = ref(new Set<string>());
const detail = ref<HTMLElement>();
const versionOptions = computed(() => versions.value.map(item => ({ value: item.id, label: [item.name, item.minecraft, item.loader].filter(Boolean).join(' · ') })));
let nextOffset = 0;
let searchRevision = 0;
let versionRevision = 0;
let timer: ReturnType<typeof setTimeout> | undefined;

const iconOf = (pack: PackEntry) => pack.icon && !failedIcons.value.has(pack.icon) ? pack.icon : providerIcon.value;
function downloads(pack: PackEntry) {
  if (!pack.downloads) return '';
  const count = Number(pack.downloads);
  return props.t('downloadsCount').replace('{count}', Number.isFinite(count) ? new Intl.NumberFormat(props.locale, { notation: 'compact' }).format(count) : pack.downloads);
}
async function load(append = false) {
  clearTimeout(timer);
  const revision = ++searchRevision;
  loading.value = true; error.value = '';
  if (!append) { packs.value = []; hasMore.value = false; nextOffset = 0; close(); }
  try {
    const result = await props.searchPacks(provider.value, query.value.trim(), nextOffset);
    if (revision !== searchRevision) return;
    const known = new Set(packs.value.map(pack => pack.id));
    packs.value = [...packs.value, ...result.packs.filter(pack => !known.has(pack.id))];
    nextOffset += result.packs.length;
    hasMore.value = result.hasMore;
  } catch (problem) {
    if (revision === searchRevision) error.value = problem instanceof Error && problem.message ? problem.message : props.t('catalogLoadError');
  } finally { if (revision === searchRevision) loading.value = false; }
}
async function open(pack: PackEntry) {
  if (selected.value?.id !== pack.id) name.value = '';
  selected.value = pack;
  versionId.value = ''; versions.value = []; versionError.value = '';
  const revision = ++versionRevision;
  versionsLoading.value = true;
  if (detail.value) detail.value.scrollTop = 0;
  try {
    const result = await props.packVersions(provider.value, pack.id);
    if (revision !== versionRevision) return;
    versions.value = result.versions;
    versionId.value = result.versions[0]?.id || '';
  } catch (problem) {
    if (revision === versionRevision) versionError.value = problem instanceof Error && problem.message ? problem.message : props.t('catalogVersionsError');
  } finally { if (revision === versionRevision) versionsLoading.value = false; }
}
function close() { selected.value = null; versionsLoading.value = false; ++versionRevision; }
function closeDetail() {
  const id = selected.value?.id;
  close();
  void nextTick(() => document.querySelector<HTMLElement>(`.modpack-card[data-id="${CSS.escape(id ?? '')}"]`)?.focus());
}
function escape(event: KeyboardEvent) {
  if (!selected.value || (event.target as HTMLElement).matches('input')) return;
  event.preventDefault();
  closeDetail();
}
function install() {
  const pack = selected.value;
  if (!pack || !versionId.value || !props.enabled) return;
  emit('install', { provider: provider.value, packId: pack.id, versionId: versionId.value, name: name.value.trim() || pack.name, group: group.value.trim() });
}
watch(provider, () => { query.value = ''; void load(); });
// A keystroke also invalidates the request that is still under way for the older query.
watch(query, () => {
  clearTimeout(timer); ++searchRevision;
  loading.value = true; timer = setTimeout(() => void load(), 300);
});
onMounted(() => void load());
onUnmounted(() => { clearTimeout(timer); ++searchRevision; ++versionRevision; });
</script>

<template>
  <div class="discover-page" :class="{ 'has-detail': selected }" @keydown.esc="escape">
    <div class="discover-top">
      <header class="page-header">
        <h1>{{ t('discover') }}</h1>
        <label class="search-field pack-search"><span class="visually-hidden">{{ t('searchPacks') }}</span><Icon name="search" :size="16" /><input id="pack-search" v-model="query" class="field" type="search" :placeholder="t('searchPacks')" autocomplete="off" spellcheck="false" /></label>
        <button type="button" class="icon-button" :disabled="loading" :aria-label="t('refresh')" :title="t('refresh')" @click="load()"><Icon name="refresh" :size="16" /></button>
      </header>
      <TabStrip v-model="provider" class="discover-providers" :items="providers" :label="t('sources')" panel="discover-results" :t="t" />
    </div>
    <div class="discover-body">
      <div id="discover-results" class="discover-results" role="tabpanel" :aria-label="t('modpacks')" :aria-busy="loading">
        <p v-if="provider === 'ftb-app'" class="secondary discover-note">{{ t('ftbAppExplanation') }}</p>
        <EmptyState v-if="error && !packs.length" class="catalog-status" role="alert" :title="t('catalogLoadError')" :body="error === t('catalogLoadError') ? undefined : error"><button type="button" class="button" @click="load()">{{ t('retry') }}</button></EmptyState>
        <EmptyState v-else-if="!loading && !packs.length" class="catalog-status" :title="t('noPacks')" :body="query.trim() ? t('noResultsFor').replace('{query}', query.trim()) : undefined" />
        <ul v-if="packs.length" class="pack-grid">
          <li v-for="pack in packs" :key="pack.id">
            <button type="button" class="modpack-card" :data-id="pack.id" :aria-pressed="selected?.id === pack.id" @click="open(pack)">
              <img :src="iconOf(pack)" width="72" height="72" alt="" loading="lazy" decoding="async" @error="failedIcons.add(pack.icon)" />
              <span class="pack-copy"><strong>{{ pack.name }}</strong><span class="pack-description">{{ pack.description }}</span><span class="pack-meta">{{ [pack.minecraft, pack.loader, downloads(pack), pack.author].filter(Boolean).join(' · ') }}</span></span>
            </button>
          </li>
        </ul>
        <div v-if="loading && !packs.length" class="pack-grid" role="status"><span class="visually-hidden">{{ t('working') }}</span><div v-for="n in 6" :key="n" class="pack-placeholder" aria-hidden="true"></div></div>
        <div v-if="error && packs.length" class="discover-more" role="alert"><p class="error-text">{{ error }}</p><button type="button" class="button" @click="load(true)">{{ t('retry') }}</button></div>
        <div v-else-if="hasMore" class="discover-more"><button type="button" class="button catalog-more" :disabled="loading" @click="load(true)">{{ t(loading ? 'working' : 'loadMore') }}</button></div>
      </div>
      <aside v-if="selected" ref="detail" class="pack-detail" :aria-label="selected.name">
        <header><img :src="iconOf(selected)" width="64" height="64" alt="" /><button type="button" class="icon-button" :aria-label="t('close')" :title="t('close')" @click="closeDetail"><Icon name="close" :size="16" /></button></header>
        <h2>{{ selected.name }}</h2>
        <p v-if="selected.author" class="secondary">{{ selected.author }}</p>
        <p class="pack-full-description">{{ selected.description }}</p>
        <p class="hint">{{ [selected.minecraft && `${t('minecraft')} ${selected.minecraft}`, selected.loader, downloads(selected)].filter(Boolean).join(' · ') }}</p>
        <form class="pack-form" @submit.prevent="install">
          <LoadingSkeleton v-if="versionsLoading" :label="t('working')" :rows="1" />
          <div v-else-if="versionError" class="pack-version-error" role="alert"><p class="error-text">{{ versionError }}</p><button type="button" class="button" @click="open(selected)">{{ t('retry') }}</button></div>
          <p v-else-if="!versions.length" class="secondary">{{ t('noPackVersions') }}</p>
          <div v-else class="field-label"><label for="pack-version">{{ t('packVersion') }}</label><ThemedSelect id="pack-version" v-model="versionId" :label="t('packVersion')" :options="versionOptions" /></div>
          <label class="field-label">{{ t('name') }}<input id="pack-name" v-model="name" class="field" :placeholder="selected.name" autocomplete="off" /></label>
          <label class="field-label">{{ t('group') }}<input id="pack-group" v-model="group" class="field" list="pack-groups" :placeholder="t('noGroup')" autocomplete="off" /></label>
          <datalist id="pack-groups"><option v-for="item in groups" :key="item" :value="item"></option></datalist>
          <button type="submit" class="button button-primary button-large pack-install" :disabled="!enabled || !versionId"><Icon name="download" />{{ t('install') }}</button>
        </form>
      </aside>
    </div>
  </div>
</template>

<style scoped>
.discover-page { padding: 0 var(--page-gutter-end) 40px var(--page-gutter); }
.discover-top { position: sticky; top: 0; z-index: 5; padding-top: 24px; background: var(--background); }
.discover-top > .page-header { padding-bottom: 6px; }
.pack-search { width: 320px; }
.discover-providers { border-bottom: 1px solid var(--hairline); }
.discover-body { display: flex; align-items: flex-start; gap: 28px; }
.discover-results { flex: 1; min-width: 0; padding-top: 16px; }
.discover-note { margin-bottom: 12px; }
.pack-grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(min(100%, 340px), 1fr)); gap: 6px; margin: 0 -12px; }
.modpack-card { display: flex; align-items: flex-start; gap: 16px; width: 100%; height: 100%; padding: 12px; border-radius: var(--radius-card); text-align: left; content-visibility: auto; contain-intrinsic-size: auto 400px auto 112px; transition: background-color var(--motion); }
.modpack-card:hover { background: var(--surface); }
.modpack-card[aria-pressed='true'] { background: var(--raised); }
.modpack-card:focus-visible { outline-offset: -2px; }
.modpack-card > img { border-radius: var(--radius-control); object-fit: cover; }
.pack-copy { min-width: 0; }
.pack-copy > strong { display: block; overflow: hidden; font-weight: 600; text-overflow: ellipsis; white-space: nowrap; }
.pack-description { display: -webkit-box; overflow: hidden; -webkit-box-orient: vertical; -webkit-line-clamp: 2; color: var(--text-secondary); font-size: 13px; }
.pack-meta { display: block; margin-top: 4px; overflow: hidden; color: var(--text-muted); font-size: 12px; text-overflow: ellipsis; white-space: nowrap; }
.pack-placeholder { height: 88px; margin: 6px 12px; border-radius: var(--radius-card); background: var(--surface); }
.discover-more { display: grid; justify-items: center; gap: 10px; padding: 24px 0; }
.pack-detail { position: sticky; top: 128px; display: grid; gap: 6px; width: 340px; max-height: calc(100vh - 148px); margin-top: 20px; padding: 20px; flex-shrink: 0; overflow-y: auto; border-radius: var(--radius-card); background: var(--surface); animation: detail-in 160ms ease-out; }
.pack-detail > header { display: flex; align-items: flex-start; justify-content: space-between; }
.pack-detail > header > img { margin-bottom: 8px; border-radius: var(--radius-control); object-fit: cover; }
.pack-detail .icon-button { margin: -8px -8px 0 0; }
.pack-full-description { margin: 6px 0; overflow-wrap: anywhere; }
.pack-form { display: grid; gap: 14px; margin-top: 14px; }
.pack-version-error { display: grid; justify-items: start; gap: 10px; }
.pack-install { margin-top: 4px; }
@keyframes detail-in { from { opacity: 0; transform: translateX(8px); } }
@media (max-width: 1100px) { .pack-detail { width: 296px; padding: 16px; } .discover-body { gap: 20px; } .pack-search { width: 260px; } }
@media (max-height: 640px) { .discover-top { padding-top: 14px; } .pack-detail { top: 112px; max-height: calc(100vh - 124px); margin-top: 12px; } }
</style>
