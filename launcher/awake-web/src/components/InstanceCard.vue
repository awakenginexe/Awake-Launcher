<script setup lang="ts">
import { computed } from 'vue';
import type { Instance, SortMode } from '../features/library/model.ts';
import { formatLastPlayedDay, formatPlaytimeShort } from '../features/library/playtime.ts';
import type { Locale, MessageKey } from '../i18n/catalogs.ts';
import CoverArt from './CoverArt.vue';
import Icon from './Icon.vue';
import InstanceIcon from './InstanceIcon.vue';
import InstanceStatus from './InstanceStatus.vue';

const props = defineProps<{ instance: Instance; sort: SortMode; locale: Locale; tabbable: boolean; deferred?: boolean; t: (key: MessageKey) => string }>();
const emit = defineEmits<{
  (event: 'open'): void; (event: 'play'): void; (event: 'stop'): void; (event: 'pin'): void; (event: 'menu', button: HTMLElement): void; (event: 'reveal'): void;
}>();
const tabindex = computed(() => props.tabbable ? 0 : -1);
// The extra fact is the one the library is sorted by; otherwise the version and loader say enough.
const meta = computed(() => [
  props.instance.minecraftVersion, props.instance.loader,
  props.sort === 'LastLaunch' ? formatLastPlayedDay(props.instance.lastLaunch, props.locale)
    : props.sort === 'TotalTimePlayed' && props.instance.totalTimePlayed ? formatPlaytimeShort(props.instance.totalTimePlayed, props.locale) : '',
].filter(Boolean).join(' · '));
</script>

<template>
  <li class="instance-item instance-card" :data-id="instance.id" :class="{ 'is-running': instance.running, 'is-broken': instance.broken, 'is-pinned': instance.pinned }">
    <button type="button" class="instance-select" :tabindex="tabindex" @focus="deferred && emit('reveal')" @click="emit('open')">
      <span v-if="deferred" class="icon-placeholder" aria-hidden="true"></span>
      <InstanceIcon v-else :url="instance.iconUrl" :name="instance.name" :size="32" />
      <span class="card-copy"><span class="instance-name" :title="instance.name">{{ instance.name }}</span><span class="instance-meta">{{ meta }}</span></span>
    </button>
    <div class="card-art">
      <CoverArt v-if="!deferred" :instance="instance" sizes="320px" :icon-size="56" />
      <InstanceStatus v-if="instance.running || instance.broken || !instance.canLaunch" class="card-status" :instance="instance" :t="t" />
      <div class="card-tools">
        <button type="button" class="art-button card-more" :tabindex="tabindex" aria-haspopup="menu" :aria-label="`${t('more')}: ${instance.name}`" :title="t('more')" @focus="deferred && emit('reveal')" @click="emit('menu', $event.currentTarget as HTMLElement)"><Icon v-if="!deferred" name="more" :size="14" /></button>
        <button type="button" class="art-button pin-toggle" :tabindex="tabindex" :aria-pressed="instance.pinned" :aria-label="`${t(instance.pinned ? 'unpin' : 'pin')}: ${instance.name}`" :title="t(instance.pinned ? 'unpin' : 'pin')" @focus="deferred && emit('reveal')" @click="emit('pin')"><Icon v-if="!deferred" name="pin" :size="14" /></button>
      </div>
      <button v-if="instance.running" type="button" class="art-button card-play is-stop" :tabindex="tabindex" :aria-label="`${t('kill')}: ${instance.name}`" :title="t('kill')" @focus="deferred && emit('reveal')" @click="emit('stop')"><Icon v-if="!deferred" name="stop" :size="16" /></button>
      <button v-else-if="instance.canLaunch && !instance.broken" type="button" class="art-button card-play" :tabindex="tabindex" :aria-label="`${t('play')}: ${instance.name}`" :title="t('play')" @focus="deferred && emit('reveal')" @click="emit('play')"><Icon v-if="!deferred" name="play" :size="16" /></button>
    </div>
  </li>
