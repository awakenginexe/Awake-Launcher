<script setup lang="ts">
import { computed, onUnmounted, ref, shallowRef, watch } from 'vue';
import type { AccountItem } from '../features/library/model.ts';
import { parseSkinState, skinChanged } from '../features/library/skins.ts';
import type { SkinEntry, SkinService, SkinState, SkinVariant } from '../features/library/skins.ts';
import type { MessageKey } from '../i18n/catalogs.ts';
import BusyBar from '../components/BusyBar.vue';
import EmptyState from '../components/EmptyState.vue';
import Icon from '../components/Icon.vue';
import SkinPreview from '../components/SkinPreview.vue';
import ThemedSelect from '../components/ThemedSelect.vue';

const props = defineProps<{ accounts: AccountItem[]; accountId: string; service: SkinService; report: (error: unknown, accountId: string) => void; t: (key: MessageKey) => string }>();
const emit = defineEmits<{ (event: 'account', id: string): void; (event: 'accounts'): void }>();
const state = shallowRef<SkinState | null>(null), selected = shallowRef<SkinEntry | null>(null);
const variant = ref<SkinVariant>('CLASSIC'), capeId = ref(''), username = ref('');
const busy = ref(false), failure = ref(''), message = ref('');
const localName = ref('');
watch(selected, entry => { localName.value = entry?.name ?? ''; });
const minecraftReset = ref(false);
let revision = 0;
const defaults = computed(() => state.value?.defaults.filter(item => item.variant === variant.value) ?? []);
const accountOptions = computed(() => props.accounts.map(account => ({ value: account.id, label: account.name, imageUrl: account.headUrl })));
const capeUrl = computed(() => state.value?.capes.find(cape => cape.id === capeId.value)?.textureUrl ?? '');
const hasChanges = computed(() => minecraftReset.value || skinChanged(state.value, selected.value, variant.value, capeId.value));
const canApply = computed(() => !busy.value && state.value?.editable && hasChanges.value);
function pick(entry: SkinEntry) { selected.value = entry; variant.value = entry.variant; minecraftReset.value = false; message.value = ''; }
function resetCurrent() {
  selected.value = state.value?.current ?? null;
  variant.value = selected.value?.variant ?? 'CLASSIC';
  capeId.value = state.value?.capeId ?? '';
  minecraftReset.value = false; failure.value = ''; message.value = '';
}
function resetMinecraft() {
  if (!state.value?.minecraftDefault) return;
  resetCurrent();
  selected.value = state.value.minecraftDefault;
  variant.value = selected.value.variant;
  minecraftReset.value = true; message.value = props.t('skinResetPending');
}
function changeModel(value: SkinVariant) {
  minecraftReset.value = false; message.value = '';
  variant.value = value;
  if (selected.value?.id.startsWith('default/')) {
    const name = selected.value.name;
    selected.value = state.value?.defaults.find(entry => entry.name === name && entry.variant === value) ?? null;
  }
}
function accept(value: unknown, id: string, preview = false) {
  const result = parseSkinState(value);
  if (result.accountId !== id) throw new Error(props.t('skinAccountChanged'));
  state.value = result;
  minecraftReset.value = false;
  selected.value = preview ? result.preview ?? result.current : result.current;
  variant.value = selected.value?.variant ?? 'CLASSIC';
  capeId.value = result.capeId;
  return result;
}
async function loadCapeTextures(generation: number, id: string) {
  if (!state.value?.capes.some(cape => !cape.textureUrl)) return;
  const result = parseSkinState(await props.service.command(id, 'capes'));
  if (generation !== revision) return;
  if (result.accountId !== id) throw new Error(props.t('skinAccountChanged'));
  state.value = result;
}
async function load() {
  const generation = ++revision, id = props.accountId;
  state.value = null; selected.value = null; failure.value = ''; message.value = ''; busy.value = true;
  try {
    const result = await props.service.state(id);
    if (generation !== revision) return;
    accept(result, id);
    await loadCapeTextures(generation, id);
  }
  catch (error) { if (generation === revision) failure.value = error instanceof Error ? error.message : String(error); }
  finally { if (generation === revision) busy.value = false; }
}
async function run(command: string) {
  if (busy.value) return;
  if (command === 'apply' && minecraftReset.value) command = 'reset';
  const generation = ++revision, id = props.accountId;
  busy.value = true; failure.value = ''; message.value = '';
  try {
    const result = await props.service.command(id, command, { id: selected.value?.id ?? '', variant: variant.value, capeId: capeId.value, username: username.value.trim(), name: localName.value.trim() });
    if (generation !== revision) return;
    if (command === 'saveLocal') {
      const updated = parseSkinState(result);
      if (updated.accountId !== id) throw new Error(props.t('skinAccountChanged'));
      state.value = updated;
      message.value = props.t('skinLocalSaved');
    } else accept(result, id, command === 'browse' || command === 'lookup');
    if (command === 'apply' || command === 'reset') message.value = props.t('skinSaved');
    await loadCapeTextures(generation, id);
  } catch (error) {
    if (generation === revision) failure.value = error instanceof Error ? error.message : String(error);
    // The player has left this page or account, so the launcher tells them that the change did not happen.
    else props.report(error, id);
  }
  finally { if (generation === revision) busy.value = false; }
}
watch(() => props.accountId, () => { if (props.accountId) void load(); }, { immediate: true });
onUnmounted(() => { revision++; });
</script>

