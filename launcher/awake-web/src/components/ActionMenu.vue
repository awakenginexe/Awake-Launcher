<script lang="ts">
import type { IconName } from './Icon.vue';
export interface MenuItem { id: string; label: string; icon: IconName; disabled?: boolean; danger?: boolean; separated?: boolean }
/** `right` anchors the menu's right edge to `x`, for menus opened from a button. `top` is where the menu ends when it has to open upwards. */
export interface MenuAnchor { x: number; y: number; top?: number; right?: boolean }
</script>

<script setup lang="ts">
import { nextTick, onMounted, onUnmounted, ref } from 'vue';
import Icon from './Icon.vue';

const props = defineProps<{ label: string; items: MenuItem[]; anchor: MenuAnchor }>();
const emit = defineEmits<{ (event: 'select', id: string): void; (event: 'close', restoreFocus: boolean): void }>();
const menu = ref<HTMLElement>();
const placed = ref(false);
const position = ref<Record<string, string>>({ visibility: 'hidden', left: '0px', top: '0px' });
const margin = 8;

onMounted(async () => {
  const bounds = menu.value!.getBoundingClientRect();
  const { x, y, top = y, right } = props.anchor;
  const left = right ? x - bounds.width : x;
  const below = y + bounds.height + margin <= window.innerHeight;
  position.value = {
    left: `${Math.max(margin, Math.min(left, window.innerWidth - bounds.width - margin))}px`,
    top: `${Math.max(margin, below ? y : top - bounds.height)}px`,
  };
  placed.value = true;
  window.addEventListener('resize', dismiss);
  await nextTick();
  menu.value?.querySelector<HTMLButtonElement>('button:not(:disabled)')?.focus();
});
onUnmounted(() => window.removeEventListener('resize', dismiss));
function dismiss() { emit('close', false); }
function keydown(event: KeyboardEvent) {
  if (event.key === 'Escape' || event.key === 'Tab') { event.preventDefault(); event.stopPropagation(); emit('close', true); return; }
  if (!['ArrowDown', 'ArrowUp', 'Home', 'End'].includes(event.key)) return;
  event.preventDefault();
  const items = [...menu.value!.querySelectorAll<HTMLButtonElement>('button:not(:disabled)')];
  const index = items.indexOf(document.activeElement as HTMLButtonElement);
  const next = event.key === 'Home' ? 0 : event.key === 'End' ? items.length - 1 : index + (event.key === 'ArrowDown' ? 1 : -1);
  items[(next + items.length) % items.length]?.focus();
}
</script>

<template>
  <div class="menu-backdrop" @pointerdown.self="emit('close', true)" @contextmenu.prevent.self="emit('close', true)">
    <div ref="menu" class="action-menu" :class="{ 'is-open': placed }" role="menu" :aria-label="label" :style="position" @keydown="keydown" @contextmenu.prevent>
      <template v-for="item in items" :key="item.id">
        <div v-if="item.separated" class="menu-separator" role="separator"></div>
        <button type="button" role="menuitem" :data-action="item.id" :class="{ danger: item.danger }" :disabled="item.disabled" @click="emit('select', item.id)"><Icon :name="item.icon" :size="16" />{{ item.label }}</button>
      </template>
    </div>
  </div>
</template>

<style scoped>
.menu-backdrop { position: fixed; inset: 0; z-index: 30; }
.action-menu { position: absolute; min-width: 208px; max-width: 320px; max-height: calc(100vh - 16px); overflow-y: auto; padding: 6px; border: 1px solid rgba(255, 255, 255, .1); border-radius: var(--radius-card); background: rgba(28, 31, 36, .92); backdrop-filter: blur(12px); box-shadow: var(--shadow-float); transform-origin: top center; }
.action-menu.is-open { animation: awake-pop-in 240ms var(--ease-liquid); }
.action-menu button { display: flex; align-items: center; gap: 12px; width: 100%; min-height: 32px; padding: 5px 10px; border-radius: var(--radius-control); text-align: left; line-height: 1.45; transition: background-color var(--motion-fast), color var(--motion-fast), transform var(--motion-fast); }
.action-menu button:active:not(:disabled) { transform: scale(.98); }
.action-menu button > svg { color: var(--text-secondary); }
.action-menu button:hover:not(:disabled), .action-menu button:focus-visible { background: rgba(255, 255, 255, .08); }
.action-menu button:focus-visible { outline-offset: -2px; }
.action-menu button:disabled { opacity: .4; }
.action-menu .danger, .action-menu .danger > svg { color: var(--danger); }
.menu-separator { height: 1px; margin: 6px 10px; background: var(--hairline); }
@media (forced-colors: active) { .action-menu { border-color: CanvasText; } }
</style>
