<script setup lang="ts">
import { computed, nextTick, onMounted, onUnmounted, ref, shallowRef, watch } from 'vue';
import type { Instance } from '../features/library/model.ts';
import type { MessageKey } from '../i18n/catalogs.ts';
import { BridgeError } from '../bridge/client.ts';
import LoadingSkeleton from './LoadingSkeleton.vue';
import JavaPicker from './JavaPicker.vue';
import type { JavaService } from './JavaPicker.vue';
import JvmPresetPicker from './JvmPresetPicker.vue';
import MemoryPresets from './MemoryPresets.vue';
import { jvmPresets, type JvmPreset } from '../features/library/jvm.ts';
import ModBrowserModal from './ModBrowserModal.vue';
import AppDialog from './AppDialog.vue';
import Icon from './Icon.vue';
import ThemedSelect from './ThemedSelect.vue';
import { formatLastPlayed, formatPlaytime } from '../features/library/playtime.ts';
import type { Locale } from '../i18n/catalogs.ts';
import type { ModService } from '../bridge/mods.ts';
import PackVersionPicker from './PackVersionPicker.vue';
import PackLinkPicker from './PackLinkPicker.vue';
import type { PackService } from './PackVersionPicker.vue';
import type { InstalledPack } from '../features/library/packUpdates.ts';
import type { CatalogResult, MinecraftVersion } from '../bridge/catalog.ts';

interface Row { id: string; name: string; detail?: string; enabled?: boolean; status?: string }
interface EditorSettings { minMemory: number; maxMemory: number; width: number; height: number; fullscreen: boolean; overrideMemory: boolean; overrideWindow: boolean; jvmArgs: string; jvmPreset: JvmPreset; useGlobalJvmArgs: boolean }
interface JvmConfig { jvmArgs: string; jvmPreset: JvmPreset }
interface Details { ok: boolean; error?: string; field?: string; rows?: Row[]; text?: string; settings?: EditorSettings; running?: boolean; pack?: InstalledPack; jvmConfig?: { local: JvmConfig; global: JvmConfig } }
const props = defineProps<{
  instance: Instance; initialSection?: string; change?: { id: string; section: string } | null; busy: boolean; locale: Locale; totalMemoryMb: number; t: (key: MessageKey) => string;
  details: (id: string, section: string) => Promise<unknown>;
  command: (id: string, command: string, payload?: unknown) => Promise<unknown>;
  minecraftVersions: () => Promise<CatalogResult>;
  javaService: JavaService;
  modService: ModService;
  packService: PackService;
}>();
// A gap in the side list separates the instance's content, its setup and its records.
const allSections: { id: string; label: MessageKey; separated?: boolean }[] = [
  { id: 'overview', label: 'editorOverview' },
  { id: 'mods', label: 'editorMods', separated: true }, { id: 'resourcepacks', label: 'editorResourcePacks' }, { id: 'shaderpacks', label: 'editorShaderPacks' },
  { id: 'worlds', label: 'editorWorlds' }, { id: 'screenshots', label: 'editorScreenshots' },
  { id: 'versions', label: 'editorVersions', separated: true }, { id: 'java', label: 'javaRuntime' }, { id: 'memory', label: 'editorMemory' }, { id: 'settings', label: 'gameWindow' },
  { id: 'log', label: 'editorConsole', separated: true }, { id: 'otherlogs', label: 'editorOtherLogs' }, { id: 'notes', label: 'editorNotes' },
];
// The manager owns everything a linked workspace could change here, which leaves what can be read.
const sections = computed(() => props.instance.managerLinked ? allSections.filter(item => item.id === 'overview' || item.id === 'log') : allSections);
const section = ref(props.initialSection || 'overview');
const data = ref<Details | null>(null);
const loading = ref(false);
const working = ref(false);
const javaRevision = ref(0);
const error = ref('');
const fieldErrors = ref<Record<string, string>>({});
const validationAttempted = ref(false);
const feedback = ref('');
const notes = ref('');
const savedNotes = ref('');
const settings = ref<EditorSettings | null>(null);
const savedSettings = ref('');
let localJvm: JvmConfig | undefined;
const wrap = ref(true);
const filter = ref('');
const pendingRemoval = ref<Row | null>(null);
/** What to do once unsaved changes are saved or discarded. */
const pendingLeave = shallowRef<(() => void) | null>(null);
const showModBrowser = ref(false);
const loaderChoices = ['Vanilla', 'NeoForge', 'Forge', 'Fabric', 'Quilt'];
const gameVersions = ref<MinecraftVersion[]>([]);
const targetMinecraft = ref(props.instance.minecraftVersion);
const targetLoader = ref(props.instance.loader || 'Vanilla');
const showSnapshots = ref(false);
const versionPending = ref(false);
const versionChoices = computed(() => gameVersions.value.filter(item => showSnapshots.value || item.type === 'release' || item.version === targetMinecraft.value));
const versionChanged = computed(() => targetMinecraft.value !== props.instance.minecraftVersion || targetLoader.value !== (props.instance.loader || 'Vanilla'));
const versionLocked = computed(() => disabled.value || versionPending.value || props.instance.running || !gameVersions.value.length);
const root = ref<HTMLElement>();
const nav = ref<HTMLElement>();
const pill = ref({ top: 0, height: 0, visible: false });
const navObserver = new ResizeObserver(measureNav);
function measureNav() {
  const active = nav.value?.querySelector<HTMLElement>('.editor-tab[aria-current]');
  if (active) pill.value = { top: active.offsetTop, height: active.offsetHeight, visible: true };
  else pill.value = { top: 0, height: 0, visible: false };
}
function suspend() { closed = true; ++revision; stopPoll(); }
let revision = 0;
let closed = false;
let poll: ReturnType<typeof setTimeout> | undefined;
const title = computed(() => props.t(allSections.find(item => item.id === section.value)?.label || 'editorOverview'));
const disabled = computed(() => props.busy || working.value || loading.value);
const rows = computed(() => (data.value?.rows || []).filter(row => `${row.name} ${row.detail || ''}`.toLowerCase().includes(filter.value.toLowerCase())));
const fileSection = computed(() => ['mods', 'resourcepacks', 'shaderpacks'].includes(section.value));
const settingsSection = computed(() => ['java', 'memory', 'settings'].includes(section.value));
const dirty = computed(() => section.value === 'notes' ? notes.value !== savedNotes.value : settingsSection.value && JSON.stringify(settings.value) !== savedSettings.value);
const settingsLocked = computed(() => working.value || props.instance.running);
const validationErrors = computed(() => {
  const value = settings.value;
  const errors: Record<string, string> = {};
  if (!value) return errors;
  for (const key of ['minMemory', 'maxMemory', 'width', 'height'] as const) {
    const memory = key.endsWith('Memory');
    if (!value[memory ? 'overrideMemory' : 'overrideWindow']) continue;
    if (!Number.isInteger(value[key]) || value[key] < (memory ? 128 : 320) || value[key] > (memory ? 1048576 : 16384))
      errors[key] = props.t(memory ? 'editorMemoryRange' : 'editorWindowRange');
  }
  if (value.overrideMemory && value.minMemory > value.maxMemory) errors.minMemory = props.t('editorMemoryOrder');
  if (!value.useGlobalJvmArgs) {
    if (!jvmPresets.some(preset => preset.id === value.jvmPreset)) errors.jvmPreset = props.t('editorJvmPresetError');
    if (value.jvmArgs.length > 8192 || value.jvmArgs.includes('\0')) errors.jvmArgs = props.t('editorJvmArgsError');
  }
  return errors;
});
const visibleErrors = computed(() => ({ ...(validationAttempted.value ? validationErrors.value : {}), ...fieldErrors.value }));

