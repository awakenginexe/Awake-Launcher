<script setup lang="ts">
import { ref } from 'vue';
import type { MessageKey } from '../i18n/catalogs.ts';
import type { GpuSettings } from '../features/library/hardware.ts';
import AppDialog from './AppDialog.vue';
import GpuPicker, { type GpuService } from './GpuPicker.vue';

const props = defineProps<{ settings: GpuSettings; service: GpuService; t: (key: MessageKey) => string }>();
const emit = defineEmits<{ (e: 'close'): void; (e: 'continue'): void }>();
const mode = ref(props.settings.mode);
const saving = ref(false);
const error = ref('');
async function save() {
  if (saving.value) return;
  saving.value = true; error.value = '';
  try { await props.service.select(mode.value); emit('continue'); }
  catch (failure) { error.value = failure instanceof Error ? failure.message : String(failure); }
  finally { saving.value = false; }
}
</script>

<template>
  <AppDialog class="gpu-launch-dialog" :title="t('gpuLaunchTitle')" describedby="gpu-launch-hint" :busy="saving" :t="t" @close="emit('close')">
    <p id="gpu-launch-hint" class="secondary gpu-launch-hint">{{ t('gpuLaunchHint') }}</p>
    <fieldset :disabled="saving"><GpuPicker :initial="settings" :service="service" :t="t" deferred @choose="mode = $event" /></fieldset>
    <p v-if="error" class="error-text gpu-launch-error" role="alert">{{ error }}</p>
    <template #footer>
      <button type="button" class="button button-quiet" :disabled="saving" @click="emit('close')">{{ t('cancel') }}</button>
      <button type="button" class="button button-primary" :disabled="saving" @click="save">{{ t('gpuSaveContinue') }}</button>
    </template>
  </AppDialog>
</template>

<style scoped>
.gpu-launch-hint { margin-bottom: 18px; }
.gpu-launch-error { margin-top: 12px; }
</style>
