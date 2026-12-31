<script setup lang="ts">
import { nextTick, onMounted, onUnmounted, ref, watch } from 'vue';
import type { MessageKey } from '../i18n/catalogs.ts';
import Icon from './Icon.vue';

const props = defineProps<{ modelValue: string; items: { id: string; label: string; count?: number; image?: string }[]; label: string; panel: string; t: (key: MessageKey) => string }>();
const emit = defineEmits<{ (event: 'update:modelValue', id: string): void }>();
const strip = ref<HTMLElement>();
const more = ref({ left: false, right: false });
const indicator = ref({ left: 0, width: 0, visible: false });
const observer = new ResizeObserver(measure);

function measure() {
  const element = strip.value;
  if (!element) return;
  const left = element.scrollLeft > 1, right = element.scrollLeft + element.clientWidth < element.scrollWidth - 1;
  if (left !== more.value.left || right !== more.value.right) more.value = { left, right };
  const active = selectedTab();
  if (active) {
    indicator.value = { left: active.offsetLeft, width: active.offsetWidth, visible: true };
  } else {
    indicator.value = { left: 0, width: 0, visible: false };
  }
}
function page(direction: number) { strip.value?.scrollBy({ left: direction * strip.value.clientWidth * .7 }); }
function wheel(event: WheelEvent) {
  if (!strip.value || event.deltaX || !(more.value.left || more.value.right)) return;
  event.preventDefault();
  strip.value.scrollLeft += event.deltaY;
}
function keydown(event: KeyboardEvent) {
  if (!['ArrowLeft', 'ArrowRight', 'Home', 'End'].includes(event.key) || event.altKey) return;
  event.preventDefault();
  const index = props.items.findIndex(item => item.id === props.modelValue);
  const next = event.key === 'Home' ? 0 : event.key === 'End' ? props.items.length - 1 : (index + (event.key === 'ArrowRight' ? 1 : -1) + props.items.length) % props.items.length;
  emit('update:modelValue', props.items[next]!.id);
  void nextTick(() => selectedTab()?.focus());
}
const selectedTab = () => strip.value?.querySelector<HTMLElement>('[aria-selected="true"]');
watch(() => props.modelValue, () => void nextTick(() => { selectedTab()?.scrollIntoView({ block: 'nearest', inline: 'nearest' }); measure(); }));
watch(() => props.items, () => void nextTick(measure));
onMounted(() => { observer.observe(strip.value!); measure(); });
onUnmounted(() => observer.disconnect());
</script>

<template>
  <div class="tab-strip">
    <button v-if="more.left" type="button" class="icon-button" tabindex="-1" aria-hidden="true" @click="page(-1)"><Icon name="left" :size="14" /></button>
    <div ref="strip" class="tab-strip-items" role="tablist" :aria-label="label" @scroll.passive="measure" @wheel="wheel" @keydown="keydown">
      <button v-for="item in items" :key="item.id" type="button" role="tab" class="tab" :data-tab="item.id" :aria-selected="modelValue === item.id" :aria-controls="panel" :tabindex="modelValue === item.id ? 0 : -1" :title="item.label" @click="emit('update:modelValue', item.id)">
        <img v-if="item.image" :src="item.image" width="16" height="16" alt="" /><span class="tab-label">{{ item.label }}</span><span v-if="item.count !== undefined" class="tab-count">{{ item.count }}</span>
      </button>
      <span class="tab-indicator" aria-hidden="true" :style="{ transform: `translateX(${indicator.left}px)`, width: `${indicator.width}px`, opacity: indicator.visible ? 1 : 0 }"></span>
    </div>
    <button v-if="more.right" type="button" class="icon-button" tabindex="-1" aria-hidden="true" @click="page(1)"><Icon name="right" :size="14" /></button>
  </div>
</template>

<style scoped>
.tab-strip { display: flex; align-items: center; min-width: 0; }
.tab-strip > .icon-button { width: 28px; height: 32px; }
.tab-strip-items { position: relative; display: flex; flex: 1; min-width: 0; gap: 24px; overflow-x: auto; scrollbar-width: none; }
.tab { position: relative; display: flex; align-items: center; gap: 8px; flex-shrink: 0; max-width: 240px; height: 42px; color: var(--text-secondary); font-weight: 500; transition: color var(--motion), transform var(--motion-fast); }
.tab:hover { color: var(--text); }
.tab:active { transform: scale(.97); }
.tab[aria-selected='true'] { color: var(--text); }
.tab-indicator { position: absolute; left: 0; bottom: 0; height: 2.5px; border-radius: 99px; background: var(--accent); box-shadow: 0 0 10px rgba(61, 180, 255, .45); pointer-events: none; transition: transform var(--motion-fluid), width var(--motion-fluid), opacity var(--motion-fast); }
.tab:focus-visible { outline-offset: -2px; border-radius: 4px; }
.tab-label { overflow: hidden; text-overflow: ellipsis; white-space: nowrap; line-height: 1.6; }
.tab-count { color: var(--text-muted); font-size: 12px; font-weight: 400; }
@media (forced-colors: active) { .tab-indicator { background: Highlight; } }
</style>