async function focusError(field?: string) {
  if (field && Object.keys(settings.value || {}).includes(field)) {
    section.value = ['overrideMemory', 'minMemory', 'maxMemory'].includes(field) ? 'memory'
      : ['jvmArgs', 'jvmPreset', 'useGlobalJvmArgs'].includes(field) ? 'java' : 'settings';
  }
  await nextTick();
  const group = field && Object.keys(settings.value || {}).includes(field) ? root.value?.querySelector<HTMLElement>(`[data-setting="${field}"]`) : null;
  const target = group?.querySelector<HTMLElement>('input:not(:disabled), textarea:not(:disabled), button:not(:disabled)') || group || root.value?.querySelector<HTMLElement>('.editor-error');
  const reducedMotion = document.querySelector('.launcher')?.classList.contains('reduced-motion') || matchMedia('(prefers-reduced-motion: reduce)').matches;
  target?.scrollIntoView({ block: 'center', behavior: reducedMotion ? 'instant' : 'smooth' });
  target?.focus({ preventScroll: true });
}

function stopPoll() { clearTimeout(poll); poll = undefined; }
function schedulePoll() {
  stopPoll();
  if (!closed && section.value === 'log' && document.visibilityState === 'visible' && document.hasFocus()) {
    poll = setTimeout(() => { void load(true); }, 2500);
  }
}
async function load(quiet = false) {
  stopPoll();
  const request = ++revision;
  const activeSection = section.value;
  if (!quiet) { loading.value = true; data.value = null; error.value = ''; fieldErrors.value = {}; validationAttempted.value = false; }
  else if (!data.value) loading.value = true;
  try {
    const result = await props.details(props.instance.id, settingsSection.value ? 'settings' : activeSection) as Details;
    if (closed || request !== revision) return;
    if (!result.ok) throw new Error(result.error || props.t('editorReadError'));
    data.value = result;
    error.value = '';
    if (activeSection === 'notes') notes.value = savedNotes.value = result.text || '';
    if (activeSection === 'versions' && !result.pack && !gameVersions.value.length) void loadGameVersions();
    if (['java', 'memory', 'settings'].includes(activeSection)) {
      settings.value = result.settings ? { ...result.settings } : null;
      localJvm = result.jvmConfig?.local ? { ...result.jvmConfig.local } : undefined;
      savedSettings.value = JSON.stringify(settings.value);
    }
  } catch (reason) {
    if (!closed && request === revision) error.value = reason instanceof Error ? reason.message : String(reason);
  } finally {
    if (!closed && request === revision) { loading.value = false; schedulePoll(); }
  }
}
async function run(name: string, payload?: unknown, refresh = true) {
  if (disabled.value) return false;
  const activeSection = section.value;
  const request = ++revision;
  stopPoll(); working.value = true; error.value = ''; feedback.value = '';
  try {
    const result = await props.command(props.instance.id, name, payload) as Details;
    if (closed || request !== revision) return false;
    if (!result.ok) {
      const message = result.error || props.t('editorActionError');
      const field = result.field;
      if (name === 'saveSettings' && field && Object.keys(settings.value || {}).includes(field)) fieldErrors.value = { [field]: message };
      else error.value = message;
      return false;
    }
    pendingRemoval.value = null;
    feedback.value = name === 'saveNotes' || name === 'saveSettings' ? props.t('editorSaved') : name === 'copyLog' ? props.t('editorConsoleCopied') : '';
    if (refresh && activeSection === section.value) await load(true);
    return !error.value;
  } catch (reason) {
    if (!closed && request === revision) {
      const message = reason instanceof Error ? reason.message : String(reason);
      const field = reason instanceof BridgeError ? reason.field : undefined;
      if (name === 'saveSettings' && field && Object.keys(settings.value || {}).includes(field)) fieldErrors.value = { [field]: message };
      else error.value = message;
    }
    return false;
  } finally {
    if (!closed) {
      working.value = false; schedulePoll();
      if (error.value || Object.keys(fieldErrors.value).length) await focusError(Object.keys(fieldErrors.value)[0]);
    }
  }
}
async function save() {
  if (disabled.value) return false;
  if (!dirty.value) return true;
  if (settingsSection.value) {
    validationAttempted.value = true;
    fieldErrors.value = {};
    const firstError = Object.keys(validationErrors.value)[0];
    if (firstError) { await focusError(firstError); return false; }
    return run('saveSettings', settings.value);
  }
  return run('saveNotes', notes.value);
}
async function saveAndContinue() {
  const proceed = pendingLeave.value;
  pendingLeave.value = null;
  if (await save()) proceed?.();
}
async function loadGameVersions() {
  try {
    const result = await props.minecraftVersions();
    if (!closed) gameVersions.value = result.minecraftVersions;
  } catch (reason) {
    if (!closed) error.value = reason instanceof Error ? reason.message : String(reason);
  }
}
async function changeVersion() {
  if (!await run('setGameVersion', { minecraft: targetMinecraft.value, loader: targetLoader.value }, false)) return;
  versionPending.value = true;
  feedback.value = props.t('editorVersionChanging');
}
function toggleJvmInheritance() {
  const value = settings.value;
  if (!value) return;
  if (value.useGlobalJvmArgs) localJvm = { jvmArgs: value.jvmArgs, jvmPreset: value.jvmPreset };
  const config = value.useGlobalJvmArgs ? data.value?.jvmConfig?.global : localJvm;
  if (config) Object.assign(value, config);
}
/** Runs `proceed` now, or after the user has decided what happens to unsaved changes. */
function leave(proceed: () => void) {
  if (working.value) return;
  if (dirty.value) pendingLeave.value = proceed;
  else proceed();
}
function changeSection(id: string) {
  if (id === section.value) return;
  leave(() => {
    section.value = id; filter.value = ''; pendingRemoval.value = null; feedback.value = ''; void load();
    if ((root.value?.getBoundingClientRect().top ?? 0) < 0) root.value?.scrollIntoView();
  });
}
function discardChanges() {
  const proceed = pendingLeave.value;
  pendingLeave.value = null;
  revert();
  proceed?.();
}
function revert() {
  notes.value = savedNotes.value;
  if (savedSettings.value) settings.value = JSON.parse(savedSettings.value) as EditorSettings | null;
  fieldErrors.value = {}; validationAttempted.value = false; error.value = '';
}
/** False while leaving would interrupt the user: unsaved changes, a running command or the mod browser. */
const idle = () => !dirty.value && !working.value && !showModBrowser.value;
function activity() {
  stopPoll();
  if (section.value !== 'log' || working.value) return;
  ++revision;
  if (document.visibilityState === 'visible' && document.hasFocus()) void load(true);
}
function sectionKeydown(event: KeyboardEvent) {
  if (!['ArrowDown', 'ArrowUp', 'Home', 'End'].includes(event.key)) return;
  event.preventDefault();
  const items = [...(event.currentTarget as HTMLElement).querySelectorAll<HTMLButtonElement>('button')];
  const index = items.indexOf(document.activeElement as HTMLButtonElement);
  const next = event.key === 'Home' ? 0 : event.key === 'End' ? items.length - 1 : index + (event.key === 'ArrowDown' ? 1 : -1);
  items[(next + items.length) % items.length]?.focus();
}
watch(() => props.instance.id, () => { pendingRemoval.value = null; void load(); });
watch(() => [props.instance.minecraftVersion, props.instance.loader], () => {
  targetMinecraft.value = props.instance.minecraftVersion;
  targetLoader.value = props.instance.loader || 'Vanilla';
});
watch(() => props.change, change => {
  if (!change || change.id !== props.instance.id) return;
  // 'versionChange' marks the end of a setGameVersion run; component edits during the run arrive as 'versions'.
  if (change.section === 'versionChange') {
    versionPending.value = false;
    if (feedback.value === props.t('editorVersionChanging')) feedback.value = '';
    if (section.value === 'versions' && !working.value) void load(true);
    return;
  }
  if (change.section === 'java' || !change.section) javaRevision.value++;
  const active = settingsSection.value ? 'settings' : section.value;
  if ((change.section === active || (active === 'overview' && change.section === 'versions') || !change.section) && !working.value && !dirty.value) void load(Boolean(data.value));
});
watch(settings, () => { fieldErrors.value = {}; }, { deep: true });
watch(showModBrowser, value => { if (!value) void load(true); });
watch(section, () => void nextTick(measureNav));
watch(sections, () => void nextTick(measureNav));
onMounted(() => {
  if (nav.value) navObserver.observe(nav.value);
  measureNav();
  document.addEventListener('visibilitychange', activity); window.addEventListener('focus', activity); window.addEventListener('blur', activity);
  void load();
});
onUnmounted(() => {
  closed = true; ++revision; stopPoll(); navObserver.disconnect();
  document.removeEventListener('visibilitychange', activity); window.removeEventListener('focus', activity); window.removeEventListener('blur', activity);
});
defineExpose({ leave, idle, show: changeSection, suspend });
</script>

