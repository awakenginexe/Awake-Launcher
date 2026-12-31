<script setup lang="ts">
import { computed, ref } from 'vue';
import type { Instance } from '../features/library/model.ts';
import { formatLastPlayedDay, formatPlaytimeShort } from '../features/library/playtime.ts';
import type { Locale, MessageKey } from '../i18n/catalogs.ts';
import type { ModService } from '../bridge/mods.ts';
import type { CatalogResult } from '../bridge/catalog.ts';
import type { JavaService } from '../components/JavaPicker.vue';
import type { PackService } from '../components/PackVersionPicker.vue';
import type { MenuAnchor } from '../components/ActionMenu.vue';
import CoverArt from '../components/CoverArt.vue';
import Icon from '../components/Icon.vue';
import InstanceEditor from '../components/InstanceEditor.vue';
import InstanceIcon from '../components/InstanceIcon.vue';
import InstanceStatus from '../components/InstanceStatus.vue';

const props = defineProps<{
  instance: Instance; initialSection: string; change: { id: string; section: string } | null; locale: Locale; busy: boolean; enabled: boolean; totalMemoryMb: number;
  t: (key: MessageKey) => string;
  details: (id: string, section: string) => Promise<unknown>;
  command: (id: string, command: string, payload?: unknown) => Promise<unknown>;
  minecraftVersions: () => Promise<CatalogResult>;
  javaService: JavaService; modService: ModService; packService: PackService;
  coverService: { browse: (id: string) => Promise<unknown>; reset: (id: string) => Promise<unknown> };
}>();
const emit = defineEmits<{ (event: 'back'): void; (event: 'play'): void; (event: 'stop'): void; (event: 'folder'): void; (event: 'menu', anchor: MenuAnchor, invoker: HTMLElement): void }>();

const editor = ref<InstanceType<typeof InstanceEditor>>();
const coverBusy = ref(false);
const coverError = ref('');
const playable = computed(() => props.instance.canLaunch && !props.instance.broken);
const facts = computed(() => {
  const { minecraftVersion, loader, loaderVersion, lastLaunch, totalTimePlayed, running } = props.instance;
  const day = formatLastPlayedDay(lastLaunch, props.locale);
  return [
    minecraftVersion && `${props.t('minecraft')} ${minecraftVersion}`, [loader, loaderVersion].filter(Boolean).join(' '),
    !running && day && props.t('playedWhen').replace('{when}', day), totalTimePlayed && formatPlaytimeShort(totalTimePlayed, props.locale),
  ].filter(Boolean) as string[];
});
const hint = computed(() => props.instance.managerShared ? props.t('managerSharedHint') : props.instance.managerLinked ? props.t('managerWorkspaceHint') : props.instance.broken ? props.t('brokenHint') : '');

async function changeCover(reset: boolean) {
  if (coverBusy.value) return;
  coverBusy.value = true; coverError.value = '';
  try { await (reset ? props.coverService.reset : props.coverService.browse)(props.instance.id); }
  catch (reason) { coverError.value = reason instanceof Error ? reason.message : String(reason); }
  finally { coverBusy.value = false; }
}
function openMenu(event: MouseEvent) {
  const button = event.currentTarget as HTMLElement;
  const bounds = button.getBoundingClientRect();
  emit('menu', { x: bounds.left, y: bounds.bottom + 4, top: bounds.top - 4 }, button);
}
defineExpose({
  leave: (proceed: () => void) => editor.value ? editor.value.leave(() => { editor.value?.suspend(); proceed(); }) : proceed(),
  idle: () => editor.value?.idle() ?? true,
  show: (section: string) => editor.value?.show(section),
});
</script>

