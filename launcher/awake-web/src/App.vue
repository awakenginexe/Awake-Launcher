<script setup lang="ts">
import { computed, nextTick, onMounted, onUnmounted, ref, shallowRef, watch } from 'vue';
import { useLauncher } from './composables/useLauncher.ts';
import { groupNames } from './features/library/model.ts';
import type { Action, Instance } from './features/library/model.ts';
import ActionMenu, { type MenuAnchor, type MenuItem } from './components/ActionMenu.vue';
import { dialogOpen } from './components/AppDialog.vue';
import AccountsModal from './components/AccountsModal.vue';
import BusyBar from './components/BusyBar.vue';
import CreateInstanceModal from './components/CreateInstanceModal.vue';
import GpuLaunchModal from './components/GpuLaunchModal.vue';
import Icon from './components/Icon.vue';
import NavigationRail from './components/NavigationRail.vue';
import PackUpdateModal from './components/PackUpdateModal.vue';
import PackVersionConfirmation from './components/PackVersionConfirmation.vue';
import UpdateModal from './components/UpdateModal.vue';
import DiscoverPage from './pages/DiscoverPage.vue';
import InstancePage from './pages/InstancePage.vue';
import LibraryPage from './pages/LibraryPage.vue';
import SettingsPage from './pages/SettingsPage.vue';
import SkinsPage from './pages/SkinsPage.vue';

type Page = 'library' | 'instance' | 'discover' | 'skins' | 'settings';

const { state, status, totalPlaytime, busy, failure, showFailure, reducedMotion, systemMotion, t, connect, select, launch, action, preference, searchPacks, packVersions, packDetails, minecraftVersions, browseArchive, localInstances, instanceDetails, instanceCommand, editorChange, editorRequest, accountsRequest, javaService, modService, skinService, coverService, gpuService, gpuChoice, continueGpuLaunch, updateService, packService, packChoice, decidePackUpdate, packConfirmation, confirmPackUpdate } = useLauncher();

const page = ref<Page>('library');
const visited = ref(new Set<Page>());
const openId = ref('');
const openSection = ref('overview');
const settingsTab = ref('general');
const skinAccountId = ref('');
const createTab = ref<'custom' | 'import'>();
const showAccounts = ref(false);
const showUpdates = ref(false);
const menu = shallowRef<{ id: string; anchor: MenuAnchor; invoker: HTMLElement } | null>(null);
const library = ref<InstanceType<typeof LibraryPage>>();
const instancePage = ref<InstanceType<typeof InstancePage>>();
const libraryScroll = ref<HTMLElement>();
let libraryOffset = 0;

const enabled = computed(() => status.value === 'ready' && !busy.value && !state.value.deletion.active);
const groups = computed(() => groupNames(state.value.instances, state.value.locale));
const activeAccount = computed(() => state.value.accounts.find(account => account.active));
const openedInstance = computed(() => find(openId.value));
const find = (id: string) => state.value.instances.find(instance => instance.id === id);

/** Every way out of the instance page passes its unsaved-changes check first. */
function navigate(next: Page, prepare?: () => void, focus?: () => void) {
  const proceed = () => {
    if (page.value === 'library') libraryOffset = libraryScroll.value?.scrollTop ?? 0;
    const returning = next === 'library' && page.value !== 'library';
    prepare?.();
    visited.value.add(next);
    page.value = next;
    void nextTick(() => {
      if (returning && libraryScroll.value) libraryScroll.value.scrollTop = libraryOffset;
      if (focus) focus();
      else if (returning) library.value?.focusActive();
      else document.getElementById('page')?.focus();
    });
  };
  if (page.value === 'instance' && instancePage.value) instancePage.value.leave(proceed);
  else proceed();
}
function go(next: Page) { if (next !== page.value) navigate(next); }
function openInstance(id: string, section = 'overview') {
  if (!find(id)) return;
  navigate('instance', () => {
    openId.value = id; openSection.value = section;
    if (state.value.selectedId !== id) void select(id);
  });
}
/** The chosen account, or the active one when none was chosen or the chosen one is gone. */
const skinAccount = computed(() => state.value.accounts.some(account => account.id === skinAccountId.value) ? skinAccountId.value : activeAccount.value?.id ?? '');
function openSkins(id = '') {
  showAccounts.value = false;
  skinAccountId.value = id;
  go('skins');
}
function skinFailed(error: unknown, id: string) { showFailure(error, async () => { failure.value = null; openSkins(id); }); }
function openAccounts() { menu.value = null; createTab.value = undefined; showUpdates.value = false; showAccounts.value = true; }
// The page belongs to an instance that is gone, for example after it was deleted.
watch(openedInstance, instance => {
  if (instance || page.value !== 'instance') return;
  page.value = 'library';
  void nextTick(() => { if (libraryScroll.value) libraryScroll.value.scrollTop = libraryOffset; document.getElementById('page')?.focus(); });
});
watch(accountsRequest, openAccounts);
// The native side asks for the console after a crash or when an instance cannot launch. Unsaved work always wins.
watch(editorRequest, request => {
  if (!request || !find(request.id) || (page.value === 'instance' && instancePage.value && !instancePage.value.idle())) return;
  menu.value = null; showAccounts.value = false; createTab.value = undefined; showUpdates.value = false;
  if (page.value === 'instance' && openId.value === request.id) instancePage.value?.show(request.section);
  else openInstance(request.id, request.section);
});

