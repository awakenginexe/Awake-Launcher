<script setup lang="ts">
import { nextTick, ref } from 'vue';
import type { AccountItem, Action } from '../features/library/model.ts';
import type { MessageKey } from '../i18n/catalogs.ts';
import AppDialog from './AppDialog.vue';
import Icon from './Icon.vue';

defineProps<{ accounts: AccountItem[]; busy: boolean; t: (key: MessageKey) => string }>();
const emit = defineEmits<{ (e: 'close'): void; (e: 'action', name: Action, id?: string): void; (e: 'skins', id: string): void }>();
const username = ref('');
const addingOffline = ref(false);
const offlineInput = ref<HTMLInputElement>();
const removing = ref('');

function addOffline() { addingOffline.value = true; void nextTick(() => offlineInput.value?.focus()); }
function submitOffline() {
  const name = username.value.trim();
  if (!name) return;
  emit('action', 'addOffline', name);
  username.value = ''; addingOffline.value = false;
}
function remove(id: string) { removing.value = ''; emit('action', 'removeAccount', id); }
</script>

<template>
  <AppDialog class="accounts-dialog" :title="t('accounts')" :t="t" @close="emit('close')">
    <p v-if="!accounts.length" class="secondary accounts-empty">{{ t('noAccountsHint') }}</p>
    <ul v-else class="rows">
      <li v-for="account in accounts" :key="account.id" class="row account-row" :class="{ 'is-active': account.active }">
        <img v-if="account.headUrl" class="account-skin-head pixel-art" :src="account.headUrl" alt="" width="36" height="36" /><span v-else class="account-no-head"><Icon name="user" :size="18" /></span>
        <div class="row-copy"><strong>{{ account.name }}</strong><p>{{ account.type === 'microsoft' ? 'Microsoft' : t('offlineAccount') }}</p></div>
        <template v-if="removing === account.id">
          <button type="button" class="button button-quiet" @click="removing = ''">{{ t('cancel') }}</button>
          <button type="button" class="button button-danger account-remove-confirm" :disabled="busy" @click="remove(account.id)">{{ t('removeAccount') }}</button>
        </template>
        <template v-else>
          <span v-if="account.active" class="tag account-active"><Icon name="check" :size="12" />{{ t('activeBadge') }}</span>
          <button v-else type="button" class="button account-use" :disabled="busy" @click="emit('action', 'setDefaultAccount', account.id)">{{ t('setActive') }}</button>
          <button type="button" class="icon-button account-skins" :aria-label="`${t('skins')}: ${account.name}`" :title="t('skins')" @click="emit('skins', account.id)"><Icon name="skins" :size="16" /></button>
          <button type="button" class="icon-button account-refresh" :disabled="busy" :aria-label="`${t('refreshAccount')}: ${account.name}`" :title="t('refreshAccount')" @click="emit('action', 'refreshAccount', account.id)"><Icon name="refresh" :size="16" /></button>
          <button type="button" class="icon-button account-remove" :disabled="busy" :aria-label="`${t('removeAccount')}: ${account.name}`" :title="t('removeAccount')" @click="removing = account.id"><Icon name="trash" :size="16" /></button>
        </template>
      </li>
    </ul>
    <form v-if="addingOffline" class="offline-form" @submit.prevent="submitOffline">
      <input ref="offlineInput" v-model="username" class="field offline-name" :aria-label="t('enterUsername')" :placeholder="t('enterUsername')" autocomplete="off" spellcheck="false" />
      <button type="button" class="button button-quiet" @click="addingOffline = false">{{ t('cancel') }}</button>
      <button type="submit" class="button" :disabled="busy || !username.trim()">{{ t('addOffline') }}</button>
    </form>
    <template #footer>
      <button v-if="!addingOffline" type="button" class="button button-quiet add-offline" @click="addOffline">{{ t('addOffline') }}</button>
      <button type="button" class="button button-primary add-microsoft" data-autofocus :disabled="busy" @click="emit('action', 'addMicrosoft')"><Icon name="microsoft" :size="15" />{{ t('addMicrosoft') }}</button>
    </template>
  </AppDialog>
</template>

<style scoped>
.account-row { gap: 6px; }
.account-row > .row-copy { padding: 0 8px; }
.account-skin-head, .account-no-head { border-radius: 4px; }
.account-no-head { display: grid; place-items: center; width: 36px; height: 36px; background: var(--raised); color: var(--text-secondary); }
.account-active { margin-right: 6px; color: var(--text); }
.account-use { margin-right: 6px; }
.offline-form { display: flex; gap: 8px; margin-top: 16px; }
.accounts-empty { padding: 12px 0 8px; }
</style>
