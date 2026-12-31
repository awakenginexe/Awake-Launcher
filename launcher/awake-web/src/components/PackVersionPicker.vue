<script setup lang="ts">
import LoadingSkeleton from './LoadingSkeleton.vue';
import { computed, onMounted, onUnmounted, ref } from 'vue';
import ThemedSelect from './ThemedSelect.vue';
import type { MessageKey } from '../i18n/catalogs.ts';
import type { InstalledPack } from '../features/library/packUpdates.ts';
import type { CatalogResult, PackVersion } from '../bridge/catalog.ts';

export interface PackService {
  search: (provider: string, query: string, offset: number) => Promise<CatalogResult>;
  releases: (provider: string, id: string) => Promise<CatalogResult>;
  link: (id: string, provider: string, packId: string, versionId: string) => Promise<unknown>;
  versions: (id: string) => Promise<CatalogResult>;
  update: (id: string, version: string) => Promise<unknown>;
  reminder: (id: string, enabled: boolean) => Promise<unknown>;
}
const props = defineProps<{ id: string; pack: InstalledPack; running: boolean; service: PackService; t: (key: MessageKey) => string }>();
const versions = ref<PackVersion[]>([]);
const selected = ref('');
const loading = ref(false);
const error = ref('');
const reminders = ref(props.pack.reminders);
const skippedVersion = ref(props.pack.skippedVersion);
const options = computed(() => versions.value.map(item => ({
  value: item.id, label: [item.name, item.minecraft, item.loader].filter(Boolean).join(' · ') + (item.id === props.pack.versionId ? ` (${props.t('packInstalled')})` : ''),
})));
let closed = false;
onUnmounted(() => { closed = true; });
async function check() {
  if (loading.value) return;
  loading.value = true; error.value = '';
  try {
    const result = await props.service.versions(props.id);
    if (closed) return;
    versions.value = result.versions;
    selected.value = result.versions[0]?.id || '';
  } catch (reason) { if (!closed) error.value = reason instanceof Error ? reason.message : String(reason); }
  finally { loading.value = false; }
}
async function update() {
  loading.value = true; error.value = '';
  try { await props.service.update(props.id, selected.value); }
  catch (reason) { error.value = reason instanceof Error ? reason.message : String(reason); }
  finally { loading.value = false; }
}
async function setReminders(enabled: boolean) {
  loading.value = true; error.value = '';
  try {
    await props.service.reminder(props.id, enabled);
    reminders.value = enabled;
    if (enabled) skippedVersion.value = '';
  }
  catch (reason) { error.value = reason instanceof Error ? reason.message : String(reason); }
  finally { loading.value = false; }
}
onMounted(check);
</script>

<template>
  <section class="editor-block pack-version-section" :aria-busy="loading">
    <div class="pack-version-heading"><div class="row-copy"><h3>{{ pack.name }}</h3><p class="secondary">{{ t('packInstalled') }}: {{ pack.versionName || pack.versionId }}</p></div><button type="button" class="button pack-check" :disabled="loading" @click="check">{{ t('packCheckUpdates') }}</button></div>
    <LoadingSkeleton v-if="loading && !versions.length" :label="t('working')" :rows="1" />
    <div v-else-if="versions.length" class="field-label"><label :for="`pack-version-${id}`">{{ t('packVersion') }}</label>
      <div class="pack-version-tools"><ThemedSelect :id="`pack-version-${id}`" v-model="selected" :label="t('packVersion')" :options="options" :disabled="loading" /><button type="button" class="button button-primary pack-change" :disabled="loading || running || pack.requiresLink || !selected || selected === pack.versionId" @click="update">{{ t('packChangeVersion') }}</button></div>
    </div>
    <p v-else-if="!error" class="hint">{{ t('noPackVersions') }}</p>
    <p v-if="error" class="error-text" role="alert">{{ error }}</p>
    <label class="check"><input type="checkbox" :checked="reminders" :disabled="loading" @change="setReminders(!reminders)" />{{ t('packRemindLaunch') }}</label>
    <button v-if="skippedVersion && reminders" type="button" class="button pack-reset-reminder" :disabled="loading" @click="setReminders(true)">{{ t('packResetReminder') }}</button>
  </section>
</template>

<style scoped>
.pack-version-heading { display: flex; align-items: flex-start; gap: 16px; }
.pack-version-heading h3 { margin: 0; }
.pack-version-tools { display: flex; gap: 10px; }
.pack-version-tools > :deep(.select-trigger) { flex: 1; min-width: 0; }
.pack-reset-reminder { justify-self: start; }
</style>
