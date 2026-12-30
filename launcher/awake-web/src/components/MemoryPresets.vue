<script setup lang="ts">
import type { MessageKey } from '../i18n/catalogs.ts';
import HardwareVisibility from './HardwareVisibility.vue';
import { useHardwarePrivacy } from '../composables/useHardwarePrivacy.ts';
import { ramPresets, memoryRisk, presetFits, installedMemoryMb } from '../features/library/memory.ts';

const props = defineProps<{ modelValue: number; totalMemoryMb: number; disabled?: boolean; t: (key: MessageKey) => string }>();
const emit = defineEmits<{ (event: 'update:modelValue', value: number): void }>();
const { ramVisible } = useHardwarePrivacy();
const titles: Record<string, MessageKey> = { safe: 'ramSafe', caution: 'ramCaution', danger: 'ramDanger' };
function title(mb: number) {
  const key = presetFits(mb, props.totalMemoryMb) ? titles[memoryRisk(mb, props.totalMemoryMb)] : 'ramPresetUnavailable';
  return key && props.t(key);
}
</script>

<template>
  <div class="memory-presets">
    <div class="ram-presets" role="group" :aria-label="t('maxRamLabel')">
      <button v-for="preset in ramPresets" :key="preset.mb" type="button" class="ram-preset" :class="memoryRisk(preset.mb, totalMemoryMb)" :aria-pressed="modelValue === preset.mb" :disabled="disabled || !presetFits(preset.mb, totalMemoryMb)" :title="title(preset.mb)" @click="emit('update:modelValue', preset.mb)">{{ preset.label }}</button>
    </div>
    <p v-if="totalMemoryMb" class="ram-legend hint"><span class="safe">{{ t('ramSafe') }}</span><span class="caution">{{ t('ramCaution') }}</span><span class="danger">{{ t('ramDanger') }}</span></p>
    <p v-if="totalMemoryMb" class="ram-installed"><span class="installed-ram">{{ t('installedRam') }}: {{ ramVisible ? installedMemoryMb(totalMemoryMb) / 1024 : '-----' }} GB</span><HardwareVisibility :visible="ramVisible" :label="t(ramVisible ? 'hideRam' : 'showRam')" @toggle="ramVisible = !ramVisible" /></p>
    <p class="hint">{{ t('ramOverrideHint') }}</p>
  </div>
</template>

<style scoped>
.memory-presets { display: grid; gap: 12px; }
.ram-presets { display: grid; grid-template-columns: repeat(8, minmax(0, 1fr)); gap: 6px; }
/* The bar under each value says how much memory would be left; its colour is explained in the legend. */
.ram-preset { position: relative; min-height: 40px; overflow: hidden; border: 1px solid transparent; border-radius: var(--radius-control); background: var(--surface); font-size: 13px; white-space: nowrap; }
.ram-preset::after { content: ''; position: absolute; inset: auto 0 0; height: 3px; background: var(--risk, transparent); }
.ram-preset:hover:not(:disabled) { background: var(--raised); }
.ram-preset[aria-pressed='true'] { border-color: var(--accent); background: var(--raised); font-weight: 600; }
.ram-preset:disabled { opacity: .35; }
.safe { --risk: var(--running); }
.caution { --risk: var(--warning); }
.danger { --risk: var(--danger); }
.ram-legend { display: flex; flex-wrap: wrap; gap: 4px 20px; }
.ram-legend > span { display: inline-flex; align-items: center; gap: 8px; }
.ram-legend > span::before { content: ''; width: 14px; height: 3px; background: var(--risk); }
.ram-installed { display: flex; align-items: center; gap: 4px; }
</style>
