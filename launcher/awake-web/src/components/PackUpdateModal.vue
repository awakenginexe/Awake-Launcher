<script setup lang="ts">
import { ref } from 'vue';
import type { InstalledPack } from '../features/library/packUpdates.ts';
import type { PackVersion } from '../bridge/catalog.ts';
import type { MessageKey } from '../i18n/catalogs.ts';
import AppDialog from './AppDialog.vue';

const props = defineProps<{ pack: InstalledPack; version: PackVersion; decide: (choice: 'update' | 'skip' | 'skipVersion' | 'disable') => Promise<void>; t: (key: MessageKey) => string }>();
const emit = defineEmits<{ (event: 'close'): void }>();
const working = ref(false);
const error = ref('');
async function choose(choice: 'update' | 'skip' | 'skipVersion' | 'disable') {
  if (working.value) return;
  working.value = true; error.value = '';
  try { await props.decide(choice); }
  catch (reason) { error.value = reason instanceof Error ? reason.message : String(reason); }
  finally { working.value = false; }
}
</script>

<template>
  <AppDialog class="pack-update-dialog" :title="t('packUpdateAvailable')" :busy="working" :t="t" @close="emit('close')">
    <h3>{{ pack.name }}</h3>
    <dl class="facts pack-update-facts">
      <div><dt>{{ t('packInstalled') }}</dt><dd>{{ pack.versionName || pack.versionId }}</dd></div>
      <div><dt>{{ t('packAvailable') }}</dt><dd>{{ version.name }}<span class="secondary">{{ [version.minecraft, version.loader].filter(Boolean).join(' · ') }}</span></dd></div>
    </dl>
    <p v-if="error" class="error-text" role="alert">{{ error }}</p>
    <template #footer>
      <button type="button" class="button button-quiet pack-disable" :disabled="working" @click="choose('disable')">{{ t('packDoNotRemind') }}</button>
      <button type="button" class="button button-quiet pack-skip-version" :disabled="working" @click="choose('skipVersion')">{{ t('packSkipVersion') }}</button>
      <button type="button" class="button pack-skip" :disabled="working" @click="choose('skip')">{{ t('packSkipTime') }}</button>
      <button type="button" class="button button-primary pack-update" data-autofocus :disabled="working" @click="choose('update')">{{ t('packUpdate') }}</button>
    </template>
  </AppDialog>
</template>

<style scoped>
.pack-update-facts { margin-top: 8px; }
.pack-update-facts .secondary { display: block; font-size: 13px; }
</style>