<template>
  <div class="skins-page" :aria-busy="busy">
    <header class="page-header">
      <h1>{{ t('skins') }}</h1>
      <ThemedSelect v-if="accounts.length" id="skin-account" class="skin-account" :label="t('accounts')" :model-value="accountId" :options="accountOptions" :disabled="busy" :placeholder="t('accounts')" @update:model-value="id => emit('account', id)" />
    </header>
    <EmptyState v-if="!accounts.length" :title="t('noAccountsYet')" :body="t('skinNoAccountHint')"><button type="button" class="button button-primary" @click="emit('accounts')">{{ t('addAccount') }}</button></EmptyState>
    <template v-else>
      <div class="skins-body">
        <div class="skin-display">
          <strong class="skin-selected-name truncate">{{ selected?.name }}</strong>
          <SkinPreview :texture-url="selected?.textureUrl ?? ''" :variant="variant" :name="selected?.name ?? ''" :cape-url="capeUrl" :t="t" />
        </div>
        <div class="skin-tools">
          <p v-if="state && !state.editable" class="secondary skin-readonly"><Icon name="info" :size="16" />{{ t('skinSignInHint') }}</p>
          <section class="skin-sources">
            <form class="skin-search" @submit.prevent="run('lookup')"><label class="search-field"><span class="visually-hidden">{{ t('skinUsername') }}</span><Icon name="search" :size="16" /><input id="skin-username" v-model="username" class="field" maxlength="16" :disabled="busy" :placeholder="t('skinUsername')" autocomplete="off" spellcheck="false" /></label><button type="submit" class="button" :disabled="busy || !/^[A-Za-z0-9_]{1,16}$/.test(username.trim())">{{ t('skinSearch') }}</button></form>
            <button type="button" class="button skin-select-file" :disabled="busy" @click="run('browse')"><Icon name="folder" :size="16" />{{ t('skinSelectFile') }}</button>
            <p class="hint">{{ t('skinSearchHint') }}</p>
          </section>
          <section class="skin-model-field"><h2>{{ t('skinModel') }}</h2>
            <div class="segmented skin-model-options" role="group" :aria-label="t('skinModel')"><button type="button" :aria-pressed="variant === 'CLASSIC'" :disabled="busy" @click="changeModel('CLASSIC')">{{ t('skinClassic') }}</button><button type="button" :aria-pressed="variant === 'SLIM'" :disabled="busy" @click="changeModel('SLIM')">{{ t('skinSlim') }}</button></div>
            <p class="hint">{{ t('skinModelHint') }}</p>
          </section>
          <section class="skin-saved"><h2>{{ t('skinLibrary') }}</h2>
            <div v-if="state?.current || state?.saved.length" class="skin-grid skin-library-grid"><button v-if="state.current" type="button" class="skin-default skin-current" :aria-pressed="selected?.id === state.current.id" :disabled="busy" @click="pick(state.current)"><SkinPreview thumbnail :texture-url="state.current.textureUrl" :variant="state.current.variant" :name="state.current.name" :t="t" /><span>{{ t('skinCurrent') }}</span></button><button v-for="entry in state.saved" :key="entry.id" type="button" class="skin-default" :aria-pressed="selected?.id === entry.id" :disabled="busy" @click="pick(entry)"><SkinPreview thumbnail :texture-url="entry.textureUrl" :variant="entry.variant" :name="entry.name" :t="t" /><span>{{ entry.name }}</span></button></div>
            <p v-if="!state?.saved.length" class="hint">{{ t('skinLibraryEmpty') }}</p>
          </section>
          <section class="skin-defaults"><h2>{{ t('skinDefaults') }}</h2><div class="skin-grid skin-default-grid"><button v-for="entry in defaults" :key="entry.id" type="button" class="skin-default" :aria-pressed="selected?.id === entry.id" :disabled="busy" @click="pick(entry)"><SkinPreview thumbnail :texture-url="entry.textureUrl" :variant="entry.variant" :name="entry.name" :t="t" /><span>{{ entry.name }}</span></button></div></section>
          <section class="skin-capes"><h2>{{ t('skinCape') }}</h2><div class="skin-grid skin-cape-grid" role="group" :aria-label="t('skinCape')">
            <button type="button" class="skin-cape-choice" :aria-pressed="capeId === ''" :disabled="busy || !state?.editable" @click="capeId = ''"><span class="skin-cape-none" aria-hidden="true"><Icon name="close" :size="20" /></span><span>{{ t('skinNoCape') }}</span></button>
            <button v-for="cape in state?.capes" :key="cape.id" type="button" class="skin-cape-choice" :aria-pressed="capeId === cape.id" :disabled="busy || !state?.editable" @click="capeId = cape.id"><span class="skin-cape-image" aria-hidden="true" :style="{ backgroundImage: cape.textureUrl ? `url(${cape.textureUrl})` : undefined }"></span><span>{{ cape.name }}</span></button>
          </div></section>
        </div>
      </div>
      <footer class="skin-actions">
        <div class="skin-status">
          <BusyBar v-if="busy" :label="t('skinWorking')" />
          <p v-else-if="failure" class="skin-feedback error-text" role="alert">{{ failure }}</p>
          <p v-else-if="message" class="skin-feedback hint" role="status">{{ message }}</p>
        </div>
        <form class="skin-local-save" @submit.prevent="run('saveLocal')"><input v-model="localName" class="field" maxlength="64" :aria-label="t('skinName')" :placeholder="t('skinName')" :disabled="busy || !selected" /><button type="submit" class="button" :disabled="busy || !selected || !localName.trim()">{{ t('skinSaveLocal') }}</button></form>
        <button type="button" class="button button-quiet skin-reset-current" :disabled="busy || !hasChanges" @click="resetCurrent">{{ t('editorDiscardChanges') }}</button>
        <button type="button" class="button button-quiet skin-reset-minecraft" :disabled="busy || !state?.editable || !state?.minecraftDefault" @click="resetMinecraft">{{ t('skinResetMinecraft') }}</button>
        <button type="button" class="button button-primary skin-apply" :disabled="!canApply" @click="run('apply')">{{ t('skinApplyAccount') }}</button>
      </footer>
    </template>
  </div>