<template>
  <div ref="root" class="editor">
    <nav ref="nav" class="editor-nav" :aria-label="t('editorSidebarLabel')" @keydown="sectionKeydown">
      <span class="editor-indicator" aria-hidden="true" :style="{ transform: `translateY(${pill.top}px)`, height: `${pill.height}px`, opacity: pill.visible ? 1 : 0 }"></span>
      <button v-for="item in sections" :key="item.id" type="button" class="editor-tab" :class="{ separated: item.separated }" :data-section="item.id" :aria-current="section === item.id ? 'page' : undefined" @click="changeSection(item.id)">{{ t(item.label) }}</button>
    </nav>
    <div class="editor-content" :data-active-section="section" :aria-busy="loading || working">
      <header class="editor-header">
        <h2 :key="section">{{ title }}</h2>
        <span class="editor-feedback" role="status">{{ feedback }}</span>
        <button v-if="section !== 'overview' && !instance.managerLinked" type="button" class="button button-quiet editor-advanced" :disabled="disabled || dirty" :title="t('editorAdvancedHint')" @click="run('openAdvanced', { section }, false)"><Icon name="external" :size="15" />{{ t('editorAdvancedTools') }}</button>
        <button type="button" class="icon-button editor-refresh" :disabled="disabled || dirty" :aria-label="t('refresh')" :title="t('refresh')" @click="fileSection ? run('refreshFiles', { section }) : load(true)"><Icon name="refresh" :size="16" /></button>
      </header>
      <div v-if="error" class="editor-error" role="alert" tabindex="-1"><p>{{ error }}</p><button v-if="!dirty" type="button" class="button" :disabled="disabled" @click="load()">{{ t('retry') }}</button></div>
      <LoadingSkeleton v-if="loading && !data" :label="t('working')" />
      <template v-else-if="data">
        <template v-if="section === 'overview'">
          <dl class="facts">
            <div><dt>{{ t('minecraft') }}</dt><dd>{{ instance.minecraftVersion || '—' }}</dd></div>
            <div><dt>{{ t('loaderLabel') }}</dt><dd>{{ [instance.loader, instance.loaderVersion].filter(Boolean).join(' ') || '—' }}</dd></div>
            <div v-if="data.pack"><dt>{{ t('modpack') }}</dt><dd>{{ [data.pack.name, data.pack.versionName].filter(Boolean).join(' · ') }}</dd></div>
            <div><dt>{{ t('group') }}</dt><dd>{{ instance.group || t('noGroup') }}</dd></div>
            <div><dt>{{ t('lastPlayed') }}</dt><dd>{{ formatLastPlayed(instance.lastLaunch, locale) || t('noRecordedSession') }}</dd></div>
            <div><dt>{{ t('lastSession') }}</dt><dd>{{ instance.lastLaunch ? formatPlaytime(instance.lastTimePlayed, locale) : '—' }}</dd></div>
            <div><dt>{{ t('instanceTotalPlaytime') }}</dt><dd>{{ formatPlaytime(instance.totalTimePlayed, locale) }}</dd></div>
          </dl>
          <template v-if="data.rows?.length"><h3>{{ t('installedComponents') }}</h3><ul class="rows component-rows"><li v-for="row in data.rows" :key="row.id" class="row"><span>{{ row.name }}</span><span class="secondary">{{ row.detail }}</span></li></ul></template>
        </template>
        <template v-else-if="section === 'log'">
          <div class="editor-toolbar"><button type="button" class="button editor-copy-log" :disabled="disabled || !data.text" @click="run('copyLog', undefined, false)"><Icon name="copy" :size="15" />{{ t('editorCopy') }}</button><button type="button" class="button editor-clear-log" :disabled="disabled || !data.text || !data.running" :title="!data.running ? t('editorClearLogHint') : undefined" @click="run('clearLog')"><Icon name="trash" :size="15" />{{ t('editorClear') }}</button><label class="check"><input v-model="wrap" type="checkbox" />{{ t('editorWrapLines') }}</label><span class="tag" :class="{ 'tag-running': data.running }">{{ data.running ? t('running') : t('editorStopped') }}</span></div>
          <template v-if="data.text"><pre class="editor-console" :class="{ 'wrap-lines': wrap }" tabindex="0" :aria-label="t('editorMinecraftConsole')">{{ data.text }}</pre><p class="hint">{{ t('editorConsoleRecent') }}</p></template>
          <p v-else class="editor-empty">{{ t('editorNoConsoleOutput') }}</p>
        </template>
        <template v-else-if="section === 'notes'"><label class="visually-hidden" for="editor-notes">{{ t('editorNotes') }}</label><textarea id="editor-notes" v-model="notes" class="field editor-notes" :disabled="working" :placeholder="t('editorNotesPlaceholder')"></textarea></template>
        <template v-else-if="settingsSection">
          <JavaPicker v-if="section === 'java'" :instance-id="instance.id" :revision="javaRevision" :service="javaService" :t="t" @loaded="Object.keys(visibleErrors).length && focusError(Object.keys(visibleErrors)[0])" />
          <div v-if="settings" class="editor-settings">
            <p v-if="instance.running" class="hint" role="status">{{ t('editorStopGameSettings') }}</p>
            <fieldset v-if="section === 'memory'"><legend class="visually-hidden">{{ t('editorMemory') }}</legend>
              <label class="check" data-setting="overrideMemory" tabindex="-1"><input v-model="settings.overrideMemory" type="checkbox" :disabled="settingsLocked" :aria-invalid="Boolean(visibleErrors.overrideMemory)" :aria-describedby="visibleErrors.overrideMemory ? 'editor-memory-switch-error' : undefined" />{{ t('editorUseInstanceMemory') }}<span v-if="visibleErrors.overrideMemory" id="editor-memory-switch-error" class="error-text" role="alert">{{ visibleErrors.overrideMemory }}</span></label>
              <p v-if="!settings.overrideMemory" class="hint">{{ t('editorGlobalMemory') }}</p>
              <MemoryPresets v-model="settings.maxMemory" :total-memory-mb="totalMemoryMb" :disabled="settingsLocked || !settings.overrideMemory" :t="t" />
              <div class="editor-fields">
                <label class="field-label" data-setting="minMemory" tabindex="-1">{{ t('editorMinimumMemory') }}<input v-model.number="settings.minMemory" class="field" type="number" min="128" max="1048576" :disabled="settingsLocked || !settings.overrideMemory" :aria-invalid="Boolean(visibleErrors.minMemory)" :aria-describedby="visibleErrors.minMemory ? 'editor-min-memory-error' : undefined" /><span v-if="visibleErrors.minMemory" id="editor-min-memory-error" class="error-text" role="alert">{{ visibleErrors.minMemory }}</span></label>
                <label class="field-label" data-setting="maxMemory" tabindex="-1">{{ t('editorMaximumMemory') }}<input v-model.number="settings.maxMemory" class="field" type="number" min="128" max="1048576" :disabled="settingsLocked || !settings.overrideMemory" :aria-invalid="Boolean(visibleErrors.maxMemory)" :aria-describedby="visibleErrors.maxMemory ? 'editor-max-memory-error' : undefined" /><span v-if="visibleErrors.maxMemory" id="editor-max-memory-error" class="error-text" role="alert">{{ visibleErrors.maxMemory }}</span></label>
              </div>
            </fieldset>
            <fieldset v-if="section === 'settings'"><legend class="visually-hidden">{{ t('gameWindow') }}</legend>
              <label class="check" data-setting="overrideWindow" tabindex="-1"><input v-model="settings.overrideWindow" type="checkbox" :disabled="settingsLocked" :aria-invalid="Boolean(visibleErrors.overrideWindow)" />{{ t('editorUseInstanceWindow') }}<span v-if="visibleErrors.overrideWindow" class="error-text" role="alert">{{ visibleErrors.overrideWindow }}</span></label>
              <div class="editor-fields">
                <label class="field-label" data-setting="width" tabindex="-1">{{ t('editorWidth') }}<input v-model.number="settings.width" class="field" type="number" min="320" max="16384" :disabled="settingsLocked || !settings.overrideWindow" :aria-invalid="Boolean(visibleErrors.width)" :aria-describedby="visibleErrors.width ? 'editor-width-error' : undefined" /><span v-if="visibleErrors.width" id="editor-width-error" class="error-text" role="alert">{{ visibleErrors.width }}</span></label>
                <label class="field-label" data-setting="height" tabindex="-1">{{ t('editorHeight') }}<input v-model.number="settings.height" class="field" type="number" min="320" max="16384" :disabled="settingsLocked || !settings.overrideWindow" :aria-invalid="Boolean(visibleErrors.height)" :aria-describedby="visibleErrors.height ? 'editor-height-error' : undefined" /><span v-if="visibleErrors.height" id="editor-height-error" class="error-text" role="alert">{{ visibleErrors.height }}</span></label>
              </div>
              <label class="check" data-setting="fullscreen" tabindex="-1"><input v-model="settings.fullscreen" type="checkbox" :disabled="settingsLocked || !settings.overrideWindow" :aria-invalid="Boolean(visibleErrors.fullscreen)" />{{ t('maximizeOnStart') }}<span v-if="visibleErrors.fullscreen" class="error-text" role="alert">{{ visibleErrors.fullscreen }}</span></label>
            </fieldset>
            <fieldset v-if="section === 'java'"><legend class="visually-hidden">{{ t('jvmArguments') }}</legend>
              <label class="check" data-setting="useGlobalJvmArgs" tabindex="-1"><input v-model="settings.useGlobalJvmArgs" type="checkbox" :disabled="settingsLocked" @change="toggleJvmInheritance" />{{ t('jvmUseGlobal') }}<span v-if="visibleErrors.useGlobalJvmArgs" class="error-text" role="alert">{{ visibleErrors.useGlobalJvmArgs }}</span></label>
              <div data-setting="jvmPreset" tabindex="-1"><JvmPresetPicker id="instance-jvm-preset" v-model="settings.jvmPreset" :disabled="settingsLocked || settings.useGlobalJvmArgs" :t="t" /><p v-if="visibleErrors.jvmPreset" class="error-text" role="alert">{{ visibleErrors.jvmPreset }}</p></div>
              <div class="field-label" data-setting="jvmArgs" tabindex="-1"><label for="instance-jvm-args">{{ t('jvmArguments') }}</label>
                <textarea id="instance-jvm-args" v-model="settings.jvmArgs" class="field jvm-arguments" rows="3" maxlength="8192" spellcheck="false" :disabled="settingsLocked || settings.useGlobalJvmArgs || settings.jvmPreset !== 'custom'" :aria-invalid="Boolean(visibleErrors.jvmArgs)" :aria-describedby="visibleErrors.jvmArgs ? 'editor-jvm-args-error' : undefined" />
                <p v-if="visibleErrors.jvmArgs" id="editor-jvm-args-error" class="error-text" role="alert">{{ visibleErrors.jvmArgs }}</p>
              </div>
              <p class="hint">{{ t('jvmInstanceHint') }} {{ t('jvmMemoryHint') }}</p>
            </fieldset>
          </div><p v-else class="editor-empty">{{ t('editorSettingsUnavailable') }}</p>
        </template>
        <template v-else>
          <PackVersionPicker v-if="section === 'versions' && data.pack" :id="instance.id" :pack="data.pack" :running="instance.running" :service="packService" :t="t" />
          <PackLinkPicker v-if="section === 'versions' && (!data.pack || data.pack.requiresLink)" :id="instance.id" :pack="data.pack" :running="instance.running" :busy="disabled" :service="packService" :t="t" @linked="load()" />
          <fieldset v-if="section === 'versions' && !data.pack" class="editor-block editor-game-version"><legend>{{ t('editorGameVersion') }}</legend>
            <div class="editor-fields">
              <div class="field-label"><label for="editor-minecraft">{{ t('versionLabel') }}</label><ThemedSelect id="editor-minecraft" v-model="targetMinecraft" :label="t('versionLabel')" :placeholder="targetMinecraft || t('working')" :options="versionChoices.map(item => ({ value: item.version, label: item.version }))" :disabled="versionLocked" /></div>
              <div class="field-label"><label for="editor-loader">{{ t('loaderLabel') }}</label><ThemedSelect id="editor-loader" v-model="targetLoader" :label="t('loaderLabel')" :options="loaderChoices.map(loader => ({ value: loader, label: loader }))" :disabled="versionLocked" /></div>
              <button type="button" class="button button-primary editor-change-version" :disabled="versionLocked || !versionChanged" @click="changeVersion">{{ t(versionPending ? 'editorVersionChanging' : 'editorChangeVersion') }}</button>
            </div>
            <label class="check"><input v-model="showSnapshots" type="checkbox" :disabled="versionLocked" />{{ t('snapshots') }}</label>
            <p class="hint">{{ instance.running ? t('editorStopGameVersion') : t('editorGameVersionHint') }}</p>
          </fieldset>
          <div class="editor-toolbar">
            <h3 v-if="section === 'versions'">{{ t('installedComponents') }}</h3>
            <label v-else-if="data.rows?.length" class="search-field editor-filter"><span class="visually-hidden">{{ t('editorSearchAria').replace('{section}', title) }}</span><Icon name="search" :size="16" /><input v-model="filter" class="field" type="search" :placeholder="t('editorSearchPlaceholder').replace('{section}', title.toLowerCase())" /></label>
            <button v-if="section === 'mods'" type="button" class="button editor-download-mods" :disabled="disabled || instance.running" @click="showModBrowser = true"><Icon name="download" :size="15" />{{ t('editorDownloadMods') }}</button>
            <button v-if="fileSection" type="button" class="button editor-add-files" :disabled="disabled || instance.running" @click="run('addFiles', { section })"><Icon name="import" :size="15" />{{ t('editorImportFiles') }}</button>
            <button v-if="section === 'worlds'" type="button" class="button editor-servers" :disabled="disabled" @click="run('openAdvanced', { section: 'servers' }, false)">{{ t('editorManageServers') }}</button>
            <button v-if="section !== 'versions'" type="button" class="button editor-open-folder" :disabled="disabled" @click="run('openFolder', { section }, false)"><Icon name="folder" :size="15" />{{ t('folder') }}</button>
          </div>
          <div v-if="pendingRemoval" class="editor-remove-confirm" role="alert"><p>{{ t('editorRemoveConfirm').replace('{name}', pendingRemoval.name) }}</p><button type="button" class="button" :disabled="disabled" @click="pendingRemoval = null">{{ t('cancel') }}</button><button type="button" class="button button-danger" :disabled="disabled" @click="run('removeFile', { section, id: pendingRemoval.id })">{{ t('editorRemoveFile') }}</button></div>
          <ul v-if="rows.length" class="rows editor-file-list"><li v-for="row in rows" :key="row.id" class="row editor-file-row" :class="{ 'is-disabled': row.enabled === false }"><input v-if="section === 'mods' && typeof row.enabled === 'boolean'" type="checkbox" :checked="row.enabled" :disabled="disabled" :aria-label="t('editorEnableMod').replace('{name}', row.name)" @change="run('toggleMod', { id: row.id, enabled: ($event.target as HTMLInputElement).checked })" /><div class="row-copy"><strong>{{ row.name }}</strong><p v-if="row.detail">{{ row.detail }}</p></div><span v-if="row.enabled === false || (typeof row.enabled !== 'boolean' && row.status)" class="tag">{{ row.enabled === false ? t('editorDisabled') : row.status }}</span><button v-if="fileSection" type="button" class="icon-button editor-remove" :disabled="disabled" :aria-label="t('editorRemoveAria').replace('{name}', row.name)" :title="t('editorRemove')" @click="pendingRemoval = row"><Icon name="trash" :size="16" /></button></li></ul>
          <p v-else class="editor-empty">{{ filter ? t('editorNoMatchingItems') : t('editorNoItems').replace('{section}', title.toLowerCase()) }}</p>
          <p v-if="section === 'versions'" class="hint">{{ t('editorVersionsHint') }}</p>
        </template>
      </template>
      <div v-if="dirty" class="editor-save-bar" role="group" :aria-label="t('editorUnsavedChanges')"><span>{{ working ? t('working') : t('editorUnsavedChanges') }}</span><button type="button" class="button editor-revert" :disabled="disabled" @click="revert">{{ t('editorDiscardChanges') }}</button><button type="button" class="button button-primary editor-save" :disabled="disabled || (settingsSection && instance.running)" @click="save">{{ t('editorSaveChanges') }}</button></div>
    </div>
    <AppDialog v-if="pendingLeave" class="editor-discard-confirm" size="small" role="alertdialog" :title="t('editorUnsavedChanges')" describedby="editor-discard-description" :t="t" @close="pendingLeave = null">
      <p id="editor-discard-description">{{ t('editorDiscardDescription') }}</p>
      <template #footer>
        <button type="button" class="button button-quiet button-danger editor-discard-button" @click="discardChanges">{{ t('editorDiscardChanges') }}</button>
        <button type="button" class="button editor-keep-editing" data-autofocus @click="pendingLeave = null">{{ t('editorKeepEditing') }}</button>
        <button type="button" class="button button-primary editor-save-continue" :disabled="disabled || (settingsSection && instance.running)" @click="saveAndContinue">{{ t('editorSaveChanges') }}</button>
      </template>
    </AppDialog>
    <ModBrowserModal v-if="showModBrowser" :instance="instance" :service="modService" :t="t" @close="showModBrowser = false" />
  </div>
