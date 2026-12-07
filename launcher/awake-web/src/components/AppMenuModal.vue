<script setup lang="ts">
import type { MessageKey } from '../i18n/catalogs.ts';
import type { Action } from '../features/library/model.ts';

defineProps<{
  compact: boolean;
  reducedMotion: boolean;
  t: (key: MessageKey) => string;
}>();

const emit = defineEmits<{
  (e: 'close'): void;
  (e: 'action', name: Action): void;
  (e: 'update-pref', key: string, val: unknown): void;
  (e: 'open-accounts'): void;
  (e: 'open-settings', tab?: 'general' | 'java' | 'memory' | 'window' | 'about'): void;
}>();

function triggerAction(actionName: Action) {
  emit('close');
  emit('action', actionName);
}

function openAccounts() {
  emit('close');
  emit('open-accounts');
}

function openSettings(tab: 'general' | 'java' | 'memory' | 'window' | 'about' = 'general') {
  emit('close');
  emit('open-settings', tab);
}

interface MenuItem { label: MessageKey; icon: string; run: () => void }
// Line icons drawn on a 24px grid, matching the section headers.
const icon = {
  folder: 'M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z',
  layers: 'M12 2 2 7l10 5 10-5-10-5z M2 17l10 5 10-5 M2 12l10 5 10-5',
  box: 'M21 8 12 3 3 8v8l9 5 9-5z M3 8l9 5 9-5 M12 13v8',
  file: 'M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z M14 2v6h6 M8 13h8 M8 17h5',
  cup: 'M17 8h1a4 4 0 0 1 0 8h-1 M3 8h14v9a4 4 0 0 1-4 4H7a4 4 0 0 1-4-4z M6 2v2 M10 2v2 M14 2v2',
  shirt: 'M20.4 3.5 16 2a4 4 0 0 1-8 0L3.6 3.5a2 2 0 0 0-1.3 2.2l.6 3.5a1 1 0 0 0 1 .8H6v10a2 2 0 0 0 2 2h8a2 2 0 0 0 2-2V10h2.2a1 1 0 0 0 1-.8l.6-3.5a2 2 0 0 0-1.4-2.2z',
  refresh: 'M21 12a9 9 0 1 1-2.6-6.4 M21 3v6h-6',
  terminal: 'M4 17l6-6-6-6 M12 19h8',
  user: 'M20 21v-2a4 4 0 0 0-4-4H8a4 4 0 0 0-4 4v2 M16 7a4 4 0 1 1-8 0 4 4 0 0 1 8 0z',
  sliders: 'M4 21v-7 M4 10V3 M12 21v-9 M12 8V3 M20 21v-5 M20 12V3 M1 14h6 M9 8h6 M17 16h6',
  trash: 'M3 6h18 M8 6V4a2 2 0 0 1 2-2h4a2 2 0 0 1 2 2v2 M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6',
  alert: 'M12 9v4 M12 17h.01 M10.3 3.9 1.8 18a2 2 0 0 0 1.7 3h17a2 2 0 0 0 1.7-3L13.7 3.9a2 2 0 0 0-3.4 0z',
  info: 'M22 12a10 10 0 1 1-20 0 10 10 0 0 1 20 0z M12 16v-4 M12 8h.01',
};
const sections: { title: MessageKey; icon: string; items: MenuItem[] }[] = [
  { title: 'folders', icon: icon.folder, items: [
    { label: 'rootFolder', icon: icon.folder, run: () => triggerAction('openRootFolder') },
    { label: 'instancesFolder', icon: icon.layers, run: () => triggerAction('openInstancesFolder') },
    { label: 'modsFolder', icon: icon.box, run: () => triggerAction('openModsFolder') },
    { label: 'logsFolder', icon: icon.file, run: () => triggerAction('openLogsFolder') },
    { label: 'javaFolder', icon: icon.cup, run: () => triggerAction('openJavaFolder') },
    { label: 'skinsFolder', icon: icon.shirt, run: () => triggerAction('openSkinsFolder') },
  ] },
  { title: 'tools', icon: icon.sliders, items: [
    { label: 'checkForUpdates', icon: icon.refresh, run: () => triggerAction('checkForUpdates') },
    { label: 'logs', icon: icon.terminal, run: () => triggerAction('logs') },
    { label: 'accounts', icon: icon.user, run: openAccounts },
    { label: 'settings', icon: icon.sliders, run: () => openSettings('general') },
    { label: 'clearMetadata', icon: icon.trash, run: () => triggerAction('clearMetadata') },
  ] },
];
const help: MenuItem[] = [
  { label: 'reportBug', icon: icon.alert, run: () => triggerAction('reportBug') },
  { label: 'aboutAwake', icon: icon.info, run: () => openSettings('about') },
];
</script>

<template>
  <div class="modal-overlay" @click.self="emit('close')">
    <div class="modal-dialog app-menu-dialog glass-surface" role="dialog" aria-modal="true" :aria-label="t('appMenuTitle')">
      <header class="modal-header">
        <div class="modal-title-group">
          <svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
            <rect x="3" y="3" width="7" height="7" rx="1.5" />
            <rect x="14" y="3" width="7" height="7" rx="1.5" />
            <rect x="14" y="14" width="7" height="7" rx="1.5" />
            <rect x="3" y="14" width="7" height="7" rx="1.5" />
          </svg>
          <h2>{{ t('appMenuTitle') }}</h2>
        </div>
        <button class="modal-close-btn" :aria-label="t('close')" @click="emit('close')">✕</button>
      </header>

      <div class="modal-body app-menu-body">
        <section v-for="group in sections" :key="group.title" class="menu-section">
          <h3 class="section-title">
            <svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path :d="group.icon" /></svg>
            {{ t(group.title) }}
          </h3>
          <div class="menu-card-grid">
            <button v-for="item in group.items" :key="item.label" class="menu-grid-btn" type="button" @click="item.run()">
              <svg class="menu-icon" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path :d="item.icon" /></svg>
              <span class="btn-label">{{ t(item.label) }}</span>
            </button>
          </div>
        </section>

        <section class="menu-section">
          <h3 class="section-title">
            <svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path :d="icon.sliders" /></svg>
            {{ t('filters') }}
          </h3>
          <div class="menu-toggles-row">
            <label class="toggle-card">
              <span>{{ t('compact') }}</span>
              <input type="checkbox" :checked="compact" @change="emit('update-pref', 'compact', ($event.target as HTMLInputElement).checked)" />
            </label>
            <label class="toggle-card">
              <span>{{ t('reducedMotion') }}</span>
              <input type="checkbox" :checked="reducedMotion" @change="emit('update-pref', 'reducedMotion', ($event.target as HTMLInputElement).checked)" />
            </label>
          </div>
        </section>

        <section class="menu-section">
          <h3 class="section-title">
            <svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path :d="icon.info" /></svg>
            {{ t('help') }}
          </h3>
          <div class="menu-card-grid">
            <button v-for="item in help" :key="item.label" class="menu-grid-btn" type="button" @click="item.run()">
              <svg class="menu-icon" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path :d="item.icon" /></svg>
              <span class="btn-label">{{ t(item.label) }}</span>
            </button>
          </div>
        </section>
      </div>
    </div>
  </div>
</template>
