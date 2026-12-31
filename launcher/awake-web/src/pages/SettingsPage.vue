<script setup lang="ts">
import { computed, nextTick, onMounted, onUnmounted, ref, watch } from 'vue';
import type { Action, LauncherSettings, UpdateState } from '../features/library/model.ts';
import { presetFits } from '../features/library/memory.ts';
import type { MessageKey } from '../i18n/catalogs.ts';
import GpuPicker, { type GpuService } from '../components/GpuPicker.vue';
import Icon, { type IconName } from '../components/Icon.vue';
import JavaPicker, { type JavaService } from '../components/JavaPicker.vue';
import JvmPresetPicker from '../components/JvmPresetPicker.vue';
import MemoryPresets from '../components/MemoryPresets.vue';
import ThemedSelect from '../components/ThemedSelect.vue';
import UpdateActions from '../components/UpdateActions.vue';
import UpdateDetails from '../components/UpdateDetails.vue';
import logoUrl from '../../../../program_info/io.github.awakenginexe.AwakeLauncher_256.png';

const props = defineProps<{
  tab: string; settings: LauncherSettings; updates: UpdateState; busy: boolean; enabled: boolean; totalMemoryMb: number;
  compact: boolean; reducedMotion: boolean; systemMotion: boolean; locale: string;
  t: (key: MessageKey) => string; javaService: JavaService; gpuService: GpuService;
}>();
const emit = defineEmits<{
  (e: 'update:tab', tab: string): void; (e: 'update-pref', key: string, value: unknown): void; (e: 'action', name: Action): void;
  (e: 'download-update', kind: 'setup' | 'portable' | 'release'): void; (e: 'automatic-updates', enabled: boolean): void;
}>();

const tabs: { id: string; label: MessageKey; icon: IconName }[] = [
  { id: 'general', label: 'general', icon: 'settings' }, { id: 'appearance', label: 'appearance', icon: 'appearance' },
  { id: 'java', label: 'javaTab', icon: 'java' }, { id: 'memory', label: 'editorMemory', icon: 'memory' },
  { id: 'graphics', label: 'graphics', icon: 'graphics' }, { id: 'window', label: 'gameWindow', icon: 'window' },
  { id: 'updates', label: 'updatesAbout', icon: 'info' }, { id: 'folders', label: 'foldersTools', icon: 'folder' },
];
const languages = [{ value: 'en', label: 'English' }, { value: 'th', label: 'ภาษาไทย' }, { value: 'zh-CN', label: '简体中文' }, { value: 'zh-TW', label: '繁體中文' }];
const sizes = [[854, 480], [1280, 720], [1600, 900], [1920, 1080]] as const;
const folders: { action: Action; label: MessageKey }[] = [
  { action: 'openRootFolder', label: 'rootFolder' }, { action: 'openInstancesFolder', label: 'instancesFolder' }, { action: 'openModsFolder', label: 'modsFolder' },
  { action: 'openSkinsFolder', label: 'skinsFolder' }, { action: 'openJavaFolder', label: 'javaFolder' }, { action: 'openLogsFolder', label: 'logsFolder' },
];
const title = computed(() => props.t(tabs.find(item => item.id === props.tab)?.label ?? 'general'));
/** The box goes back at once and follows the saved setting, so it never shows a change that was refused. */
function checked(event: Event) {
  const box = event.target as HTMLInputElement, value = box.checked;
  box.checked = !value;
  return value;
}
const number = (event: Event) => Number((event.target as HTMLInputElement).value);
/** Java and graphics ask the native side for data; once opened they stay so that switching back shows no loading state. */
const opened = ref(new Set<string>());
const nav = ref<HTMLElement>();
const pill = ref({ top: 0, height: 0, visible: false });
const observer = new ResizeObserver(measure);
function measure() {
  const active = nav.value?.querySelector<HTMLElement>('.settings-tab-btn[aria-current]');
  if (active) pill.value = { top: active.offsetTop, height: active.offsetHeight, visible: true };
  else pill.value = { top: 0, height: 0, visible: false };
}
watch(() => props.tab, tab => { opened.value.add(tab); void nextTick(measure); }, { immediate: true });
onMounted(() => { if (nav.value) observer.observe(nav.value); measure(); });
onUnmounted(() => observer.disconnect());
function keydown(event: KeyboardEvent) {
  if (!['ArrowDown', 'ArrowUp', 'Home', 'End'].includes(event.key)) return;
  event.preventDefault();
  const items = [...(event.currentTarget as HTMLElement).querySelectorAll<HTMLButtonElement>('button')];
  const index = items.indexOf(document.activeElement as HTMLButtonElement);
  const next = event.key === 'Home' ? 0 : event.key === 'End' ? items.length - 1 : index + (event.key === 'ArrowDown' ? 1 : -1);
  items[(next + items.length) % items.length]?.focus();
}
</script>

