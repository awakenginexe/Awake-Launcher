<script setup lang="ts">
import { ref } from 'vue';
import type { MessageKey } from '../i18n/catalogs.ts';
import AppDialog from './AppDialog.vue';

const props = defineProps<{ confirmation: { instanceName: string; versionName: string; warning: string }; decide: (confirmed: boolean) => Promise<void>; t: (key: MessageKey) => string }>();
const working = ref(false);
const error = ref('');
async function choose(confirmed: boolean) {
  if (working.value) return;
  working.value = true; error.value = '';
  try { await props.decide(confirmed); }
  catch (reason) { error.value = reason instanceof Error ? reason.message : String(reason); }
  finally { working.value = false; }
}
</script>

<template>
  <AppDialog class="pack-version-confirmation" role="alertdialog" describedby="pack-confirm-warning" :title="t('packChangeVersion')" :busy="working" :t="t" @close="choose(false)">
    <h3>{{ confirmation.instanceName }}</h3>
    <p class="secondary pack-confirm-version">{{ t('packVersion') }}: <strong>{{ confirmation.versionName }}</strong></p>
    <p id="pack-confirm-warning">{{ confirmation.warning }}</p>
    <p v-if="error" class="error-text" role="alert">{{ error }}</p>
    <template #footer>
      <button type="button" class="button pack-cancel" data-autofocus :disabled="working" @click="choose(false)">{{ t('cancel') }}</button>
      <button type="button" class="button button-primary pack-confirm" :disabled="working" @click="choose(true)">{{ t('packChangeVersion') }}</button>
    </template>
  </AppDialog>
</template>

<style scoped>
.pack-confirm-version { margin-top: 2px; overflow-wrap: anywhere; }
.pack-confirm-version > strong { color: var(--text); font-weight: 500; }
#pack-confirm-warning { margin: 18px 0 0; white-space: pre-line; overflow-wrap: anywhere; }
.error-text { margin-top: 12px; }
</style>
