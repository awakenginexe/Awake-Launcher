<script setup lang="ts">
import type { Instance } from '../features/library/model.ts';
import type { MessageKey } from '../i18n/catalogs.ts';
defineProps<{ instance: Instance; t: (key: MessageKey) => string }>();
</script>

<template>
  <span v-if="instance.running" class="tag tag-running">{{ t('running') }}</span>
  <span v-else-if="instance.broken" class="tag tag-warning">{{ t('broken') }}</span>
  <span v-else-if="!instance.canLaunch" class="tag">{{ t('unavailable') }}</span>
</template>
