<script setup lang="ts">
import { computed, nextTick, onMounted, onUnmounted, ref, watch } from 'vue';
import type { AccountItem, UpdateState } from '../features/library/model.ts';
import type { MessageKey } from '../i18n/catalogs.ts';
import Icon, { type IconName } from './Icon.vue';

const props = defineProps<{ page: string; account?: AccountItem; updates: UpdateState; enabled: boolean; t: (key: MessageKey) => string }>();
const emit = defineEmits<{ (event: 'go', page: 'library' | 'discover' | 'skins' | 'settings'): void; (event: 'accounts'): void; (event: 'updates'): void }>();
const places: { id: 'library' | 'discover' | 'skins'; label: MessageKey; icon: IconName }[] = [
  { id: 'library', label: 'library', icon: 'library' }, { id: 'discover', label: 'discover', icon: 'discover' }, { id: 'skins', label: 'skins', icon: 'skins' },
];
const current = (id: string) => props.page === id || (id === 'library' && props.page === 'instance');
const updateLabel = computed(() => ({
  available: props.t('updateTo').replace('{version}', props.updates.latestVersion),
  downloading: props.t('updateDownloading'), installing: props.t('updateInstalling'),
} as Record<string, string>)[props.updates.status] ?? '');
const rail = ref<HTMLElement>();
const pill = ref({ top: 0, height: 0, visible: false });
const observer = new ResizeObserver(measure);
function measure() {
  const active = rail.value?.querySelector<HTMLElement>('.rail-item[aria-current]');
  if (active) pill.value = { top: active.offsetTop, height: active.offsetHeight, visible: true };
  else pill.value = { top: 0, height: 0, visible: false };
}
watch(() => props.page, () => void nextTick(measure));
watch(() => props.updates.status, () => void nextTick(measure));
onMounted(() => { if (rail.value) observer.observe(rail.value); measure(); });
onUnmounted(() => observer.disconnect());
</script>

<template>
  <nav ref="rail" class="rail" :aria-label="t('navigation')">
    <span class="rail-indicator" aria-hidden="true" :style="{ transform: `translateY(${pill.top}px)`, height: `${pill.height}px`, opacity: pill.visible ? 1 : 0 }"></span>
    <button v-for="place in places" :key="place.id" type="button" class="rail-item" :data-page="place.id" :aria-current="current(place.id) ? 'page' : undefined" @click="emit('go', place.id)"><Icon :name="place.icon" :size="20" /><span>{{ t(place.label) }}</span></button>
    <div class="rail-space"></div>
    <button v-if="updateLabel" type="button" class="rail-item update-shortcut" @click="emit('updates')"><Icon name="download" :size="20" /><span>{{ updateLabel }}</span></button>
    <progress v-if="updates.status === 'downloading'" :value="updates.progress" max="100" :aria-label="t('updateDownloading')"></progress>
    <button type="button" class="rail-item settings-button" data-page="settings" :aria-current="current('settings') ? 'page' : undefined" @click="emit('go', 'settings')"><Icon name="settings" :size="20" /><span>{{ t('settings') }}</span></button>
    <button type="button" class="rail-item account-button" aria-haspopup="dialog" :disabled="!enabled" :aria-label="account ? `${t('accounts')}: ${account.name}` : t('accounts')" @click="emit('accounts')">
      <img v-if="account?.headUrl" class="account-head pixel-art" :src="account.headUrl" width="24" height="24" alt="" /><Icon v-else name="user" :size="20" />
      <span>{{ account?.name || t('addAccount') }}</span>
    </button>
  </nav>
</template>

<style scoped>
.rail { position: relative; z-index: 10; display: flex; flex-direction: column; gap: 2px; width: var(--rail-width); flex-shrink: 0; padding: 14px 10px 12px; background: var(--rail); }
.rail-indicator { position: absolute; top: 0; left: 10px; right: 10px; z-index: 0; border: 1px solid rgba(255, 255, 255, .06); border-radius: var(--radius-control); background: var(--raised); box-shadow: 0 2px 10px rgba(0, 0, 0, .24); pointer-events: none; transition: transform var(--motion-fluid), height var(--motion-fluid), opacity var(--motion-fast); }
.rail-indicator::before { content: ''; position: absolute; left: 2px; top: 50%; width: 3px; height: 18px; border-radius: 99px; background: var(--accent); box-shadow: 0 0 10px rgba(61, 180, 255, .5); transform: translateY(-50%); }
.rail-space { flex: 1; }
.rail-item { position: relative; z-index: 1; display: flex; align-items: center; gap: 14px; min-height: 42px; padding: 0 12px; border-radius: var(--radius-control); color: var(--text-secondary); font-weight: 500; text-align: left; transition: background-color var(--motion), color var(--motion), transform var(--motion-fast); }
.rail-item:hover:not(:disabled) { background: rgba(255, 255, 255, .04); color: var(--text); }
.rail-item:active:not(:disabled) { transform: scale(.97); }
.rail-item[aria-current] { color: var(--text); }
.rail-item > svg { transition: transform 240ms var(--ease-liquid); }
.rail-item:hover:not(:disabled) > svg { transform: scale(1.08); }
.rail-item:focus-visible { outline-offset: -2px; }
.rail-item:disabled { opacity: .5; }
.rail-item > span { min-width: 0; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; line-height: 1.6; }
.update-shortcut { color: var(--accent); }
.update-shortcut:hover:not(:disabled) { color: var(--accent-hover); }
.rail > progress { width: auto; margin: -2px 12px 6px; }
.account-button { min-height: 48px; padding: 0 10px; color: var(--text); }
.account-button > .account-head { border-radius: 3px; }
.account-button > svg { margin: 0 2px; }
@media (max-width: 1100px) {
  .rail-item { justify-content: center; padding: 0; }
  /* Collapsed labels become tooltips; they stay in the accessibility tree. */
  .rail-item > span { position: absolute; left: calc(100% + 12px); max-width: 260px; padding: 5px 10px; border-radius: var(--radius-control); background: var(--hover); box-shadow: var(--shadow-float); color: var(--text); opacity: 0; transform: translateX(-6px); pointer-events: none; transition: opacity 240ms var(--ease-liquid), transform 240ms var(--ease-liquid); }
  .rail-item:hover > span, .rail-item:focus-visible > span { opacity: 1; transform: none; }
  .rail > progress { margin: 0 6px 6px; }
}
@media (max-height: 460px) { .rail-item { min-height: 36px; } }
@media (forced-colors: active) { .rail { border-right: 1px solid CanvasText; } .rail-item[aria-current] { outline: 1px solid Highlight; outline-offset: -1px; } }
</style>