let updatePresentation = 0;
watch(() => [state.value.updates.presentation, page.value, settingsTab.value], () => {
  if (page.value === 'settings' && settingsTab.value === 'updates') updatePresentation = Math.max(updatePresentation, state.value.updates.presentation);
}, { immediate: true });
watch(() => [state.value.updates.presentation, page.value, dialogOpen(), state.value.modalActive, busy.value], () => {
  if (state.value.updates.presentation <= updatePresentation || page.value === 'instance' || dialogOpen() || state.value.modalActive || busy.value) return;
  updatePresentation = state.value.updates.presentation;
  menu.value = null; showUpdates.value = true;
}, { immediate: true });
watch(() => [showUpdates.value, state.value.updates.status], async () => {
  if (!showUpdates.value || state.value.updates.status !== 'available') return;
  await nextTick();
  if (showUpdates.value) await updateService.acknowledge().catch(() => {});
});

const menuInstance = computed(() => menu.value ? find(menu.value.id) : undefined);
const menuItems = computed<MenuItem[]>(() => {
  const instance = menuInstance.value;
  if (!instance) return [];
  const { running, broken, managerLinked, managerShared, pinned, canLaunch } = instance;
  const managed = Boolean(managerLinked || managerShared);
  return [
    ...(page.value === 'instance' ? [] : [
      running ? { id: 'kill', label: t('kill'), icon: 'stop' as const } : { id: 'launch', label: t('play'), icon: 'play' as const, disabled: !canLaunch || broken },
      { id: 'edit', label: t('manage'), icon: 'settings' as const },
      { id: 'log', label: t('logs'), icon: 'log' as const },
      { id: 'folder', label: t('folder'), icon: 'folder' as const },
    ]),
    { id: 'pin', label: t(pinned ? 'unpin' : 'pin'), icon: 'pin', separated: page.value !== 'instance' },
    { id: 'rename', label: t('rename'), icon: 'edit' },
    { id: 'changeGroup', label: t('changeGroup'), icon: 'group' },
    { id: 'copy', label: t('copy'), icon: 'copy', disabled: running || managed },
    { id: 'export', label: t('export'), icon: 'export', disabled: running || broken || managed },
    { id: 'delete', label: t('delete'), icon: 'trash', danger: true, separated: true, disabled: running || managed },
  ];
});
function openMenu(instance: Instance, anchor: MenuAnchor, invoker: HTMLElement) {
  if (enabled.value) menu.value = { id: instance.id, anchor, invoker };
}
function closeMenu(restoreFocus: boolean) {
  const invoker = menu.value?.invoker;
  menu.value = null;
  if (restoreFocus) invoker?.focus();
}
function runMenu(item: string) {
  const instance = menuInstance.value;
  closeMenu(true);
  if (!instance) return;
  if (item === 'edit') openInstance(instance.id);
  else if (item === 'log') openInstance(instance.id, 'log');
  else if (item === 'pin') togglePin(instance);
  else void action(item as Action, instance.id);
}
function togglePin(instance: Instance) { if (enabled.value) void preference('pin', { id: instance.id, pinned: !instance.pinned }); }
function play(id: string) { if (enabled.value) void launch(id); }
function stop(id: string) { if (enabled.value) void action('kill', id); }
function create(name: Action, payload: unknown) { createTab.value = undefined; void action(name, JSON.stringify(payload)); }

// Most actions finish at once; only the ones that keep the user waiting are worth a notice.
const working = ref(false);
let workingTimer: ReturnType<typeof setTimeout> | undefined;
watch(busy, value => {
  clearTimeout(workingTimer);
  if (value) workingTimer = setTimeout(() => { working.value = true; }, 400);
  else working.value = false;
});