</template>

<style scoped>
.skins-page { display: flex; flex-direction: column; min-height: 100%; padding: 24px var(--page-gutter-end) 0 var(--page-gutter); }
.skins-page :deep(.skin-account) { width: 220px; }
.skins-body { display: grid; flex: 1; grid-template-columns: minmax(300px, 5fr) minmax(0, 7fr); gap: 40px; max-width: 1280px; padding: 20px 0 28px; }
.skin-display { position: sticky; top: 24px; align-self: start; height: min(620px, calc(100vh - 176px)); min-height: 300px; }
.skin-tools { display: grid; align-content: start; gap: 28px; min-width: 0; }
.skin-tools h2 { margin-bottom: 10px; font-size: 16px; }
.skin-readonly { display: flex; align-items: center; gap: 10px; }
.skin-sources { display: flex; flex-wrap: wrap; gap: 10px; }
.skin-search { display: flex; flex: 1 1 280px; gap: 8px; }
.skin-search > .search-field { flex: 1; }
.skin-sources > .hint { flex-basis: 100%; }
.skin-library-grid + .hint { margin-top: 8px; }
.skin-model-field > .hint { margin-top: 8px; }
.skin-model-options > button { min-width: 96px; }
.skin-grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(104px, 1fr)); gap: 8px; }
.skin-default, .skin-cape-choice { display: grid; align-content: start; justify-items: center; gap: 6px; min-width: 0; padding: 12px 8px 8px; border: 1px solid transparent; border-radius: var(--radius-control); background: var(--surface); color: var(--text-secondary); font-size: 13px; transition: background-color 280ms var(--ease-liquid), border-color 280ms var(--ease-liquid), color 280ms var(--ease-liquid), transform 320ms var(--ease-liquid), box-shadow 320ms var(--ease-liquid); }
.skin-default:hover:not(:disabled), .skin-cape-choice:hover:not(:disabled) { background: var(--raised); transform: translateY(-3px); box-shadow: 0 8px 20px rgba(0, 0, 0, .26); }
.skin-default:active:not(:disabled), .skin-cape-choice:active:not(:disabled) { transform: translateY(-1px) scale(.97); }
.skin-default[aria-pressed='true'], .skin-cape-choice[aria-pressed='true'] { border-color: var(--accent); background: var(--raised); color: var(--text); box-shadow: 0 0 0 1px var(--accent), 0 8px 22px rgba(61, 180, 255, .16); }
.skin-default > span, .skin-cape-choice > span:last-child { max-width: 100%; overflow-wrap: anywhere; line-height: 1.45; }
.skin-cape-choice:disabled { opacity: .5; }
.skin-cape-image { width: 40px; height: 64px; background-position: -4px -4px; background-repeat: no-repeat; background-size: 256px 128px; image-rendering: pixelated; }
.skin-cape-none { display: grid; place-items: center; height: 64px; }
.skin-actions { position: sticky; bottom: 0; z-index: 5; display: flex; flex-wrap: wrap; align-items: center; gap: 8px; margin: 0 calc(-1 * var(--page-gutter-end)) 0 calc(-1 * var(--page-gutter)); padding: 12px var(--page-gutter-end) 12px var(--page-gutter); border-top: 1px solid var(--hairline); background: var(--background); }
.skin-status { flex: 1 1 60px; min-width: 0; }
.skin-status > .busy-bar { max-width: 200px; }
.skin-selected-name { position: absolute; top: 14px; left: 18px; z-index: 1; max-width: calc(100% - 36px); font-weight: 500; pointer-events: none; }
.skin-local-save { display: flex; gap: 6px; }
.skin-local-save > .field { width: 132px; }
@media (max-width: 1100px) { .skins-body { grid-template-columns: minmax(260px, 2fr) minmax(0, 3fr); gap: 24px; } }
</style>