<template>
  <div class="settings-page">
    <nav ref="nav" class="settings-nav" :aria-label="t('settings')" @keydown="keydown">
      <h1>{{ t('settings') }}</h1>
      <span class="settings-indicator" aria-hidden="true" :style="{ transform: `translateY(${pill.top}px)`, height: `${pill.height}px`, opacity: pill.visible ? 1 : 0 }"></span>
      <button v-for="item in tabs" :key="item.id" type="button" class="settings-tab-btn" :data-tab="item.id" :aria-current="tab === item.id ? 'page' : undefined" @click="emit('update:tab', item.id)"><Icon :name="item.icon" :size="18" />{{ t(item.label) }}</button>
    </nav>
    <div class="settings-content" :data-active-tab="tab">
      <div class="settings-heading">
        <Transition name="settings-title">
          <h2 :key="tab">{{ title }}</h2>
        </Transition>
      </div>
      <div class="settings-panels">
        <Transition name="settings-panel">
          <div v-if="tab === 'general'" class="settings-panel">
            <div class="setting"><div class="setting-copy"><label for="settings-lang">{{ t('languageLabel') }}</label><p>{{ t('languageHint') }}</p></div><ThemedSelect id="settings-lang" :label="t('languageLabel')" :model-value="locale" :options="languages" @update:model-value="value => emit('update-pref', 'language', value)" /></div>
            <div class="setting"><div class="setting-copy"><label for="close-on-launch">{{ t('closeAfterLaunch') }}</label><p>{{ t('closeAfterLaunchHint') }}</p></div><input id="close-on-launch" type="checkbox" :checked="settings.closeOnLaunch" @change="emit('update-pref', 'closeOnLaunch', checked($event))" /></div>
          </div>
        </Transition>
        <Transition name="settings-panel">
          <div v-if="tab === 'appearance'" class="settings-panel">
            <div class="setting"><div class="setting-copy"><label for="compact-view">{{ t('compact') }}</label><p>{{ t('compactHint') }}</p></div><input id="compact-view" type="checkbox" :checked="compact" @change="emit('update-pref', 'compact', checked($event))" /></div>
            <div class="setting"><div class="setting-copy"><label for="reduce-motion">{{ t('reducedMotion') }}</label><p>{{ systemMotion ? `${t('reducedMotionHint')} ${t('systemMotion')}` : t('reducedMotionHint') }}</p></div><input id="reduce-motion" type="checkbox" :checked="reducedMotion" @change="emit('update-pref', 'reducedMotion', checked($event))" /></div>
          </div>
        </Transition>
        <Transition name="settings-panel">
          <div v-if="opened.has('java')" v-show="tab === 'java'" class="settings-panel">
            <div class="setting-stack">
              <JavaPicker :service="javaService" :t="t" />
              <JvmPresetPicker id="global-jvm-preset" :model-value="settings.jvmPreset" :t="t" @update:model-value="value => emit('update-pref', 'jvmPreset', value)" />
              <div class="field-label"><label for="global-jvm-args">{{ t('jvmArguments') }}</label>
                <textarea id="global-jvm-args" class="field jvm-arguments" rows="3" maxlength="8192" spellcheck="false" :disabled="settings.jvmPreset !== 'custom'" :value="settings.jvmArgs" @change="emit('update-pref', 'jvmArgs', ($event.target as HTMLTextAreaElement).value)"></textarea>
                <p class="hint">{{ t('jvmGlobalHint') }} {{ t('jvmMemoryHint') }}</p>
              </div>
            </div>
          </div>
        </Transition>
        <Transition name="settings-panel">
          <div v-if="tab === 'memory'" class="settings-panel">
            <div class="setting-stack">
              <h3>{{ t('maxRamLabel') }}</h3>
              <MemoryPresets :model-value="settings.maxMem" :total-memory-mb="totalMemoryMb" :t="t" @update:model-value="value => presetFits(value, totalMemoryMb) && emit('update-pref', 'maxMem', value)" />
              <div class="setting-pair">
                <label class="field-label">{{ t('editorMinimumMemory') }}<input id="min-memory" class="field" type="number" min="512" max="16384" step="512" :value="settings.minMem" @change="emit('update-pref', 'minMem', number($event))" /></label>
                <label class="field-label">{{ t('editorMaximumMemory') }}<input id="max-memory" class="field" type="number" min="1024" max="65536" step="512" :value="settings.maxMem" @change="emit('update-pref', 'maxMem', number($event))" /></label>
              </div>
            </div>
          </div>
        </Transition>
        <Transition name="settings-panel">
          <div v-if="opened.has('graphics')" v-show="tab === 'graphics'" class="settings-panel">
            <div class="setting-stack"><GpuPicker :service="gpuService" :t="t" /></div>
          </div>
        </Transition>
        <Transition name="settings-panel">
          <div v-if="tab === 'window'" class="settings-panel">
            <div class="setting-stack">
              <h3 id="window-size">{{ t('windowSizeLabel') }}</h3>
              <div class="segmented window-sizes" role="group" aria-labelledby="window-size"><button v-for="[width, height] in sizes" :key="width" type="button" :aria-pressed="settings.gameWidth === width && settings.gameHeight === height" @click="emit('update-pref', 'gameWidth', width); emit('update-pref', 'gameHeight', height)">{{ width }} × {{ height }}</button></div>
              <div class="setting-pair">
                <label class="field-label">{{ t('editorWidth') }}<input id="game-width" class="field" type="number" min="320" max="7680" :value="settings.gameWidth" @change="emit('update-pref', 'gameWidth', number($event))" /></label>
                <label class="field-label">{{ t('editorHeight') }}<input id="game-height" class="field" type="number" min="240" max="4320" :value="settings.gameHeight" @change="emit('update-pref', 'gameHeight', number($event))" /></label>
              </div>
            </div>
            <div class="setting"><div class="setting-copy"><label for="maximize-game">{{ t('maximizeOnStart') }}</label></div><input id="maximize-game" type="checkbox" :checked="settings.maximizeGame" @change="emit('update-pref', 'maximizeGame', checked($event))" /></div>
          </div>
        </Transition>
        <Transition name="settings-panel">
          <div v-if="tab === 'updates'" class="settings-panel">
            <div class="setting-stack">
              <div class="about-brand"><img :src="logoUrl" width="56" height="56" alt="" /><div><h3>Awake Launcher</h3><p v-if="settings.version" class="secondary">{{ settings.version }}</p></div></div>
              <UpdateDetails :state="updates" :busy="busy" :t="t" @automatic="value => emit('automatic-updates', value)" />
              <div class="setting-actions"><UpdateActions :state="updates" :busy="busy" :t="t" @check="emit('action', 'checkForUpdates')" @download="kind => emit('download-update', kind)" /></div>
              <button type="button" class="button button-quiet report-bug" :disabled="!enabled" @click="emit('action', 'reportBug')"><Icon name="bug" :size="16" />{{ t('reportBug') }}</button>
            </div>
          </div>
        </Transition>
        <Transition name="settings-panel">
          <div v-if="tab === 'folders'" class="settings-panel">
            <ul class="folder-grid"><li v-for="folder in folders" :key="folder.action"><button type="button" class="folder-button" :data-action="folder.action" :disabled="!enabled" @click="emit('action', folder.action)"><Icon name="folder" :size="18" />{{ t(folder.label) }}</button></li></ul>
            <div class="setting"><div class="setting-copy"><strong>{{ t('launcherLog') }}</strong><p>{{ t('launcherLogHint') }}</p></div><button type="button" class="button" data-action="logs" :disabled="!enabled" @click="emit('action', 'logs')">{{ t('open') }}</button></div>
            <div class="setting"><div class="setting-copy"><strong>{{ t('clearMetadata') }}</strong><p>{{ t('clearMetadataHint') }}</p></div><button type="button" class="button" data-action="clearMetadata" :disabled="!enabled" @click="emit('action', 'clearMetadata')">{{ t('editorClear') }}</button></div>
          </div>
        </Transition>
      </div>
    </div>
  </div>