</template>

<style>
.editor { display: grid; grid-template-columns: 184px minmax(0, 1fr); gap: 36px; scroll-margin-top: 0; }
.editor-nav { position: sticky; top: 24px; align-self: start; display: grid; gap: 1px; max-height: calc(100vh - 48px); margin-left: -12px; overflow-y: auto; }
.editor-indicator { position: absolute; top: 0; left: 0; right: 0; z-index: 0; border: 1px solid rgba(255, 255, 255, .06); border-radius: var(--radius-control); background: var(--raised); box-shadow: 0 2px 10px rgba(0, 0, 0, .2); pointer-events: none; transition: transform 340ms var(--ease-liquid), height 340ms var(--ease-liquid), opacity var(--motion-fast); }
.editor-indicator::before { content: ''; position: absolute; left: 2px; top: 50%; width: 3px; height: 16px; border-radius: 99px; background: var(--accent); box-shadow: 0 0 10px rgba(61, 180, 255, .5); transform: translateY(-50%); }
.editor-tab { position: relative; z-index: 1; min-height: 32px; padding: 4px 12px; border-radius: var(--radius-control); color: var(--text-secondary); text-align: left; transition: background-color var(--motion), color var(--motion), transform var(--motion-fast); }
.editor-tab:hover { color: var(--text); background: rgba(255, 255, 255, .04); }
.editor-tab:active { transform: scale(.98); }
.editor-tab[aria-current] { color: var(--text); font-weight: 500; }
.editor-tab:focus-visible { outline-offset: -2px; }
.editor-tab.separated { margin-top: 10px; }
.editor-content { display: flex; flex-direction: column; gap: 16px; min-width: 0; max-width: 1200px; padding-bottom: 32px; }
.editor-content h3 { margin-top: 8px; }
.editor-header { display: flex; align-items: center; gap: 6px; min-height: 36px; }
.editor-header > h2 { margin-right: 10px; animation: awake-panel-in 300ms var(--ease-liquid); }
.editor-feedback { flex: 1; min-width: 0; color: var(--running); font-size: 13px; }
.editor-error { display: flex; align-items: center; flex-wrap: wrap; gap: 12px; padding: 12px 16px; border-radius: var(--radius-control); background: var(--raised); color: var(--danger); }
.editor-error > p { flex: 1; min-width: 200px; overflow-wrap: anywhere; }
.editor-toolbar { display: flex; align-items: center; flex-wrap: wrap; gap: 10px; }
.editor-toolbar > h3 { flex: 1; }
.editor-toolbar > .tag { margin-left: auto; }
.editor-filter { flex: 1 1 200px; max-width: 360px; margin-right: auto; }
.editor-empty { padding: 28px 0; color: var(--text-secondary); }
.editor-console { height: calc(100vh - 210px); min-height: 220px; overflow: auto; padding: 14px 16px; border-radius: var(--radius-card); background: var(--rail); font: 12px/1.65 Consolas, 'Cascadia Mono', monospace; white-space: pre; overscroll-behavior: contain; }
.editor-console.wrap-lines { white-space: pre-wrap; overflow-wrap: anywhere; }
.editor-notes { min-height: 320px; }
.editor-settings, .editor-settings > fieldset { display: grid; gap: 18px; }
.editor-fields { display: flex; align-items: flex-end; flex-wrap: wrap; gap: 14px; }
.editor-fields .select-trigger { width: 190px; }
.editor-block { display: grid; gap: 14px; padding-bottom: 24px; border-bottom: 1px solid var(--hairline); }
.editor-block > legend, .editor-block > h3 { margin: 0; font-size: 16px; font-weight: 600; }
.editor-block > legend { margin-bottom: 14px; }
.jvm-arguments { font-family: Consolas, 'Cascadia Mono', monospace; font-size: 13px; }
.editor-remove-confirm { display: flex; align-items: center; flex-wrap: wrap; gap: 10px; padding: 12px 16px; border-radius: var(--radius-control); background: var(--raised); animation: awake-panel-in 280ms var(--ease-liquid); }
.editor-remove-confirm > p { flex: 1; min-width: 200px; overflow-wrap: anywhere; }
.editor-file-row { content-visibility: auto; contain-intrinsic-size: auto 60px; transition: background-color var(--motion-fast), opacity var(--motion); }
.editor-file-row.is-disabled strong { color: var(--text-secondary); }
.component-rows .row { justify-content: space-between; min-height: 40px; padding: 6px 0; }
.facts > div { display: grid; grid-template-columns: 180px minmax(0, 1fr); gap: 16px; padding: 9px 0; }
.facts > div + div { border-top: 1px solid var(--hairline); }
.facts dt { color: var(--text-secondary); }
.facts dd { overflow-wrap: anywhere; }
/* Stays in reach while a long settings page scrolls under it. */
.editor-save-bar { position: sticky; bottom: 16px; z-index: 4; display: flex; align-items: center; flex-wrap: wrap; gap: 10px; padding: 10px 10px 10px 18px; border: 1px solid var(--hairline); border-radius: var(--radius-card); background: var(--raised); box-shadow: var(--shadow-float); animation: awake-page-in 300ms var(--ease-liquid); }
.editor-save-bar > span { flex: 1; min-width: 120px; font-weight: 500; }
.editor-save-bar > .editor-revert { background: var(--hover); }
@media (max-width: 1100px) { .editor { grid-template-columns: 160px minmax(0, 1fr); gap: 24px; } }
</style>
