<script setup lang="ts">
import { computed, onMounted, onUnmounted, ref, watch } from 'vue';
import type { CatalogResult, PackDetails, PackEntry, PackVersion } from '../bridge/catalog.ts';
import type { Locale, MessageKey } from '../i18n/catalogs.ts';
import EmptyState from '../components/EmptyState.vue';
import Icon from '../components/Icon.vue';
import PackDetailModal from '../components/PackDetailModal.vue';
import TabStrip from '../components/TabStrip.vue';
import atlauncherIcon from '../assets/icons/atlauncher.svg';
import curseforgeIcon from '../assets/icons/curseforge.svg';
import ftbIcon from '../assets/icons/ftb.svg';
import modrinthIcon from '../assets/icons/modrinth.svg';
import technicIcon from '../assets/icons/technic.svg';

const props = defineProps<{
  groups: string[]; enabled: boolean; locale: Locale; t: (key: MessageKey) => string;
  searchPacks: (provider: string, query: string, offset: number) => Promise<CatalogResult>;
  packVersions: (provider: string, id: string) => Promise<CatalogResult>;
  packDetails?: (provider: string, id: string) => Promise<CatalogResult>;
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
const versionsLoading = ref(false);
const versionError = ref('');
const details = ref<PackDetails | null>(null);
const detailsLoading = ref(false);
const failedIcons = ref(new Set<string>());
let nextOffset = 0;
let searchRevision = 0;
let versionRevision = 0;
let detailRevision = 0;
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
async function loadVersions(pack: PackEntry) {
  versions.value = []; versionError.value = '';
  const revision = ++versionRevision;
  versionsLoading.value = true;
  try {
    const result = await props.packVersions(provider.value, pack.id);
    if (revision !== versionRevision) return;
    versions.value = result.versions;
  } catch (problem) {
    if (revision === versionRevision) versionError.value = problem instanceof Error && problem.message ? problem.message : props.t('catalogVersionsError');
  } finally { if (revision === versionRevision) versionsLoading.value = false; }
}
async function loadDetails(pack: PackEntry) {
  details.value = null;
  if (!props.packDetails) { detailsLoading.value = false; return; }
  const revision = ++detailRevision;
  detailsLoading.value = true;
  try {
    const result = await props.packDetails(provider.value, pack.id);
    if (revision !== detailRevision) return;
    details.value = result.details ?? null;
  } catch {
    if (revision === detailRevision) details.value = null;
  } finally { if (revision === detailRevision) detailsLoading.value = false; }
}
function open(pack: PackEntry) {
  selected.value = pack;
  void loadVersions(pack);
  void loadDetails(pack);
}
function close() {
  selected.value = null;
  versionsLoading.value = false;
  detailsLoading.value = false;
  ++versionRevision;
  ++detailRevision;
}
function install(payload: { versionId: string; name: string; group: string }) {
  const pack = selected.value;
  if (!pack || !payload.versionId || !props.enabled) return;
  emit('install', { provider: provider.value, packId: pack.id, versionId: payload.versionId, name: payload.name, group: payload.group });
}
watch(provider, () => { query.value = ''; void load(); });
// A keystroke also invalidates the request that is still under way for the older query.
watch(query, () => {
  clearTimeout(timer); ++searchRevision;
  loading.value = true; timer = setTimeout(() => void load(), 300);
});
onMounted(() => void load());
onUnmounted(() => { clearTimeout(timer); ++searchRevision; ++versionRevision; ++detailRevision; });
</script>

<template>
  <div class="discover-page">
    <div class="discover-top">
      <header class="page-header">
        <h1>{{ t('discover') }}</h1>
        <label class="search-field pack-search"><span class="visually-hidden">{{ t('searchPacks') }}</span><Icon name="search" :size="16" /><input id="pack-search" v-model="query" class="field" type="search" :placeholder="t('searchPacks')" autocomplete="off" spellcheck="false" /></label>
        <button type="button" class="icon-button" :disabled="loading" :aria-label="t('refresh')" :title="t('refresh')" @click="load()"><Icon name="refresh" :size="16" /></button>
      </header>
      <TabStrip v-model="provider" class="discover-providers" :items="providers" :label="t('sources')" panel="discover-results" :t="t" />
    </div>
    <div id="discover-results" class="discover-results" role="tabpanel" :aria-label="t('modpacks')" :aria-busy="loading">
      <p v-if="provider === 'ftb-app'" class="secondary discover-note">{{ t('ftbAppExplanation') }}</p>
      <EmptyState v-if="error && !packs.length" class="catalog-status" role="alert" :title="t('catalogLoadError')" :body="error === t('catalogLoadError') ? undefined : error"><button type="button" class="button" @click="load()">{{ t('retry') }}</button></EmptyState>
      <EmptyState v-else-if="!loading && !packs.length" class="catalog-status" :title="t('noPacks')" :body="query.trim() ? t('noResultsFor').replace('{query}', query.trim()) : undefined" />
      <ul v-if="packs.length" :key="provider" class="pack-grid">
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

    <PackDetailModal
      v-if="selected"
      :pack="selected"
      :provider-icon="providerIcon"
      :groups="groups"
      :enabled="enabled"
      :locale="locale"
      :versions="versions"
      :versions-loading="versionsLoading"
      :version-error="versionError"
      :details="details"
      :details-loading="detailsLoading"
      :t="t"
      @close="close"
      @retry-versions="selected && loadVersions(selected)"
      @install="install"
    />
  </div>
</template>

<style scoped>
.discover-page { padding: 0 var(--page-gutter-end) 40px var(--page-gutter); }
.discover-top { position: sticky; top: 0; z-index: 5; padding-top: 24px; background: var(--background); }
.discover-top > .page-header { padding-bottom: 6px; }
.pack-search { width: 320px; }
.discover-providers { border-bottom: 1px solid var(--hairline); }
.discover-results { padding-top: 16px; }
.discover-note { margin-bottom: 12px; }
.pack-grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(min(100%, 340px), 1fr)); gap: 6px; margin: 0 -12px; animation: awake-panel-in 340ms var(--ease-liquid); }
.modpack-card { display: flex; align-items: flex-start; gap: 16px; width: 100%; height: 100%; padding: 12px; border: 1px solid transparent; border-radius: var(--radius-card); text-align: left; content-visibility: auto; contain-intrinsic-size: auto 400px auto 112px; transition: background-color 320ms var(--ease-liquid), border-color 320ms var(--ease-liquid), transform 320ms var(--ease-liquid), box-shadow 320ms var(--ease-liquid); }
.modpack-card:hover { background: var(--surface); border-color: rgba(255, 255, 255, .09); transform: translateY(-3px); box-shadow: 0 10px 26px rgba(0, 0, 0, .28); }
.modpack-card:active { transform: translateY(-1px) scale(.985); }
.modpack-card[aria-pressed='true'] { background: var(--raised); }
.modpack-card:focus-visible { outline-offset: -2px; }
.modpack-card > img { border-radius: var(--radius-control); object-fit: cover; transition: transform 420ms var(--ease-liquid); }
.modpack-card:hover > img { transform: scale(1.07); }
.pack-copy { min-width: 0; }
.pack-copy > strong { display: block; overflow: hidden; font-weight: 600; text-overflow: ellipsis; white-space: nowrap; }
.pack-description { display: -webkit-box; overflow: hidden; -webkit-box-orient: vertical; -webkit-line-clamp: 2; color: var(--text-secondary); font-size: 13px; }
.pack-meta { display: block; margin-top: 4px; overflow: hidden; color: var(--text-muted); font-size: 12px; text-overflow: ellipsis; white-space: nowrap; }
.pack-placeholder { height: 88px; margin: 6px 12px; border-radius: var(--radius-card); background: linear-gradient(90deg, var(--surface) 25%, var(--raised) 50%, var(--surface) 75%); background-size: 200% 100%; animation: awake-shimmer 1.4s ease-in-out infinite; }
.discover-more { display: grid; justify-items: center; gap: 10px; padding: 24px 0; }
@media (max-width: 1100px) { .pack-search { width: 260px; } }
@media (max-height: 640px) { .discover-top { padding-top: 14px; } }
</style>
