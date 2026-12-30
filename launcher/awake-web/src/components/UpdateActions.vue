<script setup lang="ts">
import { computed } from 'vue';
import type { UpdateState } from '../features/library/model.ts';
import type { MessageKey } from '../i18n/catalogs.ts';

const props = defineProps<{ state: UpdateState; busy: boolean; t: (key: MessageKey) => string }>();
const emit = defineEmits<{ (e: 'check'): void; (e: 'download', kind: 'setup' | 'portable' | 'release'): void }>();
const available = computed(() => props.state.status === 'available');
const download = computed(() => props.state.canInstall ? 'setup' : props.state.portable && props.state.hasPortable ? 'portable' : undefined);
const checkLabel = computed<MessageKey>(() => ({ installing: 'updateInstalling', downloading: 'updateDownloading', error: 'retry' } as Record<string, MessageKey>)[props.state.status] ?? 'checkForUpdates');
</script>

<template>
  <template v-if="available">
    <button type="button" class="button button-quiet" :disabled="busy" @click="emit('check')">{{ t('checkForUpdates') }}</button>
    <button v-if="state.hasRelease" type="button" class="button update-release" :class="{ 'button-primary': !download }" :disabled="busy" @click="emit('download', 'release')">{{ t('updateReleasePage') }}</button>
    <button v-if="download" type="button" class="button button-primary update-download" :disabled="busy" @click="emit('download', download)">{{ t(download === 'setup' ? 'updateDownloadSetup' : 'updateDownloadPortable') }}</button>
  </template>
  <button v-else-if="state.status !== 'unavailable'" type="button" class="button update-check" :disabled="busy || ['checking', 'downloading', 'installing'].includes(state.status)" @click="emit('check')">{{ t(checkLabel) }}</button>
</template>