function keydown(event: KeyboardEvent) {
  if (event.defaultPrevented || dialogOpen() || menu.value || status.value !== 'ready') return;
  if ((event.ctrlKey || event.metaKey) && event.key.toLowerCase() === 'f') {
    event.preventDefault();
    if (page.value === 'library') library.value?.focusSearch();
    else navigate('library', undefined, () => library.value?.focusSearch());
    return;
  }
  if (page.value === 'library') return;
  if (event.altKey && event.key === 'ArrowLeft') { event.preventDefault(); go('library'); return; }
  if (event.key !== 'Escape') return;
  const target = event.target as HTMLElement;
  // In a text field the first Escape only leaves the field.
  if (target.matches('textarea, input:not([type="checkbox"])')) { target.blur(); return; }
  event.preventDefault();
  go('library');
}
watch(() => state.value.locale, locale => { document.documentElement.lang = locale; }, { immediate: true });
onMounted(() => { window.addEventListener('keydown', keydown); void connect(); });
onUnmounted(() => { window.removeEventListener('keydown', keydown); clearTimeout(workingTimer); });
</script>

<template>
  <main class="launcher" :class="{ 'reduced-motion': reducedMotion }" :data-status="status" :data-page="page" :aria-busy="status === 'loading'">
    <div id="shell" class="shell">
      <a class="skip-link" href="#page">{{ t('skipToContent') }}</a>
      <NavigationRail :page="page" :account="activeAccount" :updates="state.updates" :enabled="enabled" :t="t" @go="place => place === 'skins' ? openSkins() : go(place)" @accounts="openAccounts" @updates="showUpdates = true" />
      <div id="page" class="page-area" tabindex="-1">
        <div v-if="status === 'error' && failure" class="connection-error" role="alert">
          <h1>{{ t('connectionTitle') }}</h1>
          <p>{{ t(failure.code) }}</p>
          <p v-if="failure.code === 'disconnected'" class="secondary">{{ t('openLauncher') }}</p>
          <button type="button" class="button button-primary" @click="failure.retry">{{ t('retry') }}</button>
          <details><summary>{{ t('technicalDetails') }}</summary><pre>{{ failure.detail }}</pre></details>
        </div>
        <template v-else>
          <Transition name="page">
            <div v-show="page === 'library'" ref="libraryScroll" class="page-scroll">
              <LibraryPage ref="library" :instances="state.instances" :sort="state.sortMode" :compact="state.compact" :locale="state.locale" :total-playtime="totalPlaytime" :loading="status === 'loading'" :enabled="enabled" :t="t" @open="openInstance" @play="play" @stop="stop" @pin="togglePin" @menu="openMenu" @sort="sort => preference('sortMode', sort)" @compact="value => preference('compact', value)" @create="tab => createTab = tab" @discover="go('discover')" />
            </div>
          </Transition>
          <Transition name="page">
            <div v-if="page === 'instance' && openedInstance" class="page-scroll">
              <InstancePage ref="instancePage" :key="openId" :instance="openedInstance" :initial-section="openSection" :change="editorChange" :locale="state.locale" :busy="busy" :enabled="enabled" :total-memory-mb="state.totalMemoryMb" :t="t" :details="instanceDetails" :command="instanceCommand" :minecraft-versions="minecraftVersions" :java-service="javaService" :mod-service="modService" :pack-service="packService" :cover-service="coverService" @back="go('library')" @play="play(openId)" @stop="stop(openId)" @folder="action('folder', openId)" @menu="(anchor, invoker) => openMenu(openedInstance!, anchor, invoker)" />
            </div>
          </Transition>
          <Transition name="page">
            <div v-if="visited.has('discover')" v-show="page === 'discover'" class="page-scroll">
              <DiscoverPage :groups="groups" :enabled="enabled" :locale="state.locale" :search-packs="searchPacks" :pack-versions="packVersions" :pack-details="packDetails" :t="t" @install="payload => action('installPack', JSON.stringify(payload))" />
            </div>
          </Transition>
          <Transition name="page">
            <div v-if="page === 'skins'" class="page-scroll">
              <SkinsPage :accounts="state.accounts" :account-id="skinAccount" :service="skinService" :report="skinFailed" :t="t" @account="id => skinAccountId = id" @accounts="openAccounts" />
            </div>
          </Transition>
          <Transition name="page">
            <div v-if="page === 'settings'" class="page-scroll">
              <SettingsPage v-model:tab="settingsTab" :settings="state.launcherSettings" :updates="state.updates" :busy="busy" :enabled="enabled" :total-memory-mb="state.totalMemoryMb" :compact="state.compact" :reduced-motion="state.reducedMotion" :system-motion="systemMotion" :locale="state.locale" :gpu-service="gpuService" :java-service="javaService" :t="t" @update-pref="preference" @action="name => action(name)" @download-update="updateService.openDownload" @automatic-updates="updateService.setAutomatic" />
            </div>
          </Transition>
        </template>
      </div>
      <ActionMenu v-if="menu && menuInstance" :key="menu.id" :label="menuInstance.name" :items="menuItems" :anchor="menu.anchor" @select="runMenu" @close="closeMenu" />
    </div>

    <div id="overlays"></div>
    <AccountsModal v-if="showAccounts" :accounts="state.accounts" :busy="busy" :t="t" @close="showAccounts = false" @action="(name, id) => action(name, id)" @skins="openSkins" />
    <CreateInstanceModal v-if="createTab" :initial-tab="createTab" :groups="groups" :busy="busy" :minecraft-versions="minecraftVersions" :browse-archive="browseArchive" :local-instances="localInstances" :t="t" @close="createTab = undefined" @create-quick="payload => create('createQuick', payload)" @import-archive="payload => create('importArchive', payload)" @import-local="payload => create('importLocal', payload)" @link-workspace="createTab = undefined; action('linkManagerWorkspace')" />
    <PackUpdateModal v-if="packChoice" :pack="packChoice.pack" :version="packChoice.version" :decide="decidePackUpdate" :t="t" @close="packChoice = null" />
    <PackVersionConfirmation v-else-if="packConfirmation" :confirmation="packConfirmation" :decide="confirmPackUpdate" :t="t" />
    <GpuLaunchModal v-if="gpuChoice" :settings="gpuChoice.settings" :service="gpuService" :t="t" @close="gpuChoice = null" @continue="continueGpuLaunch" />
    <UpdateModal v-if="showUpdates && !gpuChoice" :state="state.updates" :busy="busy" :t="t" @close="showUpdates = false" @check="action('checkForUpdates')" @download="updateService.openDownload" @automatic="updateService.setAutomatic" />
    <div v-if="state.modalActive" class="native-dialog-shade" aria-hidden="true"></div>

    <div class="notices">
      <div v-if="state.deletion.active" class="notice deletion-status" role="status"><strong>{{ t('deletingInstance') }}</strong><p>{{ state.deletion.name }}</p><BusyBar :label="t('deletingInstance')" /></div>
      <div v-else-if="working" class="notice working-notice" role="status"><strong>{{ t('working') }}</strong><BusyBar :label="t('working')" /></div>
      <div v-if="status === 'ready' && failure" class="notice operation-error" role="alert">
        <strong><Icon name="alert" :size="16" />{{ t('errorTitle') }}</strong>
        <p>{{ t(failure.code) }}</p>
        <details><summary>{{ t('technicalDetails') }}</summary><pre>{{ failure.detail }}</pre></details>
        <div class="notice-actions"><button type="button" class="button button-quiet dismiss-error" @click="failure = null">{{ t('dismiss') }}</button><button type="button" class="button retry-error" :disabled="busy" @click="failure.retry">{{ t('retry') }}</button></div>
      </div>
    </div>
  </main>
