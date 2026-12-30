<script setup lang="ts">
import LoadingSkeleton from './LoadingSkeleton.vue';
import { computed, onMounted, ref, watch } from 'vue';
import type { MessageKey } from '../i18n/catalogs.ts';
import Icon from './Icon.vue';

export interface JavaSettings {
  ok: boolean; error?: string; profile: string; inherited: boolean; globalProfile: string;
  path: string; version: string; vendor: string; majors: number[]; running: boolean; canceled?: boolean;
}
export interface JavaService {
  settings: (id: string) => Promise<unknown>;
  select: (id: string, profile: string) => Promise<unknown>;
  browse: (id: string) => Promise<unknown>;
}
const props = defineProps<{ instanceId?: string; revision?: number; service: JavaService; t: (key: MessageKey) => string }>();
const emit = defineEmits<{ (event: 'loaded'): void }>();
const options: { id: string; name: string | MessageKey; translated?: boolean; badge: MessageKey; description: MessageKey }[] = [
  { id: 'awake', name: 'javaAwake', translated: true, badge: 'javaRecommended', description: 'javaAwakeDescription' },
  { id: 'minecraft', name: 'javaMinecraft', translated: true, badge: 'javaMostCompatible', description: 'javaMinecraftDescription' },
  { id: 'microsoft', name: 'Microsoft OpenJDK', badge: 'javaPerformanceCompatibility', description: 'javaProviderDescription' },
  { id: 'graalvm', name: 'GraalVM', badge: 'javaExperimentalPerformance', description: 'javaGraalDescription' },
  { id: 'temurin', name: 'Eclipse Temurin', badge: 'javaStable', description: 'javaProviderDescription' },
  { id: 'zulu', name: 'Azul Zulu', badge: 'javaAlternative', description: 'javaProviderDescription' },
  { id: 'oracle', name: 'Oracle OpenJDK', badge: 'javaStandard', description: 'javaProviderDescription' },
  { id: 'custom', name: 'javaCustom', translated: true, badge: 'javaAdvanced', description: 'javaCustomDescription' },
];
const data = ref<JavaSettings>();
const working = ref(false);
const error = ref('');
const saved = ref(false);
const choice = computed(() => options.find(option => option.id === data.value?.profile) || options[0]);
const descriptions = [...new Set(options.map(option => option.description))];
const name = (option: typeof options[number]) => option.translated ? props.t(option.name as MessageKey) : option.name;
async function load() {
  working.value = true; error.value = '';
  try {
    const result = await props.service.settings(props.instanceId || '') as JavaSettings;
    if (!result.ok) throw new Error(result.error || props.t('editorReadError'));
    data.value = result;
  } catch (reason) { error.value = reason instanceof Error ? reason.message : String(reason); }
  finally { working.value = false; emit('loaded'); }
}
async function select(profile: string, browse = false) {
  if (working.value || data.value?.running) return;
  working.value = true; error.value = ''; saved.value = false;
  try {
    const result = await (browse ? props.service.browse(props.instanceId || '') : props.service.select(props.instanceId || '', profile)) as JavaSettings;
    if (result.canceled) return;
    if (!result.ok) throw new Error(result.error || props.t('editorActionError'));
    data.value = result; saved.value = true;
  } catch (reason) { error.value = reason instanceof Error ? reason.message : String(reason); }
  finally { working.value = false; }
}
onMounted(load);
watch(() => props.revision, () => { if (!working.value) void load(); });
</script>

