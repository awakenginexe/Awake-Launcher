<script setup lang="ts">
import { computed } from 'vue';
import type { UpdateState } from '../features/library/model.ts';
import type { MessageKey } from '../i18n/catalogs.ts';
import BusyBar from './BusyBar.vue';

const props = defineProps<{ state: UpdateState; busy: boolean; t: (key: MessageKey) => string }>();
const emit = defineEmits<{ (e: 'automatic', enabled: boolean): void }>();
const updating = computed(() => ['downloading', 'installing'].includes(props.state.status));
const texts: Record<UpdateState['status'], [MessageKey, MessageKey?]> = {
  idle: ['updatesTitle'], unavailable: ['updatesTitle', 'updateUnsupported'], checking: ['updateChecking', 'updateCheckingHint'],
  available: ['updateAvailable', 'updateAvailableHint'], upToDate: ['updateCurrent', 'updateCurrentHint'], error: ['updateFailed', 'updateFailedHint'],
  downloading: ['updateDownloading', 'updateSetupHint'], installing: ['updateInstalling', 'updateSetupHint'],
};
</script>

<template>
  <div class="update-details">
    <div class="update-heading" role="status" aria-live="polite">
      <h3>{{ t(texts[state.status][0]) }}</h3>
      <p v-if="texts[state.status][1]" class="secondary">{{ t(texts[state.status][1]!) }}</p>
    </div>
    <BusyBar v-if="state.status === 'checking' || state.status === 'installing'" :label="t(texts[state.status][0])" />
    <div v-if="state.status === 'downloading'" class="update-progress"><progress :value="state.progress" max="100" :aria-label="t('updateDownloading')"></progress><span>{{ state.progress }}%</span></div>
    <dl v-if="state.currentVersion" class="update-versions">
      <div><dt>{{ t('updateInstalled') }}</dt><dd>{{ state.currentVersion }}</dd></div>
      <div><dt>{{ t('updateLatest') }}</dt><dd>{{ state.latestVersion || t('updateNotChecked') }}</dd></div>
    </dl>
    <details v-if="state.notes" class="update-notes" open><summary>{{ t('updateNotes') }}</summary><p tabindex="0">{{ state.notes }}</p></details>
    <p v-if="state.error && state.status === 'available'" class="error-text" role="alert">{{ state.error }}</p>
    <details v-if="state.status === 'error' && state.error" class="update-notes"><summary>{{ t('technicalDetails') }}</summary><p>{{ state.error }}</p></details>
    <label v-if="state.status !== 'unavailable'" class="check update-automatic"><input type="checkbox" :checked="state.automatic" :disabled="busy || updating" @change="emit('automatic', ($event.target as HTMLInputElement).checked)" />{{ t('updateAutomatic') }}</label>
    <p v-if="state.status === 'available'" class="hint">{{ t(state.portable ? 'updatePortableHint' : 'updateSetupHint') }}</p>
  </div>
</template>

<style scoped>
.update-details { display: grid; gap: 18px; }
.update-heading { display: grid; gap: 4px; }
.update-versions { display: flex; gap: 48px; }
.update-versions dt { color: var(--text-secondary); font-size: 13px; }
.update-versions dd { font-size: 20px; font-weight: 500; }
.update-notes > summary { color: var(--text); font-weight: 500; }
.update-notes > p { max-height: 180px; margin-top: 8px; overflow-y: auto; color: var(--text-secondary); line-height: 1.6; white-space: pre-wrap; overflow-wrap: anywhere; }
.update-progress { display: flex; align-items: center; gap: 14px; }
@media (max-height: 640px) { .update-details { gap: 12px; } .update-notes > p { max-height: 96px; } }
</style>
