<script setup lang="ts">
import Icon from './Icon.vue';
import LoadingSkeleton from './LoadingSkeleton.vue';
import ThemedSelect from './ThemedSelect.vue';
import { computed, onUnmounted, ref } from 'vue';
import type { MessageKey } from '../i18n/catalogs.ts';
import type { PackEntry, PackVersion } from '../bridge/catalog.ts';
import type { InstalledPack } from '../features/library/packUpdates.ts';
import type { PackService } from './PackVersionPicker.vue';

const props = defineProps<{ id: string; pack?: InstalledPack; running: boolean; busy: boolean; service: PackService; t: (key: MessageKey) => string }>();
const emit = defineEmits<{ (event: 'linked'): void }>();
const provider = ref(props.pack?.provider || 'curseforge');
const query = ref(props.pack?.name || '');
const packs = ref<PackEntry[]>([]);
const hasMore = ref(false);
let offset = 0;
const selected = ref<PackEntry>();
const versions = ref<PackVersion[]>([]);
const release = ref('');
const loading = ref(false);
const error = ref('');
const providers = [{ value: 'curseforge', label: 'CurseForge' }, { value: 'modrinth', label: 'Modrinth' }, { value: 'atlauncher', label: 'ATLauncher' }];
const releases = computed(() => versions.value.map(item => ({ value: item.id, label: [item.name, item.minecraft, item.loader].filter(Boolean).join(' · ') })));
const locked = computed(() => loading.value || props.busy || props.running);
let revision = 0;
onUnmounted(() => { ++revision; });
function reset() { ++revision; packs.value = []; hasMore.value = false; offset = 0; selected.value = undefined; versions.value = []; release.value = ''; error.value = ''; loading.value = false; }
async function search(more = false) {
  if (!more) reset();
  const request = ++revision;
  loading.value = true;
  try {
    const result = await props.service.search(provider.value, query.value.trim(), offset);
    if (request === revision) { packs.value.push(...result.packs); hasMore.value = result.hasMore; offset += 25; }
  } catch (reason) { if (request === revision) error.value = reason instanceof Error ? reason.message : String(reason); }
  finally { if (request === revision) loading.value = false; }
}
async function select(pack: PackEntry) {
  const request = ++revision;
  selected.value = pack; versions.value = []; release.value = ''; error.value = ''; loading.value = true;
  try {
    const result = await props.service.releases(provider.value, pack.id);
    if (request === revision) versions.value = result.versions;
  } catch (reason) { if (request === revision) error.value = reason instanceof Error ? reason.message : String(reason); }
  finally { if (request === revision) loading.value = false; }
}
async function link() {
  if (!selected.value || !release.value || locked.value) return;
  const request = ++revision;
  loading.value = true; error.value = '';
  try {
    await props.service.link(props.id, provider.value, selected.value.id, release.value);
    if (request === revision) emit('linked');
  } catch (reason) { if (request === revision) error.value = reason instanceof Error ? reason.message : String(reason); }
  finally { if (request === revision) loading.value = false; }
}
</script>

<template>
  <section class="editor-block pack-link-section" :aria-busy="loading">
    <h3>{{ t('packLinkTitle') }}</h3>
    <p class="secondary">{{ t(running ? 'packLinkStopGame' : 'packLinkExplanation') }}</p>
    <form class="pack-link-tools" @submit.prevent="search()">
      <ThemedSelect id="pack-link-provider" v-model="provider" :label="t('packLinkProvider')" :options="providers" :disabled="locked" @update:model-value="reset" />
      <label class="search-field"><span class="visually-hidden">{{ t('searchPacks') }}</span><Icon name="search" :size="16" /><input id="pack-link-query" v-model="query" type="search" class="field" :placeholder="t('searchPacks')" :disabled="locked" @input="reset" /></label>
      <button type="submit" class="button pack-link-search" :disabled="locked">{{ t('packLinkSearch') }}</button>
    </form>
    <LoadingSkeleton v-if="loading && !packs.length" :label="t('working')" />
    <p v-if="error" class="error-text" role="alert">{{ error }}</p>
    <ul v-if="packs.length" class="rows pack-link-results">
      <li v-for="pack in packs" :key="pack.id" class="row"><div class="row-copy"><strong>{{ pack.name }}</strong><p>{{ pack.author }}</p></div><button type="button" class="button" :aria-pressed="selected?.id === pack.id" :disabled="locked" @click="select(pack)"><Icon v-if="selected?.id === pack.id" name="check" :size="14" />{{ selected?.id === pack.id ? t('packSelected') : t('selectPack') }}</button></li>
    </ul>
    <p v-else-if="!loading && !error" class="hint">{{ t('packLinkSearchHint') }}</p>
    <button v-if="hasMore" type="button" class="button pack-link-more" :disabled="locked" @click="search(true)">{{ t('loadMore') }}</button>
    <template v-if="selected">
      <div class="pack-link-release field-label"><label for="pack-link-release">{{ t('packLinkInstalledRelease') }}</label>
        <div><ThemedSelect id="pack-link-release" v-model="release" :label="t('packLinkInstalledRelease')" :placeholder="t('packLinkChooseRelease')" :options="releases" :disabled="locked || !versions.length" /><button type="button" class="button button-primary pack-link-confirm" :disabled="locked || !release" @click="link">{{ t('packLinkConfirm') }}</button></div>
      </div>
      <p v-if="!loading && !versions.length && !error" class="hint">{{ t('noPackVersions') }}</p>
    </template>
  </section>
</template>

<style scoped>
.pack-link-tools, .pack-link-release > div { display: flex; gap: 10px; }
.pack-link-tools > :deep(.select-trigger) { width: 150px; flex-shrink: 0; }
.pack-link-tools > .search-field, .pack-link-release :deep(.select-trigger) { flex: 1; min-width: 0; }
.pack-link-results { max-height: 240px; padding: 0 12px; overflow-y: auto; border-radius: var(--radius-control); background: var(--rail); }
.pack-link-more { justify-self: start; }
</style>
