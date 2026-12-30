<script setup lang="ts">
import LoadingSkeleton from './LoadingSkeleton.vue';
import { computed, onMounted, ref } from 'vue';
import type { MessageKey } from '../i18n/catalogs.ts';
import type { GpuSettings } from '../features/library/hardware.ts';
import { privateGpuName } from '../features/library/hardware.ts';
import { useHardwarePrivacy } from '../composables/useHardwarePrivacy.ts';
import HardwareVisibility from './HardwareVisibility.vue';
import Icon from './Icon.vue';
import ThemedSelect from './ThemedSelect.vue';
export interface GpuService {
  settings: () => Promise<unknown>;
  select: (mode: string) => Promise<unknown>;
  openWindows: () => Promise<unknown>;
}
const props = defineProps<{ service: GpuService; t: (key: MessageKey) => string; initial?: GpuSettings; deferred?: boolean }>();
const emit = defineEmits<{ (e: 'choose', mode: string): void }>();
const { gpuVisible } = useHardwarePrivacy();
const data = ref<GpuSettings | undefined>(props.initial);
const working = ref(false);
const error = ref('');
const saved = ref(false);
const options = computed(() => [
  { value: 'automatic', label: props.t('gpuAutomatic') },
  { value: 'powerSaving', label: props.t('gpuPowerSaving') + (data.value?.powerSavingName ? ` · ${privateGpuName(data.value.powerSavingName, gpuVisible.value)}` : '') },
  { value: 'highPerformance', label: props.t('gpuHighPerformance') + (data.value?.highPerformanceName ? ` · ${privateGpuName(data.value.highPerformanceName, gpuVisible.value)}` : '') },
]);
async function run(mode?: string) {
  if (mode && props.deferred && data.value) {
    data.value = { ...data.value, mode };
    emit('choose', mode);
    return;
  }
  if (working.value) return;
  working.value = true; error.value = ''; saved.value = false;
  try {
    data.value = await (mode ? props.service.select(mode) : props.service.settings()) as GpuSettings;
    saved.value = Boolean(mode);
  } catch (failure) { error.value = failure instanceof Error ? failure.message : String(failure); }
  finally { working.value = false; }
}
async function openWindows() {
  try { await props.service.openWindows(); }
  catch (failure) { error.value = failure instanceof Error ? failure.message : String(failure); }
}
onMounted(() => { if (!data.value) void run(); });
</script>

<template>
  <div class="gpu-picker" :aria-busy="working">
    <div class="gpu-label"><label for="gpu-preference">{{ t('gpuSelection') }}</label><HardwareVisibility :visible="gpuVisible" :label="t(gpuVisible ? 'hideGpu' : 'showGpu')" @toggle="gpuVisible = !gpuVisible" /></div>
    <LoadingSkeleton v-if="working && !data" :label="t('working')" :rows="2" />
    <template v-if="data?.supported">
      <ul class="gpu-devices secondary"><li v-for="(device, index) in data.devices" :key="index">{{ privateGpuName(device.name, gpuVisible) }}</li></ul>
      <ThemedSelect id="gpu-preference" :label="t('gpuSelection')" :model-value="data.mode" :options="options" :disabled="working" @update:model-value="run($event)" />
      <p v-if="saved" class="gpu-saved" role="status">{{ t('gpuSaved') }}</p>
      <p class="hint">{{ t('gpuGlobalHint') }} {{ t('gpuWindowsHint') }}</p>
      <button type="button" class="button gpu-windows" @click="openWindows"><Icon name="external" :size="15" />{{ t('gpuWindowsSettings') }}</button>
    </template>
    <p v-else-if="data" class="secondary">{{ t('gpuUnsupported') }}</p>
    <p v-if="error" class="gpu-error" role="alert"><span class="error-text">{{ error }}</span><button type="button" class="button" @click="run()">{{ t('retry') }}</button></p>
  </div>
</template>

<style scoped>
.gpu-picker { display: grid; gap: 12px; }
.gpu-label { display: flex; align-items: center; gap: 4px; font-weight: 500; }
.gpu-devices { margin-top: -8px; }
.gpu-saved { color: var(--running); font-size: 13px; }
.gpu-windows { justify-self: start; }
.gpu-error { display: flex; align-items: center; flex-wrap: wrap; gap: 12px; }
</style>
