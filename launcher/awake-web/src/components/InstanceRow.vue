<script setup lang="ts">
import { computed } from 'vue';
import type { Instance } from '../features/library/model.ts';
import { formatLastPlayed, formatLastPlayedDay, formatPlaytimeShort } from '../features/library/playtime.ts';
import type { Locale, MessageKey } from '../i18n/catalogs.ts';
import CoverArt from './CoverArt.vue';
import Icon from './Icon.vue';
import InstanceIcon from './InstanceIcon.vue';
import InstanceStatus from './InstanceStatus.vue';

const props = defineProps<{ instance: Instance; locale: Locale; tabbable: boolean; t: (key: MessageKey) => string }>();
const emit = defineEmits<{
  (event: 'open'): void; (event: 'play'): void; (event: 'stop'): void; (event: 'pin'): void; (event: 'menu', button: HTMLElement): void;
}>();
const tabindex = computed(() => props.tabbable ? 0 : -1);
</script>

<template>
  <li class="instance-item instance-row" :data-id="instance.id" :class="{ 'is-running': instance.running, 'is-pinned': instance.pinned }">
    <span class="row-art"><CoverArt :instance="instance" sizes="80px" /></span>
    <InstanceIcon :url="instance.iconUrl" :name="instance.name" :size="24" />
    <button type="button" class="instance-select" :tabindex="tabindex" :title="instance.name" @click="emit('open')"><span class="instance-name">{{ instance.name }}</span></button>
    <InstanceStatus :instance="instance" :t="t" />
    <span class="cell cell-group">{{ instance.group }}</span>
    <span class="cell cell-version">{{ instance.minecraftVersion }}</span>
    <span class="cell cell-loader">{{ instance.loader }}</span>
    <span class="cell cell-played" :title="formatLastPlayed(instance.lastLaunch, locale) ?? undefined">{{ formatLastPlayedDay(instance.lastLaunch, locale) }}</span>
    <span class="cell cell-time">{{ instance.totalTimePlayed ? formatPlaytimeShort(instance.totalTimePlayed, locale) : '' }}</span>
    <span class="row-tools">
      <button v-if="instance.running" type="button" class="icon-button card-play is-stop" :tabindex="tabindex" :aria-label="`${t('kill')}: ${instance.name}`" :title="t('kill')" @click="emit('stop')"><Icon name="stop" :size="15" /></button>
      <button v-else type="button" class="icon-button card-play" :tabindex="tabindex" :disabled="!instance.canLaunch || instance.broken" :aria-label="`${t('play')}: ${instance.name}`" :title="t('play')" @click="emit('play')"><Icon name="play" :size="15" /></button>
      <button type="button" class="icon-button card-more" :tabindex="tabindex" aria-haspopup="menu" :aria-label="`${t('more')}: ${instance.name}`" :title="t('more')" @click="emit('menu', $event.currentTarget as HTMLElement)"><Icon name="more" :size="14" /></button>
      <button type="button" class="icon-button pin-toggle" :tabindex="tabindex" :aria-pressed="instance.pinned" :aria-label="`${t(instance.pinned ? 'unpin' : 'pin')}: ${instance.name}`" :title="t(instance.pinned ? 'unpin' : 'pin')" @click="emit('pin')"><Icon name="pin" :size="14" /></button>
    </span>
  </li>
</template>

<style scoped>
.instance-row { position: relative; display: flex; align-items: center; gap: 12px; height: 48px; padding: 0 8px; border-radius: var(--radius-control); content-visibility: auto; contain-intrinsic-size: auto 48px; transition: background-color 240ms var(--ease-liquid); }
.instance-row:hover, .instance-row:focus-within { background: var(--surface); }
.row-art { width: 64px; height: 36px; flex-shrink: 0; overflow: hidden; border-radius: 4px; background: var(--raised); }
.row-art :deep(.cover-image) { transition: transform 420ms var(--ease-liquid); }
.instance-row:hover .row-art :deep(.cover-image) { transform: scale(1.08); }
.instance-select { flex: 1; min-width: 0; text-align: left; }
.instance-select::after { content: ''; position: absolute; inset: 0; border-radius: var(--radius-control); }
.instance-select:focus-visible { outline: none; }
.instance-select:focus-visible::after { outline: var(--focus-ring); outline-offset: -2px; }
.instance-name { display: block; overflow: hidden; font-weight: 500; text-overflow: ellipsis; white-space: nowrap; }
.row-tools { position: relative; z-index: 1; display: flex; }
.row-tools .icon-button { width: 34px; height: 34px; transition: background-color var(--motion-fast), color var(--motion-fast), opacity 260ms var(--ease-liquid), transform 260ms var(--ease-liquid); }
.row-tools .icon-button:hover:not(:disabled) { background: var(--hover); }
.pin-toggle, .card-more { opacity: 0; transform: translateX(4px); }
.instance-row:hover .icon-button:not(:disabled), .instance-row:focus-within .icon-button:not(:disabled), .is-pinned .pin-toggle { opacity: 1; transform: none; }
.is-pinned .pin-toggle { color: var(--text); }
.card-play:not(:disabled) { color: var(--text); }
.card-play:hover:not(:disabled) { color: var(--accent); }
.card-play.is-stop { color: var(--danger); }
</style>
