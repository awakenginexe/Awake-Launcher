<script setup lang="ts">
import { computed, nextTick, onMounted, onUnmounted, ref, watch } from 'vue';
import Icon from './Icon.vue';

defineOptions({ inheritAttrs: false });
const props = defineProps<{ id: string; label: string; modelValue: string; options: { value: string; label: string; imageUrl?: string }[]; disabled?: boolean; placeholder?: string }>();
const emit = defineEmits<{ (event: 'update:modelValue', value: string): void }>();
const trigger = ref<HTMLButtonElement>();
const menu = ref<HTMLElement>();
const open = ref(false);
const placed = ref(false);
const active = ref(0);
const position = ref<Record<string, string>>({ visibility: 'hidden' });
const selected = computed(() => props.options.find(option => option.value === props.modelValue));
function close() { open.value = false; placed.value = false; }
async function show(index = props.options.findIndex(option => option.value === props.modelValue)) {
  if (props.disabled || !props.options.length) return;
  active.value = Math.max(0, index);
  placed.value = false;
  position.value = { visibility: 'hidden' };
  open.value = true;
  await nextTick();
  await placeMenu();
}
async function placeMenu() {
  if (!trigger.value || !menu.value || !open.value) return;
  const rect = trigger.value.getBoundingClientRect();
  const width = Math.min(rect.width, window.innerWidth - 16);
  position.value = { ...position.value, width: `${width}px` };
  await nextTick();
  if (!menu.value || !open.value) return;
  const below = window.innerHeight - rect.bottom - 14;
  const above = rect.top - 14;
  const upward = below < menu.value.scrollHeight && above > below;
  const height = Math.min(menu.value.scrollHeight, Math.max(0, upward ? above : below));
  position.value = {
    left: `${Math.max(8, Math.min(rect.left, window.innerWidth - width - 8))}px`,
    top: `${upward ? rect.top - height - 6 : rect.bottom + 6}px`,
    width: `${width}px`, maxHeight: `${height}px`,
  };
  placed.value = true;
}
function choose(index: number) {
  const option = props.options[index];
  if (!option || props.disabled) return;
  emit('update:modelValue', option.value);
  close();
  trigger.value?.focus();
}
function move(index: number) {
  active.value = (index + props.options.length) % props.options.length;
  void nextTick(() => menu.value?.children[active.value]?.scrollIntoView({ block: 'nearest' }));
}
function keyboard(event: KeyboardEvent) {
  if (props.disabled || !props.options.length) return;
  const key = event.key;
  if (key === 'Escape' && open.value) { event.preventDefault(); event.stopPropagation(); close(); }
  else if (key === 'Tab') close();
  else if (key === 'ArrowDown' || key === 'ArrowUp' || key === 'Home' || key === 'End') {
    event.preventDefault();
    const index = key === 'Home' ? 0 : key === 'End' ? props.options.length - 1 : active.value + (key === 'ArrowDown' ? 1 : -1);
    if (!open.value) void show(key === 'Home' || key === 'End' ? index : undefined);
    else move(index);
  } else if (key === 'Enter' || key === ' ') {
    event.preventDefault();
    if (open.value) choose(active.value); else void show();
  } else if (key.length === 1 && !event.ctrlKey && !event.altKey && !event.metaKey) {
    const start = open.value ? active.value + 1 : 0;
    const index = props.options.findIndex((_, offset) => props.options[(start + offset) % props.options.length]!.label.toLocaleLowerCase().startsWith(key.toLocaleLowerCase()));
    if (index >= 0) {
      event.preventDefault();
      const match = (start + index) % props.options.length;
      if (open.value) move(match); else void show(match);
    }
  }
}
function outside(event: PointerEvent) {
  if (!trigger.value?.contains(event.target as Node) && !menu.value?.contains(event.target as Node)) close();
}
function scroll(event: Event) { if (open.value && !menu.value?.contains(event.target as Node)) void placeMenu(); }
watch(() => props.disabled, value => { if (value) close(); });
onMounted(() => {
  document.addEventListener('pointerdown', outside);
  document.addEventListener('scroll', scroll, true);
  window.addEventListener('resize', close);
});
onUnmounted(() => {
  document.removeEventListener('pointerdown', outside);
  document.removeEventListener('scroll', scroll, true);
  window.removeEventListener('resize', close);
});
</script>

<template>
  <button :id="id" ref="trigger" type="button" class="field select-trigger" v-bind="$attrs" role="combobox" :value="modelValue" :aria-label="label" aria-haspopup="listbox" :aria-controls="`${id}-listbox`" :aria-expanded="open" :aria-activedescendant="open ? `${id}-option-${active}` : undefined" :disabled="disabled" @click="open ? close() : show()" @keydown="keyboard" @blur="close">
    <span class="select-copy"><img v-if="selected?.imageUrl" :src="selected.imageUrl" alt="" width="20" height="20" /><span>{{ selected?.label ?? placeholder }}</span></span>
    <Icon name="down" :size="14" />
  </button>
  <Teleport to="body">
    <div v-if="open" :id="`${id}-listbox`" ref="menu" class="select-menu" :class="{ 'is-open': placed }" :style="position" role="listbox" :aria-label="label" @pointerdown.prevent>
      <div v-for="(option, index) in options" :id="`${id}-option-${index}`" :key="option.value" :data-value="option.value" class="select-option" role="option" :aria-selected="modelValue === option.value" :class="{ 'is-active': active === index }" @pointermove="active = index" @click="choose(index)">
        <span class="select-copy"><img v-if="option.imageUrl" :src="option.imageUrl" alt="" width="20" height="20" /><span>{{ option.label }}</span></span>
        <Icon v-if="modelValue === option.value" name="check" :size="14" />
      </div>
    </div>
  </Teleport>
</template>

<style>
.select-trigger { display: flex; align-items: center; justify-content: space-between; gap: 10px; text-align: left; }
.select-trigger > svg { color: var(--text-secondary); transition: transform 280ms var(--ease-liquid); }
.select-trigger[aria-expanded='true'] > svg { transform: rotate(180deg); }
.select-copy { display: flex; align-items: center; gap: 10px; min-width: 0; }
.select-copy > img { image-rendering: pixelated; border-radius: 3px; }
.select-copy > span { min-width: 0; overflow-wrap: anywhere; }
.select-trigger .select-copy > span { overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.select-menu { position: fixed; z-index: 60; overflow-y: auto; padding: 6px; border: 1px solid rgba(255, 255, 255, .1); border-radius: var(--radius-card); background: rgba(28, 31, 36, .92); backdrop-filter: blur(12px); box-shadow: var(--shadow-float); transform-origin: top center; }
.select-menu.is-open { animation: awake-pop-in 240ms var(--ease-liquid); }
.select-option { display: flex; align-items: center; justify-content: space-between; gap: 10px; min-height: 32px; padding: 5px 10px; border-radius: var(--radius-control); color: var(--text-secondary); cursor: pointer; transition: background-color var(--motion-fast), color var(--motion-fast); }
.select-option[aria-selected='true'] { color: var(--text); }
.select-option.is-active { background: rgba(255, 255, 255, .08); color: var(--text); }
@media (forced-colors: active) { .select-menu { border-color: CanvasText; } .select-option.is-active { forced-color-adjust: none; background: Highlight; color: HighlightText; } }
</style>