</template>

<style>
.launcher { height: 100%; }
.shell { display: flex; height: 100%; }
.page-area { position: relative; flex: 1; min-width: 0; height: 100%; overflow: hidden; outline: none; }
.page-scroll { height: 100%; overflow: hidden auto; scrollbar-gutter: stable; }
.page-enter-active { position: relative; z-index: 2; animation: awake-page-in 340ms var(--ease-liquid); }
.page-leave-active { position: absolute; inset: 0; z-index: 1; pointer-events: none; animation: awake-page-out 200ms var(--ease-out-soft) forwards; }
.skip-link { position: absolute; top: 8px; left: 8px; z-index: 50; padding: 8px 14px; border-radius: var(--radius-control); background: var(--accent); color: var(--accent-ink); font-weight: 600; text-decoration: none; transform: translateY(-60px); }
.skip-link:focus { transform: none; }
.connection-error { display: grid; align-content: center; justify-items: start; gap: 10px; max-width: 560px; height: 100%; margin: 0 auto; padding: 24px; overflow: auto; }
.connection-error > .button { margin: 12px 0; }
.connection-error > details { width: 100%; }
.native-dialog-shade { position: fixed; inset: 0; z-index: 45; background: rgba(0, 0, 0, .6); }
.notices { position: fixed; right: 20px; bottom: 20px; z-index: 50; display: grid; gap: 10px; width: min(360px, calc(100vw - 40px)); pointer-events: none; }
.notice { display: grid; gap: 6px; padding: 14px 16px; border: 1px solid var(--hairline); border-radius: var(--radius-card); background: var(--raised); box-shadow: var(--shadow-float); pointer-events: auto; animation: notice-in 340ms var(--ease-liquid); }
.notice > strong { display: flex; align-items: center; gap: 8px; font-weight: 600; }
.notice > p { color: var(--text-secondary); overflow-wrap: anywhere; }
.notice > .busy-bar { margin-top: 6px; }
.operation-error > strong > svg { color: var(--danger); }
.notice-actions { display: flex; justify-content: flex-end; gap: 8px; margin-top: 6px; }
.notice-actions > .retry-error { background: var(--hover); }
@keyframes notice-in { from { opacity: 0; transform: translateY(16px) scale(.95); filter: blur(4px); } to { opacity: 1; transform: none; filter: none; } }
</style>