</template>

<style scoped>
/* The name button comes first in the document, so keyboard and screen reader order starts with the instance and not with its tools. */
.instance-card { position: relative; display: flex; flex-direction: column-reverse; justify-content: flex-end; padding: 8px; border: 1px solid transparent; border-radius: 14px; transition: background-color 300ms var(--ease-liquid), border-color 300ms var(--ease-liquid), transform 360ms var(--ease-liquid), box-shadow 360ms var(--ease-liquid); }
.instance-card:hover, .instance-card:focus-within { background: var(--surface); border-color: rgba(255, 255, 255, .08); transform: translateY(-3px); box-shadow: 0 12px 28px rgba(0, 0, 0, .32); }
.instance-card:active { transform: translateY(-1px) scale(.985); }
.instance-select { display: flex; align-items: flex-start; gap: 10px; width: 100%; padding: 10px 2px 4px; text-align: left; }
.instance-select::after { content: ''; position: absolute; inset: 0; border-radius: inherit; }
.instance-select:focus-visible { outline: none; }
.instance-select:focus-visible::after { border-radius: 14px; outline: var(--focus-ring); outline-offset: -2px; }
.instance-select > .instance-icon { margin-top: 2px; }
.icon-placeholder { width: 32px; height: 32px; flex: none; margin-top: 2px; }
.card-copy { min-width: 0; flex: 1; }
.instance-name { display: -webkit-box; overflow: hidden; -webkit-box-orient: vertical; -webkit-line-clamp: 2; font-weight: 500; line-height: 1.45; overflow-wrap: anywhere; }
.instance-meta { display: block; overflow: hidden; color: var(--text-secondary); font-size: 12px; text-overflow: ellipsis; white-space: nowrap; }
.card-art { position: relative; aspect-ratio: 16 / 9; overflow: hidden; border-radius: var(--radius-card); background: var(--raised); }
.card-art :deep(.cover-image) { transition: transform 560ms var(--ease-liquid); }
.instance-card:hover .card-art :deep(.cover-image), .instance-card:focus-within .card-art :deep(.cover-image) { transform: scale(1.06); }
.is-broken .card-art :deep(.cover-image) { filter: grayscale(1); opacity: .45; }
.card-status { position: absolute; top: 8px; left: 8px; background: var(--over-art); }
.card-tools { position: absolute; top: 8px; right: 8px; display: flex; gap: 6px; }
.art-button { position: relative; z-index: 1; display: grid; place-items: center; width: 30px; height: 30px; border-radius: var(--radius-control); background: var(--over-art); color: var(--text); opacity: 0; transform: translateY(4px) scale(.92); transition: opacity 280ms var(--ease-liquid), transform 280ms var(--ease-liquid), background-color var(--motion-fast), box-shadow var(--motion); }
.instance-card:hover .card-tools .art-button:nth-child(2) { transition-delay: 30ms; }
.art-button:hover { background: #000; transform: scale(1.06); }
.art-button:active { transform: scale(.93); }
.instance-card:hover .art-button, .instance-card:focus-within .art-button, .art-button.is-stop, .is-pinned .pin-toggle { opacity: 1; transform: none; }
.pin-toggle { color: var(--text-secondary); }
.pin-toggle[aria-pressed='true'] { color: var(--text); }
.card-play { position: absolute; right: 8px; bottom: 8px; width: 40px; height: 40px; background: var(--accent); color: var(--accent-ink); transform: translateY(12px) scale(.86); transition: opacity 320ms var(--ease-liquid), transform 320ms var(--ease-liquid), background-color var(--motion-fast), box-shadow var(--motion); }
.card-play:hover { background: var(--accent-hover); box-shadow: 0 6px 20px rgba(61, 180, 255, .42); }
.card-play.is-stop { background: var(--over-art); color: var(--danger); }
.card-play.is-stop:hover { background: #000; }
</style>