<template>
  <div class="instance-page" :data-id="instance.id">
    <header class="hero">
      <CoverArt class="hero-image" :instance="instance" sizes="100vw" eager />
      <div class="hero-scrim"></div>
      <button type="button" class="hero-button back-button" @click="emit('back')"><Icon name="back" :size="16" />{{ t('library') }}</button>
      <div class="hero-cover">
        <button v-if="instance.customCover" type="button" class="hero-button reset-cover" :disabled="coverBusy" @click="changeCover(true)"><Icon name="undo" :size="15" />{{ t('resetCover') }}</button>
        <button type="button" class="hero-button change-cover" :disabled="coverBusy" @click="changeCover(false)"><Icon name="image" :size="15" />{{ t('changeCover') }}</button>
      </div>
      <div class="hero-body">
        <InstanceIcon :url="instance.iconUrl" :name="instance.name" :size="64" />
        <div class="hero-copy">
          <h1 :title="instance.name">{{ instance.name }}</h1>
          <p class="hero-meta"><InstanceStatus :instance="instance" :t="t" /><span v-for="fact in facts" :key="fact">{{ fact }}</span></p>
        </div>
        <div class="hero-actions">
          <button v-if="instance.running" id="play" type="button" class="button button-stop button-large is-stop" :disabled="!enabled" @click="emit('stop')"><Icon name="stop" />{{ t('kill') }}</button>
          <button v-else id="play" type="button" class="button button-primary button-large" :disabled="!enabled || !playable" @click="emit('play')"><Icon name="play" />{{ t('play') }}</button>
          <button type="button" class="button button-large hero-square instance-folder" :disabled="!enabled" :aria-label="t('folder')" :title="t('folder')" @click="emit('folder')"><Icon name="folder" /></button>
          <button type="button" class="button button-large hero-square instance-more" :disabled="!enabled" aria-haspopup="menu" :aria-label="t('more')" :title="t('more')" @click="openMenu"><Icon name="more" /></button>
        </div>
      </div>
    </header>
    <div class="instance-body">
      <p v-if="coverError" class="error-text cover-error" role="alert">{{ coverError }}</p>
      <p v-if="hint" class="instance-hint secondary"><Icon name="info" :size="16" />{{ hint }}</p>
      <InstanceEditor ref="editor" :instance="instance" :initial-section="initialSection" :change="change" :busy="busy" :locale="locale" :total-memory-mb="totalMemoryMb" :t="t" :details="details" :command="command" :minecraft-versions="minecraftVersions" :java-service="javaService" :mod-service="modService" :pack-service="packService" />
    </div>
  </div>
</template>

<style scoped>
.hero { position: relative; display: flex; flex-direction: column; justify-content: flex-end; height: clamp(176px, 36vh, 340px); overflow: hidden; background: var(--surface); }
.hero-image { position: absolute; inset: 0; object-position: 50% 45%; animation: hero-settle 420ms var(--ease-liquid); }
@keyframes hero-settle { from { transform: scale(1.045); } to { transform: none; } }
.hero-scrim { position: absolute; inset: 0; background: linear-gradient(0deg, var(--background), rgba(15, 17, 19, .82) 32%, rgba(15, 17, 19, .12) 78%); }
.hero-button { position: absolute; top: 16px; display: inline-flex; align-items: center; gap: 8px; min-height: 34px; padding: 4px 12px; border-radius: var(--radius-control); background: var(--over-art); font-weight: 500; transition: background-color var(--motion), transform var(--motion-fast), opacity var(--motion); }
.hero-button:hover:not(:disabled) { background: #000; }
.hero-button:active:not(:disabled) { transform: scale(.96); }
.hero-button:disabled { opacity: .5; }
.back-button { left: calc(var(--page-gutter) - 4px); }
.hero-cover { position: absolute; top: 16px; right: var(--page-gutter-end); display: flex; gap: 8px; }
.hero-cover > .hero-button { position: static; }
.hero-body { position: relative; display: flex; align-items: flex-end; gap: 18px; padding: 0 var(--page-gutter-end) 20px var(--page-gutter); animation: awake-page-in 340ms var(--ease-liquid); }
.hero-copy { flex: 1; min-width: 0; }
.hero-copy > h1 { display: -webkit-box; overflow: hidden; -webkit-box-orient: vertical; -webkit-line-clamp: 2; }
.hero-meta { display: flex; flex-wrap: wrap; align-items: center; gap: 2px 16px; margin-top: 4px; color: var(--text-secondary); }
.hero-actions { display: flex; gap: 8px; }
.hero-actions > #play { min-width: 128px; }
.hero-square { width: 44px; padding: 0; }
.instance-body { padding: 20px var(--page-gutter-end) 0 var(--page-gutter); animation: awake-panel-in 380ms var(--ease-liquid); }
.instance-hint { display: flex; align-items: center; gap: 10px; margin-bottom: 20px; }
.cover-error { margin-bottom: 16px; }
@media (max-width: 1100px), (max-height: 640px) {
  .hero-body { gap: 14px; padding-bottom: 14px; }
  .hero-body > .instance-icon { width: 48px; height: 48px; }
  .hero-copy > h1 { font-size: 20px; }
  .hero-actions > .button { min-height: 38px; font-size: 14px; }
  .hero-actions > #play { min-width: 104px; }
  .hero-square { width: 38px; }
}
@media (forced-colors: active) { .hero-scrim { display: none; } .hero-copy { forced-color-adjust: none; background: rgba(11, 12, 14, .84); } }
</style>
