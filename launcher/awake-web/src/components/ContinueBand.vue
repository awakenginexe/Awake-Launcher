<script setup lang="ts">
import { computed } from 'vue';
import type { Instance } from '../features/library/model.ts';
import { formatLastPlayed, formatLastPlayedDay } from '../features/library/playtime.ts';
import type { Locale, MessageKey } from '../i18n/catalogs.ts';
import CoverArt from './CoverArt.vue';
import Icon from './Icon.vue';

const props = defineProps<{ instance: Instance; locale: Locale; enabled: boolean; t: (key: MessageKey) => string }>();
const emit = defineEmits<{ (event: 'open'): void; (event: 'play'): void; (event: 'stop'): void }>();
const played = computed(() => {
  const when = formatLastPlayedDay(props.instance.lastLaunch, props.locale);
  return when ? props.t('playedWhen').replace('{when}', when) : '';
});
</script>

<template>
  <section class="continue" :aria-label="t('continuePlaying')">
    <CoverArt :instance="instance" sizes="100vw" eager />
    <div class="continue-copy">
      <p class="continue-label" :class="{ 'is-running': instance.running }">{{ t(instance.running ? 'nowPlaying' : 'continuePlaying') }}</p>
      <h2 :title="instance.name">{{ instance.name }}</h2>
      <p class="continue-meta"><span>{{ [instance.minecraftVersion, instance.loader].filter(Boolean).join(' · ') }}</span><span v-if="!instance.running" :title="formatLastPlayed(instance.lastLaunch, locale) ?? undefined">{{ played }}</span></p>
      <div class="continue-actions">
        <button v-if="instance.running" type="button" class="button button-stop button-large continue-play is-stop" :disabled="!enabled" @click="emit('stop')"><Icon name="stop" />{{ t('kill') }}</button>
        <button v-else type="button" class="button button-primary button-large continue-play" :disabled="!enabled" @click="emit('play')"><Icon name="play" />{{ t('play') }}</button>
        <button type="button" class="button button-large continue-open" @click="emit('open')">{{ t('openInstance') }}</button>
      </div>
    </div>
  </section>
</template>

<style scoped>
.continue { position: relative; height: 248px; overflow: hidden; border: 1px solid var(--hairline); border-radius: var(--radius-card); background: var(--raised); transition: border-color 340ms var(--ease-liquid), box-shadow 360ms var(--ease-liquid); }
.continue:hover { border-color: rgba(255, 255, 255, .13); box-shadow: 0 14px 34px rgba(0, 0, 0, .32); }
.continue :deep(.cover-image) { position: absolute; inset: 0; object-position: 50% 45%; transition: transform 640ms var(--ease-liquid); }
.continue:hover :deep(.cover-image) { transform: scale(1.035); }
/* The scrim is the one gradient in the app: it keeps the text readable over any artwork. */
.continue-copy { position: absolute; inset: 0; display: flex; flex-direction: column; justify-content: flex-end; align-items: flex-start; padding: 24px 28px; background: linear-gradient(90deg, rgba(11, 12, 14, .94), rgba(11, 12, 14, .88) 20%, rgba(11, 12, 14, .7) 38%, rgba(11, 12, 14, .42) 54%, rgba(11, 12, 14, .18) 68%, rgba(11, 12, 14, .05) 80%, rgba(11, 12, 14, 0) 90%) 0 0 / min(100%, 1300px) 100% no-repeat; }
.continue-label { color: var(--text-secondary); font-size: 13px; }
.continue-label.is-running { color: var(--running); }
h2 { display: -webkit-box; max-width: min(520px, 58%); margin-top: 2px; overflow: hidden; font-size: 28px; -webkit-box-orient: vertical; -webkit-line-clamp: 2; }
.continue-meta { display: flex; flex-wrap: wrap; gap: 0 16px; margin-top: 4px; color: var(--text-secondary); }
.continue-actions { display: flex; gap: 10px; margin-top: 18px; }
.continue-play { min-width: 124px; }
.continue-open { background: rgba(255, 255, 255, .1); }
.continue-open:hover:not(:disabled) { background: rgba(255, 255, 255, .16); }
@media (min-width: 1700px) and (min-height: 900px) { .continue { height: 280px; } }
@media (max-height: 760px) { .continue { height: 212px; } .continue-copy { padding: 20px 24px; } }
@media (max-height: 640px) {
  .continue { height: 132px; }
  .continue-copy { padding: 14px 20px; }
  .continue-label { display: none; }
  h2 { font-size: 20px; -webkit-line-clamp: 1; }
  .continue-meta { margin-top: 0; font-size: 13px; }
  .continue-actions { margin-top: 10px; }
  .continue-actions .button { min-height: 34px; padding: 4px 16px; font-size: 14px; }
}
@media (forced-colors: active) { .continue-copy { forced-color-adjust: none; } }
</style>