<template>
  <section class="java-picker" :aria-label="t('javaRuntime')" :aria-busy="working">
    <div class="java-heading"><h3 v-if="!instanceId">{{ t('javaRuntime') }}</h3><span class="java-saved" role="status">{{ saved ? t('editorSaved') : '' }}</span></div>
    <p class="secondary">{{ instanceId ? t('javaInstanceHint') : t('javaGlobalHint') }}</p>
    <p v-if="error" class="java-error" role="alert"><span class="error-text">{{ error }}</span><button type="button" class="button" :disabled="working" @click="load">{{ t('retry') }}</button></p>
    <LoadingSkeleton v-if="working && !data" :label="t('working')" />
    <template v-if="data">
      <label v-if="instanceId" class="check java-inherit"><input type="checkbox" :checked="data.inherited" :disabled="working || data.running" @change="select(($event.target as HTMLInputElement).checked ? 'inherit' : data.profile)" />{{ t('javaUseGlobal') }}<span class="secondary">{{ name(options.find(option => option.id === data?.globalProfile) || options[0]) }}</span></label>
      <div class="java-options" :class="{ 'is-unavailable': data.running || data.inherited }" role="group" :aria-label="t('javaRuntime')">
        <button v-for="option in options" :key="option.id" type="button" class="java-option" :aria-pressed="!data.inherited && data.profile === option.id" :disabled="working || data.running || data.inherited" :data-java-profile="option.id" @click="select(option.id, option.id === 'custom' && (data.profile !== 'custom' || !data.path))">
          <strong>{{ name(option) }}</strong><span>{{ t(option.badge) }}</span><Icon name="check" :size="16" />
        </button>
      </div>
      <!-- Every description is laid out in the same cell, so choosing another option does not move what is below. -->
      <div class="java-descriptions secondary"><p v-for="description in descriptions" :key="description" :class="{ 'is-current': description === choice.description }" :aria-hidden="description !== choice.description">{{ t(description) }}</p></div>
      <div v-if="data.profile === 'custom'" class="java-path"><span>{{ t('javaExecutable') }}</span><output>{{ data.path || t('javaChooseExecutable') }}</output><button type="button" class="button" :disabled="working || data.running || data.inherited" @click="select('custom', true)">{{ t('javaBrowse') }}</button></div>
      <p v-if="data.majors.length" class="hint">{{ t('javaCompatibleVersions').replace('{versions}', data.majors.join(', ')) }}</p>
      <details v-if="data.path && data.profile !== 'custom'" class="java-last-runtime"><summary>{{ t('javaLastRuntime') }}</summary><p>{{ [data.vendor, data.version].filter(Boolean).join(' · ') }}</p><output>{{ data.path }}</output></details>
      <p v-if="data.running" class="hint">{{ t('javaStopGame') }}</p>
    </template>
  </section>
</template>

<style scoped>
.java-picker { display: grid; gap: 14px; }
.java-heading { display: flex; align-items: baseline; gap: 12px; }
.java-saved { color: var(--running); font-size: 13px; }
.java-heading + .secondary { margin-top: -8px; }
.java-error { display: flex; align-items: center; flex-wrap: wrap; gap: 12px; }
.java-options { display: grid; grid-template-columns: repeat(auto-fill, minmax(220px, 1fr)); gap: 8px; }
.java-option { position: relative; display: grid; gap: 1px; align-content: center; min-height: 58px; padding: 9px 38px 9px 14px; border: 1px solid transparent; border-radius: var(--radius-control); background: var(--surface); text-align: left; transition: background-color var(--motion); }
.java-option > strong { font-weight: 500; }
.java-option > span { color: var(--text-secondary); font-size: 12px; }
.java-option > svg { position: absolute; top: 50%; right: 12px; color: var(--accent); opacity: 0; transform: translateY(-50%); }
.java-option:hover:not(:disabled) { background: var(--raised); }
.java-option[aria-pressed='true'] { border-color: var(--accent); background: var(--raised); }
.java-option[aria-pressed='true'] > svg { opacity: 1; }
.java-options.is-unavailable { opacity: .5; }
.java-descriptions { display: grid; }
.java-descriptions > p { grid-area: 1 / 1; visibility: hidden; }
.java-descriptions > .is-current { visibility: visible; }
.java-path { display: grid; grid-template-columns: 1fr auto; align-items: center; gap: 2px 14px; padding: 12px 14px; border-radius: var(--radius-control); background: var(--surface); }
.java-path > span { color: var(--text-secondary); font-size: 13px; }
.java-path > output { grid-row: 2; overflow-wrap: anywhere; }
.java-path > button { grid-area: 1 / 2 / span 2; background: var(--raised); }
.java-last-runtime > p, .java-last-runtime > output { display: block; margin-top: 4px; font-size: 13px; overflow-wrap: anywhere; }
</style>
