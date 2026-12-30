<script setup lang="ts">
import type { UpdateState } from '../features/library/model.ts';
import type { MessageKey } from '../i18n/catalogs.ts';
import AppDialog from './AppDialog.vue';
import UpdateActions from './UpdateActions.vue';
import UpdateDetails from './UpdateDetails.vue';

defineProps<{ state: UpdateState; busy: boolean; t: (key: MessageKey) => string }>();
const emit = defineEmits<{ (e: 'close'): void; (e: 'check'): void; (e: 'download', kind: 'setup' | 'portable' | 'release'): void; (e: 'automatic', enabled: boolean): void }>();
</script>

<template>
  <AppDialog class="update-dialog" title="Awake Launcher" :t="t" @close="emit('close')">
    <UpdateDetails :state="state" :busy="busy" :t="t" @automatic="value => emit('automatic', value)" />
    <template #footer><UpdateActions v-if="state.status !== 'unavailable'" :state="state" :busy="busy" :t="t" @check="emit('check')" @download="kind => emit('download', kind)" /><button v-else type="button" class="button" @click="emit('close')">{{ t('close') }}</button></template>
  </AppDialog>
</template>