</template>

<style scoped>
.settings-page { display: grid; grid-template-columns: 200px minmax(0, 1fr); gap: 48px; padding: 24px var(--page-gutter-end) 40px var(--page-gutter); }
.settings-nav { position: sticky; top: 24px; align-self: start; display: grid; gap: 2px; }
.settings-nav > h1 { margin-bottom: 16px; }
.settings-indicator { position: absolute; top: 0; left: -12px; right: 0; z-index: 0; border: 1px solid rgba(255, 255, 255, .06); border-radius: var(--radius-control); background: var(--raised); box-shadow: 0 2px 10px rgba(0, 0, 0, .2); pointer-events: none; transition: transform 340ms var(--ease-liquid), height 340ms var(--ease-liquid), opacity var(--motion-fast); }
.settings-indicator::before { content: ''; position: absolute; left: 2px; top: 50%; width: 3px; height: 18px; border-radius: 99px; background: var(--accent); box-shadow: 0 0 10px rgba(61, 180, 255, .5); transform: translateY(-50%); }
.settings-tab-btn { position: relative; z-index: 1; display: flex; align-items: center; gap: 12px; min-height: 38px; margin-left: -12px; padding: 5px 12px; border-radius: var(--radius-control); color: var(--text-secondary); text-align: left; transition: background-color var(--motion), color var(--motion), transform var(--motion-fast); }
.settings-tab-btn:hover { background: rgba(255, 255, 255, .04); color: var(--text); }
.settings-tab-btn:active { transform: scale(.98); }
.settings-tab-btn[aria-current] { color: var(--text); font-weight: 500; }
.settings-tab-btn:focus-visible { outline-offset: -2px; }
.settings-content { max-width: 720px; padding-top: 8px; }
.settings-heading { position: relative; margin-bottom: 12px; }
.settings-heading > h2 { margin: 0; }
.settings-panels { position: relative; }
.settings-panel { width: 100%; }
.setting { display: flex; align-items: center; justify-content: space-between; gap: 32px; min-height: 64px; padding: 14px 0; }
.setting + .setting, .setting-stack + .setting { border-top: 1px solid var(--hairline); }
.setting-copy { min-width: 0; }
.setting-copy > label, .setting-copy > strong { display: block; font-weight: 500; }
.setting-copy > p { color: var(--text-secondary); font-size: 13px; }
.setting > :deep(.select-trigger) { width: 200px; flex-shrink: 0; }
.setting-stack { display: grid; gap: 20px; padding: 8px 0 20px; }
.setting-pair { display: flex; gap: 14px; }
.window-sizes { justify-self: start; }
.window-sizes > button { padding: 4px 14px; }
.jvm-arguments { font: 13px/1.6 Consolas, 'Cascadia Mono', monospace; }
.about-brand { display: flex; align-items: center; gap: 16px; }
.setting-actions { display: flex; flex-wrap: wrap; gap: 10px; }
.setting-actions > :deep(.button-quiet) { order: 3; }
.report-bug { justify-self: start; margin-left: -14px; }
.folder-grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(210px, 1fr)); gap: 8px; margin-bottom: 20px; padding-top: 4px; }
.folder-button { display: flex; align-items: center; gap: 12px; width: 100%; min-height: 48px; padding: 6px 14px; border-radius: var(--radius-control); background: var(--surface); text-align: left; transition: background-color var(--motion), transform var(--motion-fast); }
.folder-button:hover:not(:disabled) { background: var(--raised); }
.folder-button:active:not(:disabled) { transform: scale(.98); }
.folder-button > svg { color: var(--text-secondary); }
.settings-title-enter-active { position: relative; z-index: 2; animation: awake-panel-in 260ms var(--ease-liquid); }
.settings-title-leave-active { position: absolute; top: 0; left: 0; right: 0; z-index: 1; pointer-events: none; animation: awake-panel-out 150ms var(--ease-out-soft) forwards; }
.settings-panel-enter-active { position: relative; z-index: 2; animation: awake-panel-in 300ms var(--ease-liquid); }
.settings-panel-leave-active { position: absolute; top: 0; left: 0; right: 0; z-index: 1; pointer-events: none; animation: awake-panel-out 180ms var(--ease-out-soft) forwards; }
@media (max-width: 1100px) { .settings-page { grid-template-columns: 172px minmax(0, 1fr); gap: 28px; } }
</style>
